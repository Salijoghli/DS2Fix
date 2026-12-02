// Carried-over special abilities in combat: does an ability on an equipped possessed weapon really fire? Logging only.
//
// Three hooks, each only counts and then runs the game's own code:
//   - the script event raise (patches::kEventRaise): the player's "onHitVictim" with its HitInfo is one hit;
//     HitInfo+0x154 bit 0x20 is IsCritical. Hits and crits are the attempts an ability rolls on.
//   - the call of one event handler's script method (reached through the raise's call at +0x183): a call into a
//     script ability's stand-in (sacrificescript.cpp) is its script running (onHitVictim, onKilled, ...).
//   - the Enhancement combat effect's apply (patches::kEnhancementApply): the enhancement class it applies (Name at
//     effect+0x58). Most data abilities fire by applying one (Defile: enhancement_elemental_defile on the enemy, on a
//     crit with a 50 % chance; sacrificelogic::kFireSpecs), and so do some script ones (Execution's buff).
// What is watched: every special ability on an equipped possessed weapon (sacrificescript::CarriedEquipped; all of them
// are copies, since legendaries are never possessed). Log: the first 5 fires per ability in detail, then once a
// minute "<ability> fired N times in the last minute (H hits, C crits)", and a warning when an ability should have
// fired about 10 times by now and never did (sacrificelogic::LooksBroken: "Defile: 0 fires in 30 crits - not
// working?"). An enhancement of the same class from another source while the ability is equipped (a native item with
// the same ability in another slot) counts too; that is rare and logged with the item that has it.

#include "fixes/sacrificefire.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "fixes/sacrifice.h"
#include "fixes/sacrificescript.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "sacrificelogic.h"
#include "timing.h"

