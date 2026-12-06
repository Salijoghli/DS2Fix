// Arena stuck-enemy test probe (see arenatest.h).
#include "arenatest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "arenalogic.h"
#include "fixes/arena.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "timing.h"

namespace arenatest {
namespace {
namespace arena = fixes::arena;
using arenalogic::Vec3;

constexpr double kTestOutside = 8.0, kTestStuck = 12.0;
constexpr double kSteady = 3.0;        // Death in a fight's area this long before the check starts
constexpr double kHoldLimit = kTestOutside + 15.0;
constexpr double kSettle = 4.0;        // after the bring-back, before the check
constexpr float kBeyond = 800.f;       // how far beyond the area's edge the enemy is held
constexpr float kMinFromPlayer = 300.f;

enum class Step { Wait, Hold, Settle, Done };
Step g_step = Step::Wait;
double g_waitLimit = 600;  // seconds of gameplay
double g_waited = 0, g_last = 0, g_t = 0, g_steadySince = 0;
void* g_monster = nullptr;
arenalogic::Arena g_area;
Vec3 g_holdAt;
int g_rescues0 = 0, g_holdFrames = 0;
bool g_loggedWait = false;
bool g_afterSpawning = false;  // "done=1": start only once the game emptied the fight's spawn point list
int g_lastLive = -1;

void Finish(const char* verdict, const std::string& why) {
    arena::SetTestTimes(arenalogic::Watch::kOutsideSeconds, arenalogic::Watch::kStuckSeconds);
    logger::Info("ArenaTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

std::string Text(const Vec3& v) {
    char b[64];
    std::snprintf(b, sizeof b, "(%.0f, %.0f, %.0f)", v.x, v.y, v.z);
    return b;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    switch (g_step) {
        case Step::Wait: {
            if (!gameplay) {
                g_steadySince = 0;
                return;
            }
            g_waited += dt;
            if (!g_loggedWait) {
                g_loggedWait = true;
                logger::Info("ArenaTest: waiting up to {:.0f} s of play for a fight with Death inside its area",
                             g_waitLimit);
            }
            void* m = nullptr;
            arenalogic::Arena a;
            if (!arena::TestPick(&m, &a)) {
                g_steadySince = 0;
                if (g_waited > g_waitLimit) Finish("SKIP", "no arena fight with Death inside it came up");
                return;
            }
            int live = -1, seen = -1;
            arena::TestSpawnPoints(m, &live, &seen);
            if (live != g_lastLive) {
                g_lastLive = live;
                logger::Info("ArenaTest: fight's spawn points: {} in the game's list, {} kept by DS2Fix{}", live, seen,
                             g_afterSpawning && live != 0 ? " (waiting for spawning to finish: done=1)" : "");
            }
            if (g_afterSpawning && live != 0) {
                g_steadySince = 0;
                if (g_waited > g_waitLimit) Finish("SKIP", "the fight never finished spawning (done=1)");
                return;
            }
            if (g_steadySince == 0) g_steadySince = now;
            if (now - g_steadySince < kSteady) return;
            g_monster = m;
            g_area = a;
            Vec3 pos;
            if (!arena::TestPosition(m, &pos)) return Finish("FAIL", "enemy position unreadable");
            float dx = pos.x - a.center.x, dy = pos.y - a.center.y, len = std::hypot(dx, dy);
            if (len < 1.f) dx = 1.f, dy = 0.f, len = 1.f;
            g_holdAt = {a.center.x + dx / len * (a.radius + kBeyond), a.center.y + dy / len * (a.radius + kBeyond), pos.z};
            g_rescues0 = arena::Rescues(m);
            arena::SetTestTimes(kTestOutside, kTestStuck);
            logger::Info("ArenaTest: fight area around {} radius {:.0f} ({} spawn points in the game's list, {} kept); "
                         "holding the enemy at {} (was {}) outside it",
                         Text(a.center), a.radius, live, seen, Text(g_holdAt), Text(pos));
            g_t = now;
            g_holdFrames = 0;
            g_step = Step::Hold;
            return;
        }
        case Step::Hold: {
            if (arena::Rescues(g_monster) > g_rescues0) {
                logger::Info("ArenaTest: the fix brought it back after {:.1f} s ({} frames held)", now - g_t,
                             g_holdFrames);
                g_t = now;
                g_step = Step::Settle;
                return;
            }
            if (!arena::TestInFight(g_monster))
                return Finish("SKIP", "the enemy left the fight's list during the hold (killed or out of the world)");
            if (now - g_t > kHoldLimit) {
                char b[128];
                std::snprintf(b, sizeof b, "not brought back within %.0f s (fix wait %.0f s)", kHoldLimit, kTestOutside);
                return Finish("FAIL", b);
            }
            if (!gameplay) return;  // the fix's wait is held outside gameplay as well
            if (!arena::TestWarp(g_monster, g_holdAt)) return Finish("FAIL", "Monster.warp failed");
            ++g_holdFrames;
            return;
        }
        case Step::Settle: {
            if (now - g_t < kSettle) return;
            Vec3 pos, player;
            if (!arena::TestPosition(g_monster, &pos)) return Finish("FAIL", "enemy position unreadable after the move");
            float fromPlayer = arena::TestPlayer(&player) ? arenalogic::Dist(pos, player) : -1.f;
            bool inFight = arena::TestInFight(g_monster);
            bool inside = g_area.Inside(pos) && !g_area.Below(pos);
            bool apart = fromPlayer >= kMinFromPlayer;
            char b[256];
            std::snprintf(b, sizeof b, "enemy at %s: %s, %s the area (%.0f from its centre, radius %.0f), %.0f from Death%s",
                          Text(pos).c_str(), inFight ? "still on the fight's list" : "NOT on the fight's list",
                          inside ? "inside" : "OUTSIDE", arenalogic::DistXY(pos, g_area.center), g_area.radius,
                          fromPlayer, apart ? "" : " (TOO CLOSE or unreadable)");
            Finish(inFight && inside && apart ? "PASS" : "FAIL", b);
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_arenatest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_afterSpawning = std::strstr(buf, "done=1") != nullptr;
    if (const char* s = std::strstr(buf, "wait=")) {
        int n = std::atoi(s + 5);
        if (n >= 30 && n <= 3600) g_waitLimit = n;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ArenaTest: probe on, waits up to {:.0f} s for a fight{}", g_waitLimit,
                 g_afterSpawning ? " that has finished spawning (done=1)" : "");
}
}  // namespace arenatest
