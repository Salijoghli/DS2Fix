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
#include "fixes/keybinds.h"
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
// button for a moment (the game's own use then, correctly). Waits up to 4 s; true = press now. A press after the wait
// with the button still the game's names the reason (splitterclick::Pass) in the log.
bool FreeForRT(double dt) {
    int pass = gs::ClickPass();
    if (pass != 0 && dt > 4.0)
        logger::Info("SplitAimTest: the gear button is still the game's after 4 s (click pass {}, split {}): pressing anyway",
                     pass, gs::SplitNow() ? 1 : 0);
    return pass == 0 || dt > 4.0;
}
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
            PadCheck(splits > g_splits0 && uses == g_padUses0 + 1 && gs::SplitNow(), "RT split");
            g_owner0 = owner;
            PadPress(XINPUT_GAMEPAD_B, 0, 1.5, now);  // Switch Forms (Hold)
            logger::Info("SplitAimTest: pad: hold B (Switch Forms) 1.5 s");
            return PadNext(Pad::Switch, now);
        case Pad::Switch:
            if (dt < 2.0) return;
            logger::Info("SplitAimTest: pad: after holding B: body {} -> {}, Soul Splitter selected {}", g_owner0, owner,
                         gs::InstantSelected() ? 1 : 0);
            // Logged, not judged. B is the pad's Switch Forms: in the 2026-12-11 runs the game's player changed at the
            // hold (Cheats "player found", Sacrifice "the body in control changed", the camera's FocusObjectCameraState)
            // while the gear owner DS2Fix captures (the last getActiveGear caller) stayed: the owner isn't proof here.
            logger::Info("SplitAimTest: pad: holding B: gear owner {}, split {}", owner != g_owner0 ? "changed" : "unchanged",
                         gs::SplitNow() ? 1 : 0);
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
            // The split flag, not the owner: after Switch Forms the gear owner may still be the other soul.
            logger::Info("SplitAimTest: pad: split {}, control on the first body {}", gs::SplitNow() ? 1 : 0,
                         owner == g_soloBody ? 1 : 0);
            PadCheck(splits == g_splits0 && uses == g_padUses0 + 1 && !gs::SplitNow(), "RT rejoined (no new split, unsplit)");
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
            PadCheck(splits > g_splits0 && uses == g_padUses0 + 1 && gs::SplitNow(), "RT split again (so the earlier RT had rejoined)");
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
            PadCheck(uses == g_padUses0 + 1 && splits == g_splits0 && !gs::SplitNow() && owner == g_soloBody,
                     "RT rejoin at the end");
            return PadNext(Pad::Done, now);
    }
}

// `key=1`: the keyboard round (Soul Splitter and a holdable gear owned): "use gear" (GAMEPLAY_POWERATTACK, gameplay
// context) is bound to G for the round (the game's SetBinding, not saved; middle click again at the end), the wheel
// steps to Soul Splitter, middle click must not split (it isn't the gear key now), G must split, G must rejoin, with F2
// Testing "Gear keys follow Key Bindings" off G must do nothing (as before the fix), the game's gear scroll bound to the
// wheel for a moment leaves the wheel to the game, and back on middle click it splits and rejoins again.
enum class Key { Off, Solo, Bind, BindCheck, Select, Middle, Split, RejoinWait, Rejoin, OffWait, OffUse, Restore, Wheel,
                 Split2, Rejoin2Wait, Rejoin2, Done };
int g_scrollUpKey = 0;  // GAMEPLAY_GEAR_SCROLLUP's keyboard key before the wheel check (Num+ by default)
Key g_key = Key::Off;
double g_keyT = 0;
int g_keyTaps = 0, g_keyOk = 0, g_keyFail = 0, g_keySplits0 = 0;
unsigned g_keyClicks0 = 0;
int g_keyHeld = 0;  // VK held, released at g_keyUpT
double g_keyUpT = -1;
void* g_keyBody0 = nullptr;
void* g_keySolo = nullptr;
void* g_startBody = nullptr;  // the body in control when the probe started (before any split)
constexpr int kCmdGearUse = 0x1B, kCmdScrollUp = 0x24, kKeyG = 'G';  // GAMEPLAY_POWERATTACK, GEAR_SCROLLUP

