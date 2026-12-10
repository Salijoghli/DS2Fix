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
// 0.1 s in gameplay: his script state (getScriptState) and his Behavior's Target member (scriptvm). Waiting for a
// target for 1 s in a row (dustlogic) -> his own script function forceIdleOnPlayer() (sets
// dust/DustPlayerForceIdleBehavior: he flies to Death and lands on him, as the game does when it wants him idle on
// the player). Logged once per freeze.
#include "fixes/dust.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <string>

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
std::atomic<unsigned> g_sends{0};
void* g_dust = nullptr;  // a held reference (+8 count)
void* g_world = nullptr;
double g_lastCheck = 0, g_lastScan = 0;
dustlogic::Watch g_watch;
void* g_pairs[1024][2];
bool g_loggedReady = false;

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
    g_dust = nullptr;
    g_world = nullptr;
    g_watch = {};
}

// Dust from the attachment map (he is in it while perched on Death). The game sometimes makes a new crow object in the
// same world (seen 2026-12-10): the one perched last is the one kept.
void Scan(void* player) {
    int n = fixes::appearance::AttachmentPairs(player, g_pairs, 1024);
    for (int i = 0; i < n; ++i) {
        void* child = g_pairs[i][0];
        if (child == g_dust || scriptvm::ClassName(child) != "dust/dust") continue;
        scriptvm::AddRef(child);
        if (g_dust) scriptvm::Release(g_dust);  // the same world: released as the game releases its objects
        g_dust = child;
        g_watch = {};
        g_world = WorldOf(player);
        if (!g_loggedReady) {
            g_loggedReady = true;
            logger::Info("Dust: found (perched on Death); frozen-in-the-air check on");
        }
        return;
    }
}

void OnTick() {
    double now = timing::Seconds();
    if (now - g_lastCheck < 0.1) return;
    g_lastCheck = now;
    void* player = fixes::cheats::dev::Player();
    void* world = WorldOf(player);
    if (g_dust && (world != g_world || WorldOf(g_dust) != g_world)) Forget();  // another world, or he left it
    if (!g_on.load(std::memory_order_relaxed) || !player || !fixes::gamestate::InGameplay()) {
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
    if (behavior) {
        void* target = scriptvm::MemberObject(behavior, "Target", &hasTarget, &targetNull);
        scriptvm::Release(target);
        scriptvm::Release(behavior);
    }
    bool waiting = dustlogic::Waiting(state, hasTarget, targetNull);
    double since = g_watch.since;
    if (!dustlogic::Update(g_watch, waiting, now)) return;
    int rc = scriptvm::Call0(g_dust, "forceIdleOnPlayer", nullptr);
    g_sends.fetch_add(1, std::memory_order_relaxed);
    logger::Info("Dust: no wander target for {:.1f} s ({}), sent back to Death{}", now - (since < 0 ? now : since),
                 state, rc == 0 ? "" : " - FAILED: forceIdleOnPlayer returned " + std::to_string(rc));
}
}  // namespace

void Install() {
    if (!scriptvm::Init()) {
        logger::Write("Dust: frozen-in-the-air fix NOT applied (script entry points not found)");
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Write("Dust: frozen-in-the-air fix ready (sends Dust back to Death when he has no wander target for 1 s)");
}

bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    g_on = on;
    logger::Info("Dust: frozen-in-the-air fix {} (F2 Testing)", on ? "on" : "off");
}
unsigned Sends() { return g_sends.load(); }
}  // namespace fixes::dust
