// Soul Splitter + aim probe (see splitaimtest.h).

#include "splitaimtest.h"

#include <windows.h>
#include <xinput.h>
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
#include "fixes/splitstore.h"
#include "input.h"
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
double g_played = 0, g_lastT = 0;  // pad round: gameplay seconds played (the wait)

void* g_body = nullptr;
bool g_aiming = false, g_instant = false, g_carrying = false;
int g_clickPass = -1;
unsigned g_splitClicks = 0;
double g_aimSince = 0, g_stuckLogged = -1;
unsigned g_passed = 0, g_blocked = 0;
double g_checkT = -1;  // a passed press waiting for the aim to end
int g_checks = 0, g_ok = 0, g_failed = 0, g_bodySwitchesAiming = 0, g_carryOk = 0;

// `pad=1`: the controller round (needs DS2Fix_padtest at launch, Soul Splitter and a holdable gear owned): D-pad right
// until Soul Splitter is selected, RT = split, hold B = Switch Forms, RT = rejoin, D-pad to a holdable gear, RT = that
// gear (no split), back to Soul Splitter, RT = split again (proves the rejoin), RT = rejoin.
enum class Pad { Off, Wake, Select, Split, Switch, SwitchWait, Rejoin, Other, OtherUse, Back, Split2, Rejoin2Wait, Rejoin2, Done };
Pad g_pad = Pad::Off;
double g_padT = 0;       // start of the current pad step
double g_pressEnd = -1;  // a held button / trigger is let go then
WORD g_padButtons = 0;
BYTE g_padRT = 0;
SHORT g_padRX = 0;
int g_taps = 0, g_splits0 = 0, g_padOk = 0, g_padFail = 0;
unsigned g_padUses0 = 0;
void* g_owner0 = nullptr;
std::string g_otherStates;
void* g_lastState = nullptr;

void PadSet(WORD buttons, BYTE rt, SHORT rx = 0) {
    g_padButtons = buttons, g_padRT = rt, g_padRX = rx;
    XINPUT_GAMEPAD g{};
    g.wButtons = buttons;
    g.bRightTrigger = rt;
    g.sThumbRX = rx;
    input::SetFakePad(&g);
}
void PadPress(WORD buttons, BYTE rt, double hold, double now) {
    PadSet(buttons, rt);
    g_pressEnd = now + hold;
}
void PadCheck(bool ok, const char* what) {
    ++(ok ? g_padOk : g_padFail);
    logger::Info("SplitAimTest: pad: {} {}", what, ok ? "ok" : "FAILED");
}
// RT only once the press would be DS2Fix's (free state): right after a split or a B press the move state may keep the
// button for a moment (the game's own use then, correctly). Waits up to 4 s; true = press now.
bool FreeForRT(double dt) { return gs::ClickPass() == 0 || dt > 4.0; }
void* g_soloBody = nullptr;  // the body before the split (a rejoin hands control back to it)

void PadNext(Pad p, double now) {
    g_pad = p;
    g_padT = now;
    g_taps = 0;
}