namespace fixes::sacrificefire {
namespace {
namespace sl = sacrificelogic;
namespace scr = fixes::sacrificescript;

using CStr_t = const char*(__fastcall*)(const void*);
CStr_t g_cstr = nullptr;
SafetyHookInline g_raiseHook, g_handlerHook, g_enhanceHook;

constexpr int kHitFlags = 0x154, kCritBit = 0x20;  // HitInfo: IsCritical
constexpr int kEffectClass = 0x58;                 // Enhancement combat effect: class Name
constexpr int kDetailLogs = 5;
constexpr double kPeriod = 60;

struct Track {
    std::string key, label, weapon;
    sl::FireSpec spec{};
    bool script = false;
    int fires = 0, calls = 0, hits = 0, crits = 0;     // session
    int mFires = 0, mCalls = 0, mHits = 0, mCrits = 0;  // this minute
    int details = 0, callDetails = 0;
    bool warned = false;
};
std::vector<Track> g_tracks;
struct Live {
    size_t track;
    void* standIn;
};
Live g_live[16];
int g_liveN = 0;
void* g_player = nullptr;
DWORD g_gameThread = 0;
int g_hits = 0, g_crits = 0, g_hitLogs = 0;
double g_lastHitT = -100, g_nextPoll = 0, g_nextReport = 0;
bool g_lastCrit = false;

// ---- Raw reads (SEH) ---------------------------------------------------------------------------------------------------
const char* NameRaw(const void* name) {
    __try {
        return name && g_cstr ? g_cstr(name) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The HitInfo's flags (+0x154, +0x158); false if unreadable.
bool HitFlagsRaw(void** arg, uint32_t& f154, uint32_t& f158) {
    __try {
        void* hi = arg ? *arg : nullptr;
        if (!hi) return false;
        f154 = *reinterpret_cast<const uint32_t*>(static_cast<char*>(hi) + kHitFlags);
        f158 = *reinterpret_cast<const uint32_t*>(static_cast<char*>(hi) + 0x158);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool OnGameThread() { return g_gameThread && GetCurrentThreadId() == g_gameThread; }

// ---- Hooks ---------------------------------------------------------------------------------------------------------------
void OnHit(void** arg) {
    uint32_t f154 = 0, f158 = 0;
    if (!HitFlagsRaw(arg, f154, f158)) return;
    bool crit = (f154 & kCritBit) != 0;
    ++g_hits;
    g_crits += crit;
    g_lastHitT = timing::Seconds();
    g_lastCrit = crit;
    for (int i = 0; i < g_liveN; ++i) {
        Track& t = g_tracks[g_live[i].track];
        ++t.hits, ++t.mHits;
        if (crit) ++t.crits, ++t.mCrits;
    }
    if (g_hitLogs < 3) {
        ++g_hitLogs;
        logger::Info("Sacrifice: hit #{} by Death{} (HitInfo flags +0x154 {:#x}, +0x158 {:#x})", g_hits,
                     crit ? ", critical" : "", f154, f158);
    }
}

bool g_offThreadLogged = false;

uint64_t __fastcall RaiseDetour(void* obj, const void* name, void** arg) {
    if (g_liveN > 0 && obj && obj == g_player) {
        if (OnGameThread()) {
            const char* n = NameRaw(name);
            if (n && std::strcmp(n, "onHitVictim") == 0) OnHit(arg);
        } else if (!g_offThreadLogged) {
            g_offThreadLogged = true;  // the counters are only touched on the game thread
            logger::Info("Sacrifice: a player event was raised on thread {} (game thread {}); not counted",
                         GetCurrentThreadId(), g_gameThread);
        }
    }
    return g_raiseHook.call<uint64_t>(obj, name, arg);
}

uint64_t __fastcall HandlerDetour(void* handler, const void* name, void** raiser, void** arg) {
    if (g_liveN > 0 && handler && OnGameThread()) {
        for (int i = 0; i < g_liveN; ++i) {
            if (g_live[i].standIn != handler) continue;
            Track& t = g_tracks[g_live[i].track];
            ++t.calls, ++t.mCalls;
            if (t.callDetails < kDetailLogs) {
                ++t.callDetails;
                const char* n = NameRaw(name);
                bool fresh = timing::Seconds() - g_lastHitT < 0.5;
                logger::Info("Sacrifice: {} script ran: {}{} (call {} of the session)", t.label, n ? n : "?",
                             fresh ? (g_lastCrit ? ", on a critical hit" : ", on a hit") : "", t.calls);
            }
        }
    }
    return g_handlerHook.call<uint64_t>(handler, name, raiser, arg);
}

uint64_t __fastcall EnhanceDetour(void* effect, void* context) {
    if (g_liveN > 0 && effect && OnGameThread()) {
        const char* cls = NameRaw(static_cast<char*>(effect) + kEffectClass);
        for (int i = 0; cls && i < g_liveN; ++i) {
            Track& t = g_tracks[g_live[i].track];
            if (!sl::EffectMatches(t.spec, cls)) continue;
            ++t.fires, ++t.mFires;
            if (t.details < kDetailLogs) {
                ++t.details;
                double ago = timing::Seconds() - g_lastHitT;
                logger::Info("Sacrifice: {} fired: {} applied{} (fire {} of the session; {} on {})", t.label, cls,
                             ago < 0.5 ? (g_lastCrit ? " on a critical hit" : " on a hit") : "", t.fires,
                             t.script ? "script ability" : "combat effect", t.weapon);
            }
        }
    }
    return g_enhanceHook.call<uint64_t>(effect, context);
}

// ---- Watch list and the per-minute report ------------------------------------------------------------------------
size_t TrackFor(const scr::Carried& c) {
    for (size_t i = 0; i < g_tracks.size(); ++i)
        if (g_tracks[i].key == c.key) return i;
    Track t;
    t.key = c.key;
    t.label = sacrifice::AbilityLabel(c.key);
    t.weapon = sacrifice::ClassName(c.item);
    t.spec = sl::FireSpecFor(c.key.c_str());
    t.script = !c.cls.empty();
    const char* how = !t.spec.name             ? "no effect known to watch: only its hits are counted"
                      : t.spec.trigger == sl::Trigger::Crit ? "on critical hits"
                      : t.spec.trigger == sl::Trigger::Hit  ? "on hits"
                                                            : "its script's handlers";
    logger::Info("Sacrifice: watching {} on the equipped {}: {}{}{}{}", t.label, t.weapon, how,
                 t.spec.chancePct ? " (" + std::to_string(t.spec.chancePct) + "%)" : std::string(),
                 t.spec.effect ? std::string(", applies ") + t.spec.effect : std::string(),
                 t.script ? ", script calls counted" : "");
    g_tracks.push_back(std::move(t));
    return g_tracks.size() - 1;
}

void Poll() {
    g_player = scr::Player();
    auto carried = scr::CarriedEquipped();
    int n = 0;
    for (auto& c : carried) {
        if (n >= 16) break;
        size_t idx = TrackFor(c);
        bool dup = false;
        for (int i = 0; i < n; ++i) dup = dup || g_live[i].track == idx;
        if (dup) continue;  // the same ability twice (both weapons): counted once
        g_live[n++] = {idx, c.standIn};
    }
    g_liveN = n;
}

void Report() {
    for (auto& t : g_tracks) {
        if (t.mHits || t.mFires || t.mCalls) {
            std::string line = sl::RateText(t.label, t.spec.effect ? t.mFires : t.mCalls, t.mHits, t.mCrits);
            if (!t.spec.effect && t.script) line += " (script calls)";
            if (t.spec.effect && t.script) line += ", " + std::to_string(t.mCalls) + " script calls";
            logger::Info("Sacrifice: {}", line);
        }
        t.mFires = t.mCalls = t.mHits = t.mCrits = 0;
        if (t.warned) continue;
        // Expected but never seen: by its trigger's chance, or (script) a handler call on every hit.
        bool broken = false;
        int attempts = 0;
        sl::Trigger trig = t.spec.trigger;
        if (t.spec.effect && trig != sl::Trigger::Script) {
            attempts = trig == sl::Trigger::Crit ? t.crits : t.hits;
            broken = sl::LooksBroken(attempts, t.fires, t.spec.chancePct);
        } else if (t.script) {
            attempts = t.hits;
            trig = sl::Trigger::Hit;
            broken = sl::LooksBroken(attempts, t.calls, 100);
        }
        if (broken) {
            t.warned = true;
            logger::Warn("Sacrifice: {}", sl::BrokenText(t.label, trig, attempts));
        }
    }
}

void OnTick() {
    g_gameThread = GetCurrentThreadId();
    double now = timing::Seconds();
    if (now >= g_nextPoll) {
        g_nextPoll = now + 0.25;
        Poll();
    }
    if (g_nextReport == 0) g_nextReport = now + kPeriod;
    if (now >= g_nextReport) {
        g_nextReport = now + kPeriod;
        Report();
    }
}

uintptr_t CallTarget(uintptr_t site) {
    return site && *reinterpret_cast<const uint8_t*>(site) == 0xE8 ? memory::RelTarget(site, 1, 5) : 0;
}
}  // namespace

bool Ready() { return g_raiseHook && g_handlerHook && g_enhanceHook; }

std::vector<AbilityStats> Stats() {
    std::vector<AbilityStats> out;
    for (auto& t : g_tracks)
        out.push_back({t.key, t.label, t.script, t.spec.effect != nullptr, t.fires, t.calls, t.hits, t.crits});
    return out;
}
int Hits() { return g_hits; }
int Crits() { return g_crits; }

void Install() {
    g_cstr = reinterpret_cast<CStr_t>(CallTarget(memory::Resolve(patches::kSacrificeCStrCall)));
    uintptr_t raise = memory::Resolve(patches::kEventRaise);
    uintptr_t handler = raise ? CallTarget(raise + patches::kEventRaiseHandlerCall) : 0;  // read before hooking
    uintptr_t enhance = memory::Resolve(patches::kEnhancementApply);
    if (!g_cstr || !raise || !handler || !enhance) {
        logger::Info("Sacrifice: ability fire log NOT on (name {}, event raise {}, handler call {}, enhancement apply {})",
                     g_cstr != nullptr, raise != 0, handler != 0, enhance != 0);
        return;
    }
    g_raiseHook = safetyhook::create_inline(reinterpret_cast<void*>(raise), reinterpret_cast<void*>(&RaiseDetour));
    g_handlerHook = safetyhook::create_inline(reinterpret_cast<void*>(handler), reinterpret_cast<void*>(&HandlerDetour));
    g_enhanceHook = safetyhook::create_inline(reinterpret_cast<void*>(enhance), reinterpret_cast<void*>(&EnhanceDetour));
    framelimiter::AddTickListener(OnTick);
    logger::Info("Sacrifice: ability fire log {} (hits {}, script calls {}, enhancements {})",
                 Ready() ? "on" : "partly on", g_raiseHook ? "on" : "NOT hooked", g_handlerHook ? "on" : "NOT hooked",
                 g_enhanceHook ? "on" : "NOT hooked");
}
}  // namespace fixes::sacrificefire
