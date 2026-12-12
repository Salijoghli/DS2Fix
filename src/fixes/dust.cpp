// Dust frozen in the air (see dust.h; the decision in src/dustlogic.h).
//
// Found 2026-12-10 with the game MCP at the user's spot (Z1_OS_06 near 16238,275,12737, on Despair): after the take-off
// from Death (OwnerTakeOff), dust/dust's wander behavior (dust/dustwanderbehavior, Filter e.g. OS_06_Wander_A) asks
// getValidTargets = CrowManager.getObjectsInSphere(Filter, Owner.Position, radius). With no waypoint of that filter near
// Death the list is empty, Behavior.Target stays null, his state goes on to TravelToTarget(Intro) and he holds the
// "TakeOff Player" pose at one spot in mid-air: 1.0 s / 1.4 s while Death rode into range, over 10 s with Death
// stopped. The game's own script; DS2Fix's background mode is not involved (the same with the window active).
//
// The fix: Dust is found when he perches on Death (an entry of the world attachment map, child of script class
// dust/dust; fixes::appearance::AttachmentPairs) and a reference to him is kept while Death is in the same world. Every
// 0.1 s in gameplay: his script state (getScriptState), his Behavior and its Target member (scriptvm), and while he is
// on Death his wander behavior's getValidTargets(). On Death under an idle behavior with nothing in range: his
// DefaultBehavior member is set to the idle behavior he is in (the idle behaviors' checkPlayerMove hands him to the
// default behavior when Death moves, so he stays), and set back once a waypoint is in range (2026-12-11; 0.7.1's
// send-back alone looped: take off, freeze, sent back, take off again while Death rode on). Fallbacks: a take-off for
// the wander behavior with nothing in range -> forceIdleOnPlayer() at once; waiting for a target in the air for 1 s ->
// forceIdleOnPlayer() (dust/DustPlayerForceIdleBehavior: he flies to Death and lands on him, as the game does when it
// wants him idle on the player).
#include "fixes/dust.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <string>

#include "buildcheck.h"
#include "dustlogic.h"
#include "fixes/appearance.h"
#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "scriptvm.h"
#include "timing.h"