void PadTick(double now) {
    if (g_pressEnd >= 0 && now >= g_pressEnd) {
        PadSet(0, 0);
        g_pressEnd = -1;
    }
    if (g_pressEnd >= 0) return;  // a press is held
    double dt = now - g_padT;
    int splits = fixes::splitstore::Splits();
    unsigned uses = gs::PadSplitterUses();
    void* owner = gs::Owner();
    switch (g_pad) {
        case Pad::Off:
        case Pad::Done:
            return;
        case Pad::Wake:  // a pad input the game sees (D-pad is hidden in gameplay): the game takes the pad map
            if (dt < 0.05) {
                PadSet(0, 0, 20000);
                g_pressEnd = now + 0.25;
                return;
            }
            if (dt < 1.0) return;
            g_owner0 = owner;
            logger::Info("SplitAimTest: pad: start, body {}, Soul Splitter selected {}, splits {}", owner,
                         gs::InstantSelected() ? 1 : 0, splits);
            return PadNext(Pad::Select, now);
        case Pad::Select:
            if (gs::InstantSelected() && FreeForRT(dt)) {
                PadCheck(true, "D-pad stepped to Soul Splitter");
                g_soloBody = owner;
                g_splits0 = splits;
                g_padUses0 = uses;
                PadPress(0, 255, 0.3, now);  // RT
                logger::Info("SplitAimTest: pad: RT (Soul Splitter selected, body {})", owner);
                return PadNext(Pad::Split, now);
            }
            if (g_taps >= 8) {
                PadCheck(false, "D-pad never reached Soul Splitter (8 steps)");
                return PadNext(Pad::Done, now);
            }
            if (dt < 0.4 * g_taps) return;
            ++g_taps;
            PadPress(XINPUT_GAMEPAD_DPAD_RIGHT, 0, 0.15, now);
            return;
        case Pad::Split:
            if (dt < 2.5) return;
            logger::Info("SplitAimTest: pad: after RT: splits {} -> {}, pad uses {} -> {}, body {} -> {}", g_splits0,
                         splits, g_padUses0, uses, g_owner0, owner);
            PadCheck(splits > g_splits0 && uses == g_padUses0 + 1, "RT split");
            g_owner0 = owner;
            PadPress(XINPUT_GAMEPAD_B, 0, 1.5, now);  // Switch Forms (Hold)
            logger::Info("SplitAimTest: pad: hold B (Switch Forms) 1.5 s");
            return PadNext(Pad::Switch, now);
        case Pad::Switch:
            if (dt < 2.0) return;
            logger::Info("SplitAimTest: pad: after holding B: body {} -> {}, Soul Splitter selected {}", g_owner0, owner,
                         gs::InstantSelected() ? 1 : 0);
            // Logged, not judged: which pad button switches souls isn't known to the probe (B didn't, 2026-12-11).
            logger::Info("SplitAimTest: pad: holding B {} the controlled soul", owner != g_owner0 ? "switched" : "didn't switch");
            if (!gs::InstantSelected()) {
                PadCheck(false, "Soul Splitter still selected on the soul you control");
                return PadNext(Pad::Done, now);
            }
            return PadNext(Pad::SwitchWait, now);
        case Pad::SwitchWait:
            if (!FreeForRT(dt)) return;
            g_splits0 = splits;
            g_padUses0 = uses;
            g_owner0 = owner;
            PadPress(0, 255, 0.3, now);
            logger::Info("SplitAimTest: pad: RT (rejoin)");
            return PadNext(Pad::Rejoin, now);
        case Pad::Rejoin:
            if (dt < 2.5) return;
            logger::Info("SplitAimTest: pad: after RT: splits {} -> {}, pad uses {} -> {}, body {} -> {}", g_splits0,
                         splits, g_padUses0, uses, g_owner0, owner);
            PadCheck(splits == g_splits0 && uses == g_padUses0 + 1 && owner == g_soloBody,
                     "RT rejoined (no new split, control back on the first body)");
            return PadNext(Pad::Other, now);
        case Pad::Other:
            if (!gs::InstantSelected()) {
                logger::Info("SplitAimTest: pad: D-pad stepped to a holdable gear (radial slot {})", gs::ActiveRadialSlot());
                g_splits0 = splits;
                g_padUses0 = uses;
                g_otherStates.clear();
                g_lastState = nullptr;
                PadPress(0, 255, 0.3, now);
                logger::Info("SplitAimTest: pad: RT (holdable gear)");
                return PadNext(Pad::OtherUse, now);
            }
            if (g_taps >= 3) {
                PadCheck(false, "D-pad didn't leave Soul Splitter");
                return PadNext(Pad::Done, now);
            }
            if (dt < 0.4 * g_taps) return;
            ++g_taps;
            PadPress(XINPUT_GAMEPAD_DPAD_RIGHT, 0, 0.15, now);
            return;
        case Pad::OtherUse:
            if (dt < 2.5) return;
            logger::Info("SplitAimTest: pad: holdable gear RT: move states seen {}", g_otherStates);
            PadCheck(splits == g_splits0 && uses == g_padUses0, "RT with another gear left to the game (no split)");
            return PadNext(Pad::Back, now);
        case Pad::Back:
            if (gs::InstantSelected() && FreeForRT(dt)) {
                g_soloBody = owner;
                g_splits0 = splits;
                g_padUses0 = uses;
                g_owner0 = owner;
                PadPress(0, 255, 0.3, now);
                logger::Info("SplitAimTest: pad: back on Soul Splitter, RT");
                return PadNext(Pad::Split2, now);
            }
            if (g_taps >= 8) {
                PadCheck(false, "D-pad never came back to Soul Splitter");
                return PadNext(Pad::Done, now);
            }
            if (dt < 0.4 * g_taps) return;
            ++g_taps;
            PadPress(XINPUT_GAMEPAD_DPAD_LEFT, 0, 0.15, now);
            return;
        case Pad::Split2:
            if (dt < 2.5) return;
            logger::Info("SplitAimTest: pad: after RT: splits {} -> {}, body {} -> {}", g_splits0, splits, g_owner0, owner);
            PadCheck(splits > g_splits0 && uses == g_padUses0 + 1, "RT split again (so the earlier RT had rejoined)");
            return PadNext(Pad::Rejoin2Wait, now);
        case Pad::Rejoin2Wait:
            if (!FreeForRT(dt)) return;
            g_padUses0 = uses;
            g_splits0 = splits;
            PadPress(0, 255, 0.3, now);
            logger::Info("SplitAimTest: pad: RT (rejoin, end)");
            return PadNext(Pad::Rejoin2, now);
        case Pad::Rejoin2:
            if (dt < 2.5) return;
            PadCheck(uses == g_padUses0 + 1 && splits == g_splits0 && owner == g_soloBody, "RT rejoin at the end");
            return PadNext(Pad::Done, now);
    }
}

