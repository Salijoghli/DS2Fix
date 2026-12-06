// Carried-over special abilities in combat: does an ability on an equipped possessed weapon really fire? Logging only.
//
// Hooks that only count and then run the game's own code:
//   - the script event raise (patches::kEventRaise): the player's "onHitVictim" with its HitInfo is one hit, its
//     "onKilled" one kill. HitInfo byte +0x158 bit 0x20 is IsCritical (its property's copy function 0x14067B170: the
//     property vtable's slot 9, next to the init 0x14067B060 that names it "IsCritical"). v0.6 read +0x154 bit 0x20,
//     which the property table gives to DoesHitPause (copy 0x14067B040, init 0x14067AF30): set on crits, but not
//     only. Hits, crits and kills are what the abilities' triggers are checked against.
//   - the call of one event handler's script method (reached through the raise's call at +0x183): a call into a
//     script ability's stand-in (sacrificescript.cpp) is its script running (onHitVictim, onKilled, queryStrike...).
//   - the Enhancement combat effect's apply (patches::kEnhancementApply): the enhancement class it applies (Name at
//     effect+0x58). The data abilities fire by applying one (Defile: enhancement_elemental_defile on the enemy, on a
//     crit with a 50 % chance; sacrificelogic::kFireSpecs).
//   - every script call by name (0x140105480, through fixes::barrier's hook on it: executeEvent and raised events):
//     while a stand-in's trigger handler runs, a call on another object is its script acting, i.e. its own condition
//     passed. Fate, for one, calls executeEvent("updateMods") on its buff item (items/enhancement_guillotine_buff)
//     after `mBuffItem.Level = getCurrentComboCount()` on every hit on a monster with the weapon's type; Execution and
//     Might of Saron add their buff items. None of those goes through the Enhancement apply, so the script abilities
//     are judged by this: "trigger met" = the handler did something.
// What is watched: every special ability on an equipped possessed weapon (sacrificescript::CarriedEquipped; all of them
// are copies, since legendaries are never possessed). Log: the first 5 fires (data) or trigger handler calls (script)
// per ability in detail, each saying whether the trigger was met; then once a minute per ability its trigger count
// and what came of it; a warning when a data ability should have fired about 10 times and never did, or when a
// script ability's handler got none of 10+ hits (its script isn't attached). Fate also reports its buff item count
// (1 expected while it runs).

#include "fixes/sacrificefire.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "fixes/barrier.h"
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
bool g_actsVisible = false;  // the script call listener is in (fixes::barrier's hook)

constexpr int kHitFlags = 0x154;                   // HitInfo: DoesHitPause bit 0x20 (logged for the first hits)
constexpr int kCritByte = 0x158, kCritBit = 0x20;  // HitInfo: IsCritical
constexpr int kEffectClass = 0x58;                 // Enhancement combat effect: class Name
constexpr int kDetailLogs = 5;
constexpr double kPeriod = 60;
constexpr const char* kFateBuff = "items/enhancement_guillotine_buff";

