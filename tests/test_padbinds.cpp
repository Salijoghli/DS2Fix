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
    CHECK(Check(l, Jump, pr::X, &other) == Press::Taken);
    CHECK(other == Attack);
    CHECK(Check(l, Jump, pr::A, &other) == Press::Same);
    CHECK(Assign(l, Jump, pr::X));
    CHECK(l.button[Jump] == pr::X);
    CHECK(l.button[Attack] == pr::A);
    CHECK(Valid(l));
    // And back.
    CHECK(Assign(l, Attack, pr::X));
    CHECK(l.IsDefault());
    // The same button is no change.
    CHECK(Assign(l, Jump, pr::A));
    CHECK(l.IsDefault());
}

TEST_CASE("padbinds: Start and Back are refused") {
    Layout l;
    Gear g = kDPadGear;
    CHECK(Check(l, g, Jump, pr::Start) == Press::Menu);
    CHECK(Check(l, g, Jump, pr::Back) == Press::Menu);
    CHECK(Check(l, g, GearRight, pr::Start) == Press::Menu);  // a gear stepping row too
    CHECK_FALSE(Assign(l, g, GearRight, pr::Back));
    CHECK(l.IsDefault());
    CHECK(g == kDPadGear);
}

TEST_CASE("padbinds: the gear stepping rows are the actions under the gear buttons") {
    Layout l;
    Gear g = kDPadGear;
    CHECK(StepOf(l, g, GearRight) == 1);
    CHECK(StepOf(l, g, GearLeft) == -1);
    CHECK(StepOf(l, g, Jump) == 0);
    CHECK(StepOf(l, g, Secondary) == 0);
    // Gear stepping on LB (a hand-edited [Gear]): Wrath is under it.
    g.next = pr::LB;
    CHECK(StepOf(l, g, Wrath) == 1);
    CHECK(StepOf(l, g, GearRight) == 0);
    // None: no row.
    CHECK(StepOf(l, kNoGear, GearRight) == 0);
}

TEST_CASE("padbinds: next gear onto a game action's button swaps it to the old D-pad button") {
    Layout l;
    Gear g = kDPadGear;
    int other = -1;
    CHECK(Check(l, g, GearRight, pr::DDown, &other) == Press::Taken);
    CHECK(other == Secondary);
    CHECK(Assign(l, g, GearRight, pr::DDown));
    CHECK(g.next == pr::DDown);  // D-pad down steps gear now
    CHECK(g.prev == pr::DLeft);
    CHECK(l.button[GearRight] == pr::DDown);  // the hidden action moved with it
    CHECK(l.button[Secondary] == pr::DRight);  // the secondary switch on the old D-pad button
    CHECK(Valid(l));
    CHECK(StepOf(l, g, Secondary) == 0);
    CHECK(StepOf(l, g, GearRight) == 1);
    // Next gear onto A: Jump moves to D-pad down.
    CHECK(Assign(l, g, GearRight, pr::A));
    CHECK(g.next == pr::A);
    CHECK(l.button[Jump] == pr::DDown);
    // Next gear onto previous gear's button: the two gear buttons swap.
    CHECK(Check(l, g, GearRight, pr::DLeft, &other) == Press::Taken);
    CHECK(other == GearLeft);
    CHECK(Assign(l, g, GearRight, pr::DLeft));
    CHECK(g.next == pr::DLeft);
    CHECK(g.prev == pr::A);
    CHECK(StepOf(l, g, GearLeft) == -1);
    CHECK(Valid(l));
}

TEST_CASE("padbinds: a game action onto a gear button takes it; gear stepping goes to its old button") {
    Layout l;
    Gear g = kDPadGear;
    int other = -1;
    CHECK(Check(l, g, Jump, pr::DRight, &other) == Press::Taken);
    CHECK(other == GearRight);
    CHECK(Assign(l, g, Jump, pr::DRight));
    CHECK(l.button[Jump] == pr::DRight);
    CHECK(g.next == pr::A);  // next gear followed its hidden action to A
    CHECK(StepOf(l, g, GearRight) == 1);
    CHECK(StepOf(l, g, Jump) == 0);
}

