#include <doctest/doctest.h>

#include <windows.h>
#include <filesystem>
#include <fstream>

#include "config.h"

namespace {
std::filesystem::path WriteIni(const char* text) {
    auto path = std::filesystem::temp_directory_path() / "ds2fix_test.ini";
    std::ofstream(path) << text;
    config::Init(path.wstring());
    return path;
}
}  // namespace

TEST_CASE("config reads values, comments, hex keys and defaults") {
    auto path = WriteIni(
        "[A]\n"
        "On = 1\n"
        "Off = 0\n"
        "Word = true ; inline comment\n"
        "F = 0.929\n"
        "Key = 0x22\n"
        "Named = PageDown\n"
        "Int = 3\n"
        "BadBool = maybe\n"
        "BadFloat = 1.5x\n"
        "BadInt = three\n"
        "BadKey = Banana\n");
    CHECK(config::GetBool(L"A", L"On", false));
    CHECK_FALSE(config::GetBool(L"A", L"Off", true));
    CHECK(config::GetBool(L"A", L"Word", false));
    CHECK(config::GetBool(L"A", L"Missing", true));
    CHECK(config::GetFloat(L"A", L"F", 1.0f) == doctest::Approx(0.929f));
    CHECK(config::GetFloat(L"A", L"Missing", 1.5f) == doctest::Approx(1.5f));
    CHECK(config::GetKey(L"A", L"Key", 0) == 0x22);
    CHECK(config::GetKey(L"A", L"Named", 0) == VK_NEXT);
    CHECK(config::GetInt(L"A", L"Int", 0) == 3);
    CHECK(config::GetKey(L"Nope", L"Key", 7) == 7);
    // invalid values fall back to the default
    CHECK(config::GetBool(L"A", L"BadBool", true));
    CHECK(config::GetFloat(L"A", L"BadFloat", 2.0f) == doctest::Approx(2.0f));
    CHECK(config::GetInt(L"A", L"BadInt", 9) == 9);
    CHECK(config::GetKey(L"A", L"BadKey", VK_HOME) == VK_HOME);
    std::filesystem::remove(path);
}

TEST_CASE("ParseKey understands key names and hex codes") {
    CHECK(config::ParseKey(L"PageUp") == VK_PRIOR);
    CHECK(config::ParseKey(L"pagedown") == VK_NEXT);  // case-insensitive
    CHECK(config::ParseKey(L"Home") == VK_HOME);
    CHECK(config::ParseKey(L"F1") == VK_F1);
    CHECK(config::ParseKey(L"F12") == VK_F12);
    CHECK(config::ParseKey(L"a") == 'A');
    CHECK(config::ParseKey(L"7") == '7');
    CHECK(config::ParseKey(L"Numpad3") == VK_NUMPAD3);
    CHECK(config::ParseKey(L"NumpadPlus") == VK_ADD);
    CHECK(config::ParseKey(L"Mouse4") == VK_XBUTTON1);
    CHECK(config::ParseKey(L"0x24") == VK_HOME);
    CHECK(!config::ParseKey(L""));
    CHECK(!config::ParseKey(L"F0"));
    CHECK(!config::ParseKey(L"F25"));
    CHECK(!config::ParseKey(L"F1x"));
    CHECK(!config::ParseKey(L"Banana"));
    CHECK(!config::ParseKey(L"0x"));
    CHECK(!config::ParseKey(L"0x1FF"));
}

TEST_CASE("the shipped DS2Fix.ini parses cleanly") {
    // Guards against typos in the default ini: every value must parse to what the code expects.
    auto ini = std::filesystem::path(DS2FIX_SOURCE_DIR) / "DS2Fix.ini";
    REQUIRE(std::filesystem::exists(ini));
    config::Init(ini.wstring());
    CHECK(config::GetBool(L"WorldMap", L"Enabled", false));
    CHECK(config::GetKey(L"WorldMap", L"ZoomOutKey", 0) == VK_NEXT);
    CHECK(config::GetKey(L"WorldMap", L"ZoomInKey", 0) == VK_PRIOR);
    CHECK(config::GetKey(L"WorldMap", L"ResetKey", 0) == VK_HOME);
    CHECK(config::GetFloat(L"WorldMap", L"Scale", 0.f) == doctest::Approx(1.0f));
    CHECK(config::GetFloat(L"WorldMap", L"DefaultScale", 0.f) == doctest::Approx(1.0f));
    CHECK(config::GetBool(L"WorldMap", L"RememberScale", false));
    CHECK(config::GetFloat(L"FOV", L"Scale", 0.f) == doctest::Approx(1.0f));
    CHECK(config::GetBool(L"FOV", L"SkipCutscenes", false));
    CHECK_FALSE(config::GetBool(L"HUD", L"HideAll", true));
    CHECK(config::GetKey(L"HUD", L"ToggleKey", 0) == 'H');
    for (auto k : {L"HideMinimap", L"HideButtonPrompts", L"HideBossHealth", L"HideComboCounter", L"HideSouls", L"HideReticle"})
        CHECK_FALSE(config::GetBool(L"HUD", k, true));
    for (auto part : {L"Health", L"Potions", L"ActiveGear", L"BossHealth", L"ButtonPrompts", L"Souls"}) {
        std::wstring p(part);
        CHECK(config::GetFloat(L"HUDLayout", (p + L"X").c_str(), -1.f) == doctest::Approx(0.0f));
        CHECK(config::GetFloat(L"HUDLayout", (p + L"Y").c_str(), -1.f) == doctest::Approx(0.0f));
        CHECK(config::GetFloat(L"HUDLayout", (p + L"Scale").c_str(), -1.f) == doctest::Approx(100.0f));
    }
    CHECK(config::GetBool(L"Borderless", L"Enabled", false));
    CHECK(config::GetFloat(L"FrameLimiter", L"MaxFps", -1.f) == doctest::Approx(0.0f));
    CHECK(config::GetString(L"IntroVideos", L"Mode") == L"Skip");
    CHECK(config::GetKey(L"IntroVideos", L"SkipKey", 0) == VK_SPACE);
    CHECK(config::GetBool(L"DamageNumbers", L"Enabled", false));
    CHECK(config::GetBool(L"CrashLog", L"Enabled", false));
    CHECK(config::GetInt(L"Test", L"FailDamageNumbers", -1) == 0);
    CHECK(config::GetInt(L"Test", L"ForceDamage", -1) == 0);
}

TEST_CASE("SetFloat round-trips") {
    auto path = WriteIni("[WorldMap]\nScale = 1.0\n");
    config::SetFloat(L"WorldMap", L"Scale", 2.25f);
    CHECK(config::GetFloat(L"WorldMap", L"Scale", 0.f) == doctest::Approx(2.25f));
    std::filesystem::remove(path);
}