struct Track {
    std::string key, label, weapon;
    sl::FireSpec spec{};
    sl::ScriptTrigger trig{};  // script abilities: trig.name set
    bool script = false;
    int fires = 0, calls = 0, trigCalls = 0, acted = 0, hits = 0, crits = 0, kills = 0;        // session
    int mFires = 0, mCalls = 0, mTrigCalls = 0, mActed = 0, mHits = 0, mCrits = 0, mKills = 0;  // this minute
    int details = 0, callDetails = 0;
    bool warned = false, notMetLogged = false;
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
int g_hits = 0, g_crits = 0, g_hitLogs = 0, g_pauseOnlyHits = 0;
double g_lastHitT = -100, g_nextPoll = 0, g_nextReport = 0;
bool g_lastCrit = false;

// The trigger handler running right now in a stand-in (innermost), and what its script did meanwhile. Static slots,
// not the detour's stack: if the game ever unwound past the detour the pointer would dangle into a dead frame
// (OnTick clears it again at the top of the next frame).
struct Nest {
    void* standIn;
    void* hitInfo;  // the event's argument object: reading it is part of every condition, not acting
    int acts;
    char first[128];
};
Nest g_nests[8];
int g_depth = 0;
Nest* g_nest = nullptr;

// ---- Raw reads (SEH) ---------------------------------------------------------------------------------------------------
const char* NameRaw(const void* name) {
    __try {
        return name && g_cstr ? g_cstr(name) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The HitInfo's flag words (+0x154, +0x158); false if unreadable.
bool HitFlagsRaw(void** arg, uint32_t& f154, uint32_t& f158) {
    __try {
        void* hi = arg ? *arg : nullptr;
        if (!hi) return false;
        f154 = *reinterpret_cast<const uint32_t*>(static_cast<char*>(hi) + kHitFlags);
        f158 = *reinterpret_cast<const uint32_t*>(static_cast<char*>(hi) + kCritByte);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* HandleObjRaw(void** h) {
    __try {
        return h ? *h : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool OnGameThread() { return g_gameThread && GetCurrentThreadId() == g_gameThread; }

// ---- Hooks ---------------------------------------------------------------------------------------------------------------
void OnHit(void** arg) {
    uint32_t f154 = 0, f158 = 0;
    if (!HitFlagsRaw(arg, f154, f158)) return;
    bool crit = (f158 & kCritBit) != 0;
    bool pause = (f154 & 0x20) != 0;
    ++g_hits;
    g_crits += crit;
    g_pauseOnlyHits += pause && !crit;
    g_lastHitT = timing::Seconds();
    g_lastCrit = crit;
    for (int i = 0; i < g_liveN; ++i) {
        Track& t = g_tracks[g_live[i].track];
        if (t.script && !g_live[i].standIn) continue;  // its script isn't running (yet): nothing could reach it
        ++t.hits, ++t.mHits;
        if (crit) ++t.crits, ++t.mCrits;
    }
    if (g_hitLogs < 5) {
        ++g_hitLogs;
        logger::Info("Sacrifice: hit #{} by Death{} (HitInfo +0x154 {:#x} (hit pause bit {}), +0x158 {:#x} (critical "
                     "bit {}))",
                     g_hits, crit ? ", critical" : "", f154, pause ? 1 : 0, f158, crit ? 1 : 0);
    }
}

void OnKill() {
    for (int i = 0; i < g_liveN; ++i) {
        Track& t = g_tracks[g_live[i].track];
        if (t.script && !g_live[i].standIn) continue;
        ++t.kills, ++t.mKills;
    }
}

bool g_offThreadLogged = false;

uint64_t __fastcall RaiseDetour(void* obj, const void* name, void** arg) {
    if (g_liveN > 0 && obj && obj == g_player) {
        if (OnGameThread()) {
            const char* n = NameRaw(name);
            if (n && std::strcmp(n, "onHitVictim") == 0) OnHit(arg);
            else if (n && std::strcmp(n, "onKilled") == 0) OnKill();
        } else if (!g_offThreadLogged) {
            g_offThreadLogged = true;  // the counters are only touched on the game thread
            logger::Info("Sacrifice: a player event was raised on thread {} (game thread {}); not counted",
                         GetCurrentThreadId(), g_gameThread);
        }
    }
    return g_raiseHook.call<uint64_t>(obj, name, arg);
}

// A script call by name (fixes::barrier's hook, before the call): inside a stand-in's trigger handler, a call on any
// other object is the script acting.
void OnScriptCall(void* obj, const void* fn) {
    Nest* n = g_nest;
    if (!n || !obj || obj == n->standIn || obj == n->hitInfo || !OnGameThread()) return;
    if (n->acts++ == 0) {
        const char* f = NameRaw(fn);
        std::string cls = sacrifice::ClassName(obj);
        std::snprintf(n->first, sizeof n->first, "%s on %s", f ? f : "?", cls.c_str());
    }
}

void DetailTrigger(Track& t, const char* event, bool acted, const char* what) {
    if (t.callDetails >= kDetailLogs) return;
    ++t.callDetails;
    std::string on;
    if (t.trig.event == sl::ScriptEvent::Hit && timing::Seconds() - g_lastHitT < 0.5)
        on = g_lastCrit ? " (a critical hit)" : " (a hit)";
    std::string verdict = !g_actsVisible ? "ran (what it did can't be seen)"
                          : acted        ? std::string("trigger met: ") + what
                                         : std::string("trigger not met (needs ") + t.trig.when + ")";
    logger::Info("Sacrifice: {} script got {}{}: {} (call {} of the session)", t.label, event, on, verdict,
                 t.trigCalls);
}

uint64_t __fastcall HandlerDetour(void* handler, const void* name, void** raiser, void** arg) {
    if (g_liveN == 0 || !handler || !OnGameThread()) return g_handlerHook.call<uint64_t>(handler, name, raiser, arg);
    // The abilities this stand-in runs (Might and Gaze of Saron share one) whose trigger handler this call is.
    size_t mine[4];
    int nm = 0;
    const char* trig = nullptr;
    for (int i = 0; i < g_liveN; ++i) {
        if (g_live[i].standIn != handler) continue;
        Track& t = g_tracks[g_live[i].track];
        ++t.calls, ++t.mCalls;
        const char* h = t.trig.name ? sl::ScriptHandler(t.trig.event) : nullptr;
        const char* n = h ? NameRaw(name) : nullptr;
        if (!n || std::strcmp(n, h) != 0 || nm >= 4) continue;  // another event (queryStrike, ...): only counted
        ++t.trigCalls, ++t.mTrigCalls;
        mine[nm++] = g_live[i].track;
        trig = h;
    }
    if (nm == 0) return g_handlerHook.call<uint64_t>(handler, name, raiser, arg);
    Nest* outer = g_nest;
    Nest* nest = g_depth < 8 ? &g_nests[g_depth] : nullptr;
    if (nest) {
        nest->standIn = handler;
        nest->hitInfo = HandleObjRaw(arg);
        nest->acts = 0;
        nest->first[0] = 0;
        ++g_depth;
        g_nest = nest;
    }
    uint64_t r = g_handlerHook.call<uint64_t>(handler, name, raiser, arg);
    if (nest) {
        --g_depth;
        g_nest = outer;
    }
    bool acted = nest && nest->acts > 0;
    for (int k = 0; k < nm; ++k) {
        Track& t = g_tracks[mine[k]];
        if (acted) ++t.acted, ++t.mActed;
        DetailTrigger(t, trig, acted, nest ? nest->first : "");
    }
    return r;
}

uint64_t __fastcall EnhanceDetour(void* effect, void* context) {
    if (g_liveN > 0 && effect && OnGameThread()) {
        const char* cls = NameRaw(static_cast<char*>(effect) + kEffectClass);
        if (Nest* n = g_nest; n && n->acts++ == 0)
            std::snprintf(n->first, sizeof n->first, "applied %s", cls ? cls : "an enhancement");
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
    if (t.script) t.trig = sl::ScriptTriggerFor(c.key.c_str());
    std::string how;
    if (t.script) {
        const char* h = t.trig.name ? sl::ScriptHandler(t.trig.event) : nullptr;
        how = std::string("script ability, trigger: ") + (t.trig.name ? t.trig.when : "?") +
              (h ? std::string("; its ") + h + " calls and what the script does then are logged"
                 : std::string("; nothing to count in combat"));
    } else if (!t.spec.name) {
        how = "no effect known to watch: only its hits are counted";
    } else {
        how = std::string("trigger: ") + (t.spec.trigger == sl::Trigger::Crit ? "critical hit" : "hit") +
              (t.spec.chancePct ? " (" + std::to_string(t.spec.chancePct) + "%)" : std::string()) + ", applies " +
              t.spec.effect;
    }
    logger::Info("Sacrifice: watching {} on the equipped {}: {}", t.label, t.weapon, how);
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

void ReportScript(Track& t) {
    if (!t.trig.name || t.trig.event == sl::ScriptEvent::Equip) return;
    bool kill = t.trig.event == sl::ScriptEvent::Kill;
    int events = kill ? t.mKills : t.mHits;
    if (events || t.mTrigCalls || t.mFires) {
        std::string line = sl::ScriptRateText(t.label, t.trig.event, events, t.mTrigCalls, t.mActed, g_actsVisible,
                                              t.trig.when);
        if (t.mFires)
            line += "; applied " + std::string(t.spec.effect) + " " + sl::CountText(t.mFires, "time", "times");
        if (sl::AbilityName(t.key.c_str()) == "Fate") {
            int buffs = scr::CountInInventory(kFateBuff);
            line += "; its buff item in the inventory: " + (buffs < 0 ? std::string("?") : std::to_string(buffs)) +
                    " (1 expected); " + std::to_string(t.mCrits) + " of " + std::to_string(t.mHits) + " hits critical";
        }
        logger::Info("Sacrifice: {}", line);
    }
    int sessionEvents = kill ? t.kills : t.hits;
    if (!t.warned && sl::LooksBroken(sessionEvents, t.trigCalls, 100)) {
        t.warned = true;
        logger::Warn("Sacrifice: {}", sl::ScriptMissText(t.label, t.trig.event, sessionEvents));
    }
    // Its handler runs, but its own condition never passed: not DS2Fix's part, worth knowing all the same.
    if (!t.notMetLogged && g_actsVisible && t.trigCalls >= 20 && t.acted == 0) {
        t.notMetLogged = true;
        logger::Info("Sacrifice: {}: trigger not met in {} calls of its script (needs {})", t.label, t.trigCalls,
                     t.trig.when);
    }
}

void Report() {
    for (auto& t : g_tracks) {
        if (t.script) {
            ReportScript(t);
        } else if (t.spec.name && (t.mHits || t.mFires)) {
            int attempts = t.spec.trigger == sl::Trigger::Crit ? t.mCrits : t.mHits;
            logger::Info("Sacrifice: {}",
                         sl::DataRateText(t.label, t.spec.trigger, attempts, t.mFires, t.spec.chancePct));
        }
        if (!t.script && t.spec.name && !t.warned) {
            int attempts = t.spec.trigger == sl::Trigger::Crit ? t.crits : t.hits;
            if (sl::LooksBroken(attempts, t.fires, t.spec.chancePct)) {
                t.warned = true;
                logger::Warn("Sacrifice: {}", sl::BrokenText(t.label, t.spec.trigger, attempts));
            }
        }
        t.mFires = t.mCalls = t.mTrigCalls = t.mActed = t.mHits = t.mCrits = t.mKills = 0;
    }
    static bool pauseLogged = false;
    if (!pauseLogged && g_pauseOnlyHits > 0) {
        pauseLogged = true;
        logger::Info("Sacrifice: {} of {} hits had the hit-pause bit without being critical (v0.6 counted those as "
                     "crits)",
                     g_pauseOnlyHits, g_hits);
    }
}

void OnTick() {
    g_gameThread = GetCurrentThreadId();
    g_depth = 0;  // no handler runs between frames
    g_nest = nullptr;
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
        out.push_back({t.key, t.label, t.script, t.spec.effect != nullptr, t.fires, t.calls, t.hits, t.crits,
                       t.trigCalls, t.acted});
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
    g_actsVisible = g_handlerHook && barrier::SetScriptCallListener(&OnScriptCall);
    framelimiter::AddTickListener(OnTick);
    logger::Info("Sacrifice: ability fire log {} (hits {}, script calls {}, enhancements {}, what scripts do {})",
                 Ready() ? "on" : "partly on", g_raiseHook ? "on" : "NOT hooked", g_handlerHook ? "on" : "NOT hooked",
                 g_enhanceHook ? "on" : "NOT hooked", g_actsVisible ? "on" : "NOT seen (no script call hook)");
}
}  // namespace fixes::sacrificefire
