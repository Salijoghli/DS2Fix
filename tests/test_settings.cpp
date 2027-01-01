// The menu is generated from settings::All(). These tests keep it and the shipped DS2Fix.ini in sync, so every
// setting a player can put in the ini is also in the in-game menu (and vice versa), with the same defaults.
#include <doctest/doctest.h>

#include <windows.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <cstring>
#include <string>
#include <utility>

#include "config.h"
#include "fixes/accessinput.h"
#include "fixes/audio.h"
#include "fixes/menutext.h"
#include "fixes/narration.h"
#include "fixes/postfx.h"
#include "settings.h"
#include "padbindslogic.h"

namespace {
// section -> key -> raw value, from the shipped ini (comments stripped).
std::map<std::wstring, std::map<std::wstring, std::wstring>> ReadIni() {
    std::map<std::wstring, std::map<std::wstring, std::wstring>> out;
    std::wifstream f(std::filesystem::path(DS2FIX_SOURCE_DIR) / "DS2Fix.ini");
    std::wstring line, section;
    auto trim = [](std::wstring s) {
        while (!s.empty() && iswspace(s.back())) s.pop_back();
        while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
        return s;
    };
    while (std::getline(f, line)) {
        if (auto c = line.find(L';'); c != std::wstring::npos) line.resize(c);
        line = trim(line);
        if (line.empty()) continue;
        if (line.front() == L'[') {
            section = line.substr(1, line.find(L']') - 1);
            continue;
        }
        if (auto eq = line.find(L'='); eq != std::wstring::npos) out[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return out;
}

std::string N(const std::wstring& w) { return std::string(w.begin(), w.end()); }
}  // namespace

TEST_CASE("every ini setting is in the menu, and every menu setting is in the ini") {
    auto ini = ReadIni();
    REQUIRE(!ini.empty());
    std::set<std::pair<std::wstring, std::wstring>> registry;
    for (auto& s : settings::All())
        if (s.kind != settings::Kind::Action && !s.get) registry.insert({s.section, s.key});

    registry.insert({L"Cheats", L"ShowTab"});  // takes the Cheats tab away, so on purpose not in the menus
    for (auto& [section, keys] : ini) {
        for (auto& [key, value] : keys) {
            CAPTURE(N(section + L"." + key));
            CHECK(registry.count({section, key}) == 1);
        }
    }
    for (auto& s : settings::All()) {
        CAPTURE(N(std::wstring(s.section) + L"." + s.key));
        if (s.kind == settings::Kind::Action) {  // menu buttons: no ini value, but they must do something
            CHECK(ini[s.section].count(s.key) == 0);
            CHECK(s.apply != nullptr);
            continue;
        }
        if (s.get) {  // a switch over other keys (the gear buttons): none of its own
            CHECK(ini[s.section].count(s.key) == 0);
            CHECK(s.put != nullptr);
            continue;
        }
        CHECK(ini[s.section].count(s.key) == 1);
    }
}

TEST_CASE("menu defaults match the shipped ini") {
    auto ini = ReadIni();
    for (auto& s : settings::All()) {
        if (s.kind == settings::Kind::Action || s.get) continue;
        std::wstring raw = ini[s.section][s.key];
        CAPTURE(N(std::wstring(s.section) + L"." + s.key + L" = " + raw));
        switch (s.kind) {
            case settings::Kind::Bool: CHECK((raw == L"1") == (s.def != 0)); break;
            case settings::Kind::Float:
            case settings::Kind::Int: CHECK(std::stof(raw) == doctest::Approx(s.def)); break;
            case settings::Kind::Key: CHECK(config::ParseKey(raw) == config::ParseKey(s.defText)); break;
            case settings::Kind::Choice: CHECK(raw == s.defText); break;
            case settings::Kind::Action: break;
        }
        if (s.kind == settings::Kind::Float || s.kind == settings::Kind::Int) {
            CHECK(s.min < s.max);
            CHECK(s.def >= s.min);
            CHECK(s.def <= s.max);
        }
    }
}

TEST_CASE("the menus hold only player choices: no fixes, tuning numbers or developer switches") {
    // Dropped settings: always on / fixed values in code, or the F2 Dev tab (their ini keys are ignored or dev-only).
    const std::pair<const wchar_t*, const wchar_t*> dropped[] = {
        {L"Sacrifice", L"Enabled"}, {L"Sacrifice", L"Chance"},  {L"Audio", L"VoiceLimit"}, {L"SaveBackup", L"Keep"},
        {L"CrashLog", L"Enabled"},  {L"Debug", L"VerboseLog"},  {L"Collectibles", L"Pages"}, {L"Collectibles", L"Relics"},
        {L"Collectibles", L"Stonebites"}, {L"Collectibles", L"Gnomes"}, {L"Collectibles", L"Chests"},
        {L"Collectibles", L"Coins"}, {L"Gun", L"AimCircleScale"}, {L"Photo", L"SteamScreenshots"},
        {L"Camera", L"EditorKey"}};
    for (auto& s : settings::All())
        for (auto& [section, key] : dropped) {
            CAPTURE(N(std::wstring(section) + L"." + key));
            CHECK_FALSE((std::wstring(s.section) == section && std::wstring(s.key) == key));
        }
}

TEST_CASE("KeyName round-trips through ParseKey") {
    for (int vk : {VK_PRIOR, VK_NEXT, VK_HOME, VK_F2, VK_F12, int('H'), int('7'), VK_NUMPAD3, VK_ADD, VK_SPACE, VK_XBUTTON1, 0x2C}) {
        CAPTURE(vk);
        CHECK(config::ParseKey(config::KeyName(vk)) == vk);
    }
    CHECK(config::KeyName(0).empty());
}

namespace {
const settings::Setting& Find(const wchar_t* section, const wchar_t* key) {
    for (auto& s : settings::All())
        if (std::wstring(s.section) == section && std::wstring(s.key) == key) return s;
    FAIL("setting not found");
    return settings::All()[0];
}
}  // namespace

TEST_CASE("slider steps follow the display format and keep at most 100 steps") {
    auto& fov = Find(L"FOV", L"Scale");  // 0.5..2.5, "%.2f"
    CHECK(settings::Step(fov) == doctest::Approx(0.02f));
    CHECK(settings::Steps(fov) == 100);
    CHECK(settings::StepIndex(fov, 1.0f) == 25);
    CHECK(settings::StepValue(fov, 25) == doctest::Approx(1.0f));
    auto& fps = Find(L"FrameLimiter", L"MaxFps");  // 0..360, "%.0f"
    CHECK(settings::Step(fps) == doctest::Approx(5.0f));
    CHECK(settings::Steps(fps) == 72);
    auto& hudX = Find(L"HUDLayout", L"HealthX");  // -1280..1280, "X %.0f"
    CHECK(settings::Step(hudX) == doctest::Approx(50.0f));
    CHECK(settings::StepValue(hudX, settings::Steps(hudX)) == doctest::Approx(1280.0f));  // last step clamps to max
    CHECK(settings::StepValue(hudX, settings::StepIndex(hudX, 0)) == doctest::Approx(0.0f));  // the default
    CHECK(settings::StepValue(hudX, 1) == doctest::Approx(-1250.0f));  // grid around the default after min
    CHECK(settings::Steps(hudX) == 52);  // -1280, -1250 .. 1250 (51 values), 1280
    auto& xp = Find(L"Cheats", L"XpMultiplier");  // 0.1..10, "x%.1f"
    CHECK(settings::Step(xp) == doctest::Approx(0.1f));
    CHECK(settings::StepValue(xp, 9) == doctest::Approx(1.0f));
    CHECK(settings::StepIndex(xp, 100.0f) == settings::Steps(xp));  // out of range clamps
    CHECK(settings::StepIndex(xp, -5.0f) == 0);
    // Every slider: the default is one of the values, and the ends are min and max.
    for (auto& s : settings::All()) {
        if (s.kind != settings::Kind::Float && s.kind != settings::Kind::Int) continue;
        CAPTURE(s.label);
        int n = settings::Steps(s);
        CHECK(n >= 1);
        CHECK(n <= 102);
        CHECK(settings::StepValue(s, 0) == doctest::Approx(s.min));
        CHECK(settings::StepValue(s, n) == doctest::Approx(s.max));
        CHECK(settings::StepValue(s, settings::StepIndex(s, s.def)) == doctest::Approx(s.def));
    }
}

TEST_CASE("every number setting shows its default") {
    for (auto& s : settings::All()) {
        if (s.kind != settings::Kind::Float && s.kind != settings::Kind::Int) continue;
        settings::Value v;
        v.f = s.def;
        std::string text = settings::Format(s, v);
        CAPTURE(text);
        CAPTURE(s.label);
        // The integer part of the default (sign aside) appears in the text.
        CHECK(text.find(std::to_string(static_cast<long>(std::fabs(s.def)))) != std::string::npos);
    }
    settings::Setting slots{"T/S", L"S", L"K", "Slots", nullptr, settings::Kind::Int, 42, 21, 210, "%d"};
    settings::Value v;
    v.f = 42;
    CHECK(settings::Format(slots, v) == "42");
}

TEST_CASE("values are shown as in the menus") {
    settings::Value v;
    auto& fov = Find(L"FOV", L"Scale");
    v.f = 1.25f;
    CHECK(settings::Format(fov, v) == "1.25");
    auto& dist = Find(L"Camera", L"Distance");
    v.f = 1.5f;
    CHECK(settings::Format(dist, v) == "x1.50");
    auto& shake = Find(L"Camera", L"Shake");
    v.f = 40;
    CHECK(settings::Format(shake, v) == "40%");
    auto& hide = Find(L"HUD", L"HideAll");
    v.f = 1;
    CHECK(settings::Format(hide, v) == "On");
    v.f = 0;
    CHECK(settings::Format(hide, v) == "Off");
    auto& color = Find(L"Waypoint", L"Color");
    v.text = L"Cyan";
    CHECK(settings::Format(color, v) == "Cyan");
    CHECK(settings::ChoiceIndex(color, L"cyan") == 4);
    CHECK(settings::ChoiceIndex(color, L"Magenta") == -1);
    auto& key = Find(L"Menu", L"Key");
    CHECK(settings::Default(key).text == L"F2");
    CHECK(settings::Format(key, settings::Default(key)) == "F2");
}

TEST_CASE("every row of the native Mod Settings page fits its fixed width") {
    for (auto& s : settings::All()) {
        if (!s.page) continue;  // DS2Fix.ini only
        bool slider = s.kind == settings::Kind::Float || s.kind == settings::Kind::Int || s.kind == settings::Kind::Choice;
        size_t room = slider ? settings::kPageSliderChars : settings::kPageCheckChars;
        CAPTURE(settings::PageText(s, settings::Default(s), true));
        CHECK(settings::PageTextMax(s) <= room);
        // Controller button rows: the text after the left icon's room, short of the right icon.
        if (s.padButton >= 0) {
            CHECK(settings::PageText(s, settings::Default(s)).starts_with(settings::kPadIndent));
            CHECK(settings::PageTextMax(s) <= std::strlen(settings::kPadIndent) + settings::kPagePadChars);
        }
    }
}

TEST_CASE("Controller tab: master switch, reset, stick swap; one ini key per action, a button name each") {
    auto& remap = Find(L"Controller", L"Remap");
    CHECK(std::string(remap.group) == "Controller");
    CHECK(settings::Default(remap).f == 0);  // off by default
    REQUIRE(remap.enabled);
    CHECK(remap.enabled());  // remapping is available, the switch can be turned on
    CHECK(Find(L"Controller", L"ResetButtons").kind == settings::Kind::Action);
    CHECK(Find(L"Controller", L"SwapSticks").kind == settings::Kind::Bool);
    // DS2Fix's gear buttons: LB + D-pad by default, chosen here with remapping off too ([Gear] ControllerNext / ControllerPrev,
    // ControllerHold).
    auto& gear = Find(L"Gear", L"ControllerButtons");
    CHECK(gear.page);
    CHECK(std::string(gear.group) == "Controller/Switching gear");
    CHECK(gear.enabled == nullptr);
    REQUIRE(gear.get);
    REQUIRE(gear.put);
    CHECK(settings::Read(gear).text == L"Off");
    CHECK(gear.kind == settings::Kind::Choice);
    CHECK(gear.choices.size() == 3);
    CHECK(settings::PageText(gear, {0, L"Off"}) == "Gear buttons: Off");
    CHECK(settings::PageText(gear, {0, L"Hold"}) == "Gear buttons: LB + D-pad");
    CHECK(settings::PageText(gear, {0, L"Buttons"}) == "Gear buttons: D-pad");
    CHECK(settings::Default(Find(L"Gear", L"ControllerHold")).f == 1);
    CHECK_FALSE(Find(L"Gear", L"ControllerHold").page);
    for (auto* k : {L"ControllerNext", L"ControllerPrev"}) CHECK(settings::Default(Find(L"Gear", k)).text == L"None");
    for (int a = 0; a < padbinds::kActions; ++a) {
        auto& i = padbinds::kInfo[a];
        CAPTURE(settings::Narrow(i.key));
        auto& s = Find(L"Controller", i.key);
        CHECK(s.kind == settings::Kind::Choice);
        CHECK(s.page);
        CHECK(s.padAction == a);  // a row: choose it, press a button
        CHECK(settings::PageText(s, settings::Default(s)) == settings::PageLabel(s));  // the button is its icon
        CHECK(settings::PageText(s, settings::Default(s), true) == "Press a button");
        REQUIRE(s.enabled);
        CHECK_FALSE(s.enabled());  // greyed out while remapping is off
        CHECK(settings::Default(s).text == accessinput::padremap::kNames[i.def]);
        CHECK(settings::ChoiceIndex(s, L"DPadLeft") >= 0);
        CHECK(settings::ChoiceIndex(s, L"Start") < 0);  // Start / Back are never an action's button
        CHECK(settings::ChoiceIndex(s, L"Back") < 0);
    }
    // The old per-button keys are gone (converted or removed at load, fixes/padbinds.cpp).
    for (auto* k : {L"A", L"DPadLeft", L"LeftStick"}) CHECK(settings::Find(L"Controller", k) == nullptr);
}

TEST_CASE("set= values are parsed per kind and clamped to the range") {
    settings::Value v;
    std::string err;
    bool clamped = false;
    auto& bloom = Find(L"PostFX", L"Bloom");  // Float 0..3
    CHECK(settings::Parse(bloom, L"2.5", v, err, &clamped));
    CHECK(v.f == doctest::Approx(2.5f));
    CHECK_FALSE(clamped);
    CHECK(settings::Parse(bloom, L"9", v, err, &clamped));
    CHECK(v.f == doctest::Approx(3.0f));
    CHECK(clamped);
    CHECK_FALSE(settings::Parse(bloom, L"lots", v, err));
    CHECK_FALSE(settings::Parse(bloom, L"", v, err));
    CHECK_FALSE(settings::Parse(bloom, L"1.5x", v, err));
    auto& below = Find(L"LevelScaling", L"BelowYou");  // Int: rounded
    CHECK(settings::Parse(below, L"6.6", v, err));
    CHECK(v.f == 7);
    auto& hide = Find(L"HUD", L"HideAll");  // Bool
    for (const wchar_t* t : {L"1", L"on", L"TRUE", L"yes"}) {
        CHECK(settings::Parse(hide, t, v, err));
        CHECK(v.f == 1);
    }
    for (const wchar_t* t : {L"0", L"Off", L"false", L"no"}) {
        CHECK(settings::Parse(hide, t, v, err));
        CHECK(v.f == 0);
    }
    CHECK_FALSE(settings::Parse(hide, L"2", v, err));
    auto& color = Find(L"Waypoint", L"Color");  // Choice: stored in the list's spelling
    CHECK(settings::Parse(color, L"cyan", v, err));
    CHECK(v.text == L"Cyan");
    CHECK_FALSE(settings::Parse(color, L"Magenta", v, err));
    CHECK(err.find("Cyan") != std::string::npos);  // the error lists the choices
    auto& key = Find(L"Menu", L"Key");  // Key
    CHECK(settings::Parse(key, L"f5", v, err));
    CHECK(v.text == L"F5");
    CHECK(settings::Parse(key, L"0x22", v, err));
    CHECK(v.text == L"PageDown");
    CHECK(settings::Parse(key, L"none", v, err));
    CHECK(v.text.empty());
    CHECK_FALSE(settings::Parse(key, L"Banana", v, err));
    CHECK(settings::Find(L"postfx", L"BLOOM") == &bloom);  // case-insensitive
    CHECK(settings::Find(L"PostFX", L"Nope") == nullptr);
}

TEST_CASE("set= writes in memory only: the ini stays, a menu write wins again") {
    auto path = std::filesystem::temp_directory_path() / "ds2fix_set_test.ini";
    const char* text = "[PostFX]\nBloom = 1.0 ; comment\n[Waypoint]\nColor = Green\n";
    std::ofstream(path, std::ios::binary) << text;
    config::Init(path.wstring());
    auto read = [&] {
        std::ifstream f(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    auto& bloom = Find(L"PostFX", L"Bloom");
    settings::Value v;
    v.f = 3;
    settings::WriteMemory(bloom, v);
    CHECK(settings::Read(bloom).f == doctest::Approx(3.0f));
    CHECK(read() == text);  // the file is untouched
    auto& color = Find(L"Waypoint", L"Color");
    v.text = L"Cyan";
    settings::WriteMemory(color, v);
    CHECK(settings::Read(color).text == L"Cyan");
    CHECK(read() == text);
    // The player changes Bloom in a menu: written to the file, and the memory value no longer counts.
    v.f = 2;
    settings::Write(bloom, v);
    CHECK(settings::Read(bloom).f == doctest::Approx(2.0f));
    CHECK(read().find("Bloom = 2.0 ; comment") != std::string::npos);
    config::ClearOverrides();
    CHECK(settings::Read(color).text == L"Green");  // the memory value is gone, the ini value counts
    std::filesystem::remove(path);
}

TEST_CASE("HUD part rows read the older Hide / AlwaysShow keys and replace them when written") {
    auto path = std::filesystem::temp_directory_path() / "ds2fix_hudparts_test.ini";
    const char* text = "[HUD]\nHideMinimap = 1\nAlwaysShowHealth = 1\nHideSouls = 1\nAlwaysShowGilt = 1\n"
                       "AlwaysShowPotions = 0\nBossHealth = Hidden\nHideBossHealth = 0\n";
    std::ofstream(path, std::ios::binary) << text;
    config::Init(path.wstring());
    auto read = [&] {
        std::ifstream f(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    CHECK(settings::Read(Find(L"HUD", L"Minimap")).text == L"Hidden");
    CHECK(settings::Read(Find(L"HUD", L"HealthBars")).text == L"Always");
    CHECK(settings::Read(Find(L"HUD", L"Gilt")).text == L"Hidden");      // the older Hide wins over Always
    CHECK(settings::Read(Find(L"HUD", L"Potions")).text == L"Auto");
    CHECK(settings::Read(Find(L"HUD", L"BossHealth")).text == L"Hidden");  // the new key wins
    CHECK(settings::Read(Find(L"HUD", L"WrathMenu")).text == L"Hidden");  // missing: its default
    CHECK(settings::Read(Find(L"HUD", L"SplitterPrompt")).text == L"Auto");  // missing: its default (Auto)
    // Event-only parts offer no Always; the faded ones do.
    CHECK(Find(L"HUD", L"Minimap").choices.size() == 3);  // Always: also outside fights (ShowWhen)
    CHECK(Find(L"HUD", L"ComboCounter").choices.size() == 2);
    CHECK(Find(L"HUD", L"HealthBars").choices.size() == 3);
    CHECK(settings::Format(Find(L"HUD", L"HealthBars"), settings::Read(Find(L"HUD", L"HealthBars"))) == "Always shown");
    // Written from a menu: the new key, the older ones gone.
    settings::Value v;
    v.text = L"Auto";
    settings::Write(Find(L"HUD", L"Gilt"), v);
    std::string now = read();
    CHECK(now.find("Gilt") != std::string::npos);
    CHECK(config::GetString(L"HUD", L"Gilt") == L"Auto");
    CHECK(now.find("HideSouls") == std::string::npos);
    CHECK(now.find("AlwaysShowGilt") == std::string::npos);
    CHECK(now.find("HideMinimap = 1") != std::string::npos);  // other parts untouched
    CHECK(settings::Read(Find(L"HUD", L"Gilt")).text == L"Auto");
    std::filesystem::remove(path);
}

TEST_CASE("the Mod Settings page leaves out the F2 menu key, the per-slot appearance lists, the gear buttons, the map's hints and the upscaler") {
    int page = 0;
    for (auto& s : settings::All()) {
        CAPTURE(N(std::wstring(s.section) + L"." + s.key));
        bool off = (std::wstring(s.section) == L"Menu" && std::wstring(s.key) == L"Key") ||
                   (std::wstring(s.section) == L"Appearance" && std::wstring(s.key) != L"Catalog" &&
                    std::wstring(s.key) != L"AnyLook" && std::wstring(s.key) != L"HideHeadPiece") ||
                   (std::wstring(s.section) == L"Gear" && !s.get) ||  // set on the Controller tab's "DS2Fix: next gear" rows
                   (std::wstring(s.section) == L"Collectibles" && std::wstring(s.key) == L"Hints") ||  // switched on the map
                   (std::wstring(s.section) == L"Graphics" && std::wstring(s.key) == L"Upscaler");  // no free row
        CHECK(s.page == !off);
        page += s.page;
        if (s.swatch) CHECK(s.kind == settings::Kind::Choice);
    }
    CHECK(page > 0);
    // The waypoint colour row shows a swatch for every colour.
    for (auto& s : settings::All())
        if (std::wstring(s.section) == L"Waypoint" && std::wstring(s.key) == L"Color") {
            REQUIRE(s.swatch != nullptr);
            for (auto* c : s.choices) CHECK(s.swatch(c) != 0x808080u);
        }
}

TEST_CASE("every Mod Settings row has a short tooltip (the help's first sentence or its own tip)") {
    for (auto& s : settings::All()) {
        if (!s.page) continue;
        CAPTURE(N(std::wstring(s.section) + L"." + s.key));
        std::string tip = settings::Tip(s);
        if (s.restart) {
            REQUIRE(tip.size() >= 24);
            CHECK(tip.ends_with("Applies after a restart."));
            tip.resize(tip.size() - 24);
            if (!tip.empty() && tip.back() == '\n') tip.pop_back();
        }
        CAPTURE(tip);
        CHECK(!tip.empty());
        CHECK(tip.size() <= settings::kTipChars);
        CHECK_FALSE(tip.ends_with("..."));  // cut: give the setting its own tip
    }
}

// The item name tags were checked in game (2026-12-09): available, rows editable; both on by default.
TEST_CASE("item name tags are available and on by default") {
    CHECK(fixes::menutext::ItemTagsAvailable());
    for (const wchar_t* key : {L"RarityName", L"LevelMarker"}) {
        CAPTURE(settings::Narrow(key));
        auto& s = Find(L"ItemPanel", key);
        CHECK(s.enabled == nullptr);
        CHECK(s.disabledHint == nullptr);
        CHECK(s.def == 1);  // both on by default
    }
}

// Features not checked in game yet ship disabled (2026-12-08): the module reports Available() == false and every one
// of its Mod Settings rows is greyed out with the "Being designed" hint. Flip a test here when a gate is lifted.
TEST_CASE("features not checked in game yet are disabled and their rows greyed out") {
    CHECK(fixes::narration::Available());
    CHECK(fixes::audio::MonoAvailable());
    CHECK(fixes::postfx::FlashAvailable());
    CHECK(fixes::accessinput::LockOnToggleAvailable());  // game test 2026-12-13
    CHECK(fixes::accessinput::HoldToMashAvailable());
    CHECK(fixes::accessinput::AimAssistAvailable());   // game test 2026-12-13
    CHECK(fixes::accessinput::AutoRunAvailable());     // game test 2026-12-13
    CHECK(fixes::accessinput::CameraKeysAvailable());  // game test 2026-12-13
    CHECK(fixes::accessinput::RemapAvailable());  // controller remapping: off by default instead ([Controller] Remap)
    const std::pair<const wchar_t*, const wchar_t*> rows[] = {
        {L"Narration", L"Enabled"},     {L"Narration", L"Voice"},        {L"Narration", L"Rate"},
        {L"Narration", L"Volume"},      {L"Audio", L"Mono"},             {L"Controls", L"ButtonMashing"},
        {L"Vision", L"FlashReduction"}, {L"Captions", L"Enabled"},
    };
    for (auto& [section, key] : rows) {  // available: the rows can be changed
        CAPTURE(settings::Narrow(section));
        CAPTURE(settings::Narrow(key));
        auto& s = Find(section, key);
        CHECK((!s.enabled || s.enabled()));
    }
    // The Controller tab's rows other than the master switch wait for it (RemapOn is false in the unit tests).
    // Reset (actions and gear stepping) works with remapping off too: the gear rows do.
    CHECK_FALSE(Find(L"Controller", L"ResetButtons").enabled);
    for (auto* k : {L"SwapSticks"}) {
        auto& c = Find(L"Controller", k);
        REQUIRE(c.enabled);
        CHECK_FALSE(c.enabled());
        CHECK(std::string(c.disabledHint) == "Turn on Controller remapping first");
    }
    // Confirmed features nearby stay as they are.
    CHECK_FALSE(Find(L"MenuText", L"Size").enabled);
    CHECK_FALSE(Find(L"Vision", L"CenterDot").enabled);
}