bool KeyIsMouse(int vk) { return vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON; }
void KeySend(int vk, bool up) {
    INPUT in{};
    if (KeyIsMouse(vk)) {
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = vk == VK_MBUTTON ? (up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN)
                        : vk == VK_RBUTTON ? (up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN)
                                           : (up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN);
    } else {
        UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    }
    input::Send(in);
}
void KeyPress(int vk, double hold, double now) {
    KeySend(vk, false);
    g_keyHeld = vk;
    g_keyUpT = now + hold;
}
void KeyWheel(int notches) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(notches * WHEEL_DELTA);
    input::Send(in);
}
void KeyCheck(bool ok, const char* what) {
    ++(ok ? g_keyOk : g_keyFail);
    logger::Info("SplitAimTest: key: {} {}", what, ok ? "ok" : "FAILED");
}
void KeyNext(Key k, double now) {
    g_key = k;
    g_keyT = now;
    g_keyTaps = 0;
}
// Before a press: the counters it is judged against.
void KeyMark() {
    g_keySplits0 = fixes::splitstore::Splits();
    g_keyClicks0 = gs::SplitterClicks();
    g_keyBody0 = gs::Owner();
}
void KeyAfter(const char* what) {
    logger::Info("SplitAimTest: key: after {}: splits {} -> {}, Soul Splitter uses {} -> {}, body {} -> {}", what,
                 g_keySplits0, fixes::splitstore::Splits(), g_keyClicks0, gs::SplitterClicks(), g_keyBody0, gs::Owner());
}

