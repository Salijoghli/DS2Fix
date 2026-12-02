// Drenchfort push ball put-back test probe (see balltest.h).
#include "balltest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/rolleyball.h"
#include "log.h"
#include "timing.h"

namespace balltest {
namespace {
namespace rb = fixes::rolleyball;

enum class Step { Wait, Delay, Dropped, Settle, Done };
Step g_step = Step::Wait;
double g_wait = 900, g_delay = 3;
bool g_stuck = false;  // stuck=1: the stuck rule (Abyssal Forge balls) instead of the fall-out rule
double g_played = 0, g_last = 0, g_t = 0;
void* g_ball = nullptr;
int g_resets0 = 0;

void Finish(const char* verdict, const std::string& why) {
    rb::SetTestDelay(-1);
    rb::SetTestStuckDelay(-1);
    logger::Info("BallTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

float DistTo(const rb::Seen& s) {
    float dx = s.pos[0] - s.home[0], dy = s.pos[1] - s.home[1], dz = s.pos[2] - s.home[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (!fixes::gamestate::InGameplay() || fixes::framelimiter::Loading()) return;
    g_played += dt;
    g_t += dt;
    rb::Seen s;
    bool have = g_ball ? rb::TestBall(g_ball, &s) : rb::TestCurrent(&s);
    switch (g_step) {
        case Step::Wait:
            if (have && (!g_stuck || s.stuckRule != 0)) {
                g_ball = s.ball;
                g_step = Step::Delay;
                g_t = 0;
                logger::Info("BallTest: {} is updating at ({:.0f}, {:.0f}, {:.0f}), {:.0f} from its placed position",
                             s.name, s.pos[0], s.pos[1], s.pos[2], DistTo(s));
            } else if (g_played >= g_wait) {
                Finish("SKIP", g_stuck ? "no Abyssal Forge ball came up within the wait"
                                       : "no covered push ball came up within the wait");
            }
            return;
        case Step::Delay: {
            if (g_t < g_delay) return;
            if (!have || s.ball != g_ball) return Finish("SKIP", "the ball stopped updating before the drop");
            g_resets0 = s.resets;
            float drop[3] = {s.home[0], s.home[1], s.home[2] - 3000.f};
            const char* how = "under its room";
            if (g_stuck) {
                rb::SetTestStuckDelay(8.0);
                if (s.stuckRule == 1) {
                    std::memcpy(drop, s.trap, sizeof drop);
                    how = "into its trap (the bridge)";
                } else {
                    float d[3];
                    if (!rb::TestPlayer(d)) return Finish("SKIP", "no player position");
                    drop[0] = d[0] + 200.f, drop[1] = d[1], drop[2] = d[2] + 60.f;
                    how = "next to Death (stand still: Death within 400 counts as trying)";
                }
            } else {
                rb::SetTestDelay(2.0);
            }
            bool ok = rb::TestMove(g_ball, drop);
            logger::Info("BallTest: moved {} {} to ({:.0f}, {:.0f}, {:.0f}): {}", s.name, how, drop[0], drop[1], drop[2],
                         ok ? "ok" : "setPosition FAILED");
            if (!ok) return Finish("FAIL", "could not move the ball");
            g_step = Step::Dropped;
            g_t = 0;
            return;
        }
        case Step::Dropped:
            if (have && s.ball == g_ball && s.resets > g_resets0) {
                if (g_stuck && !s.lastStuck) return Finish("FAIL", "put back, but as out of its area, not as stuck");
                g_step = Step::Settle;
                g_t = 0;
                return;
            }
            if (g_t > (g_stuck ? 40 : 10)) {
                char b[160];
                std::snprintf(b, sizeof b, "no put-back within %d s (ball %s at (%.0f, %.0f, %.0f))", g_stuck ? 40 : 10,
                              have ? "updating" : "NOT updating", s.pos[0], s.pos[1], s.pos[2]);
                Finish("FAIL", b);
            }
            return;
        case Step::Settle: {
            if (g_t < 2) return;
            if (!have || s.ball != g_ball) return Finish("FAIL", "the ball stopped updating after the put-back");
            float d = DistTo(s);
            char b[200];
            std::snprintf(b, sizeof b, "%s put back; 2 s later at (%.0f, %.0f, %.0f), %.0f from its placed position",
                          s.name, s.pos[0], s.pos[1], s.pos[2], d);
            Finish(d <= 300.f ? "PASS" : "FAIL", b);
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_balltest";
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
    if (const char* s = std::strstr(buf, "stuck=")) g_stuck = std::atoi(s + 6) != 0;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("BallTest: probe on ({}; waits up to {:.0f} s for a covered ball, then {:.0f} s)",
                 g_stuck ? "stuck rule, Abyssal Forge balls" : "fall-out rule", g_wait, g_delay);
}
}  // namespace balltest
