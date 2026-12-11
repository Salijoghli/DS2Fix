// Controller bindings (padbindslogic.h): one button per game action, conflicts, swaps, the ini, the old keys' conversion
// and the Soul Splitter gear button following Use gear.
#include <doctest/doctest.h>

#include <map>
#include <string>

#include "padbindslogic.h"

using namespace padbinds;
namespace pr = accessinput::padremap;

namespace {
Layout FromIni(const std::map<std::wstring, std::wstring>& ini, bool* bad = nullptr) {
    return Load([&](const wchar_t* key) -> const wchar_t* {
        auto it = ini.find(key);
        return it == ini.end() ? nullptr : it->second.c_str();
    }, bad);
}
}  // namespace

TEST_CASE("padbinds: the game's default layout, one action per button, Start / Back never used") {
    Layout l;
    CHECK(Valid(l));
    CHECK(l.IsDefault());
    CHECK(l.button[Jump] == pr::A);
    CHECK(l.button[Attack] == pr::X);
    CHECK(l.button[PowerAttack] == pr::Y);
    CHECK(l.button[Interact] == pr::B);
    CHECK(l.button[Evade] == pr::RB);
    CHECK(l.button[LockOn] == pr::LT);
    CHECK(l.button[Wrath] == pr::LB);
    CHECK(l.button[UseGear] == pr::RT);
    CHECK(l.button[GearUp] == pr::DUp);
    CHECK(l.button[GearLeft] == pr::DLeft);
    CHECK(l.button[GearRight] == pr::DRight);
    CHECK(l.button[Secondary] == pr::DDown);
    CHECK(l.button[Aim] == pr::RS);
    CHECK(l.button[Dust] == pr::LS);
    CHECK_FALSE(Assignable(pr::Start));
    CHECK_FALSE(Assignable(pr::Back));
    for (int b = 0; b < pr::kCount; ++b)
        if (Assignable(b)) CHECK(ActionOn(l, b) >= 0);  // 14 actions on the 14 buttons
}

TEST_CASE("padbinds: the game's slots and device ids (0x140237500 / 0x140752C84)") {
    // The default ids the game puts in each slot.
    const std::pair<int, int> slots[] = {{0x38, 4},    {0x3C, 5},    {0x40, 0x14}, {0x44, 0x16}, {0x48, 0x17},
                                         {0x4C, 0x15}, {0x50, 0x19}, {0x54, 0x18}, {0x58, 0x1B}, {0x5C, 0x1A},
                                         {0x68, 0x1E}, {0x6C, 0x20}, {0x70, 0x1F}, {0x74, 0x21}};
    for (auto [slot, id] : slots) {
        CAPTURE(slot);
        int found = 0;
        for (auto& i : kInfo)
            if (i.slot == slot) {
                ++found;
                CHECK(kGameId[i.def] == id);
            }
        CHECK(found == 1);
    }
    CHECK(kGameId[pr::Start] == 0x1C);
    CHECK(kGameId[pr::Back] == 0x1D);
}

TEST_CASE("padbinds: pressing a taken button asks, then swaps the two actions") {
    Layout l;
    int other = -1;
    CHECK(Check(l, Jump, pr::X, 0, &other) == Press::Taken);
    CHECK(other == Attack);
    CHECK(Check(l, Jump, pr::A, 0, &other) == Press::Same);
    CHECK(Assign(l, Jump, pr::X, 0));
    CHECK(l.button[Jump] == pr::X);
    CHECK(l.button[Attack] == pr::A);
    CHECK(Valid(l));
    // And back.
    CHECK(Assign(l, Attack, pr::X, 0));
    CHECK(l.IsDefault());
    // The same button is no change.
    CHECK(Assign(l, Jump, pr::A, 0));
    CHECK(l.IsDefault());
}

TEST_CASE("padbinds: Start, Back and DS2Fix's gear stepping buttons are refused") {
    Layout l;
    unsigned reserved = (1u << pr::DLeft) | (1u << pr::DRight);
    CHECK(Check(l, Jump, pr::Start, reserved) == Press::Reserved);
    CHECK(Check(l, Jump, pr::Back, reserved) == Press::Reserved);
    CHECK(Check(l, Jump, pr::DLeft, reserved) == Press::Reserved);
    CHECK_FALSE(Assign(l, Jump, pr::DRight, reserved));
    CHECK(l.IsDefault());
    CHECK(Shadowed(l, GearLeft, reserved));
    CHECK(Shadowed(l, GearRight, reserved));
    CHECK_FALSE(Shadowed(l, Jump, reserved));
    // Gear stepping moved to LB: Wrath on LB is shadowed, D-pad left is free for the game again.
    reserved = 1u << pr::LB;
    CHECK(Shadowed(l, Wrath, reserved));
    CHECK(Check(l, Jump, pr::DLeft, reserved) == Press::Taken);
}

TEST_CASE("padbinds: ini values load case-insensitively; missing keys keep the default; clashes fall back") {
    bool bad = true;
    Layout l = FromIni({{L"Jump", L"x"}, {L"Attack", L"A"}}, &bad);
    CHECK_FALSE(bad);
    CHECK(l.button[Jump] == pr::X);
    CHECK(l.button[Attack] == pr::A);
    CHECK(l.button[Dust] == pr::LS);
    l = FromIni({{L"Jump", L"X"}}, &bad);  // X twice (Attack keeps its default)
    CHECK(bad);
    CHECK(l.IsDefault());
    l = FromIni({{L"Jump", L"Start"}}, &bad);
    CHECK(bad);
    CHECK(l.IsDefault());
    l = FromIni({{L"Jump", L"Banana"}}, &bad);  // unknown: the default
    CHECK_FALSE(bad);
    CHECK(l.IsDefault());
    // Round trip through the names the ini is written with.
    Layout s;
    Assign(s, Aim, pr::LB, 0);
    Assign(s, UseGear, pr::Y, 0);
    std::map<std::wstring, std::wstring> ini;
    for (int a = 0; a < kActions; ++a) ini[kInfo[a].key] = pr::kNames[s.button[a]];
    CHECK(FromIni(ini) == s);
}