TEST_CASE("padbinds: gear stepping never goes on a trigger") {
    Layout l;
    Gear g = kDPadGear;
    int other = -1;
    CHECK(Check(l, g, GearRight, pr::LT, &other) == Press::Trigger);
    CHECK(other == LockOn);
    CHECK_FALSE(Assign(l, g, GearRight, pr::RT));
    // Lock on (LT) onto D-pad right would push next gear onto LT.
    CHECK(Check(l, g, LockOn, pr::DRight) == Press::Trigger);
    CHECK_FALSE(Assign(l, g, UseGear, pr::DLeft));
    CHECK(l.IsDefault());
    CHECK(g == kDPadGear);
    // Without gear stepping the same swaps are plain swaps.
    CHECK(Check(l, LockOn, pr::DRight) == Press::Taken);
}

TEST_CASE("padbinds: remapping off: the game's buttons with only the gear moves") {
    CHECK(GearOnly(Gear()).IsDefault());
    CHECK(GearOnly(kNoGear).IsDefault());
    Gear g = kDPadGear;
    g.next = pr::DDown;
    Layout l = GearOnly(g);
    CHECK(l.button[GearRight] == pr::DDown);
    CHECK(l.button[Secondary] == pr::DRight);
    CHECK(Valid(l));
    // Both moved: nothing lost under a gear button, every other action on the game's button.
    g.prev = pr::A;
    l = GearOnly(g);
    CHECK(l.button[GearLeft] == pr::A);
    CHECK(l.button[Jump] == pr::DLeft);
    CHECK(l.button[Attack] == pr::X);
    CHECK(Valid(l));
    // Swapped gear buttons.
    l = GearOnly(Gear{pr::DLeft, pr::DRight});
    CHECK(l.button[GearRight] == pr::DLeft);
    CHECK(l.button[GearLeft] == pr::DRight);
    // Back / none: the game's action stays (Back has no action).
    CHECK(GearOnly(Gear{pr::Back, kNoButton}).IsDefault());
    // Shown: the stored layout with remapping on.
    Layout stored;
    CHECK(Assign(stored, Jump, pr::X));
    CHECK(Shown(stored, true, g) == stored);
    CHECK(Shown(stored, false, g) == GearOnly(g));
}

TEST_CASE("padbinds: with remapping off only the gear rows change; the stored layout follows") {
    Gear g = kDPadGear;
    Layout stored;
    CHECK(Assign(stored, Jump, pr::X));  // the player's own layout: Jump on X, Attack on A (not applied: off)
    Layout shown = Shown(stored, false, g);
    CHECK(Changeable(shown, g, false, GearRight));
    CHECK(Changeable(shown, g, false, GearLeft));
    CHECK_FALSE(Changeable(shown, g, false, Jump));
    CHECK_FALSE(Changeable(shown, g, false, Secondary));
    for (int a = 0; a < kActions; ++a) CHECK(Changeable(stored, g, true, a));
    // Next gear onto D-pad down, remapping off.
    Layout l = shown;
    Gear ng = g;
    CHECK(Assign(l, ng, GearRight, pr::DDown));
    FollowInStored(stored, g, shown, GearRight, pr::DDown);
    CHECK(ng.next == pr::DDown);
    CHECK(GearOnly(ng) == l);  // what the game gets
    CHECK(stored.button[GearRight] == pr::DDown);
    CHECK(stored.button[Secondary] == pr::DRight);
    CHECK(stored.button[Jump] == pr::X);  // the player's own moves kept
    CHECK(Valid(stored));
    CHECK(StepOf(stored, ng, GearRight) == 1);  // turning remapping on keeps the same gear row
}

TEST_CASE("padbinds: gear buttons are off by default: D-pad left / right are the game's potions") {
    Gear g;
    CHECK_FALSE(g.On());
    CHECK(g == kNoGear);
    Layout l;
    for (bool on : {false, true}) CHECK(Shown(l, on, g).IsDefault());
    for (int a = 0; a < kActions; ++a) {
        CHECK(StepOf(l, g, a) == 0);
        CHECK_FALSE(Changeable(l, g, false, a));  // remapping off: every row greyed, the gear switch is the way back
    }
    CHECK(std::string(kInfo[GearLeft].label) == "Health potion");
    CHECK(std::string(kInfo[GearRight].label) == "Wrath potion");
}

