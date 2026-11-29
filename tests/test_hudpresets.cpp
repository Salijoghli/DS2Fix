// HUD layout presets (hudpresetlogic.h): every preset keeps every part inside the screen at many resolutions and
// aspect ratios, Compact / Large change the size and the distance to the edges as described, Centered only moves
// parts outside the middle 16:9 area, and the settings row lists the presets.
#include <doctest/doctest.h>

#include <cmath>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "config.h"
#include "hudpresetlogic.h"
#include "settings.h"

namespace {
namespace hp = hudpresets;

struct Screen {
    double w, h;
};
// 16:9, 16:10, 4:3, 21:9, 32:9, a small window and portrait-ish 5:4.
const Screen kScreens[] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {1920, 1200}, {1024, 768},
                           {2560, 1080}, {3440, 1440}, {5120, 1440}, {800, 600}, {1280, 1024}};

// Parts as the game places them, in 720p HUD units relative to a 1280x720 area anchored as the game seems to: the
// own-SWF boxes (health top-left, gear top-right, souls bottom-left) hug the screen edges, the hudcanvas clips sit in
// the centred 16:9 stage. Scale origins as in fixes/hud.cpp (box top-left / clip origin).
struct Sample {
    const char* name;
    double l, t, r, b;  // content, 720p units
    double px, py;      // scale origin, 720p units
    int anchorX;        // 0 left edge, 1 centred stage, 2 right edge
};
const Sample kSamples[] = {
    {"Health", 20, 12, 420, 140, -42, -60, 0},
    {"Potions", 40, 610, 300, 700, 40, 610, 1},
    {"Gear", 960, 20, 1230, 290, 941.5, 10.5, 2},
    {"BossHealth", 340, 40, 940, 90, 640, 40, 1},
    {"ButtonPrompts", 500, 560, 780, 620, 640, 600, 1},
    {"Souls", 60, 600, 590, 670, 50, 595, 0},
};

hp::Part PartFor(const Sample& s, const Screen& sc) {
    double u = sc.h / 720.0;  // pixels per unit (height limited at 16:9 and wider)
    double stage = std::min(sc.w / 1280.0, sc.h / 720.0);
    double ox = 0;
    hp::Part p;
    p.valid = true;
    if (s.anchorX == 1) {  // hudcanvas: stage shown whole and centred
        u = stage;
        ox = (sc.w - 1280 * stage) / 2;
        double oy = (sc.h - 720 * stage) / 2;
        p.def = {ox + s.l * u, oy + s.t * u, ox + s.r * u, oy + s.b * u};
        p.px = ox + s.px * u;
        p.py = oy + s.py * u;
        p.unit = u;
        return p;
    }
    if (s.anchorX == 2) ox = sc.w - 1280 * u;  // right edge
    p.def = {ox + s.l * u, s.t * u, ox + s.r * u, s.b * u};
    p.px = ox + s.px * u;
    p.py = s.py * u;
    p.unit = u;
    return p;
}

const settings::Setting* Find(const wchar_t* section, const wchar_t* key) {
    for (auto& s : settings::All())
        if (_wcsicmp(s.section, section) == 0 && _wcsicmp(s.key, key) == 0) return &s;
    return nullptr;
}
}  // namespace

TEST_CASE("every HUD preset keeps every part inside the screen at every resolution") {
    for (auto& sc : kScreens)
        for (auto& s : kSamples)
            for (int level = 0; level < hp::kCount; ++level) {
                CAPTURE(sc.w);
                CAPTURE(sc.h);
                CAPTURE(s.name);
                CAPTURE(level);
                hp::Part p = PartFor(s, sc);
                hp::Layout l = hp::Compute(level, p, sc.w, sc.h);
                hp::Rect r = hp::Place(p, l);
                CHECK(hp::Inside(r, sc.w, sc.h, 0.01));
                CHECK(l.scale >= hp::kScaleMin);
                CHECK(l.scale <= hp::kScaleMax);
                CHECK(std::fabs(l.x) <= hp::kXRange);
                CHECK(std::fabs(l.y) <= hp::kYRange);
                CHECK(l.x == std::round(l.x));  // whole units
                CHECK(l.y == std::round(l.y));
            }
}

TEST_CASE("Original is the game's layout, and an unmeasured part keeps it in every preset") {
    hp::Part p = PartFor(kSamples[0], {2560, 1440});
    hp::Layout o = hp::Compute(hp::kOriginal, p, 2560, 1440);
    CHECK(o.x == 0);
    CHECK(o.y == 0);
    CHECK(o.scale == 100);
    p.valid = false;
    for (int level = 0; level < hp::kCount; ++level) {
        hp::Layout l = hp::Compute(level, p, 2560, 1440);
        CHECK(l.x == 0);
        CHECK(l.y == 0);
        CHECK(l.scale == 100);
    }
}

