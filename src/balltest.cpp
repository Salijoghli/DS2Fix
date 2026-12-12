// Drenchfort push ball put-back test probe (see balltest.h).
#include "balltest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/rolleyball.h"
#include "log.h"
#include "probelogic.h"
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
std::string g_want;          // ball=<part of its name>: only that ball
std::string g_next;          // ball=a,b,...: the balls still to check after this one (one launch, one goto each)
double g_quiet = 0;          // gameplay seconds with the dev toolkit idle (its DS2Fix_devtest travel done)
std::string g_skipped;       // balls passed over (logged once each)
float g_before[3] = {}, g_drop[3] = {};
bool g_moveChecked = false;

void Finish(const char* verdict, const std::string& why) {
    rb::SetTestDelay(-1);
    rb::SetTestStuckDelay(-1);
    logger::Info("BallTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
    if (g_next.empty()) return;
    // The next ball of the list: wait again (a dev goto to its room comes from the session, DS2Fix_devcmd).
    size_t c = g_next.find(',');
    g_want = g_next.substr(0, c);
    g_next = c == std::string::npos ? "" : g_next.substr(c + 1);
    g_step = Step::Wait;
    g_ball = nullptr;
    g_played = g_quiet = g_t = 0;
    g_skipped.clear();
    logger::Info("BallTest: next ball {} (waits up to {:.0f} s)", g_want, g_wait);
}

float Dist(const float a[3], const float b[3]) {
    float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
float DistTo(const rb::Seen& s) { return Dist(s.pos, s.home); }

// Wait: a ball only once the dev toolkit is idle for 2 s (a DS2Fix_devtest goto has arrived: the save's own room may
// have a ball that updates at once, run35 took DLC2_Rm06's before the travel to R05), and only one it may use: the
// one asked for (ball=), not resting on its puzzle's plate (solved), with a stuck rule when stuck=1.
bool PickBall(rb::Seen& out) {
    rb::Seen all[16];
    int n = rb::TestAll(all, 16);
    for (int i = 0; i < n; ++i) {
        const rb::Seen& b = all[i];
        if (probelogic::BallUsable(b.name, g_want, b.onPlate, g_stuck, b.stuckRule)) {
            out = b;
            return true;
        }
        if (g_skipped.find(b.name) == std::string::npos) {
            g_skipped += std::string(b.name) + ";";
            logger::Info("BallTest: passing over {} at ({:.0f}, {:.0f}, {:.0f}): {}", b.name, b.pos[0], b.pos[1], b.pos[2],
                         !probelogic::HasName(b.name, g_want) ? "not the ball asked for (ball=" + g_want + ")"
                         : b.onPlate                          ? std::string("on its puzzle's plate (solved)")
                                                              : std::string("no stuck rule"));
        }
    }
    return false;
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
    bool have = g_ball ? rb::TestBall(g_ball, &s) : false;
    switch (g_step) {
        case Step::Wait:
            if (fixes::devtools::ProbeRunning() || !fixes::devtools::Busy().empty() || fixes::devtools::Pending())
                g_quiet = 0;
            else
                g_quiet += dt;
            if (g_quiet >= 2.0 && PickBall(s)) {
                g_ball = s.ball;
                g_step = Step::Delay;
                g_t = 0;
                logger::Info("BallTest: {} is updating at ({:.0f}, {:.0f}, {:.0f}), {:.0f} from its placed position",
                             s.name, s.pos[0], s.pos[1], s.pos[2], DistTo(s));
            } else if (g_played >= g_wait) {
                Finish("SKIP", std::string(g_stuck ? "no Abyssal Forge ball came up within the wait"
                                                   : "no covered push ball came up within the wait") +
                                   (g_skipped.empty() ? "" : " (passed over: " + g_skipped + ")"));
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
            std::memcpy(g_before, s.pos, sizeof g_before);
            std::memcpy(g_drop, drop, sizeof g_drop);
            g_moveChecked = false;
            bool ok = rb::TestMove(g_ball, drop);
            logger::Info("BallTest: moved {} {} to ({:.0f}, {:.0f}, {:.0f}): {}", s.name, how, drop[0], drop[1], drop[2],
                         ok ? "ok" : "setPosition FAILED");
            if (!ok) return Finish("FAIL", "could not move the ball");
            g_step = Step::Dropped;
            g_t = 0;
            return;
        }
        case Step::Dropped:
            // The move must hold: run35's rolleyball_02 read back at its old spot right after "ok" (held by its
            // puzzle), which says nothing about the fix.
            if (!g_moveChecked && g_t >= 1.0 && have && s.resets == g_resets0) {
                g_moveChecked = true;
                if (Dist(s.pos, g_before) < 50.f && Dist(g_before, g_drop) > 150.f)
                    return Finish("SKIP", std::string(s.name) + ": the move did not hold (back at its spot 1 s later; "
                                                                "held by its puzzle?): no check of the fix");
            }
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
    if (const char* s = std::strstr(buf, "ball=")) g_want.assign(s + 5, std::strcspn(s + 5, " ;\r\n"));
    if (size_t c = g_want.find(','); c != std::string::npos) {
        g_next = g_want.substr(c + 1);
        g_want.resize(c);
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("BallTest: probe on ({}; ball {}; after the dev toolkit's travel, waits up to {:.0f} s for a covered "
                 "ball not on its plate, then {:.0f} s)",
                 g_stuck ? "stuck rule, Abyssal Forge balls" : "fall-out rule", g_want.empty() ? "any" : g_want, g_wait,
                 g_delay);
}
}  // namespace balltest
