#pragma once
// Controller bindings (fixes/padbinds.cpp, the Controller tab's action rows in menu/modpage.cpp): one controller button
// per game action, kept in the game's own pad input map. Decisions only, unit tested (tests/test_padbinds.cpp).
//
// The pad input map (vtable 0x1414419F8, the input owner 0x141FF71A0 +0x60) holds one XInput device button id per
// action slot (+0x38..+0x74, set by 0x140237500). Its controller state build (0x14023795C) asks the device whether the
// id in each slot is down and writes the action's byte of the state; the device's button query (0x140752C84) maps the
// ids to the pad: 4 / 5 the triggers, 0x14..0x17 A B X Y, 0x18 / 0x19 LB / RB, 0x1A / 0x1B the stick clicks,
// 0x1C Start, 0x1D Back, 0x1E..0x21 D-pad up, down, left, right. The slots +0x28..+0x34 are the sticks' axes,
// +0x60 / +0x64 Start / Back (menus), not remapped.
#include <cctype>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <string>

#include "accessinputlogic.h"

namespace padbinds {
namespace pr = accessinput::padremap;

enum Action : int {
    Jump, Attack, PowerAttack, Interact, Evade, LockOn, Wrath, UseGear, GearUp, GearLeft, GearRight, Secondary, Aim, Dust,
    kActions
};

struct ActionInfo {
    const wchar_t* key;    // [Controller] key
    const char* label;     // name when the game has none (the screen shows the game's own where it has one)
    const char* command;   // GameplayCommandId name (the game's move list names its rows "$MoveList.FOOT.<command>")
    int commandId;         // GameplayCommandId
    int slot;              // offset of the action's button id in the pad input map
    int def;               // the game's default button (pr::Button)
};
// The game's slots, from the state build: the state byte each slot fills is the one the keyboard map fills for that
// command (0x14016AFB8), e.g. slot +0x40 -> state +0x82 = GAMEPLAY_JUMP.
constexpr ActionInfo kInfo[kActions] = {
    {L"Jump", "Jump", "GAMEPLAY_JUMP", 0x04, 0x40, pr::A},
    {L"Attack", "Attack", "GAMEPLAY_PRIMARY_ATTACK", 0x12, 0x44, pr::X},
    {L"PowerAttack", "Power attack", "GAMEPLAY_POWERATTACK", 0x1B, 0x48, pr::Y},
    {L"Interact", "Interact", "GAMEPLAY_CONTEXT", 0x05, 0x4C, pr::B},
    {L"Evade", "Evade", "GAMEPLAY_BLOCK", 0x06, 0x50, pr::RB},
    {L"LockOn", "Lock on", "GAMEPLAY_FOCUS", 0x07, 0x38, pr::LT},
    {L"Wrath", "Wrath", "GAMEPLAY_WRATH_DISPLAY", 0x09, 0x54, pr::LB},
    {L"UseGear", "Use gear", "GAMEPLAY_GEAR_DISPLAY", 0x13, 0x3C, pr::RT},
    {L"GearUp", "Gear up", "GAMEPLAY_GEAR_UP", 0x15, 0x68, pr::DUp},
    {L"GearLeft", "Gear left", "GAMEPLAY_GEAR_LEFT", 0x14, 0x6C, pr::DLeft},
    {L"GearRight", "Gear right", "GAMEPLAY_GEAR_RIGHT", 0x16, 0x74, pr::DRight},
    {L"SecondaryWeapon", "Secondary weapon", "GAMEPLAY_SECONDARY_SWITCH", 0x0E, 0x70, pr::DDown},
    {L"Aim", "Aim", "GAMEPLAY_AIMMODE", 0x17, 0x58, pr::RS},
    {L"Dust", "Dust", "GAMEPLAY_WATCHER", 0x0F, 0x5C, pr::LS},
};

// The XInput device's button id of each pr::Button.
constexpr int kGameId[pr::kCount] = {0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 4, 5, 0x1A, 0x1B, 0x1D, 0x1C, 0x1E, 0x1F, 0x20, 0x21};

// Start and Back stay the menus' buttons: never given to an action.
constexpr bool Assignable(int b) { return b >= 0 && b < pr::kCount && b != pr::Start && b != pr::Back; }

struct Layout {
    int button[kActions];
    Layout() {
        for (int a = 0; a < kActions; ++a) button[a] = kInfo[a].def;
    }
    bool operator==(const Layout& o) const {
        for (int a = 0; a < kActions; ++a)
            if (button[a] != o.button[a]) return false;
        return true;
    }
    bool IsDefault() const { return *this == Layout(); }
};

// The action on button b, -1 if none.
inline int ActionOn(const Layout& l, int b) {
    for (int a = 0; a < kActions; ++a)
        if (l.button[a] == b) return a;
    return -1;
}

// Every action on its own assignable button (the 14 actions take the 14 buttons other than Start and Back).
inline bool Valid(const Layout& l) {
    unsigned seen = 0;
    for (int a = 0; a < kActions; ++a) {
        int b = l.button[a];
        if (!Assignable(b) || (seen & (1u << b))) return false;
        seen |= 1u << b;
    }
    return true;
}

// Pressing button b for action a on the screen.
enum class Press {
    Same,      // a is already on b: nothing changes
    Taken,     // another action has b: the screen asks first; Assign swaps
    Reserved,  // b is DS2Fix's gear stepping (or Start / Back): refused
};
// reserved: bit pr::Button set = DS2Fix takes that button in gameplay (gear stepping, gearscroll). other: the action on b.
inline Press Check(const Layout& l, int a, int b, unsigned reserved, int* other = nullptr) {
    if (other) *other = -1;
    if (a < 0 || a >= kActions || !Assignable(b) || (reserved & (1u << b))) return Press::Reserved;
    if (l.button[a] == b) return Press::Same;
    if (other) *other = ActionOn(l, b);
    return Press::Taken;
}

// Puts action a on button b; the action that had b gets a's old button (a swap). False if refused.
inline bool Assign(Layout& l, int a, int b, unsigned reserved) {
    int other = -1;
    Press p = Check(l, a, b, reserved, &other);
    if (p == Press::Reserved) return false;
    if (p == Press::Same) return true;
    if (other >= 0) l.button[other] = l.button[a];
    l.button[a] = b;
    return true;
}

// An action whose button DS2Fix takes in gameplay (gear stepping): the game never sees it; the screen says so and
// doesn't let it be changed there.
inline bool Shadowed(const Layout& l, int a, unsigned reserved) {
    return a >= 0 && a < kActions && (reserved & (1u << l.button[a])) != 0;
}

// The button whose name an ini value is (pr::kNames, case-insensitive), -1 if none.
inline int ButtonOf(const wchar_t* v) {
    if (!v) return -1;
    for (int b = 0; b < pr::kCount; ++b)
        if (_wcsicmp(v, pr::kNames[b]) == 0) return b;
    return -1;
}

// From the ini: get(key) returns the value text (empty / nullptr when missing). Missing or unknown values keep the
// default; a layout that isn't one button per action (two actions on one button, Start / Back) is the default, and
// `bad` says so.
template <class Get>
Layout Load(Get get, bool* bad = nullptr) {
    Layout l;
    for (int a = 0; a < kActions; ++a) {
        int b = ButtonOf(get(kInfo[a].key));
        if (b >= 0) l.button[a] = b;
    }
    if (bad) *bad = !Valid(l);
    return Valid(l) ? l : Layout();
}

// Before 0.8 [Controller] had one key per button (pr::kNames) naming what the game gets for it (raw remapping, never
// switched on: it was "being designed"). Converted once when it is a rearrangement of the action buttons (every
// button sends another one, no None / AutoRun, Start / Back untouched): the action on button d then sits on the
// button p that sent d. Anything else (None, AutoRun, two buttons sending one, Start / Back) is ignored. target[p]:
// padremap::Parse of button p's old value (kSame = itself). False: nothing to convert (all Same) or not convertible.
inline bool ConvertOld(const int (&target)[pr::kCount], Layout& out) {
    int sends[pr::kCount];
    bool any = false;
    for (int p = 0; p < pr::kCount; ++p) {
        int t = target[p] == pr::kSame ? p : target[p];
        if (t < 0) return false;  // None, AutoRun
        if (t != p) any = true;
        if ((p == pr::Start || p == pr::Back) ? t != p : !Assignable(t)) return false;
        sends[p] = t;
    }
    if (!any) return false;
    Layout l;
    for (int a = 0; a < kActions; ++a) {
        int d = kInfo[a].def, from = -1;
        for (int p = 0; p < pr::kCount; ++p)
            if (sends[p] == d) {
                if (from >= 0) return false;  // two buttons send it
                from = p;
            }
        if (from < 0) return false;
        l.button[a] = from;
    }
    if (!Valid(l)) return false;
    out = l;
    return true;
}

// ---- the raw pad (XINPUT_GAMEPAD fields), for DS2Fix's own readers of a game action's button (the Soul Splitter
// filter follows the button Use gear is on).
inline bool Down(uint16_t buttons, uint8_t lt, uint8_t rt, int b) {
    if (b == pr::LT) return lt > pr::kTriggerDown;
    if (b == pr::RT) return rt > pr::kTriggerDown;
    return b >= 0 && b < pr::kCount && (buttons & pr::kBits[b]) != 0;
}
inline void Clear(uint16_t& buttons, uint8_t& lt, uint8_t& rt, int b) {
    if (b == pr::LT) lt = 0;
    else if (b == pr::RT) rt = 0;
    else if (b >= 0 && b < pr::kCount) buttons = static_cast<uint16_t>(buttons & ~pr::kBits[b]);
}

// ---- the game's move guides and prompts: its text button replacement (scripts.obsp TextReplacementList,
// PlatformButtonTextReplacementItem: Btn_Jump -> ui_Button_Face_3, Btn_Attack -> ui_button_face_0, ...) gives every
// controller token a fixed icon of the pad package in use, whatever the pad map says. RemapIcons rewrites the icons in
// such text (img src of a pad package: ui_buttons_x360 / _xbox / _steam / _ps3; never _pc) so each shows the button
// the action it stands for is on now: the icon of default button d becomes the icon of the button the action that
// has d by default is on. One pass, so swapped icons don't swap back; matching ignores case (the game writes
// ui_button_face_0 for Attack).
inline int IconButton(const char* s, size_t n) {  // the pr::Button whose kIcons name s[0..n) is, -1 if none
    for (int b = 0; b < pr::kCount; ++b) {
        size_t m = std::strlen(pr::kIcons[b]);
        if (m != n) continue;
        bool same = true;
        for (size_t i = 0; i < n && same; ++i)
            same = std::tolower(static_cast<unsigned char>(s[i])) == std::tolower(static_cast<unsigned char>(pr::kIcons[b][i]));
        if (same) return b;
    }
    return -1;
}
inline std::string RemapIcons(const std::string& html, const Layout& l) {
    int to[pr::kCount];
    for (int b = 0; b < pr::kCount; ++b) to[b] = b;
    for (int a = 0; a < kActions; ++a) to[kInfo[a].def] = l.button[a];
    std::string out;
    size_t i = 0;
    while (i < html.size()) {
        size_t p = html.find("ui_buttons_", i);
        if (p == std::string::npos) break;
        size_t slash = html.find('/', p);
        size_t end = slash == std::string::npos ? std::string::npos : html.find_first_of("'\"", slash);
        if (end == std::string::npos) break;
        std::string pkg = html.substr(p, slash - p);
        for (char& c : pkg) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        int b = pkg == "ui_buttons_pc" ? -1 : IconButton(html.c_str() + slash + 1, end - slash - 1);
        out.append(html, i, slash + 1 - i);
        if (b >= 0 && to[b] != b) out += pr::kIcons[to[b]];
        else out.append(html, slash + 1, end - slash - 1);
        i = end;
    }
    out.append(html, i, std::string::npos);
    return out;
}

// The button of action a that applies now: the layout's while it is in the game's map (remapping on, outside the
// menus), else the game's default.
inline int ButtonNow(const Layout& l, int a, bool applied) {
    if (a < 0 || a >= kActions) return -1;
    return applied ? l.button[a] : kInfo[a].def;
}
}  // namespace padbinds