TEST_CASE("padbinds: the gear switch: on takes the potions' buttons, off gives them back") {
    // Remapping off.
    Layout stored;
    Gear g = TurnGearOn(stored, false);
    CHECK(g == kDPadGear);
    CHECK(g.On());
    CHECK(stored.IsDefault());
    // Next gear moved to D-pad down, then off: the game's layout, and the stored one is not left moved.
    Layout shown = Shown(stored, false, g), l = shown;
    Gear ng = g;
    CHECK(Assign(l, ng, GearRight, pr::DDown));
    FollowInStored(stored, g, shown, GearRight, pr::DDown);
    CHECK(stored.button[GearRight] == pr::DDown);
    g = TurnGearOff(stored, ng, false);
    CHECK(g == kNoGear);
    CHECK(stored.IsDefault());
    CHECK(Shown(stored, false, g).IsDefault());
    // The two gear buttons swapped with each other, then off.
    Layout swapped;
    CHECK(Assign(swapped, GearRight, pr::DLeft));
    TurnGearOff(swapped, Gear{pr::DLeft, pr::DRight}, false);
    CHECK(swapped.IsDefault());
    // The player's own moves in the stored layout stay; a potion put elsewhere goes back under the D-pad for gear.
    Layout own;
    CHECK(Assign(own, Jump, pr::X));
    CHECK(Assign(own, GearRight, pr::Y));
    CHECK(TurnGearOn(own, false) == kDPadGear);
    CHECK(own.button[Jump] == pr::X);
    CHECK(own.button[GearRight] == pr::DRight);
    CHECK(own.button[PowerAttack] == pr::Y);
    CHECK(Valid(own));
}

