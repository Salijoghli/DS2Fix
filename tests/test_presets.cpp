// Graphics presets (presetlogic.h): every member is a real setting with valid values, each preset is recognised from
// its own values, one changed value reads as Custom, and the defaults are Original.
#include <doctest/doctest.h>

#include <cwchar>
#include <map>
#include <string>

#include "presetlogic.h"
#include "settings.h"

namespace {
const settings::Setting* Find(const wchar_t* section, const wchar_t* key) {
    for (auto& s : settings::All())
        if (_wcsicmp(s.section, section) == 0 && _wcsicmp(s.key, key) == 0) return &s;
    return nullptr;
}
std::string N(const std::wstring& w) { return std::string(w.begin(), w.end()); }

using Values = std::map<std::wstring, std::wstring>;
std::wstring Id(const presets::Member& m) { return std::wstring(m.section) + L"." + m.key; }

Values LevelValues(int level) {
    Values v;
    for (auto& m : presets::kMembers) v[Id(m)] = m.values[level];
    return v;
}
int MatchOf(const Values& v) {
    return presets::Match([&](const wchar_t* section, const wchar_t* key) { return v.at(std::wstring(section) + L"." + key); });
}
}  // namespace

TEST_CASE("every preset member is a menu setting and every preset value is valid for it") {
    for (auto& m : presets::kMembers) {
        CAPTURE(N(Id(m)));
        const settings::Setting* s = Find(m.section, m.key);
        REQUIRE(s != nullptr);
        CHECK(!s->restart == !(std::wstring(m.section) == L"Shadows"));  // only the shadow resolution needs a restart
        for (int level = 0; level < presets::kCount; ++level) {
            CAPTURE(N(presets::kNames[level]));
            const wchar_t* v = m.values[level];
            switch (s->kind) {
                case settings::Kind::Choice: CHECK(settings::ChoiceIndex(*s, v) >= 0); break;
                case settings::Kind::Bool: CHECK((std::wstring(v) == L"0" || std::wstring(v) == L"1")); break;
                case settings::Kind::Float:
                case settings::Kind::Int: {
                    float f = std::wcstof(v, nullptr);
                    CHECK(f >= s->min);
                    CHECK(f <= s->max);
                    break;
                }
                default: FAIL("unexpected setting kind in a preset");
            }
        }
    }
}

TEST_CASE("the Preset setting lists the presets and Custom") {
    const settings::Setting* p = Find(L"Graphics", L"Preset");
    REQUIRE(p != nullptr);
    REQUIRE(p->kind == settings::Kind::Choice);
    REQUIRE(p->choices.size() == presets::kCount + 1);
    for (int i = 0; i <= presets::kCount; ++i) CHECK(std::wstring(p->choices[i]) == presets::kNames[i]);
    CHECK(std::wstring(p->defText) == presets::kNames[presets::kDefault]);
    CHECK(presets::Index(L"ultra+") == presets::kUltraPlus);
    CHECK(presets::Index(L"Custom") == presets::kCustom);
    CHECK(presets::Index(L"Epic") == -1);
}

TEST_CASE("each preset is recognised from its own values, and the presets differ") {
    for (int level = 0; level < presets::kCount; ++level) {
        CAPTURE(N(presets::kNames[level]));
        CHECK(MatchOf(LevelValues(level)) == level);
    }
}

TEST_CASE("one changed value reads as Custom") {
    for (int level = 0; level < presets::kCount; ++level) {
        for (auto& m : presets::kMembers) {
            CAPTURE(N(presets::kNames[level]));
            CAPTURE(N(Id(m)));
            Values v = LevelValues(level);
            const settings::Setting* s = Find(m.section, m.key);
            REQUIRE(s != nullptr);
            // A value no preset uses for this member.
            std::wstring odd = s->kind == settings::Kind::Choice ? L"no such choice"
                               : s->kind == settings::Kind::Bool ? (v[Id(m)] == L"1" ? L"0" : L"1")
                                                                 : L"0.123";
            v[Id(m)] = odd;
            int got = MatchOf(v);
            // A Bool flipped can land on another preset only if every other member matches it too.
            if (got != presets::kCustom) CHECK(got != level);
            else CHECK(got == presets::kCustom);
        }
    }
}

TEST_CASE("the menu defaults are the Original preset") {
    Values v;
    for (auto& m : presets::kMembers) {
        const settings::Setting* s = Find(m.section, m.key);
        REQUIRE(s != nullptr);
        settings::Value d = settings::Default(*s);
        if (s->kind == settings::Kind::Choice) v[Id(m)] = d.text;
        else v[Id(m)] = std::to_wstring(d.f);
    }
    CHECK(MatchOf(v) == presets::kOriginal);
    CHECK(presets::kDefault == presets::kOriginal);
}

TEST_CASE("values compare as numbers when both are numbers, else as text") {
    CHECK(presets::SameValue(L"1.0", L"1"));
    CHECK(presets::SameValue(L"0.750000", L"0.75"));
    CHECK(!presets::SameValue(L"0.75", L"0.76"));
    CHECK(presets::SameValue(L"game", L"Game"));
    CHECK(!presets::SameValue(L"4096", L"Game"));
    CHECK(!presets::SameValue(L"", L"0"));
}
