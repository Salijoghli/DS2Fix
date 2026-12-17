// Controller items probe: lock-on toggle, gear stepping buttons, controller remapping (see padbindstest.h).
#include "padbindstest.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <string>

#include "config.h"
#include "fixes/accessinput.h"
#include "fixes/camera.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/padbinds.h"
#include "input.h"
#include "log.h"
#include "probedelay.h"
#include "timing.h"

namespace padbindstest {
namespace {
namespace pb = ::padbinds;
namespace pr = accessinput::padremap;
namespace gs = fixes::gearscroll;

constexpr double kPress = 0.15;     // a button tap is held this long (the game reads the pad once a frame)
constexpr double kJumpRise = 40;    // units Death's height must rise for a jump
constexpr double kJumpWatch = 0.8;  // s after the press

enum class Part { Wake, Lock, Gear, Hold, Remap, Restore, Done };
Part g_part = Part::Wake;
int g_step = 0;
double g_delay = 3, g_timeout = 900, g_first = -1, g_last = 0, g_stepAt = 0, g_start = -1;
bool g_running = false;
int g_ok = 0, g_failed = 0, g_partsRun = 0;
std::string g_failures, g_skips;

// The pad as the probe holds it now.
WORD g_buttons = 0;
BYTE g_lt = 0;
SHORT g_rx = 0;
double g_releaseAt = -1;

void PadSet(WORD buttons, BYTE lt = 0, SHORT rx = 0) {
    g_buttons = buttons, g_lt = lt, g_rx = rx;
    XINPUT_GAMEPAD g{};
    g.wButtons = buttons;
    g.bLeftTrigger = lt;
    g.sThumbRX = rx;
    input::SetFakePad(&g);
}
void Tap(int button, double now, double hold = kPress) {
    if (button == pr::LT) PadSet(0, 255);
    else PadSet(pr::kBits[button]);
    g_releaseAt = now + hold;
}

void Check(const char* part, bool ok, const std::string& what) {
    ++(ok ? g_ok : g_failed);
    if (!ok && g_failures.size() < 600) g_failures += (g_failures.empty() ? "" : "; ") + std::string(part) + ": " + what;
    logger::Info("PadBindsTest: {}: {} {}", part, what, ok ? "ok" : "FAILED");
}
void Skip(const char* part, const std::string& why) {
    g_skips += (g_skips.empty() ? "" : "; ") + std::string(part) + " " + why;
    logger::Info("PadBindsTest: {}: SKIP ({})", part, why);
}

float Height() {
    std::string world;
    float p[3] = {};
    return fixes::devtools::Where(world, p) ? p[2] : 0.0f;
}
int GearSig() { return gs::ActiveRadialSlot() * 2 + (gs::InstantSelected() ? 1 : 0); }

// [Controller] / [Gear] as DS2Fix.ini had them before (put back at the end, byte for byte through the same setters).
struct Saved {
    const wchar_t* section;
    const wchar_t* key;
    std::wstring value;
};
Saved g_saved[pb::kActions + 3];
int g_savedN = 0;
int g_jumpSlot0 = -1;
void SaveIni() {
    g_savedN = 0;
    for (auto& i : pb::kInfo) g_saved[g_savedN++] = {L"Controller", i.key, config::GetString(L"Controller", i.key)};
    g_saved[g_savedN++] = {L"Gear", L"ControllerNext", config::GetString(L"Gear", L"ControllerNext")};
    g_saved[g_savedN++] = {L"Gear", L"ControllerPrev", config::GetString(L"Gear", L"ControllerPrev")};
    g_saved[g_savedN++] = {L"Gear", L"ControllerHold", config::GetString(L"Gear", L"ControllerHold")};
}
void RestoreIni() {
    for (int i = 0; i < g_savedN; ++i) {
        const Saved& s = g_saved[i];
        if (config::GetString(s.section, s.key) == s.value) continue;
        if (s.value.empty()) config::RemoveKey(s.section, s.key);
        else config::SetString(s.section, s.key, s.value);
    }
    config::ClearOverride(L"Controller", L"Remap");
    config::ClearOverride(L"Controls", L"LockOnToggle");
    fixes::padbinds::Reload();
    gs::Reload();
    fixes::accessinput::Reload();
}

void Finish(const char* verdict, const std::string& why) {
    if (g_part == Part::Done) return;
    PadSet(0);
    g_part = Part::Done;
    logger::Info("PadBindsTest: RESULT {} {}", verdict, why);
}
void Next(Part p, double now) {
    g_part = p;
    g_step = 0;
    g_stepAt = now;
}

// ---- lock-on: 0 hold LT, 1 held (focus?), 2 released (focus gone?), 3 toggle on + tap, 4 after (focus kept?),
//      5 second tap, 6 after (focus gone?)
bool g_lockBase = false;
int g_focusSeen = 0, g_focusSamples = 0;
void LockTick(double now) {
    double t = now - g_stepAt;
    bool focus = fixes::camera::FocusCameraActive();
    auto step = [&](int s) {
        g_step = s;
        g_stepAt = now;
        g_focusSeen = g_focusSamples = 0;
    };
    switch (g_step) {
        case 0:
            ++g_partsRun;
            PadSet(0, 255);  // LT held (toggle off: the game's own hold)
            step(1);
            return;
        case 1:
            if (t >= 0.6) ++g_focusSamples, g_focusSeen += focus ? 1 : 0;
            if (t < 1.2) return;
            PadSet(0);
            if (!g_focusSeen) {
                Skip("lockon", "LT held gives no focus camera here");
                return Next(Part::Gear, now);
            }
            g_lockBase = true;
            step(2);
            return;
        case 2:
            if (t < 1.0) return;
            Check("lockon", !focus, "toggle off: letting go of LT ends the lock-on");
            config::SetOverride(L"Controls", L"LockOnToggle", L"1");
            fixes::accessinput::Reload();
            step(3);
            return;
        case 3:
            if (t < 0.3) return;
            Tap(pr::LT, now);
            step(4);
            return;
        case 4:  // 1 s after the release: still locked on
            if (t < kPress + 1.0) {
                if (t >= kPress + 0.4) ++g_focusSamples, g_focusSeen += focus ? 1 : 0;
                return;
            }
            Check("lockon", g_focusSeen == g_focusSamples && g_focusSamples > 0,
                  std::format("toggle on: one tap of LT keeps the lock-on after the release ({} of {} samples)",
                              g_focusSeen, g_focusSamples));
            Tap(pr::LT, now);
            step(5);
            return;
        case 5:
            if (t < kPress + 1.0) return;
            Check("lockon", !focus, "toggle on: the next tap of LT ends the lock-on");
            config::ClearOverride(L"Controls", L"LockOnToggle");
            fixes::accessinput::Reload();
            return Next(Part::Gear, now);
    }
}

// ---- gear: 0 gear buttons off + D-pad right (the game's), 1 reached the game? then on + D-pad right, 2 stepped? then next
//      gear put on D-pad down, 3 press, 4 stepped? then off: the game's buttons back
int g_sig0 = 0;
bool g_potionSeen = false;  // the game's D-pad right action (the wrath potion) was down since the last tap
void GearTick(double now) {
    double t = now - g_stepAt;
    auto step = [&](int s) {
        g_step = s;
        g_stepAt = now;
    };
    switch (g_step) {
        case 0:
            ++g_partsRun;
            fixes::padbinds::SetGear(pb::GearMode::Off);
            g_sig0 = GearSig();
            g_potionSeen = false;
            Tap(pr::DRight, now);
            step(1);
            return;
        case 1:
            if (t < 1.0) return;
            Check("gear", fixes::padbinds::GearModeNow() == pb::GearMode::Off && g_potionSeen && GearSig() == g_sig0,
                  std::format("gear buttons off: D-pad right reaches the game as its potion button ({}), no gear step",
                              g_potionSeen ? "seen" : "not seen"));
            fixes::padbinds::SetGear(pb::GearMode::Buttons);
            Check("gear", fixes::padbinds::GearButtons() == pb::kDPadGear, "gear buttons on: D-pad right / left");
            g_sig0 = GearSig();
            g_potionSeen = false;
            Tap(pr::DRight, now);
            step(2);
            return;
        case 2: {
            if (t < 1.0) return;
            int sig = GearSig();
            Check("gear", !g_potionSeen, "gear buttons on: D-pad right is hidden from the game");
            if (sig == g_sig0) {
                Skip("gear", std::format("D-pad right stepped no gear (radial slot {}, Soul Splitter {}): fewer than two "
                                         "gear?", gs::ActiveRadialSlot(), gs::InstantSelected() ? 1 : 0));
                return Next(Part::Remap, now);
            }
            logger::Info("PadBindsTest: gear: D-pad right stepped the gear (radial slot {} -> {}, Soul Splitter {} -> {})",
                         g_sig0 / 2, sig / 2, g_sig0 & 1, sig & 1);
            int row = -1;
            for (int a = 0; a < pb::kActions; ++a)
                if (fixes::padbinds::GearStep(a) == 1) row = a;
            bool ok = row >= 0 && fixes::padbinds::Assign(row, pr::DDown);
            auto g = fixes::padbinds::GearButtons();
            Check("gear", ok && g.next == pr::DDown,
                  std::format("\"DS2Fix: next gear\" row (action {}) put on D-pad down: next gear button {}", row,
                              g.next >= 0 ? pr::kLabels[g.next] : "none"));
            if (!ok) return Next(Part::Remap, now);
            g_sig0 = GearSig();
            step(3);
            return;
        }
        case 3:
            if (t < 0.3) return;
            Tap(pr::DDown, now);
            step(4);
            return;
        case 4: {
            if (t < 1.0) return;
            int sig = GearSig();
            Check("gear", sig != g_sig0, std::format("D-pad down steps the gear now (radial slot {} -> {}, Soul Splitter "
                                                     "{} -> {})", g_sig0 / 2, sig / 2, g_sig0 & 1, sig & 1));
            fixes::padbinds::SetGear(pb::GearMode::Off);
            Check("gear", fixes::padbinds::GearModeNow() == pb::GearMode::Off && fixes::padbinds::Current().IsDefault(),
                  "gear buttons off again: every action back on the game's button");
            return Next(Part::Hold, now);
        }
    }
}

// ---- hold: gear with the Wrath button (LB) held: each case is a row of pad states; what the game got (the potions' and
//      the Wrath button's state bytes) and whether the gear changed are compared at its end
struct HoldPhase {
    WORD buttons;
    double s;
};
struct HoldCase {
    const char* name;
    HoldPhase phase[5];  // until s = 0
    int step;            // net gear steps
    bool potion;         // the game must see a potion button
    bool wrath;          // the game must see the Wrath button
};
constexpr WORD kLB = XINPUT_GAMEPAD_LEFT_SHOULDER, kR = XINPUT_GAMEPAD_DPAD_RIGHT, kL = XINPUT_GAMEPAD_DPAD_LEFT;
constexpr HoldCase kHold[] = {
    {"LB held, D-pad right", {{kLB, 0.2}, {kLB | kR, 0.15}, {kLB, 0.2}}, 1, false, true},
    {"LB held, D-pad left", {{kLB, 0.2}, {kLB | kL, 0.15}, {kLB, 0.2}}, -1, false, true},
    {"D-pad right alone", {{kR, 0.15}}, 0, true, false},
    {"D-pad left alone", {{kL, 0.15}}, 0, true, false},
    {"LB let go before D-pad right", {{kLB, 0.2}, {kLB | kR, 0.1}, {kR, 0.3}}, 1, false, true},
    {"LB and D-pad left pressed together", {{kLB | kL, 0.15}}, -1, false, true},
    {"D-pad right down before LB", {{kR, 0.1}, {kLB | kR, 0.2}, {kLB, 0.1}}, 0, true, true},
    {"LB alone", {{kLB, 0.4}}, 0, false, true},
};
size_t g_case = 0;
int g_phase = 0;
bool g_wrathSeen = false;
int g_sigStart = 0;
void HoldTick(double now) {
    double t = now - g_stepAt;
    if (g_step == 0) {
        fixes::padbinds::SetGear(pb::GearMode::Hold);
        Check("hold", fixes::padbinds::GearModeNow() == pb::GearMode::Hold && !fixes::padbinds::GearButtons().On() &&
                          fixes::padbinds::Current().IsDefault(), "LB + D-pad chosen: no button moved");
        g_case = 0, g_phase = -1, g_step = 1, g_stepAt = now;
        g_sigStart = GearSig();
        return;
    }
    if (g_step == 1) {  // a case starts after a rest
        if (t < 0.4) return;
        g_sig0 = GearSig();
        g_potionSeen = g_wrathSeen = false;
        g_phase = 0, g_step = 2, g_stepAt = now;
        PadSet(kHold[g_case].phase[0].buttons);
        return;
    }
    const HoldCase& c = kHold[g_case];
    if (g_step == 2) {
        if (t < c.phase[g_phase].s) return;
        ++g_phase, g_stepAt = now;
        const bool more = g_phase < 5 && c.phase[g_phase].s > 0;
        PadSet(more ? c.phase[g_phase].buttons : 0);
        if (!more) g_step = 3;
        return;
    }
    if (t < 0.6) return;
    const int sig = GearSig();
    const bool stepped = sig != g_sig0;
    Check("hold", stepped == (c.step != 0) && g_potionSeen == c.potion && g_wrathSeen == c.wrath,
          std::format("{}: gear {} (radial slot {} -> {}, Soul Splitter {} -> {}), potion button {} by the game, Wrath {}",
                      c.name, stepped ? "stepped" : "stayed", g_sig0 / 2, sig / 2, g_sig0 & 1, sig & 1,
                      g_potionSeen ? "seen" : "not seen", g_wrathSeen ? "seen" : "not seen"));
    g_step = 1, g_stepAt = now;
    if (++g_case < std::size(kHold)) return;
    // (with Soul Splitter selected the gear under it may be another one than at the start)
    Check("hold", sig == g_sigStart || (sig & 1 && g_sigStart & 1), "as many steps forward as back: the first gear again");
    fixes::padbinds::SetGear(pb::GearMode::Off);
    Next(Part::Remap, now);
}

// ---- remap: 0 A (baseline jump), 1 watch, 2 remap on + Jump on Y, 3 Y, 4 watch
float g_z0 = 0, g_zMax = 0;
void RemapTick(double now) {
    double t = now - g_stepAt;
    auto step = [&](int s) {
        g_step = s;
        g_stepAt = now;
    };
    switch (g_step) {
        case 0:
            if (t < 1.0) return;  // let Death settle after the gear steps
            ++g_partsRun;
            g_z0 = g_zMax = Height();
            Tap(pr::A, now);
            step(1);
            return;
        case 1:
            g_zMax = std::max(g_zMax, Height());
            if (t < kJumpWatch) return;
            if (g_zMax - g_z0 < kJumpRise) {
                Skip("remap", std::format("A gave no jump here (height +{:.0f})", g_zMax - g_z0));
                return Next(Part::Restore, now);
            }
            logger::Info("PadBindsTest: remap: baseline: A jumps (height +{:.0f})", g_zMax - g_z0);
            step(2);
            return;
        case 2: {
            if (t < 1.5) return;  // landed
            config::SetOverride(L"Controller", L"Remap", L"1");
            fixes::padbinds::Reload();
            fixes::accessinput::Reload();
            bool ok = fixes::padbinds::Assign(pb::Jump, pr::Y);
            Check("remap", ok, "remapping on, Jump put on Y (Controller tab path)");
            if (!ok) return Next(Part::Restore, now);
            step(3);
            return;
        }
        case 3: {
            if (t < 0.5) return;  // the layout goes into the game's map on its next update
            int jump = fixes::padbinds::SlotNow(pb::Jump), power = fixes::padbinds::SlotNow(pb::PowerAttack);
            Check("remap", jump == pb::kGameId[pr::Y] && power == pb::kGameId[pr::A],
                  std::format("the game's pad map: jump slot {:#x} (Y = {:#x}), power attack slot {:#x} (A = {:#x})", jump,
                              pb::kGameId[pr::Y], power, pb::kGameId[pr::A]));
            g_z0 = g_zMax = Height();
            Tap(pr::Y, now);
            step(4);
            return;
        }
        case 4:
            g_zMax = std::max(g_zMax, Height());
            if (t < kJumpWatch) return;
            Check("remap", g_zMax - g_z0 >= kJumpRise, std::format("Y makes Death jump (height +{:.0f})", g_zMax - g_z0));
            return Next(Part::Restore, now);
    }
}

void OnTick() {
    if (g_part == Part::Done) return;
    double now = timing::Seconds();
    if (g_start < 0) g_start = now;
    g_last = now;
    if (g_running && (fixes::padbinds::PotionDown() || fixes::padbinds::PotionDown(true))) g_potionSeen = true;
    if (g_running && fixes::padbinds::WrathDown()) g_wrathSeen = true;
    if (g_releaseAt >= 0 && now >= g_releaseAt) {
        PadSet(0);
        g_releaseAt = -1;
    }
    if (!g_running) {
        if (now - g_start > g_delay + g_timeout) return Finish("SKIP", "no gameplay in time");
        bool play = !fixes::framelimiter::Loading() && fixes::gamestate::InGameplay();
        if (g_first < 0) {  // delay= counts wall time from the first gameplay frame (as shoptest / renametest)
            if (!play) return;
            g_first = now;
        }
        if (now - g_first < g_delay || !play) return;
        g_running = true;
        SaveIni();
        g_jumpSlot0 = fixes::padbinds::SlotNow(pb::Jump);
        logger::Info("PadBindsTest: start (jump slot {:#x}, gear next {}, remapping {})", g_jumpSlot0,
                     fixes::padbinds::GearButtons().next >= 0 ? pr::kLabels[fixes::padbinds::GearButtons().next] : "none",
                     fixes::padbinds::On() ? "on" : "off");
        Next(Part::Wake, now);
    }
    if (g_releaseAt >= 0) return;  // a press is held
    if (g_part != Part::Restore && (fixes::framelimiter::Loading() || !fixes::gamestate::InGameplay())) {
        if (now - g_stepAt > 20) {
            Check("probe", false, std::format("left gameplay for 20 s ({})", fixes::gamestate::Reason()));
            Next(Part::Restore, now);
        }
        return;
    }
    double t = now - g_stepAt;
    switch (g_part) {
        case Part::Wake:
            if (g_step == 0) {
                PadSet(0, 0, 20000);  // a stick the game sees (the D-pad can be DS2Fix's in gameplay)
                g_releaseAt = now + 0.25;
                g_step = 1;
                return;
            }
            if (t < 1.0) return;
            if (!input::PadUsedLast()) {
                RestoreIni();
                return Finish("SKIP", "the game didn't take the virtual pad (DS2Fix_padtest at launch?)");
            }
            return Next(Part::Lock, now);
        case Part::Lock:
            return LockTick(now);
        case Part::Gear:
            return GearTick(now);
        case Part::Hold:
            return HoldTick(now);
        case Part::Remap:
            return RemapTick(now);
        case Part::Restore: {
            if (g_step == 0) {
                RestoreIni();
                g_step = 1;
                g_stepAt = now;
                return;
            }
            if (t < 0.5) return;
            int jump = fixes::padbinds::SlotNow(pb::Jump);
            if (g_partsRun) Check("restore", jump == g_jumpSlot0,
                                  std::format("[Controller] / [Gear] as before: jump slot {:#x} (before {:#x})", jump,
                                              g_jumpSlot0));
            if (!g_partsRun) return Finish("SKIP", g_skips);
            if (g_failed) return Finish("FAIL", g_failures);
            return Finish("PASS", std::format("{} checks: lock-on toggle, gear buttons off / on / moved, LB + D-pad, Jump remapped{}", g_ok,
                                              g_skips.empty() ? "" : "; skipped: " + g_skips));
        }
        case Part::Done:
            return;
    }
}

double Option(const char* buf, const char* key, double lo, double hi, double def) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double n = std::atof(s + std::strlen(key));
    return n >= lo && n <= hi ? n : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_padbindstest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (!probedelay::Read("PadBindsTest", buf, g_delay)) return;
    g_timeout = Option(buf, "timeout=", 30, 3600, 900);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("PadBindsTest: probe on: delay {:.0f} s after the first gameplay, timeout {:.0f} s", g_delay, g_timeout);
}
}  // namespace padbindstest