std::string Summary() {
    std::string pad = g_pad == Pad::Off ? "" : std::format("; pad round {} ok, {} failed", g_padOk, g_padFail);
    return std::format("{} check(s): {} ok, {} failed; aim key held back {}x, passed {}x; body switches while aiming {}; "
                       "carrying with the click to the game {}x{}",
                       g_checks, g_ok, g_failed, g_blocked, g_passed, g_bodySwitchesAiming, g_carryOk, pad);
}

void Finish() {
    if (g_pad != Pad::Off) PadSet(0, 0);
    const char* v = g_failed || g_padFail ? "FAIL" : g_checks || g_padOk ? "PASS" : "SKIP";
    logger::Info("SplitAimTest: RESULT {} {}", v, Summary());
    g_step = Step::Done;
}

void OnTick() {
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (g_pad != Pad::Off) {  // pad round: delay= counts gameplay outside menus and loads (menus don't restart it)
                double dt = g_lastT > 0 ? now - g_lastT : 0;
                g_lastT = now;
                if (fixes::framelimiter::Loading() || !fixes::gamestate::InGameplay() || dt > 1.0) return;
                g_played += dt;
                if (g_played < g_delay || !gs::Owner()) return;
            } else if (!g_steady.Update(fixes::gamestate::InGameplay() && gs::Owner(), now, 30, 2.0 + g_delay)) {
                return;
            }
            g_start = now;
            g_padT = now;
            g_step = Step::Run;
            logger::Info("SplitAimTest: running for {:.0f} s: aim with a gear, select Soul Splitter / split, switch "
                         "bodies, use the gear key, press the aim key while the aim camera is up",
                         g_timeout);
            return;
        case Step::Run: {
            if (now - g_start > g_timeout || g_checks >= kChecks || g_pad == Pad::Done) return Finish();
            if (!fixes::gamestate::InGameplay()) return;
            if (g_pad != Pad::Off) {
                if (g_pad == Pad::OtherUse) {  // the move states the holdable gear's RT goes through
                    void *st = nullptr, *desc = nullptr;
                    if (gs::MoveState(&st, &desc) && st != g_lastState) {
                        g_lastState = st;
                        if (g_otherStates.size() < 300) g_otherStates += fixes::itemhelp::ItemClassName(desc) + " ";
                    }
                }
                PadTick(now);
            }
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
    if (const char* s = std::strstr(buf, "pad=")) {
        bool plugged = GetFileAttributesW((gameDir + L"DS2Fix_padtest").c_str()) != INVALID_FILE_ATTRIBUTES;
        if (std::atoi(s + 4) && plugged) g_pad = Pad::Wake;
        else if (std::atoi(s + 4)) logger::Info("SplitAimTest: pad=1 needs DS2Fix_padtest at launch: no pad round");
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("SplitAimTest: probe on (delay {:.0f} s, timeout {:.0f} s{})", g_delay, g_timeout,
                 g_pad != Pad::Off ? ", controller round" : "");
}
}  // namespace splitaimtest
