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
//   - Voice limit (always on, 256): once Init.bnk has set the project's limit, raises it to at least that many voices
//     with AK::SoundEngine::SetMaxNumVoicesLimit. More voices cost a little audio thread time, and very busy scenes
//     get louder rather than losing sounds.
//   - Diagnostics: refused events (by name, the first time each), voices the limiter stopped, the voice count peak
//     against the limit, Wwise pool use (a warning near full), and every pause / resume of the game's four sound
//     categories (whatever did it). A summary line every 5 minutes when anything happened.
//   - Output (always on, #63): while Wwise starts (patches::kAkEngineStartTimer, before its output exists) DS2Fix reads
//     the default playback device from Windows (name, format, "Configure speakers" setup, headphones or not) and logs
//     it. Wwise mixes for the device's channel count (7.1 from 7 channels, 5.1 from 4); when the device is left at
//     5.1 / 7.1 but Windows says only two speakers or ears are there (physical speakers, headphones / headset), Wwise
//     is set to stereo, so the centre channel (most dialogue) and the surround sounds are mixed into left / right
//     instead of going to speakers that aren't there (audiologic::ForceStereo). A device at another rate than Wwise's
//     48 kHz gets two more output buffers (audiologic::RefillsFor) against crackling.
//   - Mono ([Audio] Mono, off by default, live): Wwise plays its whole mix through one XAudio2 source voice (the sink's,
//     patches::kAkSinkList). With Mono on, that voice gets an output matrix that sends the same sum of all its channels
//     to every speaker (audiologic::MonoMatrix; the subwoofer channel stays apart); off puts back the matrix it had.
//     Checked every frame tick: a new sink (the output restarted) gets it again.
//   - Device-loss hang (always on, issue #1): XAudio2 2.7 (the output Wwise plays through) could deadlock when the
//     playback device went away or changed (issue #1: right when a controller was turned back on): Windows'
//     audio session report stops the mixing thread and waits for it while holding the engine lock, and the mixing
//     thread, whose pass failed at the same moment, blocks on that lock with its own report. Wwise's audio thread then
//     waits on the engine and the game's main thread on Wwise's full command queue: the game froze for good.
//     xaudiopatch.cpp (gate in xaudiogatelogic.h) skips the mixing thread's report while the other one runs; checked
//     every second, so an XAudio2_7.dll loaded later (or again) gets it too. Reproduced and checked with the real DLL
//     by tools/xaudiorepro.
#include "fixes/audio.h"

#include <windows.h>
#include <intrin.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <atomic>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "audiologic.h"
#include "config.h"
#include "fixes/background.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "iat.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"
#include "xaudiopatch.h"

