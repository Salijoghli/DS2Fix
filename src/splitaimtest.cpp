// Soul Splitter + aim probe (see splitaimtest.h).

#include "splitaimtest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/gun.h"
#include "fixes/itemhelp.h"
#include "fixes/rolleyball.h"
#include "log.h"
#include "timing.h"

namespace splitaimtest {
namespace {
namespace gs = fixes::gearscroll;
namespace gun = fixes::gun;

constexpr double kLeaveS = 1.0;   // a passed aim key press must end the aim camera within this
constexpr double kStuckS = 20.0;  // aim up with Soul Splitter selected this long without a press: logged
constexpr int kChecks = 3;

enum class Step { WaitGameplay, Run, Done };
Step g_step = Step::WaitGameplay;
timing::Sustain g_steady;
double g_delay = 0, g_timeout = 900, g_start = 0;

void* g_body = nullptr;
bool g_aiming = false, g_instant = false, g_carrying = false;
int g_clickPass = -1;
unsigned g_splitClicks = 0;
double g_aimSince = 0, g_stuckLogged = -1;
unsigned g_passed = 0, g_blocked = 0;
double g_checkT = -1;  // a passed press waiting for the aim to end
int g_checks = 0, g_ok = 0, g_failed = 0, g_bodySwitchesAiming = 0, g_carryOk = 0;

std::string Summary() {
    return std::format("{} check(s): {} ok, {} failed; aim key held back {}x, passed {}x; body switches while aiming {}; "
                       "carrying with the click to the game {}x",
                       g_checks, g_ok, g_failed, g_blocked, g_passed, g_bodySwitchesAiming, g_carryOk);
}

void Finish() {
    const char* v = g_failed ? "FAIL" : g_checks ? "PASS" : "SKIP";
    logger::Info("SplitAimTest: RESULT {} {}", v, Summary());
    g_step = Step::Done;
}

void OnTick() {
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (!g_steady.Update(fixes::gamestate::InGameplay() && gs::Owner(), now, 30, 2.0 + g_delay)) return;
            g_start = now;
            g_step = Step::Run;
            logger::Info("SplitAimTest: running for {:.0f} s: aim with a gear, select Soul Splitter / split, switch "
                         "bodies, use the gear key, press the aim key while the aim camera is up",
                         g_timeout);
            return;
        case Step::Run: {
            if (now - g_start > g_timeout || g_checks >= kChecks) return Finish();
            if (!fixes::gamestate::InGameplay()) return;
            void* body = gs::Owner();
            bool aiming = gun::AimingNow();
            bool instant = gs::InstantSelected();
            if (body != g_body) {
                if (g_body && g_aiming) ++g_bodySwitchesAiming;
                logger::Info("SplitAimTest: controlled body {} -> {} (aim camera {})", g_body, body,
                             aiming ? "up" : "down");
                g_body = body;
            }
            if (instant != g_instant) {
                g_instant = instant;
                logger::Info("SplitAimTest: Soul Splitter selected {} (aim camera {})", instant ? 1 : 0,
                             aiming ? "up" : "down");
            }
            if (instant && (gs::Carrying() != g_carrying || gs::ClickPass() != g_clickPass)) {
                g_carrying = gs::Carrying();
                g_clickPass = gs::ClickPass();
                static const char* kPass[] = {"Soul Splitter", "game (Deathgrip target)", "game (state uses the button)",
                                              "game (carrying: throw)"};
                logger::Info("SplitAimTest: carrying {}: middle click goes to {}", g_carrying ? 1 : 0,
                             g_clickPass >= 0 && g_clickPass < 4 ? kPass[g_clickPass] : "?");
                if (g_carrying && g_clickPass != 3) {
                    ++g_checks;
                    ++g_failed;
                    logger::Info("SplitAimTest: carrying but the click isn't the game's FAILED");
                } else if (g_carrying) {
                    ++g_checks;
                    ++g_carryOk;
                }
            }
            if (unsigned n = gs::SplitterClicks(); n != g_splitClicks) {  // a middle click used Soul Splitter
                g_splitClicks = n;
                void *st = nullptr, *desc = nullptr;
                gs::MoveState(&st, &desc);
                logger::Info("SplitAimTest: middle click used Soul Splitter: carrying (attach points / ball) {} / {}, "
                             "move state {} ({}), desc {}",
                             gs::Carrying() ? 1 : 0, fixes::rolleyball::PlayerHoldsBall() ? 1 : 0, st,
                             fixes::itemhelp::ItemClassName(st), desc);
                if (fixes::rolleyball::PlayerHoldsBall() || gs::Carrying()) {
                    ++g_checks;
                    ++g_failed;
                    logger::Info("SplitAimTest: Soul Splitter used while carrying FAILED");
                }
            }
            if (aiming != g_aiming) {
                g_aiming = aiming;
                g_aimSince = now;
                g_stuckLogged = -1;
                logger::Info("SplitAimTest: aim camera {} (body {}, Soul Splitter selected {})", aiming ? "up" : "down",
                             body, instant ? 1 : 0);
            }
            gun::test::SplitAimStats st = gun::test::SplitAim();
            if (st.aimKeyBlocked != g_blocked) {
                g_blocked = st.aimKeyBlocked;
                logger::Info("SplitAimTest: aim key held back (no aim up: Soul Splitter doesn't aim)");
            }
            if (st.aimKeyPassed != g_passed) {
                g_passed = st.aimKeyPassed;
                g_checkT = now;
                logger::Info("SplitAimTest: aim key passed while the aim camera was up: it must end within {:.1f} s",
                             kLeaveS);
            }
            if (g_checkT >= 0) {
                if (!aiming) {
                    ++g_checks;
                    ++g_ok;
                    logger::Info("SplitAimTest: aim left after {:.2f} s ok", now - g_checkT);
                    g_checkT = -1;
                } else if (now - g_checkT > kLeaveS) {
                    ++g_checks;
                    ++g_failed;
                    logger::Info("SplitAimTest: aim still up {:.1f} s after the aim key FAILED", now - g_checkT);
                    g_checkT = -1;
                }
            }
            if (aiming && instant && g_checkT < 0 && now - g_aimSince > kStuckS && g_stuckLogged < 0) {
                g_stuckLogged = now;
                logger::Info("SplitAimTest: aim camera up {:.0f} s with Soul Splitter selected (stuck? press the aim "
                             "key)",
                             now - g_aimSince);
            }
            return;
        }
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_splitaimtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[160]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_delay = d;
    }
    if (const char* s = std::strstr(buf, "timeout=")) {
        double d = std::atof(s + 8);
        if (d >= 10 && d <= 7200) g_timeout = d;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("SplitAimTest: probe on (delay {:.0f} s, timeout {:.0f} s)", g_delay, g_timeout);
}
}  // namespace splitaimtest
