#pragma once
// Which input device the player uses and how DS2Fix names its buttons (photo mode's button prompts). Pure, so it is
// unit tested (tests/test_padglyphs.cpp) without a game.
//
// The game reads pads only through XInput, which doesn't say what pad it is: a PlayStation pad reaches it through
// Steam Input (or DS4Windows) as an XInput pad. Its HID device stays in the Raw Input device list with Sony's vendor id,
// so a game pad (HID usage page 1, usage 4 joystick / 5 game pad) from Sony there means PlayStation button names.

#include <windows.h>
#include <xinput.h>

#include <cstdlib>

namespace padglyphs {

enum class Device { Keyboard, Xbox, PlayStation };

constexpr DWORD kSonyVid = 0x054C;

inline bool IsPlayStationPad(DWORD vendorId, USHORT usagePage, USHORT usage) {
    return vendorId == kSonyVid && usagePage == 0x01 && (usage == 0x04 || usage == 0x05);
}

// The pad is being used: a button, a stick out of its dead zone or a trigger pulled (a resting pad's small stick
// drift doesn't count).
inline bool PadActive(const XINPUT_GAMEPAD& g) {
    constexpr int kStick = 12000, kTrigger = 40;
    return g.wButtons != 0 || std::abs(g.sThumbLX) > kStick || std::abs(g.sThumbLY) > kStick ||
           std::abs(g.sThumbRX) > kStick || std::abs(g.sThumbRY) > kStick || g.bLeftTrigger > kTrigger ||
           g.bRightTrigger > kTrigger;
}

// Mouse movement (raw counts, summed) that counts as the player turning to the mouse; less is a bump of the desk.
constexpr long kMouseSwitch = 40;

enum class Button { A, B, X, Y, LB, RB, LT, RT, LS, RS, Back, Start, LStick, RStick, DPadUp, DPadDown, DPadLeft, DPadRight, DPadUpDown };

// The face buttons are drawn as shapes / coloured letters; every other button as a short name in a key cap.
inline bool IsFace(Button b) { return b == Button::A || b == Button::B || b == Button::X || b == Button::Y; }
inline bool IsDPad(Button b) { return b >= Button::DPadUp && b <= Button::DPadUpDown; }

// Name of a button on the given pad ("LB" / "L1"); for face buttons the Xbox letter or the PlayStation shape name.
inline const char* Name(Button b, Device d) {
    const bool ps = d == Device::PlayStation;
    switch (b) {
        case Button::A: return ps ? "Cross" : "A";
        case Button::B: return ps ? "Circle" : "B";
        case Button::X: return ps ? "Square" : "X";
        case Button::Y: return ps ? "Triangle" : "Y";
        case Button::LB: return ps ? "L1" : "LB";
        case Button::RB: return ps ? "R1" : "RB";
        case Button::LT: return ps ? "L2" : "LT";
        case Button::RT: return ps ? "R2" : "RT";
        case Button::LS: return ps ? "L3" : "LS";
        case Button::RS: return ps ? "R3" : "RS";
        case Button::Back: return ps ? "Share" : "View";
        case Button::Start: return ps ? "Options" : "Menu";
        case Button::LStick: return "L";
        case Button::RStick: return "R";
        default: return "";
    }
}

}  // namespace padglyphs