namespace fixes::audio {
namespace {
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
std::atomic<void (*)(const char*, uint32_t)> g_postListener{nullptr};
std::atomic<void (*)(const char*, uint32_t)> g_postWatcher{nullptr};  // SetPostWatcher (gear wheel in focus)
std::atomic<void (*)(const char*, uint32_t, uint64_t)> g_captionWatcher{nullptr};  // SetCaptionWatcher
std::atomic<void (*)(const char*, uint32_t)> g_voiceWatcher{nullptr};  // SetVoiceWatcher (subtitle speaker names)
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
    auto watcher = g_postWatcher.load(std::memory_order_acquire);
    auto captions = g_captionWatcher.load(std::memory_order_acquire);
    auto voice = g_voiceWatcher.load(std::memory_order_acquire);
    if (id && !listener && !watcher && !captions && !voice) return;
    const char* name = EventName(reinterpret_cast<const void*>(ctx.r14));
    if (!id) {
        g_refused.fetch_add(1, std::memory_order_relaxed);
        NoteRefused(name ? name : "?");
    }
    if (listener) listener(name ? name : "?", id);
    if (watcher) watcher(name ? name : "?", id);
    if (captions && id && name) captions(name, id, static_cast<uint64_t>(ctx.r15));
    if (voice && id) voice(name ? name : "?", id);
}

void OnCull(safetyhook::Context&) { g_culled.fetch_add(1, std::memory_order_relaxed); }

thread_local void* t_triggerComp = nullptr;

int __fastcall PlayIdDetour(void* comp, int id, bool flag) {
    int r = g_playIdHook.call<int>(comp, id, flag);
    if (auto fn = g_playIdListener.load(std::memory_order_acquire)) {
        t_triggerComp = comp;
        fn(id, r, reinterpret_cast<uintptr_t>(_ReturnAddress()));
        t_triggerComp = nullptr;
    }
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
    uint16_t target = audiologic::VoiceLimitFor(audiologic::kVoiceLimit, static_cast<uint16_t>(g_projectLimit));
    if (*g_voiceLimit == target) return;
    uint16_t before = *g_voiceLimit;
    g_setMaxVoices(target);
    logger::Info("Audio: voice limit {} -> {} (at least {})", before, *g_voiceLimit, audiologic::kVoiceLimit);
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

// ---- mono ([Audio] Mono), game thread
// XAudio2 2.7 voice methods by vtable slot (IXAudio2Voice has no IUnknown): GetVoiceDetails 0, SetOutputMatrix 16,
// GetOutputMatrix 17. XAUDIO2_VOICE_DETAILS (2.7) = {CreationFlags, InputChannels, InputSampleRate}.
using GetDetails_t = void(__stdcall*)(void* self, uint32_t* details);
using SetMatrix_t = long(__stdcall*)(void* self, void* dest, uint32_t src, uint32_t dst, const float* m, uint32_t op);
using GetMatrix_t = void(__stdcall*)(void* self, void* dest, uint32_t src, uint32_t dst, float* m);

std::atomic<bool> g_monoWanted{false};
void* const* g_sinkHead = nullptr;      // the XAudio2 sink list's head (kAkSinkList)
std::atomic<uint32_t> g_deviceMask{0};  // the mastering voice's channel mask (output setup), 0 = not known
void* g_monoVoice = nullptr;            // the source voice the state below is for
bool g_monoOn = false;                  // the mono matrix is set on g_monoVoice
bool g_monoSaved = false, g_monoFailed = false;
float g_savedMatrix[64] = {};
uint32_t g_monoIn = 0, g_monoOut = 0;

void* VSlot(void* obj, int slot) { return (*static_cast<void***>(obj))[slot]; }

// The sink's voices (SEH: the sink can go away with the output). False if there is none.
bool ReadSink(void*& voice, void*& master, uint32_t& config, uint32_t& inCh, uint32_t& outCh) {
    __try {
        auto* sink = static_cast<const uint8_t*>(*g_sinkHead);
        if (!sink) return false;
        voice = *reinterpret_cast<void* const*>(sink + patches::kAkSinkVoice);
        master = *reinterpret_cast<void* const*>(sink + patches::kAkSinkMaster);
        config = *reinterpret_cast<const uint32_t*>(sink + patches::kAkSinkChannelConfig);
        if (!voice || !master) return false;
        uint32_t d[4] = {};
        reinterpret_cast<GetDetails_t>(VSlot(voice, 0))(voice, d);
        inCh = d[1];
        reinterpret_cast<GetDetails_t>(VSlot(master, 0))(master, d);
        outCh = d[1];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

long SetMatrixSafe(void* voice, void* master, uint32_t in, uint32_t out, const float* m) {
    __try {
        return reinterpret_cast<SetMatrix_t>(VSlot(voice, 16))(voice, master, in, out, m, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool GetMatrixSafe(void* voice, void* master, uint32_t in, uint32_t out, float* m) {
    __try {
        reinterpret_cast<GetMatrix_t>(VSlot(voice, 17))(voice, master, in, out, m);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void MonoTick() {
    if (!g_sinkHead) return;
    bool want = g_monoWanted.load(std::memory_order_relaxed);
    if (!want && !g_monoOn) return;
    void *voice = nullptr, *master = nullptr;
    uint32_t config = 0, in = 0, out = 0;
    if (!ReadSink(voice, master, config, in, out)) return;
    if (voice != g_monoVoice) {  // a new output (or the first): nothing of ours is on it
        g_monoVoice = voice;
        g_monoOn = g_monoSaved = g_monoFailed = false;
    }
    if (want == g_monoOn || g_monoFailed) return;
    uint32_t wwiseCh = config & 0xFF;
    if (in == 0 || out == 0 || in > 8 || out > 8 || (wwiseCh && wwiseCh != in)) {
        g_monoFailed = true;
        logger::Info("Audio: mono NOT applied (Wwise output voice {} channels, Wwise says {}, device {})", in, wwiseCh,
                     out);
        return;
    }
    if (!g_monoSaved) {
        g_monoSaved = GetMatrixSafe(voice, master, in, out, g_savedMatrix);
        g_monoIn = in;
        g_monoOut = out;
    }
    float m[64] = {};
    const float* use = m;
    if (want) {
        audiologic::MonoMatrix(config >> 12, in, g_deviceMask.load(), out, m);
    } else if (g_monoSaved && g_monoIn == in && g_monoOut == out) {
        use = g_savedMatrix;
    } else {
        for (uint32_t o = 0; o < out; ++o) m[o * in + (o < in ? o : in - 1)] = 1.0f;  // fallback: channel to channel
    }
    long hr = SetMatrixSafe(voice, master, in, out, use);
    if (hr < 0) {
        g_monoFailed = true;
        logger::Info("Audio: mono {} failed ({:#x}; {} -> {} channels)", want ? "on" : "off", static_cast<uint32_t>(hr),
                     in, out);
        return;
    }
    g_monoOn = want;
    logger::Info("Audio: mono {} ({} Wwise channels -> {} device channels)",
                 want ? "on, every speaker plays the whole mix" : "off", in, out);
}

// XAudio2 2.7 device-loss hang (xaudiopatch.h): patch the DLL once it's loaded (again after a reload), log its
// critical errors (the device went away) and the reports the fix skipped.
void XAudioTick(double now) {
    static double next = 0;
    static int lastState = -1;
    static uint32_t lastErrors = 0;
    if (now < next) return;
    next = now + 1.0;
    xaudiopatch::State st = xaudiopatch::Ensure();
    if (static_cast<int>(st) != lastState && st != xaudiopatch::State::NotLoaded) {
        if (st == xaudiopatch::State::Patched)
            logger::Info("Audio: XAudio2 2.7 device-loss hang fix in place");
        else
            logger::Info("Audio: XAudio2 2.7 device-loss hang fix NOT applied ({})",
                         st == xaudiopatch::State::Unknown ? xaudiopatch::UnknownReason() : "memory not writable");
        lastState = static_cast<int>(st);
    }
    xaudiopatch::Counts c = xaudiopatch::Now();
    if (c.errors != lastErrors) {
        logger::Info("Audio: XAudio2 lost its output (critical error {:#010x}, {} so far; the playback device went away "
                     "or changed); mixing thread reports skipped against the hang: {}",
                     c.lastError, c.errors, c.skipped);
        lastErrors = c.errors;
    }
}

void OnTick() {
    double now = timing::Seconds();
    XAudioTick(now);
    MonoTick();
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

// ---- output setup (#63), on the game's thread inside AK::SoundEngine::Init

using Qpf_t = BOOL(WINAPI*)(LARGE_INTEGER*);
Qpf_t g_qpf = nullptr;
uintptr_t g_engineStartRet = 0;
uint32_t* g_mainChannelConfig = nullptr;  // AkInitSettings global: settingsMainOutput.channelConfig
uint16_t* g_refills = nullptr;            // AkPlatformInitSettings global: uNumRefillsInVoice
std::atomic<bool> g_outputDone{false};

// Windows property keys (mmdeviceapi.h / functiondiscoverykeys), spelt out so no GUID library is needed.
constexpr PROPERTYKEY kFormFactorKey{{0x1da5d803, 0xd492, 0x4edd, {0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e}}, 0};
constexpr PROPERTYKEY kPhysicalSpeakersKey{{0x1da5d803, 0xd492, 0x4edd, {0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e}},
                                           3};
constexpr PROPERTYKEY kDeviceFormatKey{{0xf19f064d, 0x082c, 0x4e27, {0xbc, 0x73, 0x68, 0x82, 0xa1, 0xbb, 0x8e, 0x4c}}, 0};
constexpr PROPERTYKEY kFriendlyNameKey{{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

struct DeviceInfo {
    audiologic::Endpoint e;
    uint32_t bits = 0, mask = 0;
    char name[128] = {};
    bool found = false;
};

void QueryDevice(DeviceInfo& d) {
    // The thread may already be in COM (another apartment: RPC_E_CHANGED_MODE, still usable).
    HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr;
    IMMDevice* dev = nullptr;
    IPropertyStore* props = nullptr;
    if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                   reinterpret_cast<void**>(&en))) &&
        SUCCEEDED(en->GetDefaultAudioEndpoint(eRender, eConsole, &dev)) &&
        SUCCEEDED(dev->OpenPropertyStore(STGM_READ, &props))) {
        d.found = true;
        PROPVARIANT v;
        PropVariantInit(&v);
        if (SUCCEEDED(props->GetValue(kFriendlyNameKey, &v)) && v.vt == VT_LPWSTR && v.pwszVal)
            WideCharToMultiByte(CP_UTF8, 0, v.pwszVal, -1, d.name, sizeof d.name - 1, nullptr, nullptr);
        PropVariantClear(&v);
        if (SUCCEEDED(props->GetValue(kFormFactorKey, &v)) && v.vt == VT_UI4) d.e.formFactor = v.ulVal;
        PropVariantClear(&v);
        if (SUCCEEDED(props->GetValue(kPhysicalSpeakersKey, &v)) && v.vt == VT_UI4) d.e.physical = v.ulVal;
        PropVariantClear(&v);
        if (SUCCEEDED(props->GetValue(kDeviceFormatKey, &v)) && v.vt == VT_BLOB && v.blob.pBlobData &&
            v.blob.cbSize >= sizeof(WAVEFORMATEX)) {
            const auto* wf = reinterpret_cast<const WAVEFORMATEX*>(v.blob.pBlobData);
            d.e.channels = wf->nChannels;
            d.e.rate = wf->nSamplesPerSec;
            d.bits = wf->wBitsPerSample;
            if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && v.blob.cbSize >= sizeof(WAVEFORMATEXTENSIBLE)) {
                const auto* x = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(wf);
                d.mask = x->dwChannelMask;
                if (x->Samples.wValidBitsPerSample) d.bits = x->Samples.wValidBitsPerSample;
            }
        }
        PropVariantClear(&v);
    }
    if (props) props->Release();
    if (dev) dev->Release();
    if (en) en->Release();
    if (SUCCEEDED(co)) CoUninitialize();
}

const char* FormFactorName(uint32_t f) {
    switch (f) {
        case 0: return "remote network device";
        case 1: return "speakers";
        case 2: return "line out";
        case 3: return "headphones";
        case 4: return "microphone";
        case 5: return "headset";
        case 6: return "handset";
        case 7: return "digital pass-through";
        case 8: return "S/PDIF";
        case 9: return "HDMI / DisplayPort";
        default: return "unknown kind";
    }
}

void SetUpOutput(const DeviceInfo& d) {
    if (!d.found) {
        logger::Write("Audio: no default playback device found in Windows; Wwise output left to the game");
        return;
    }
    uint32_t sp = 0;
    for (uint32_t m = d.e.physical; m; m &= m - 1) ++sp;
    logger::Info("Audio: playback device '{}' ({}): {} Hz, {}-bit, {} channels (mask {:#x}); Windows speaker setup {}",
                 d.name, FormFactorName(d.e.formFactor), d.e.rate, d.bits, d.e.channels, d.mask,
                 d.e.physical ? std::format("{} speakers (mask {:#x})", sp, d.e.physical) : std::string("not set"));
    if (d.mask && d.e.channels) g_deviceMask = d.mask;  // the mastering voice has the device's channels
    bool ears = d.e.formFactor == audiologic::kFormHeadphones || d.e.formFactor == audiologic::kFormHeadset;
    if (g_mainChannelConfig && *g_mainChannelConfig == 0 && audiologic::ForceStereo(d.e)) {
        *g_mainChannelConfig = audiologic::AkChannelConfig(audiologic::kStereoMask);
        logger::Info("Audio: the device mixes for {} channels but has {}: Wwise set to stereo (centre and surround "
                     "sounds mixed into left / right)",
                     d.e.channels, ears ? "two ears" : "two speakers");
    } else if (d.e.channels > 2) {
        logger::Info("Audio: Wwise mixes for {} (the device's {} channels). Only two speakers? Set the device to Stereo "
                     "in Windows (Sound > Configure), or the centre channel (most dialogue) is lost",
                     d.e.channels >= 7 ? "7.1" : "5.1", d.e.channels);
    }
    if (g_refills) {
        uint16_t was = *g_refills, want = audiologic::RefillsFor(d.e.rate, was);
        if (want != was) {
            *g_refills = want;
            logger::Info("Audio: the device runs at {} Hz, Wwise at {}: output buffers {} -> {} (against crackling)",
                         d.e.rate, audiologic::kWwiseRate, was, want);
        }
    }
    if (d.e.rate > 96000)
        logger::Info("Audio: {} Hz is a very high output rate; if cutscenes stay green or sound crackles, 48000 Hz in "
                     "Windows (Sound > device Properties > Advanced) is the safest",
                     d.e.rate);
}

bool QueryDeviceSafe(DeviceInfo& d) {
    __try {
        QueryDevice(d);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

BOOL WINAPI HookQpf(LARGE_INTEGER* f) {
    if (g_engineStartRet && reinterpret_cast<uintptr_t>(_ReturnAddress()) == g_engineStartRet &&
        !g_outputDone.exchange(true)) {
        DeviceInfo d;
        if (QueryDeviceSafe(d))
            SetUpOutput(d);
        else
            logger::Write("Audio: reading the playback device failed; Wwise output left to the game");
    }
    return g_qpf ? g_qpf(f) : QueryPerformanceFrequency(f);  // (null only while the import is being swapped)
}

void InstallOutput() {
    uintptr_t init = memory::Resolve(patches::kAkInitSettingsCopy);
    uintptr_t plat = memory::Resolve(patches::kAkPlatformSettingsCopy);
    g_engineStartRet = memory::Resolve(patches::kAkEngineStartTimer);
    if (!init || !plat || !g_engineStartRet) {
        logger::Write("Audio: Wwise output setup NOT applied (init code not found)");
        return;
    }
    g_mainChannelConfig =
        reinterpret_cast<uint32_t*>(memory::RelTarget(init, 3, 7) + patches::kAkMainOutputChannelConfig);
    g_refills = reinterpret_cast<uint16_t*>(memory::RelTarget(plat, 3, 7) + patches::kAkPlatformRefills);
    iat::Hook("KERNEL32.dll", "QueryPerformanceFrequency", reinterpret_cast<void*>(&HookQpf), g_qpf);
    if (!g_qpf) logger::Write("Audio: Wwise output setup NOT applied (QueryPerformanceFrequency import not found)");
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
    InstallOutput();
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
    if (uintptr_t at = background::SuspendAddress()) {  // hooked by then: its entry no longer matches the pattern
        uintptr_t call = at + patches::kFocusSuspendSoundMgrCall;
        if (*reinterpret_cast<const uint8_t*>(call) == 0xE8) {
            uintptr_t getter = memory::RelTarget(call, 1, 5);
            g_soundMgr = reinterpret_cast<void* const*>(memory::RelTarget(getter + patches::kSoundMgrGetterLoad, 3, 7));
        }
    }
    if (!kMonoAvailable)
        logger::Info("Audio: mono not installed: being designed, disabled for now ([Audio] Mono in DS2Fix.ini is ignored)");
    else if (uintptr_t at = memory::Resolve(patches::kAkSinkList); at && memory::Resolve(patches::kAkSinkSourceVoice))
        g_sinkHead = reinterpret_cast<void* const*>(memory::RelTarget(at, 3, 7));
    Reload();
    bool post = g_nameStr && Mid(g_postHook, patches::kAudioPostEventDone, OnPostDone);
    framelimiter::AddTickListener(&OnTick);
    logger::Info("Audio: diagnostics on (events {}, voice limit {}, voice culling {}, pools {}, sound categories {}); "
                 "voice limit at least {}; mono {}",
                 post ? "watched" : "NOT watched", g_voiceLimit ? "found" : "NOT found",
                 g_cullStartHook ? "counted" : "NOT counted", g_poolTable ? "watched" : "NOT watched",
                 g_soundMgr ? "watched" : "NOT watched", audiologic::kVoiceLimit,
                 !kMonoAvailable ? "disabled for now"
                 : !g_sinkHead   ? "NOT available (output code not found)"
                 : g_monoWanted  ? "on"
                                 : "off");
}

void Reload() { g_monoWanted = kMonoAvailable && config::GetBool(L"Audio", L"Mono", false); }

void SetCaptionWatcher(void (*fn)(const char*, uint32_t, uint64_t)) {
    g_captionWatcher.store(fn, std::memory_order_release);
}

void SetPostListener(void (*fn)(const char*, uint32_t)) { g_postListener.store(fn, std::memory_order_release); }
void SetPostWatcher(void (*fn)(const char*, uint32_t)) { g_postWatcher.store(fn, std::memory_order_release); }
void SetVoiceWatcher(void (*fn)(const char*, uint32_t)) { g_voiceWatcher.store(fn, std::memory_order_release); }
bool PostHooked() { return static_cast<bool>(g_postHook); }

void* TriggerComponent() { return t_triggerComp; }

void HookSoundTriggers(void (*fn)(int, int, uintptr_t)) {
    if (!g_playIdHook) {
        uintptr_t at = memory::Resolve(patches::kSoundPlayId);
        if (!at) return;
        hooks::Inline(g_playIdHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&PlayIdDetour));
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