namespace fixes::dust {
namespace {
constexpr int kWorldOffset = 0x58;  // WorldObject: World*
std::atomic<bool> g_on{true};
std::atomic<unsigned> g_sends{0}, g_keeps{0}, g_holds{0};
double g_lastKeep = -1e9, g_lastHoldLog = -1e9, g_holdSince = 0;
// Held on Death: the original DefaultBehavior value (owned; set back at the end) and the wander behavior it holds
// (owned reference). g_holdFailed: the member could not be set (logged once; the fallbacks still work).
void* g_heldDefault = nullptr;
void* g_wander = nullptr;
bool g_holdFailed = false;
bool g_holdLogged = false;  // this hold had Dust on Death with nothing in range (logged and counted)
void* g_dust = nullptr;  // a held reference (+8 count)
void* g_world = nullptr;
double g_lastCheck = 0, g_lastScan = 0;
dustlogic::Watch g_watch;
void* g_pairs[1024][2];
bool g_loggedReady = false;

// WorldObject vtable +0x70: getPosition(this, Vector3* out).
bool PosOf(void* obj, float* out) {
    if (!obj) return false;
    __try {
        (*reinterpret_cast<float*(__fastcall***)(void*, float*)>(obj))[0x70 / 8](obj, out);
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* WorldOf(void* obj) {
    __try {
        return obj ? *reinterpret_cast<void**>(static_cast<char*>(obj) + kWorldOffset) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Another world: his reference is dropped without a release (a release there could run his destructor against a world
// that is being torn down; one crow object per world change is kept instead).
void Forget() {
    g_heldDefault = nullptr;  // dropped with him
    g_wander = nullptr;
    g_dust = nullptr;
    g_world = nullptr;
    g_watch = {};
}

// DefaultBehavior back to his wander behavior.
void EndHold(const char* why, double now) {
    if (!g_heldDefault) return;
    bool ok = scriptvm::SetMemberValue(g_dust, "DefaultBehavior", g_heldDefault);
    g_heldDefault = nullptr;
    scriptvm::Release(g_wander);
    g_wander = nullptr;
    if (g_holdLogged || !ok)  // a landing alone is not logged
        logger::Info("Dust: let go after {:.1f} s on Death ({}){}", now - g_holdSince, why,
                     ok ? "" : " - FAILED to set DefaultBehavior back");
}

// DefaultBehavior = the idle behavior he is in, so the idle behavior's "Death moves: back to the default behavior"
// keeps him where he is.
void StartHold(void* wander, double now) {
    void* original = scriptvm::MemberValue(g_dust, "DefaultBehavior");
    void* current = scriptvm::MemberValue(g_dust, "Behavior");
    if (!original || !current) {  // not now
        scriptvm::Release(original);
        scriptvm::Release(current);
        return;
    }
    if (!scriptvm::SetMemberValue(g_dust, "DefaultBehavior", current)) {
        scriptvm::Release(original);
        g_holdFailed = true;
        logger::Info("Dust: could not hold him on Death (DefaultBehavior not set); the fallbacks stay on");
        return;
    }
    g_heldDefault = original;
    scriptvm::AddRef(wander);
    g_wander = wander;
    g_holdSince = now;
    g_holdLogged = false;
}

// A hold that keeps him on Death with nothing in range (not just the landing): logged once per stretch, counted.
void NoteHold(double now) {
    if (g_holdLogged) return;
    g_holdLogged = true;
    unsigned n = g_holds.fetch_add(1, std::memory_order_relaxed) + 1;
    if (now - g_lastHoldLog > 10.0) {  // once per stretch with no waypoint near
        g_lastHoldLog = now;
        logger::Info("Dust: no wander waypoint in range, held on Death ({} so far)", n);
    }
}

// Takes over `dust` (an owned reference) as the Dust to watch.
void Adopt(void* dust, void* player, const char* how) {
    if (g_dust) {  // the same world: released as the game releases its objects
        EndHold("another crow object", timing::Seconds());
        scriptvm::Release(g_dust);
    }
    g_dust = dust;
    g_watch = {};
    g_world = WorldOf(player);
    if (!g_loggedReady) {
        g_loggedReady = true;
        logger::Info("Dust: found ({}); frozen-in-the-air check on", how);
    }
}

// Dust: Death's script member Crow (set as soon as Death is in a world, 2026-12-12: also while Dust is frozen in the
// air right after a load or a fast travel, before he ever perched), else the attachment map (he is in it while perched
// on Death). The game sometimes makes a new crow object in the same world (seen 2026-12-10): the newest one is kept.
void Scan(void* player) {
    bool hasCrow = false, crowNull = true;
    if (void* crow = scriptvm::MemberObject(player, "Crow", &hasCrow, &crowNull)) {
        if (crow != g_dust && scriptvm::ClassName(crow) == "dust/dust") return Adopt(crow, player, "Death's crow");
        scriptvm::Release(crow);
        if (crow == g_dust) return;
    }
    int n = fixes::appearance::AttachmentPairs(player, g_pairs, 1024);
    for (int i = 0; i < n; ++i) {
        void* child = g_pairs[i][0];
        if (child == g_dust || scriptvm::ClassName(child) != "dust/dust") continue;
        scriptvm::AddRef(child);
        return Adopt(child, player, "perched on Death");
    }
}

void OnTick() {
    double now = timing::Seconds();
    if (now - g_lastCheck < 0.1) return;
    g_lastCheck = now;
    void* player = fixes::cheats::dev::Player();
    void* world = WorldOf(player);
    if (g_dust && (world != g_world || WorldOf(g_dust) != g_world)) Forget();  // another world, or he left it
    if (!g_on.load(std::memory_order_relaxed) || !player) {
        if (g_dust) EndHold("fix off", now);
        g_watch = {};
        return;
    }
    if (!fixes::gamestate::InGameplay()) {  // a hold stays through menus and scenes
        g_watch = {};
        return;
    }
    if (now - g_lastScan >= 0.5) {
        g_lastScan = now;
        Scan(player);
    }
    if (!g_dust) return;
    std::string state;
    if (scriptvm::Call0(g_dust, "getScriptState", &state) != 0) return;
    bool hasTarget = false, targetNull = true, hasBehavior = false, behaviorNull = true;
    void* behavior = scriptvm::MemberObject(g_dust, "Behavior", &hasBehavior, &behaviorNull);
    if (behavior) scriptvm::Release(scriptvm::MemberObject(behavior, "Target", &hasTarget, &targetNull));
    bool waiting = dustlogic::Waiting(state, hasTarget, targetNull);
    bool onDeath = dustlogic::OnDeath(state);
    // his wander behavior: DefaultBehavior, or the one kept aside while he is held
    void* wander = g_wander;
    bool hasDefault = false, defaultNull = true;
    if (!wander) wander = scriptvm::MemberObject(g_dust, "DefaultBehavior", &hasDefault, &defaultNull);
    else scriptvm::AddRef(wander);
    bool isWander = behavior && behavior == wander;
    bool takingOff = dustlogic::TakingOff(state, isWander);
    bool noneInRange = false;
    if ((onDeath || takingOff) && wander) {
        // its own search (getObjectsInSphere of its filter round Death)
        std::string list;
        noneInRange = scriptvm::Call0(wander, "getValidTargets", &list) == 0 && dustlogic::EmptyList(list);
    }
    bool idleBehavior = behavior && !hasTarget;
    bool holding = g_heldDefault != nullptr;
    float pd[3], pc[3];
    bool nearDeath = PosOf(player, pd) && PosOf(g_dust, pc) &&
                std::hypot(pd[0] - pc[0], pd[1] - pc[1], pd[2] - pc[2]) < dustlogic::kOnDeathDistance;
    bool hold = !g_holdFailed && wander && dustlogic::Hold(onDeath, idleBehavior, nearDeath, noneInRange, holding);
    if (hold && !holding) StartHold(wander, now);
    if (hold && nearDeath && noneInRange && g_heldDefault) NoteHold(now);
    else if (!hold && holding) EndHold(onDeath ? "a waypoint in range" : "he left Death", now);
    scriptvm::Release(wander);
    scriptvm::Release(behavior);
    double since = g_watch.since;
    dustlogic::Act act = dustlogic::Update(g_watch, waiting, takingOff, noneInRange, now);
    if (act == dustlogic::Act::None) return;
    int rc = scriptvm::Call0(g_dust, "forceIdleOnPlayer", nullptr);
    std::string failed = rc == 0 ? "" : " - FAILED: forceIdleOnPlayer returned " + std::to_string(rc);
    if (act == dustlogic::Act::SendBack) {
        g_sends.fetch_add(1, std::memory_order_relaxed);
        logger::Info("Dust: no wander target for {:.1f} s ({}), sent back to Death{}", now - (since < 0 ? now : since),
                     state, failed);
        return;
    }
    unsigned n = g_keeps.fetch_add(1, std::memory_order_relaxed) + 1;
    if (now - g_lastKeep > 10.0 || !failed.empty())  // once per stretch of riding with no waypoint near
        logger::Info("Dust: no wander waypoint in range at his take-off, put back on Death ({} so far){}", n, failed);
    g_lastKeep = now;
}
}  // namespace

void Install() {
    if (!scriptvm::Init()) {
        logger::Write("Dust: frozen-in-the-air fix NOT applied (script entry points not found)");
        buildcheck::MarkOff(buildcheck::Feature::Dust);
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Write(
        "Dust: frozen-in-the-air fix ready (holds Dust on Death while no wander waypoint is in range; sends him back "
        "after 1 s in the air without a target)");
}

bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    g_on = on;
    logger::Info("Dust: frozen-in-the-air fix {} (test switch)", on ? "on" : "off");
}
unsigned Sends() { return g_sends.load(); }
unsigned Keeps() { return g_keeps.load(); }
unsigned Holds() { return g_holds.load(); }
}  // namespace fixes::dust