void KeyTick(double now) {
    if (g_keyUpT >= 0 && now >= g_keyUpT) {
        KeySend(g_keyHeld, true);
        g_keyUpT = -1;
    }
    if (g_keyUpT >= 0) return;
    double dt = now - g_keyT;
    int splits = fixes::splitstore::Splits();
    unsigned uses = gs::SplitterClicks();
    void* owner = gs::Owner();
    switch (g_key) {
        case Key::Off:
        case Key::Done:
            return;
        case Key::Solo:  // start unsplit: the pad round can end split (its RT may go to a state that keeps it)
            if (!g_startBody || owner == g_startBody) return KeyNext(Key::Bind, now);
            if (g_keyTaps >= 4) {
                KeyCheck(false, "still split before the keyboard round");
                return KeyNext(Key::Done, now);
            }
            if (!gs::InstantSelected()) {
                if (dt < 0.4) return;
                KeyWheel(1);
                g_keyT = now;
                return;
            }
            if (dt < 2.5 || !FreeForRT(dt)) return;
            ++g_keyTaps;
            KeyPress(VK_MBUTTON, 0.3, now);
            logger::Info("SplitAimTest: key: split at the start (body {} not the first one {}): middle click to rejoin",
                         owner, g_startBody);
            g_keyT = now;
            return;
        case Key::Bind:
            logger::Info("SplitAimTest: key: start, body {}, use gear bound to {:#x} (gear-use inputs {:#x})", owner,
                         fixes::keybinds::GameplayInput(kCmdGearUse), gs::GearInputsPacked());
            KeyCheck(fixes::keybinds::TestSetBinding(kCmdGearUse, 0, 1, kKeyG), "use gear bound to G (gameplay)");
            return KeyNext(Key::BindCheck, now);
        case Key::BindCheck:
            if (dt < 1.2) return;
            KeyCheck(gs::GearInputsPacked() == static_cast<unsigned>(kKeyG), "gear-use input read as G");
            return KeyNext(Key::Select, now);
        case Key::Select:
            if (gs::InstantSelected() && FreeForRT(dt)) {
                KeyCheck(true, "wheel stepped to Soul Splitter");
                g_keySolo = owner;
                KeyMark();
                KeyPress(VK_MBUTTON, 0.3, now);
                logger::Info("SplitAimTest: key: middle click (not the gear key now)");
                return KeyNext(Key::Middle, now);
            }
            if (g_keyTaps >= 8) {
                KeyCheck(false, "wheel never reached Soul Splitter (8 notches)");
                return KeyNext(Key::Done, now);
            }
            if (dt < 0.4 * g_keyTaps) return;
            ++g_keyTaps;
            KeyWheel(1);
            return;
        case Key::Middle:
            if (dt < 2.0) return;
            if (g_keyTaps == 0) {
                ++g_keyTaps;
                KeyAfter("middle click");
                KeyCheck(splits == g_keySplits0 && uses == g_keyClicks0, "middle click didn't use Soul Splitter");
            }
            if (!FreeForRT(dt - 2.0)) return;
            KeyMark();
            KeyPress(kKeyG, 0.3, now);
            logger::Info("SplitAimTest: key: G (split)");
            return KeyNext(Key::Split, now);
        case Key::Split:
            if (dt < 2.5) return;
            KeyAfter("G");
            KeyCheck(splits > g_keySplits0 && uses == g_keyClicks0 + 1, "G split");
            return KeyNext(Key::RejoinWait, now);
        case Key::RejoinWait:
            if (!FreeForRT(dt)) return;
            KeyMark();
            KeyPress(kKeyG, 0.3, now);
            logger::Info("SplitAimTest: key: G (rejoin)");
            return KeyNext(Key::Rejoin, now);
        case Key::Rejoin:
            if (dt < 2.5) return;
            KeyAfter("G");
            KeyCheck(splits == g_keySplits0 && uses == g_keyClicks0 + 1 && owner == g_keySolo,
                     "G rejoined (no new split, control back on the first body)");
            gs::SetAnyGearKey(false);
            return KeyNext(Key::OffWait, now);
        case Key::OffWait:
            if (!gs::InstantSelected() || !FreeForRT(dt)) {
                if (dt > 5) {
                    KeyCheck(false, "Soul Splitter not selected / free after the rejoin");
                    gs::SetAnyGearKey(true);
                    return KeyNext(Key::Restore, now);
                }
                return;
            }
            KeyMark();
            KeyPress(kKeyG, 0.3, now);
            logger::Info("SplitAimTest: key: G with the F2 switch off (before the fix)");
            return KeyNext(Key::OffUse, now);
        case Key::OffUse:
            if (dt < 2.5) return;
            KeyAfter("G, switch off");
            logger::Info("SplitAimTest: key: switch off: G {} (before the fix: nothing)",
                         splits > g_keySplits0 ? "split" : "did nothing");
            KeyCheck(splits == g_keySplits0 && uses == g_keyClicks0, "switch off: G left to the game (no split)");
            gs::SetAnyGearKey(true);
            return KeyNext(Key::Restore, now);
        case Key::Restore:
            if (dt < 0.2) return;
            if (g_keyTaps == 0) {
                ++g_keyTaps;
                KeyCheck(fixes::keybinds::TestSetBinding(kCmdGearUse, 0, 2, 0x16), "use gear bound to middle click again");
                g_keyT = now;
                return;
            }
            if (dt < 1.2) return;
            KeyCheck(gs::GearInputsPacked() == static_cast<unsigned>(VK_MBUTTON), "gear-use input read as middle click");
            KeyCheck(!gs::WheelLeftToGame(), "wheel switches gear (only the lock-on target switch on it)");
            g_scrollUpKey = fixes::keybinds::ContextInput(kCmdScrollUp, 0);
            KeyCheck(fixes::keybinds::TestSetBinding(kCmdScrollUp, 0, 2, 0x19), "the game's gear scroll bound to the wheel");
            return KeyNext(Key::Wheel, now);
        case Key::Wheel:
            if (dt < 1.2) return;
            if (g_keyTaps == 0) {
                ++g_keyTaps;
                KeyCheck(gs::WheelLeftToGame(), "wheel left to the game (its gear scroll is on it)");
                if (g_scrollUpKey > 0 && !KeyIsMouse(g_scrollUpKey))
                    fixes::keybinds::TestSetBinding(kCmdScrollUp, 0, 1, g_scrollUpKey);
                else
                    fixes::keybinds::TestSetBinding(kCmdScrollUp, 0, 1, VK_ADD);
                g_keyT = now;
                return;
            }
            KeyCheck(!gs::WheelLeftToGame(), "gear scroll back on its key: the wheel switches gear again");
            if (!gs::InstantSelected()) {
                KeyCheck(false, "Soul Splitter not selected for the middle-click round");
                return KeyNext(Key::Done, now);
            }
            return KeyNext(Key::Split2, now);
        case Key::Split2:
            if (dt < 0.1) return;
            if (g_keyTaps == 0) {
                if (!FreeForRT(dt)) return;
                ++g_keyTaps;
                g_keySolo = owner;
                KeyMark();
                KeyPress(VK_MBUTTON, 0.3, now);
                logger::Info("SplitAimTest: key: middle click (split)");
                g_keyT = now;
                return;
            }
            if (dt < 2.5) return;
            KeyAfter("middle click");
            KeyCheck(splits > g_keySplits0 && uses == g_keyClicks0 + 1, "middle click split");
            return KeyNext(Key::Rejoin2Wait, now);
        case Key::Rejoin2Wait:
            if (!FreeForRT(dt)) return;
            KeyMark();
            KeyPress(VK_MBUTTON, 0.3, now);
            logger::Info("SplitAimTest: key: middle click (rejoin)");
            return KeyNext(Key::Rejoin2, now);
        case Key::Rejoin2:
            if (dt < 2.5) return;
            KeyAfter("middle click");
            KeyCheck(splits == g_keySplits0 && uses == g_keyClicks0 + 1 && owner == g_keySolo, "middle click rejoined");
            return KeyNext(Key::Done, now);
    }
}