TEST_CASE("Compact is smaller and closer to the edges, Large is bigger and keeps the edge distance") {
    for (auto& sc : kScreens)
        for (auto& s : kSamples) {
            CAPTURE(sc.w);
            CAPTURE(sc.h);
            CAPTURE(s.name);
            hp::Part p = PartFor(s, sc);
            hp::Rect d = p.def;
            hp::Rect c = hp::Place(p, hp::Compute(hp::kCompact, p, sc.w, sc.h));
            hp::Rect g = hp::Place(p, hp::Compute(hp::kLarge, p, sc.w, sc.h));
            CHECK(c.w() == doctest::Approx(d.w() * 0.8).epsilon(0.001));
            CHECK(g.w() >= d.w());
            // Distance to the nearest horizontal edge: Compact no farther than the game's, Large about the same.
            auto edgeX = [&](const hp::Rect& r) {
                switch (hp::AnchorOf(d.l, d.r, sc.w)) {
                    case hp::kStart: return r.l;
                    case hp::kEnd: return sc.w - r.r;
                    default: return -1.0;
                }
            };
            if (edgeX(d) >= 0) {
                CHECK(edgeX(c) <= edgeX(d) * hp::kCompactMargin + 1.5 * p.unit);
                CHECK(std::fabs(edgeX(g) - edgeX(d)) <= p.unit + 0.01);  // whole units: within one
            } else {  // middle third: the centre stays
                CHECK(std::fabs((c.l + c.r) / 2 - (d.l + d.r) / 2) <= p.unit + 0.01);
            }
        }
}

TEST_CASE("Centered pulls edge parts into the middle 16:9 area on ultrawide screens only") {
    for (auto& sc : kScreens) {
        double regW = std::min(sc.w, sc.h * 16 / 9), regL = (sc.w - regW) / 2, regR = regL + regW;
        for (auto& s : kSamples) {
            CAPTURE(sc.w);
            CAPTURE(sc.h);
            CAPTURE(s.name);
            hp::Part p = PartFor(s, sc);
            hp::Layout l = hp::Compute(hp::kCentered, p, sc.w, sc.h);
            hp::Rect r = hp::Place(p, l);
            CHECK(l.scale == 100);
            CHECK(l.y == 0);
            CHECK(r.l >= regL - p.unit);
            CHECK(r.r <= regR + p.unit);
            if (sc.w <= sc.h * 16 / 9 + 0.5) CHECK(l.x == 0);  // 16:9 and narrower: nothing moves
        }
    }
    // 21:9: the health bars keep their distance from the left edge, now from the edge of the 16:9 area.
    Screen uw{3440, 1440};
    hp::Part health = PartFor(kSamples[0], uw);
    hp::Rect r = hp::Place(health, hp::Compute(hp::kCentered, health, uw.w, uw.h));
    CHECK(std::fabs(r.l - (440 + health.def.l)) <= health.unit + 0.01);
}

TEST_CASE("a part larger than the screen at 125% is sized down to fit") {
    hp::Part p;
    p.valid = true;
    p.def = {10, 10, 1000, 100};
    p.px = 10;
    p.py = 10;
    p.unit = 1;
    hp::Layout l = hp::Compute(hp::kLarge, p, 1100, 720);
    CHECK(l.scale <= 111);
    CHECK(hp::Inside(hp::Place(p, l), 1100, 720, 0.01));
}

TEST_CASE("the HUD layout Preset setting lists the presets and Custom, and its members are the part settings") {
    const settings::Setting* p = Find(L"HUDLayout", L"Preset");
    REQUIRE(p != nullptr);
    REQUIRE(p->choices.size() == hp::kCount + 1);
    for (int i = 0; i <= hp::kCount; ++i) CHECK(std::wstring(p->choices[i]) == hp::kNames[i]);
    CHECK(std::wstring(p->defText) == L"Original");
    CHECK(p->apply != nullptr);
    CHECK(std::string(p->group) == "Interface/HUD layout");
    for (auto* part : hp::kPartKeys)
        for (auto* suffix : {L"X", L"Y", L"Scale"}) {
            std::wstring key = std::wstring(part) + suffix;
            CHECK(hp::IsMember(L"HUDLayout", key.c_str()));
            CHECK(Find(L"HUDLayout", key.c_str()) != nullptr);
        }
    CHECK_FALSE(hp::IsMember(L"HUDLayout", L"Preset"));
    CHECK_FALSE(hp::IsMember(L"HUD", L"HealthX"));
}

TEST_CASE("moving a part by hand turns the HUD preset into Custom, back to the default into Original") {
    auto path = std::filesystem::temp_directory_path() / "ds2fix_hudpreset_test.ini";
    std::ofstream(path) << "[HUDLayout]\nPreset = Compact\nHealthX = 0\nHealthY = 0\nHealthScale = 100\n";
    config::Init(path.wstring());
    const settings::Setting* preset = Find(L"HUDLayout", L"Preset");
    const settings::Setting* x = Find(L"HUDLayout", L"HealthX");
    REQUIRE(preset != nullptr);
    CHECK(settings::Read(*preset).text == L"Compact");  // the line says which preset is in use
    REQUIRE(x != nullptr);
    settings::Value v;
    v.f = 30;
    settings::Write(*x, v);
    CHECK(settings::Read(*preset).text == L"Custom");
    v.f = 0;
    settings::Write(*x, v);
    CHECK(settings::Read(*preset).text == L"Original");
    // Original picked: every part back to the game's place.
    v.f = 55;
    settings::Write(*x, v);
    settings::Value o;
    o.text = L"Original";
    settings::Write(*preset, o);
    CHECK(settings::Read(*x).f == doctest::Approx(0.0f));
    CHECK(settings::Read(*preset).text == L"Original");
    std::filesystem::remove(path);
}