TEST_CASE("padbinds: the old per-button keys convert when they are a rearrangement, else not") {
    int t[pr::kCount];
    for (int& v : t) v = pr::kSame;
    Layout l;
    CHECK_FALSE(ConvertOld(t, l));  // all Same: nothing to convert
    // Old A = X, X = A: pressing A sent X (attack), X sent A (jump): jump is on X, attack on A.
    t[pr::A] = pr::X;
    t[pr::X] = pr::A;
    REQUIRE(ConvertOld(t, l));
    CHECK(l.button[Jump] == pr::X);
    CHECK(l.button[Attack] == pr::A);
    CHECK(l.button[Interact] == pr::B);
    // A three-way rotation of shoulder buttons.
    for (int& v : t) v = pr::kSame;
    t[pr::LB] = pr::RB;
    t[pr::RB] = pr::RT;
    t[pr::RT] = pr::LB;
    REQUIRE(ConvertOld(t, l));
    CHECK(l.button[Evade] == pr::LB);
    CHECK(l.button[UseGear] == pr::RB);
    CHECK(l.button[Wrath] == pr::RT);
    // Not convertible: None, AutoRun, two buttons sending one, a button sending Start / Back.
    for (int bad : {pr::kNone, pr::kAutoRun, static_cast<int>(pr::Y), static_cast<int>(pr::Start)}) {
        for (int& v : t) v = pr::kSame;
        t[pr::A] = bad;
        CAPTURE(bad);
        CHECK_FALSE(ConvertOld(t, l));
    }
    for (int& v : t) v = pr::kSame;
    t[pr::Back] = pr::A;  // Back sent A
    t[pr::A] = pr::Back;
    CHECK_FALSE(ConvertOld(t, l));
}

TEST_CASE("padbinds: the Soul Splitter gear button follows Use gear (gearscroll's pad filter)") {
    Layout l;
    CHECK(ButtonNow(l, UseGear, true) == pr::RT);
    CHECK(Assign(l, UseGear, pr::Y, 0));  // Use gear on Y, Power attack on RT
    CHECK(ButtonNow(l, UseGear, true) == pr::Y);
    CHECK(ButtonNow(l, UseGear, false) == pr::RT);  // menus / remapping off: the game's RT
    // The filter reads and hides that button on the raw pad.
    uint16_t buttons = static_cast<uint16_t>(pr::kBits[pr::Y] | pr::kBits[pr::A]);
    uint8_t lt = 0, rt = 200;
    int g = ButtonNow(l, UseGear, true);
    CHECK(Down(buttons, lt, rt, g));
    Clear(buttons, lt, rt, g);
    CHECK_FALSE(Down(buttons, lt, rt, g));
    CHECK(buttons == pr::kBits[pr::A]);  // only Y hidden
    CHECK(rt == 200);                    // RT (now Power attack) untouched
    // On RT: the trigger is the button.
    CHECK(Down(0, 0, 200, pr::RT));
    CHECK_FALSE(Down(0, 0, 20, pr::RT));
    Clear(buttons, lt, rt, pr::RT);
    CHECK(rt == 0);
    CHECK(Down(0, 100, 0, pr::LT));
}

TEST_CASE("padbinds: move guides show the icon of the button each action is on") {
    Layout l;
    const std::string jumpA = "<img src='img://ui_buttons_x360/ui_Button_Face_3' width='26'> jump";
    const std::string combo =
        "<img src=\"img://ui_buttons_x360/ui_button_face_0\"> + <img src=\"img://ui_buttons_x360/ui_Button_Face_3\">";
    CHECK(RemapIcons(jumpA, l) == jumpA);  // the defaults: nothing changes
    CHECK(Assign(l, Jump, pr::X, 0));       // Jump on X, Attack on A
    CHECK(RemapIcons(jumpA, l) == "<img src='img://ui_buttons_x360/ui_Button_Face_0' width='26'> jump");
    // One pass: X (attack) and A (jump) swap places, not back.
    CHECK(RemapIcons(combo, l) ==
          "<img src=\"img://ui_buttons_x360/ui_Button_Face_3\"> + <img src=\"img://ui_buttons_x360/ui_Button_Face_0\">");
    // The keyboard's package and other pictures are left alone; text without images too.
    const std::string pc = "<img src='img://ui_buttons_pc/ui_Button_Face_3'>";
    CHECK(RemapIcons(pc, l) == pc);
    CHECK(RemapIcons("press Jump", l) == "press Jump");
    CHECK(RemapIcons("<img src='img://ui_icons_small/ui_hudicon_splitter'>", l) ==
          "<img src='img://ui_icons_small/ui_hudicon_splitter'>");
    // Sticks' movement and Start keep their icons; a moved trigger follows.
    CHECK(Assign(l, UseGear, pr::LB, 0));  // Use gear on LB, Wrath on RT
    CHECK(RemapIcons("<img src='img://ui_buttons_steam/ui_Button_Shoulder_R2_text'>", l) ==
          "<img src='img://ui_buttons_steam/ui_Button_Shoulder_L1_text'>");
    CHECK(RemapIcons("<img src='img://ui_buttons_x360/ui_Button_LS'>", l) == "<img src='img://ui_buttons_x360/ui_Button_LS'>");
}
