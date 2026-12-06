// Foundry third heartstone retry test probe (see foundrytest.h).
#include "foundrytest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/foundry.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "timing.h"

namespace foundrytest {
namespace {
namespace fd = fixes::foundry;

constexpr int kThird = 1;
constexpr const char* kStoneName = "Youngin_Rm12_HeartStone";
// Next to Youngin_Rm12_HeartStone_Move (3226, -52942, 13583), on Rm12's floor (the stone hangs at z 14012).
constexpr float kFloor[3] = {3200.f, -53000.f, 13620.f};
// karn=1: Karn put by Youngin_Rm12_Wait_Move (2997, -52977, 13566), where the room's script parks him.
constexpr float kKarnSpot[3] = {2997.f, -52977.f, 13580.f};
bool g_moveKarn = false;

enum class Step { Wait, Delay, Watch, Done };
Step g_step = Step::Wait;
double g_wait = 600, g_delay = 5;
double g_played = 0, g_last = 0, g_t = 0;
int g_fires0 = 0, g_pickups0 = 0, g_misses0 = 0;

void Finish(const char* verdict, const std::string& why) {
    fd::SetTestGrace(-1);
    logger::Info("FoundryTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (!fixes::gamestate::InGameplay() || fixes::framelimiter::Loading()) return;
    g_played += dt;
    g_t += dt;
    void* stone = nullptr;
    void* karn = nullptr;
    float sp[3] = {}, kp[3] = {};
    bool have = fd::TestStone(kStoneName, &stone, sp) && fd::TestStone("Youngin", &karn, kp);
    switch (g_step) {
        case Step::Wait:
            if (have) {
                g_step = Step::Delay;
                g_t = 0;
                logger::Info("FoundryTest: third heartstone at ({:.0f}, {:.0f}, {:.0f}), Karn at ({:.0f}, {:.0f}, {:.0f})",
                             sp[0], sp[1], sp[2], kp[0], kp[1], kp[2]);
            } else if (g_played >= g_wait) {
                Finish("SKIP", "the third heartstone and Karn never were in the loaded world (Death in the Foundry's "
                               "Rm12 with Karn following?)");
            }
            return;
        case Step::Delay: {
            if (g_t < g_delay) return;
            if (!have) return Finish("SKIP", "the stone or Karn went away before the check");
            fd::TestCounts(kThird, &g_fires0, &g_pickups0, &g_misses0);
            fd::SetTestGrace(5.0);
            if (sp[2] > 13800.f) {
                bool ok = fd::TestMove(stone, kFloor);
                logger::Info("FoundryTest: put the stone on Rm12's floor at ({:.0f}, {:.0f}, {:.0f}): {}", kFloor[0],
                             kFloor[1], kFloor[2], ok ? "ok" : "setPosition FAILED");
                if (!ok) return Finish("FAIL", "could not move the stone");
            }
            if (g_moveKarn) {
                bool ok = fd::TestMove(karn, kKarnSpot);
                logger::Info("FoundryTest: put Karn by his Rm12 wait spot ({:.0f}, {:.0f}, {:.0f}): {}", kKarnSpot[0],
                             kKarnSpot[1], kKarnSpot[2], ok ? "ok" : "setPosition FAILED");
            }
            g_step = Step::Watch;
            g_t = 0;
            return;
        }
        case Step::Watch: {
            int fires = 0, pickups = 0, misses = 0;
            fd::TestCounts(kThird, &fires, &pickups, &misses);
            if (pickups > g_pickups0) {
                logger::Info("FoundryTest: SHOT foundry_karn_pickup");
                char b[200];
                std::snprintf(b, sizeof b, "Karn was asked again and picked the third heartstone up (Karn at (%.0f, "
                              "%.0f, %.0f))", kp[0], kp[1], kp[2]);
                return Finish("PASS", b);
            }
            if (misses > g_misses0) return Finish("FAIL", "Karn was asked again but didn't pick the stone up in 90 s");
            if (fires == g_fires0 && g_t > 30)
                return Finish("FAIL", "the fix never asked Karn (stuck state not seen: check the recipe's flags in the "
                                      "log's 'Foundry:' lines)");
            if (g_t > 150) return Finish("FAIL", "no result 150 s after the setup");
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_foundrytest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        int n = std::atoi(s + 6);
        if (n >= 0 && n <= 3600) g_delay = n;
    }
    if (const char* s = std::strstr(buf, "wait=")) {
        int n = std::atoi(s + 5);
        if (n >= 30 && n <= 7200) g_wait = n;
    }
    if (const char* s = std::strstr(buf, "karn=")) g_moveKarn = std::atoi(s + 5) != 0;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("FoundryTest: probe on (waits up to {:.0f} s for the third heartstone and Karn, then {:.0f} s)", g_wait,
                 g_delay);
}
}  // namespace foundrytest