std::string Summary() {
    std::string pad = g_pad == Pad::Off ? "" : std::format("; pad round {} ok, {} failed", g_padOk, g_padFail);
    if (g_key != Key::Off) pad += std::format("; key round {} ok, {} failed", g_keyOk, g_keyFail);
    return std::format("{} check(s): {} ok, {} failed; aim key held back {}x, passed {}x; body switches while aiming {}; "
                       "carrying with the click to the game {}x{}",
                       g_checks, g_ok, g_failed, g_blocked, g_passed, g_bodySwitchesAiming, g_carryOk, pad);
}

void Finish() {
    if (g_pad != Pad::Off) PadSet(0, 0);
    if (g_key != Key::Off && g_key != Key::Done) {  // cut short: the gear key back on middle click, the switch on
        if (g_keyUpT >= 0) KeySend(g_keyHeld, true);
        fixes::keybinds::TestSetBinding(kCmdGearUse, 0, 2, 0x16);
        if (g_key == Key::Wheel) fixes::keybinds::TestSetBinding(kCmdScrollUp, 0, 1, g_scrollUpKey > 0 ? g_scrollUpKey : VK_ADD);
        gs::SetAnyGearKey(true);
    }
    const char* v = g_failed || g_padFail || g_keyFail ? "FAIL" : g_checks || g_padOk || g_keyOk ? "PASS" : "SKIP";
    logger::Info("SplitAimTest: RESULT {} {}", v, Summary());
    g_step = Step::Done;
}

void OnTick() {
    double now = timing::Seconds();
    switch (g_step) {
        case Step::WaitGameplay:
            if (g_pad != Pad::Off || g_key != Key::Off) {  // pad / key round: delay= counts gameplay outside menus and loads (menus don't restart it)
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
            g_keyT = now;
            g_step = Step::Run;
            logger::Info("SplitAimTest: running for {:.0f} s: aim with a gear, select Soul Splitter / split, switch "
                         "bodies, use the gear key, press the aim key while the aim camera is up",
                         g_timeout);
            return;
        case Step::Run: {
            if (now - g_start > g_timeout || g_checks >= kChecks ||
                ((g_pad != Pad::Off || g_key != Key::Off) && (g_pad == Pad::Off || g_pad == Pad::Done) &&
                 (g_key == Key::Off || g_key == Key::Done)))
                return Finish();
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
            if (g_key != Key::Off && (g_pad == Pad::Off || g_pad == Pad::Done)) {  // after the pad round
                if (g_key == Key::Solo && g_pad == Pad::Done && g_keyT < g_padT) g_keyT = now;
                KeyTick(now);
            }
            void* body = gs::Owner();
            if (!g_startBody) g_startBody = body;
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
    if (const char* s = std::strstr(buf, "key="); s && std::atoi(s + 4)) g_key = Key::Solo;
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("SplitAimTest: probe on (delay {:.0f} s, timeout {:.0f} s{}{})", g_delay, g_timeout,
                 g_pad != Pad::Off ? ", controller round" : "", g_key != Key::Off ? ", keyboard round" : "");
}
}  // namespace splitaimtest
