// Sound: Wwise memory, voice limit and diagnostics for sounds that don't play.
//
// The game's sound engine is Audiokinetic Wwise, statically linked (the exe exports the AK:: API by name; addresses
// in patches.h, kAudio* / kAk*). Every sound the game makes is a Wwise event it posts by name: animation sound
// triggers (a roll's whoosh, footsteps; SoundComponent::playSoundId), cinematic sound tracks, ambience, UI. A posted
// event can fail to be heard in a few places, all vanilla behaviour:
//   - PostEvent refuses it (playing ID 0): the event's bank isn't loaded (yet), or Wwise is out of memory in its
//     default pool. The game ignores the result.
//   - It starts, but Wwise can't create the voice: the lower engine pool (voices, decoders, mix and stream buffers) is
//     full. Wwise drops the sound without telling the game; in this release build its error monitor is compiled out.
//   - It starts and gets a voice, but the playing voices are over the global voice limit (the Wwise project's setting
//     in Init.bnk; the game never sets one): the limiter stops the lowest-priority voices, typically short, quiet
//     effects such as a roll, when a fight, summons and ambience already fill it.
// The game creates the two Wwise pools at 8 MB each, half of Wwise's own defaults (Audio/WW_DEFAULT_POOL_SIZE,
// WW_LOWER_ENGINE_POOL_SIZE config vars; the Deathinitive Edition's higher quality sound didn't change them).
//
// What DS2Fix does:
//   - Pools (always on, the fix): before the game starts, the two config ints are raised to 32 MB (default pool) and
//     48 MB (lower engine pool). Only memory; nothing else in the sound changes.
//   - Voice limit ([Audio] VoiceLimit, default 256): once Init.bnk has set the project's limit, raises it to at least
//     that many voices with AK::SoundEngine::SetMaxNumVoicesLimit. "Game" keeps the project's limit. More voices
//     cost a little audio thread time, and very busy scenes get louder rather than losing sounds.
//   - Diagnostics: refused events (by name, the first time each), voices the limiter stopped, the voice count peak
//     against the limit, Wwise pool use (a warning near full), and every pause / resume of the game's four sound
//     categories (whatever did it). A summary line every 5 minutes when anything happened.
#include "fixes/audio.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "audiologic.h"
#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::audio {
namespace {
constexpr const wchar_t* kSection = L"Audio";
constexpr int kMaxRefusedNames = 40;
constexpr double kSummaryEvery = 300.0;

using NameStr_t = const char*(__fastcall*)(const void* name);
using SetMaxVoices_t = int(__fastcall*)(uint16_t);
using PlayId_t = int(__fastcall*)(void* comp, int id, bool flag);

NameStr_t g_nameStr = nullptr;
const uint8_t* const* g_poolTable = nullptr;
SetMaxVoices_t g_setMaxVoices = nullptr;
const int32_t* g_maxPools = nullptr;
const uint16_t* g_voiceLimit = nullptr;
const int32_t* g_voiceLimitLevel = nullptr;
const int32_t* g_voiceCount = nullptr;
const int32_t* g_voiceLeaving = nullptr;
void* const* g_soundMgr = nullptr;

SafetyHookMid g_postHook, g_cullStartHook, g_cullCheckHook;
SafetyHookInline g_playIdHook;

std::atomic<uint64_t> g_posted{0}, g_refused{0}, g_culled{0};
std::atomic<int> g_voiceWant{256};
std::atomic<void (*)(const char*, uint32_t)> g_postListener{nullptr};
std::atomic<void (*)(int, int, uintptr_t)> g_playIdListener{nullptr};

// Refused event names, logged the first time each (any thread).
SRWLOCK g_lock = SRWLOCK_INIT;
char g_refusedNames[kMaxRefusedNames][64] = {};
int g_refusedCount = 0;
bool g_refusedFull = false;

const char* EventName(const void* name) {
    if (!g_nameStr || !name) return nullptr;
    const char* s = nullptr;
    __try {
        s = g_nameStr(name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s = nullptr;
    }
    return s;
}

void NoteRefused(const char* name) {
    AcquireSRWLockExclusive(&g_lock);
    bool known = false;
    for (int i = 0; i < g_refusedCount && !known; ++i) known = std::strncmp(g_refusedNames[i], name, 63) == 0;
    bool log = !known && g_refusedCount < kMaxRefusedNames;
    bool full = !known && !log && !g_refusedFull;
    if (log) strncpy_s(g_refusedNames[g_refusedCount++], name, _TRUNCATE);
    if (full) g_refusedFull = true;
    ReleaseSRWLockExclusive(&g_lock);
    if (log)
        logger::Info("Audio: the sound engine refused event '{}' (its sound bank isn't loaded, or sound memory is full); "
                     "logged once per event",
                     name);
    else if (full)
        logger::Info("Audio: {} different events refused so far; further new ones are only counted", kMaxRefusedNames);
}

// After AK::SoundEngine::PostEvent in the game's wrapper: rax = playing ID, r14 = event Name.
void OnPostDone(safetyhook::Context& ctx) {
    g_posted.fetch_add(1, std::memory_order_relaxed);
    uint32_t id = static_cast<uint32_t>(ctx.rax);
    auto listener = g_postListener.load(std::memory_order_acquire);
    if (id && !listener) return;
    const char* name = EventName(reinterpret_cast<const void*>(ctx.r14));
    if (!id) {
        g_refused.fetch_add(1, std::memory_order_relaxed);
        NoteRefused(name ? name : "?");
    }
    if (listener) listener(name ? name : "?", id);
}

void OnCull(safetyhook::Context&) { g_culled.fetch_add(1, std::memory_order_relaxed); }

int __fastcall PlayIdDetour(void* comp, int id, bool flag) {
    int r = g_playIdHook.call<int>(comp, id, flag);
    if (auto fn = g_playIdListener.load(std::memory_order_acquire))
        fn(id, r, reinterpret_cast<uintptr_t>(_ReturnAddress()));
    return r;
}

int VoicesNow() {
    if (!g_voiceCount || !g_voiceLeaving) return -1;
    return *g_voiceCount - *g_voiceLeaving;
}

// ---- game thread state
bool g_limitDone = false;
int g_projectLimit = 0;
double g_wwiseSeen = 0;
int g_peak = 0, g_peakWindow = 0;
uint64_t g_lastPosted = 0, g_lastRefused = 0, g_lastCulled = 0;
double g_lastSummary = 0;
bool g_firstCullLogged = false;
uint32_t g_catFlags[4] = {};
bool g_catKnown = false;
uint32_t g_poolPeak[16] = {};
bool g_poolWarned[16] = {};

void ApplyLimit() {
    if (!g_limitDone || !g_setMaxVoices || !g_voiceLimit) return;
    int want = g_voiceWant.load();
    uint16_t target = want > 0 ? audiologic::VoiceLimitFor(want, static_cast<uint16_t>(g_projectLimit))
                               : static_cast<uint16_t>(g_projectLimit);
    if (*g_voiceLimit == target) return;
    uint16_t before = *g_voiceLimit;
    g_setMaxVoices(target);
    logger::Info("Audio: voice limit {} -> {} ({})", before, *g_voiceLimit,
                 want > 0 ? std::format("[Audio] VoiceLimit = at least {}", want) : std::string("the game's own"));
}

// Once Init.bnk has set the project's limit (level 2), or Wwise has been up for a while without one.
void CheckLimit(double now) {
    if (g_limitDone || !g_voiceLimit || !g_voiceLimitLevel) return;
    int level = *g_voiceLimitLevel;
    if (level == 3) {
        if (VoicesNow() <= 0 && !fixes::gamestate::InGameplay()) return;
        if (g_wwiseSeen == 0) g_wwiseSeen = now;
        if (now - g_wwiseSeen < 10.0) return;
    }
    g_limitDone = true;
    g_projectLimit = *g_voiceLimit;
    logger::Info("Audio: Wwise voice limit {} ({}); voices playing now {}", g_projectLimit,
                 level == 2   ? "the game's Wwise project setting"
                 : level == 3 ? "Wwise's default, the project sets none"
                              : "set elsewhere",
                 VoicesNow());
    ApplyLimit();
}

void PoolReport(bool always) {
    if (!g_poolTable || !g_maxPools || !*g_poolTable) return;
    int n = *g_maxPools;
    if (n > 16) n = 16;
    std::string line;
    for (int i = 0; i < n; ++i) {
        const uint8_t* pool = *g_poolTable + i * patches::kAkPoolStride;
        uint32_t st[2] = {*reinterpret_cast<const uint32_t*>(pool + patches::kAkPoolReserved),
                          *reinterpret_cast<const uint32_t*>(pool + patches::kAkPoolUsed)};
        if (st[0] == 0 || st[1] > st[0]) continue;  // unused entry
        if (st[1] > g_poolPeak[i]) g_poolPeak[i] = st[1];
        bool full = audiologic::PoolNearlyFull(st[1], st[0]);
        if (full && !g_poolWarned[i])
            logger::Info("Audio: Wwise memory pool {} is nearly full: {:.1f} of {:.1f} MB (sounds may be dropped)", i,
                         st[1] / 1048576.0, st[0] / 1048576.0);
        g_poolWarned[i] = full;
        if (always)
            line += std::format("{}{}: {:.1f}/{:.1f} MB (peak {:.1f})", line.empty() ? "" : ", ", i, st[1] / 1048576.0,
                                st[0] / 1048576.0, g_poolPeak[i] / 1048576.0);
    }
    if (always && !line.empty()) logger::Info("Audio: Wwise pools used/size: {}", line);
}

void WatchCategories() {
    if (!g_soundMgr) return;
    auto* mgr = static_cast<const uint8_t*>(*g_soundMgr);
    if (!mgr) return;
    uint32_t f[4];
    for (int i = 0; i < 4; ++i) f[i] = *reinterpret_cast<const uint32_t*>(mgr + patches::kSoundMgrCategoryFlags + i * 0x10);
    if (g_catKnown && std::memcmp(f, g_catFlags, sizeof f) == 0) return;
    for (int i = 0; i < 4; ++i) {
        if (g_catKnown && f[i] == g_catFlags[i]) continue;
        bool paused = (f[i] & 2) != 0;
        if (g_catKnown && ((f[i] ^ g_catFlags[i]) & 2))
            logger::Info("Audio: sound category {} {} (flags {:#x} -> {:#x}; {})", i, paused ? "PAUSED" : "resumed",
                         g_catFlags[i], f[i], fixes::gamestate::InGameplay() ? "in gameplay" : fixes::gamestate::Reason());
        else if (g_catKnown)
            logger::Info("Audio: sound category {} flags {:#x} -> {:#x}", i, g_catFlags[i], f[i]);
        else if (paused)
            logger::Info("Audio: sound category {} is paused (flags {:#x})", i, f[i]);
    }
    std::memcpy(g_catFlags, f, sizeof f);
    g_catKnown = true;
}

void OnTick() {
    double now = timing::Seconds();
    CheckLimit(now);
    WatchCategories();
    int v = VoicesNow();
    if (v > g_peak) g_peak = v;
    if (v > g_peakWindow) g_peakWindow = v;
    uint64_t culled = g_culled.load(std::memory_order_relaxed);
    if (culled && !g_firstCullLogged) {
        g_firstCullLogged = true;
        logger::Info("Audio: the voice limit ({}) stopped a playing sound to make room ({} voices playing); further "
                     "ones are counted in the summary",
                     g_voiceLimit ? *g_voiceLimit : 0, v);
    }
    if (g_lastSummary == 0) g_lastSummary = now;
    if (now - g_lastSummary < kSummaryEvery) {
        static double lastPools = 0;
        if (now - lastPools >= 10.0) {  // keep the pool peaks and the near-full warning current
            lastPools = now;
            PoolReport(false);
        }
        return;
    }
    g_lastSummary = now;
    uint64_t posted = g_posted.load(std::memory_order_relaxed), refused = g_refused.load(std::memory_order_relaxed);
    if (posted == g_lastPosted) return;  // no sound (menus, loading)
    logger::Info("Audio: last {:.0f} min: {} events posted, {} refused, {} voices stopped by the voice limit ({}); "
                 "voices peak {} ({} since start)",
                 kSummaryEvery / 60, posted - g_lastPosted, refused - g_lastRefused, culled - g_lastCulled,
                 g_voiceLimit ? *g_voiceLimit : 0, g_peakWindow, g_peak);
    PoolReport(true);
    g_lastPosted = posted;
    g_lastRefused = refused;
    g_lastCulled = culled;
    g_peakWindow = 0;
}

void LoadSettings() {
    std::wstring v = config::GetString(kSection, L"VoiceLimit");
    int want = 256;
    for (int i = 0; i < 3; ++i)
        if (_wcsicmp(v.c_str(), audiologic::kVoiceChoices[i]) == 0) want = audiologic::VoiceChoiceValue(i);
    g_voiceWant = want;
}

template <class Fn>
bool Mid(SafetyHookMid& hook, const PatchSpec& spec, Fn fn, uintptr_t* where = nullptr) {
    uintptr_t at = memory::Resolve(spec);
    if (!at) return false;
    if (where) *where = at;
    hook = safetyhook::create_mid(reinterpret_cast<void*>(at), fn);
    if (!hook) logger::Info("Audio: failed to hook {} at {:#x}", spec.name, at);
    return static_cast<bool>(hook);
}
}  // namespace

void InstallEarly() {
    uintptr_t at = memory::Resolve(patches::kAudioPoolSizes);
    if (!at) {
        logger::Write("Audio: Wwise pool sizes NOT raised (init code not found)");
        return;
    }
    auto* def = *reinterpret_cast<uint32_t**>(memory::RelTarget(at, 3, 7));
    auto* low = *reinterpret_cast<uint32_t**>(memory::RelTarget(at + patches::kAudioLowerPoolLoad, 3, 7));
    uint32_t def0 = *def, low0 = *low;
    *def = audiologic::RaisedPool(def0, audiologic::kDefaultPoolBytes);
    *low = audiologic::RaisedPool(low0, audiologic::kLowerPoolBytes);
    logger::Info("Audio: Wwise memory pools: default {} -> {} MB, lower engine (voices) {} -> {} MB", def0 >> 20,
                 *def >> 20, low0 >> 20, *low >> 20);
}

void Install() {
    LoadSettings();
    if (uintptr_t at = memory::Resolve(patches::kSacrificeCStrCall))
        if (*reinterpret_cast<const uint8_t*>(at) == 0xE8) g_nameStr = reinterpret_cast<NameStr_t>(memory::RelTarget(at, 1, 5));
    if (uintptr_t at = memory::Resolve(patches::kAkGetPoolStats)) {
        g_maxPools = reinterpret_cast<const int32_t*>(memory::RelTarget(at + patches::kAkPoolCountCmp, 2, 6));
        g_poolTable = reinterpret_cast<const uint8_t* const*>(memory::RelTarget(at + patches::kAkPoolTableLoad, 3, 7));
    }
    if (uintptr_t at = memory::Resolve(patches::kAkSetMaxVoices)) {
        g_setMaxVoices = reinterpret_cast<SetMaxVoices_t>(at);
        g_voiceLimitLevel = reinterpret_cast<const int32_t*>(memory::RelTarget(at + patches::kAkVoiceLimitLevelCmp, 2, 7));
        g_voiceLimit = reinterpret_cast<const uint16_t*>(memory::RelTarget(at + patches::kAkVoiceLimitStore, 3, 7));
    }
    uintptr_t cullAt = 0;
    if (Mid(g_cullStartHook, patches::kAkVoiceStartCull, OnCull, &cullAt)) {
        g_voiceCount = reinterpret_cast<const int32_t*>(memory::RelTarget(cullAt + patches::kAkVoiceCountLoad, 2, 6));
        g_voiceLeaving = reinterpret_cast<const int32_t*>(memory::RelTarget(cullAt + patches::kAkVoiceLeavingSub, 2, 6));
    }
    Mid(g_cullCheckHook, patches::kAkVoiceCheckCull, OnCull);
    if (uintptr_t at = memory::Resolve(patches::kFocusSuspend)) {
        uintptr_t call = at + patches::kFocusSuspendSoundMgrCall;
        if (*reinterpret_cast<const uint8_t*>(call) == 0xE8) {
            uintptr_t getter = memory::RelTarget(call, 1, 5);
            g_soundMgr = reinterpret_cast<void* const*>(memory::RelTarget(getter + patches::kSoundMgrGetterLoad, 3, 7));
        }
    }
    bool post = g_nameStr && Mid(g_postHook, patches::kAudioPostEventDone, OnPostDone);
    framelimiter::AddTickListener(&OnTick);
    logger::Info("Audio: diagnostics on (events {}, voice limit {}, voice culling {}, pools {}, sound categories {}); "
                 "[Audio] VoiceLimit {}",
                 post ? "watched" : "NOT watched", g_voiceLimit ? "found" : "NOT found",
                 g_cullStartHook ? "counted" : "NOT counted", g_poolTable ? "watched" : "NOT watched",
                 g_soundMgr ? "watched" : "NOT watched",
                 g_voiceWant.load() ? std::format("at least {}", g_voiceWant.load()) : std::string("Game"));
}

void Reload() {
    LoadSettings();
    ApplyLimit();  // from the menu (game thread)
}

void SetPostListener(void (*fn)(const char*, uint32_t)) { g_postListener.store(fn, std::memory_order_release); }

void HookSoundTriggers(void (*fn)(int, int, uintptr_t)) {
    if (!g_playIdHook) {
        uintptr_t at = memory::Resolve(patches::kSoundPlayId);
        if (!at) return;
        g_playIdHook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&PlayIdDetour));
        if (!g_playIdHook) {
            logger::Info("Audio: failed to hook the sound trigger play at {:#x}", at);
            return;
        }
    }
    g_playIdListener.store(fn, std::memory_order_release);
}

Stats Now() {
    Stats s;
    s.posted = g_posted.load(std::memory_order_relaxed);
    s.refused = g_refused.load(std::memory_order_relaxed);
    s.culled = g_culled.load(std::memory_order_relaxed);
    s.voices = VoicesNow();
    s.voicesPeak = g_peak;
    s.limit = g_voiceLimit ? *g_voiceLimit : 0;
    return s;
}
}  // namespace fixes::audio
