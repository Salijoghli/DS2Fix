#include "gnomadtest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gnomad.h"
#include "gnomadlogic.h"
#include "log.h"
#include "timing.h"

namespace gnomadtest {
namespace {
double g_delay = 5;
double g_played = 0, g_last = 0;
int g_step = 0;  // 0 waiting, 1 waiting for the fix, 2 done

void Log(const char* what, const fixes::gnomad::Snapshot& s) {
    logger::Info("GnomadTest: {}: player {}, classes {}, find gnomes objective {}, mailbox objective {}, scythe held {}, "
                 "Serpent Tome gifts {} (Gnomad scythes waiting in them {}), fix gave it {} time(s)",
                 what, s.player, s.classes, s.findStatus, s.mailboxStatus, s.held, s.gifts, s.inGifts,
                 fixes::gnomad::Gives());
}

void Result(const char* r, const char* why) {
    logger::Info("GnomadTest: RESULT {} {}", r, why);
    g_step = 2;
}

void OnTick() {
    if (g_step == 2) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? now - g_last : 0;
    g_last = now;
    if (fixes::framelimiter::Loading() || !fixes::gamestate::InGameplay() || dt > 1.0) return;
    g_played += dt;
    if (g_step == 0 && g_played < g_delay) return;
    if (g_step == 1 && g_played < g_delay + 20) return;
    auto s = fixes::gnomad::Probe();
    Log(g_step == 0 ? "state" : "after 20 s", s);
    if (!s.player) return Result("FAIL", "no player");
    if (!s.classes) return Result("FAIL", "scythe or GiftComponent class not found");
    if (s.gifts < 0 || s.inGifts < 0) return Result("FAIL", "Serpent Tome gifts not readable");
    if (s.held < 0) return Result("FAIL", "inventory not readable");
    if (s.findStatus != 2) return Result("SKIP", "gnome statues not all found or quest not started (gifts read fine)");
    gnomadlogic::State st{s.findStatus, s.mailboxStatus, s.held, s.inGifts};
    if (!gnomadlogic::RewardLost(st)) {
        if (fixes::gnomad::Gives() > 0)
            return s.held > 0 && s.mailboxStatus == 2 ? Result("PASS", "the fix gave the scythe; mailbox objective done")
                                                       : Result("FAIL", "the fix gave the scythe but the quest didn't move on");
        return Result("PASS", "the reward is held, waiting in a gift or the quest is done");
    }
    if (g_step == 0) {
        g_step = 1;
        logger::Write("GnomadTest: reward lost (empty letter case); waiting for the fix");
        return;
    }
    Result("FAIL", "reward still lost after 20 s of gameplay");
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_gnomadtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* p = std::strstr(buf, "delay=")) {
        double d = std::atof(p + 6);
        if (d >= 0 && d <= 600) g_delay = d;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("GnomadTest: probe on (delay {:.0f} s)", g_delay);
}
}  // namespace gnomadtest
