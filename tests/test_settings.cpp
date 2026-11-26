// The menu is generated from settings::All(). These tests keep it and the shipped DS2Fix.ini in sync, so every
// setting a player can put in the ini is also in the in-game menu (and vice versa), with the same defaults.
#include <doctest/doctest.h>

#include <windows.h>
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

TEST_CASE("KeyName round-trips through ParseKey") {
    for (int vk : {VK_PRIOR, VK_NEXT, VK_HOME, VK_F2, VK_F12, int('H'), int('7'), VK_NUMPAD3, VK_ADD, VK_SPACE, VK_XBUTTON1, 0x2C}) {
        CAPTURE(vk);
        CHECK(config::ParseKey(config::KeyName(vk)) == vk);
    }
    CHECK(config::KeyName(0).empty());
}
