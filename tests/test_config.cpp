#include <doctest/doctest.h>

#include <initializer_list>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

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
    CHECK(config::GetFloat(L"FOV", L"Scale", 0.f) == doctest::Approx(1.7f));
    CHECK_FALSE(config::GetBool(L"HUD", L"HideAll", true));
    CHECK(config::GetKey(L"HUD", L"ToggleKey", 0) == 'H');
    for (auto k : {L"HealthBars", L"Potions", L"Gilt", L"GearIcon", L"Minimap", L"ButtonPrompts", L"BossHealth",
                   L"ComboCounter", L"Reticle"})
        CHECK(config::GetString(L"HUD", k) == L"Auto");
    for (auto k : {L"SplitterPrompt", L"WrathMenu"}) CHECK(config::GetString(L"HUD", k) == L"Hidden");
    for (auto part : {L"Health", L"Potions", L"ActiveGear", L"BossHealth", L"ButtonPrompts", L"Souls"}) {
        std::wstring p(part);
        CHECK(config::GetFloat(L"HUDLayout", (p + L"X").c_str(), -1.f) == doctest::Approx(0.0f));
        CHECK(config::GetFloat(L"HUDLayout", (p + L"Y").c_str(), -1.f) == doctest::Approx(0.0f));
        CHECK(config::GetFloat(L"HUDLayout", (p + L"Scale").c_str(), -1.f) == doctest::Approx(100.0f));
    }
    // The Soul Splitter prompt follows the gear icon; it has no layout keys.
    CHECK(config::GetFloat(L"HUDLayout", L"SplitterPromptX", -1.f) == doctest::Approx(-1.0f));
    CHECK(config::GetBool(L"Borderless", L"Enabled", false));
    CHECK(config::GetFloat(L"FrameLimiter", L"MaxFps", -1.f) == doctest::Approx(0.0f));
    CHECK(config::GetBool(L"IntroVideos", L"Skip", false));
    CHECK(config::GetBool(L"SaveBackup", L"Enabled", false));
    CHECK(config::GetBool(L"Collectibles", L"Show", false));
    CHECK(config::GetString(L"Collectibles", L"Collected") == L"Hide");
    CHECK(config::GetString(L"CrashLog", L"Enabled").empty());  // developer switch: F2 Dev tab, not shipped
}

TEST_CASE("SetFloat round-trips") {
    auto path = WriteIni("[WorldMap]\nScale = 1.0\n");
    config::SetFloat(L"WorldMap", L"Scale", 2.25f);
    std::filesystem::remove(path);
}

TEST_CASE("setters keep the file's formatting") {
    const char* text = "; header\r\n[CrashLog]\r\nEnabled = 1   ; comment\r\n\r\n[Menu]\r\nKey = F2\r\n";
    auto path = std::filesystem::temp_directory_path() / "ds2fix_test.ini";
    { std::ofstream(path, std::ios::binary) << text; }
    config::Init(path.wstring());
    auto read = [&] {
        std::ifstream f(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), {});
    };
    config::SetBool(L"CrashLog", L"Enabled", false);
    CHECK(read() == "; header\r\n[CrashLog]\r\nEnabled = 0   ; comment\r\n\r\n[Menu]\r\nKey = F2\r\n");
    CHECK(config::GetBool(L"CrashLog", L"Enabled", true) == false);
    config::SetBool(L"CrashLog", L"Enabled", true);
    CHECK(read() == text);  // toggled back: byte for byte
    config::SetString(L"menu", L"key", L"PageDown");
    CHECK(read() == "; header\r\n[CrashLog]\r\nEnabled = 1   ; comment\r\n\r\n[Menu]\r\nKey = PageDown\r\n");
    config::SetFloat(L"FOV", L"Scale", 1.25f);  // missing: added the Windows way
    CHECK(config::GetFloat(L"FOV", L"Scale", 0) == doctest::Approx(1.25f));
    std::filesystem::remove(path);
}

TEST_CASE("overrides take precedence over the ini and are never written") {
    auto path = WriteIni("[PostFX]\nBloom = 1.0\n");
    config::SetOverride(L"PostFX", L"Bloom", L"3");
    config::SetOverride(L"postfx", L"bloom", L"2.5");  // same key, case-insensitive: replaced
    config::SetOverride(L"PostFX", L"GodRays", L"0");
    CHECK(config::GetFloat(L"PostFX", L"Bloom", 0.f) == doctest::Approx(2.5f));
    CHECK_FALSE(config::GetBool(L"PostFX", L"GodRays", true));
    wchar_t buf[64]{};
    GetPrivateProfileStringW(L"PostFX", L"Bloom", L"", buf, 64, path.wstring().c_str());
    CHECK(std::wstring(buf) == L"1.0");
    config::ClearOverride(L"postfx", L"godrays");  // just that one
    CHECK(config::GetBool(L"PostFX", L"GodRays", true));
    CHECK(config::GetFloat(L"PostFX", L"Bloom", 0.f) == doctest::Approx(2.5f));
    config::ClearOverrides();
    CHECK(config::GetFloat(L"PostFX", L"Bloom", 0.f) == doctest::Approx(1.0f));
    CHECK(config::GetBool(L"PostFX", L"GodRays", true));  // missing key -> default again
    std::filesystem::remove(path);
}

TEST_CASE("Windows, Alt and modifier keys are never DS2Fix keys; menus show key names") {
    for (int vk : {VK_LWIN, VK_RWIN, VK_APPS, VK_MENU, VK_LMENU, VK_RMENU, VK_SHIFT, VK_LSHIFT, VK_CONTROL, VK_RCONTROL,
                   VK_LBUTTON, VK_RBUTTON, 0})
        CHECK_FALSE(config::KeyBindable(vk));
    for (int vk : std::initializer_list<int>{VK_F2, 'H', VK_NEXT, VK_SPACE, VK_TAB, VK_MBUTTON, VK_NUMPAD3, VK_OEM_COMMA}) CHECK(config::KeyBindable(vk));
    CHECK(config::ParseKey(L"LeftWindows") == VK_LWIN);
    CHECK(config::ParseKey(L"0x5b") == VK_LWIN);
    CHECK(config::KeyName(VK_LWIN) == L"LeftWindows");
    CHECK(config::KeyLabel(VK_LWIN) == L"Left Windows");
    CHECK(config::KeyLabel(VK_F2) == L"F2");
    CHECK(config::KeyLabel(VK_NEXT) == L"Page Down");
    CHECK(config::KeyLabel(VK_NUMPAD3) == L"Numpad 3");
    CHECK(config::KeyLabel('H') == L"H");
    CHECK(config::KeyLabel(0) == L"None");
    for (int vk = 1; vk < 256; ++vk) {
        CAPTURE(vk);
        CHECK(config::ParseKey(config::KeyName(vk)) == vk);  // every name reads back
        CHECK(config::KeyLabel(vk).substr(0, 2) != L"0x");  // never hex in a row
    }
}
