// The menu is generated from settings::All(). These tests keep it and the shipped DS2Fix.ini in sync, so every
// setting a player can put in the ini is also in the in-game menu (and vice versa), with the same defaults.
#include <doctest/doctest.h>

#include <windows.h>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>

#include "config.h"
#include "settings.h"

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
        if (s.kind != settings::Kind::Action) registry.insert({s.section, s.key});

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
        CHECK(ini[s.section].count(s.key) == 1);
    }
}

TEST_CASE("menu defaults match the shipped ini") {
    auto ini = ReadIni();
    for (auto& s : settings::All()) {
        if (s.kind == settings::Kind::Action) continue;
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
        bool slider = s.kind == settings::Kind::Float || s.kind == settings::Kind::Int || s.kind == settings::Kind::Choice;
        size_t room = slider ? settings::kPageSliderChars : settings::kPageCheckChars;
        CAPTURE(settings::PageText(s, settings::Default(s), true));
        CHECK(settings::PageTextMax(s) <= room);
    }
}

TEST_CASE("the Mod Settings page leaves out the F2 menu key and the per-slot appearance lists") {
    int page = 0;
    for (auto& s : settings::All()) {
        CAPTURE(N(std::wstring(s.section) + L"." + s.key));
        bool off = (std::wstring(s.section) == L"Menu" && std::wstring(s.key) == L"Key") ||
                   (std::wstring(s.section) == L"Appearance" && std::wstring(s.key) != L"Catalog" &&
                    std::wstring(s.key) != L"AnyLook");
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
