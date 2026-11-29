// Bloodless kill credit test probe (see bloodlesstest.h).
#include "bloodlesstest.h"

#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/bloodless.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "timing.h"

namespace bloodlesstest {
namespace {
namespace bloodless = fixes::bloodless;

enum class Step { Delay, Watch, Done };
Step g_step = Step::Delay;
double g_delay = 0, g_wait = 900;  // seconds of gameplay
double g_played = 0, g_last = 0;
int g_seen = 0;

void Finish(const char* verdict, const std::string& why) {
    bloodless::SetTestAllCreatures(false);
    logger::Info("BloodlessTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
}

void OnDeath(const bloodless::Death& d) {  // game thread, from the fix's hook
    if (g_step == Step::Done) return;
    if (++g_seen <= 200)
        logger::Info("BloodlessTest: death: {} killed by {}: {}", d.victim, d.attacker.empty() ? "nothing" : d.attacker,
                     d.credited ? (d.callOk ? "credited to Death" : "credit call FAULTED") : "not credited (Death's own or his horse's kill)");
    if (g_step != Step::Watch || !d.credited) return;
    if (d.callOk)
        Finish("PASS", "a kill by " + (d.attacker.empty() ? std::string("nothing") : d.attacker) + " of " + d.victim +
                           " was sent to Death and the game's call returned");
    else
        Finish("FAIL", "the game's onKilled call faulted for " + d.victim);
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (!fixes::gamestate::InGameplay() || fixes::framelimiter::Loading()) return;
    g_played += dt;
    if (g_step == Step::Delay && g_played >= g_delay) {
        g_step = Step::Watch;
        g_played = 0;
        bloodless::SetTestAllCreatures(true);
        logger::Info("BloodlessTest: watching: every creature killed by something other than Death is now credited to "
                     "him (test only); let summons kill some enemies");
    } else if (g_step == Step::Watch && g_played >= g_wait) {
        Finish("SKIP", "no creature was killed by anything but Death within the wait");
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_bloodlesstest";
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
    bloodless::SetDeathListener(&OnDeath);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("BloodlessTest: probe on (delay {:.0f} s, waits up to {:.0f} s of gameplay for a non-Death kill)",
                 g_delay, g_wait);
}
}  // namespace bloodlesstest