TEST_CASE("padbinds: the gear switch with remapping on uses the buttons the player put the potions on") {
    Layout l;
    CHECK(Assign(l, GearRight, pr::LB));  // wrath potion on LB, Wrath on D-pad right
    Gear g = TurnGearOn(l, true);
    CHECK(g.next == pr::LB);
    CHECK(g.prev == pr::DLeft);
    CHECK(l.button[Wrath] == pr::DRight);
    CHECK(TurnGearOff(l, g, true) == kNoGear);
    CHECK(l.button[GearRight] == pr::LB);  // the layout stays as the rows show it
    // A potion on a trigger: gear stepping can't use one, so it goes to the D-pad.
    Layout t;
    CHECK(Assign(t, GearLeft, pr::LT));
    g = TurnGearOn(t, true);
    CHECK(g == kDPadGear);
    CHECK(t.IsDefault());
    CHECK(Valid(t));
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
    Assign(s, Aim, pr::LB);
    Assign(s, UseGear, pr::Y);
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
    CHECK(Assign(l, UseGear, pr::Y));  // Use gear on Y, Power attack on RT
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

TEST_CASE("padbinds: the in-game prompts' icons and pictures follow the layout") {
    Layout l;
    for (int b = 0; b < pr::kCount; ++b) {
        CHECK(ShownFor(l, b) == b);  // the defaults: nothing changes
        CHECK(ImageButton(kImageNames[b]) == b);
    }
    REQUIRE(Assign(l, Interact, pr::Y));  // Interact on Y, Power attack on B
    CHECK(ShownFor(l, pr::B) == pr::Y);
    CHECK(ShownFor(l, pr::Y) == pr::B);
    CHECK(ShownFor(l, pr::A) == pr::A);
    CHECK(ShownFor(l, pr::Start) == pr::Start);
    CHECK(ShownFor(l, -1) == -1);
    CHECK(ImageButton("ui_button_face_2") == pr::B);
    CHECK(ImageButton("ui_Button_Shoulder_R2") == pr::RT);
    CHECK(ImageButton("ui_Button_L1_64") == pr::LB);
    CHECK(ImageButton("ui_Button_LS") == -1);
    CHECK(ImageButton("button_ui_cancel_64") == -1);
    CHECK(ImageButton(nullptr) == -1);
    const std::string token = "ui_button_face_0' width='26'>";  // the text icons, as the game writes them
    CHECK(IconButton(token.c_str(), 16) == pr::X);
    CHECK(IconButton("ui_Button_Shoulder_R2_text", 26) == pr::RT);
    CHECK(IconButton("ui_Button_LS", 12) == -1);
    CHECK(IconButton("ui_hudicon_splitter", 19) == -1);
}

TEST_CASE("padbinds: which button pictures are the HUD's") {
    HudPictures p;
    auto core = [&](const char* name, bool action = false) {
        return p.Follows((std::string("ui_core/!button_") + name + "-nopack.dds").c_str(), action);
    };
    CHECK(p.Follows("ui_hud/!button_context-nopack.dds", true));
    CHECK_FALSE(p.Follows("ui_hud/!button_accept-nopack.dds", false));
    CHECK_FALSE(p.Follows("ui_hud/!button_catleft-nopack.dds", false));
    // HudActiveGear, as in the log
    CHECK_FALSE(core("moreinfo"));
    CHECK(core("catright"));
    CHECK(core("catleft"));
    CHECK(core("activate", true));
    // InfoDialog and the shared library keep the menus' buttons
    for (const char* n : {"start", "select", "moreinfo", "catright", "catleft", "cancel"}) CHECK_FALSE(core(n));
    for (const char* n : {"moreinfo", "ls", "l3", "dpad_13", "catright", "catleft", "cancel"}) CHECK_FALSE(core(n));
    CHECK_FALSE(core("attack", true));
    CHECK_FALSE(p.Follows("!button_activate-nopack.dds", true));
    CHECK_FALSE(p.Follows(nullptr, true));
}

TEST_CASE("padbinds: gear buttons: buttons named in the ini win over the held Wrath button; texts follow the layout") {
    CHECK(ModeOf(kNoGear, false) == GearMode::Off);
    CHECK(ModeOf(kNoGear, true) == GearMode::Hold);
    CHECK(ModeOf(kDPadGear, false) == GearMode::Buttons);
    CHECK(ModeOf(kDPadGear, true) == GearMode::Buttons);  // an ini that names buttons keeps its behaviour
    CHECK(ModeOf(Gear{pr::DRight, kNoButton}, true) == GearMode::Buttons);

    Layout l;
    CHECK(std::string(ModeText(GearMode::Off, l, kNoGear)) == "Off");
    CHECK(std::string(ModeText(GearMode::Buttons, l, kNoGear)) == "D-pad");
    CHECK(std::string(ModeText(GearMode::Buttons, l, Gear{pr::DDown, pr::DLeft})) == "Own buttons");
    {  // the same choices as icons
        GearIcons o = IconsOf(GearMode::Hold, l, kNoGear);
        CHECK((o.n == 2 && o.plus && o.button[0] == pr::LB && o.button[1] == pr::kDPadAll));
        o = IconsOf(GearMode::Buttons, l, kNoGear);
        CHECK((o.n == 1 && !o.plus && o.button[0] == pr::kDPadAll));
        CHECK(IconsOf(GearMode::Off, l, kNoGear).n == 0);
    }
    CHECK(std::string(ModeText(GearMode::Hold, l, kNoGear)) == "LB + D-pad");
    CHECK(HoldTip(l, GearLeft) == "D-pad left: health potion. With LB held: previous gear.");
    CHECK(HoldTip(l, GearRight) == "D-pad right: wrath potion. With LB held: next gear.");
    CHECK(HoldTip(l, Jump).empty());
    CHECK(HoldRowText(Jump) == nullptr);
    REQUIRE(Assign(l, Wrath, pr::LT));  // Wrath moved: the pair follows it
    CHECK(std::string(ModeText(GearMode::Hold, l, kNoGear)) == "With Wrath");
    CHECK(HoldTip(l, GearRight) == "D-pad right: wrath potion. With LT held: next gear.");
    // Triggers work as the held button and as a potion button.
    uint16_t none = 0;
    uint8_t lt = 255, rt = 0;
    CHECK(Down(none, lt, rt, ButtonNow(l, Wrath, true)));
    CHECK_FALSE(Down(none, lt, rt, ButtonNow(l, Wrath, false)));
    for (GearMode m : {GearMode::Off, GearMode::Buttons, GearMode::Hold})
        for (const Gear& g : {kNoGear, Gear{pr::DDown, pr::DLeft}}) CHECK(std::string(ModeText(m, l, g)).size() <= 11);
    for (int a = 0; a < kActions; ++a) CHECK(HoldTip(l, a).size() <= 100);
}
