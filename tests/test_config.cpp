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
        "Dec = 34\n");
    CHECK(config::GetBool(L"A", L"On", false));
    CHECK_FALSE(config::GetBool(L"A", L"Off", true));
    CHECK(config::GetBool(L"A", L"Word", false));
    CHECK(config::GetBool(L"A", L"Missing", true));
    CHECK(config::GetFloat(L"A", L"F", 1.0f) == doctest::Approx(0.929f));
    CHECK(config::GetFloat(L"A", L"Missing", 1.5f) == doctest::Approx(1.5f));
    CHECK(config::GetKey(L"A", L"Key", 0) == 0x22);
    CHECK(config::GetKey(L"A", L"Dec", 0) == 34);
    CHECK(config::GetKey(L"Nope", L"Key", 7) == 7);
    std::filesystem::remove(path);
}

TEST_CASE("SetFloat round-trips") {
    auto path = WriteIni("[WorldMap]\nScale = 1.0\n");
    config::SetFloat(L"WorldMap", L"Scale", 2.25f);
    CHECK(config::GetFloat(L"WorldMap", L"Scale", 0.f) == doctest::Approx(2.25f));
    std::filesystem::remove(path);
}
