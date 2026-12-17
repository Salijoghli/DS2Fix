// HUD layout presets (hudpresetlogic.h): every preset keeps every part inside the screen at many resolutions and
// aspect ratios, Compact / Large change the size and the distance to the edges as described, Centered only moves
// parts outside the middle 16:9 area, and the settings row lists the presets.
#include <doctest/doctest.h>

#include <cmath>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iterator>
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
// the centred 16:9 stage. Scale anchors as in fixes/hud.cpp (hp::ScaleAnchor of the content). In kPartKeys order.
struct Sample {
    const char* name;
    double l, t, r, b;  // content, 720p units
    int anchorX;        // 0 left edge, 1 centred stage, 2 right edge
};
const Sample kSamples[] = {
    {"Health", 43, 10, 558, 172, 0},      // as measured at 2560x1440 (86,20 - 1116,344 px)
    {"Potions", 166, 113, 269, 165, 1},  // the slot row under the bars, inside the medallion's height (333,226 px)
    {"Gear", 960, 20, 1230, 290, 2},
    {"BossHealth", 340, 40, 940, 90, 1},
    {"ButtonPrompts", 500, 560, 780, 620, 1},
    {"Souls", 60, 600, 590, 670, 0},
};
static_assert(std::size(kSamples) == static_cast<size_t>(hp::kParts));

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
        hp::ScaleAnchor(p.def, sc.w, sc.h, p.px, p.py);
        p.unit = u;
        return p;
    }
    if (s.anchorX == 2) ox = sc.w - 1280 * u;  // right edge
    p.def = {ox + s.l * u, s.t * u, ox + s.r * u, s.b * u};
    hp::ScaleAnchor(p.def, sc.w, sc.h, p.px, p.py);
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
                hp::Rect r = hp::Place(p, l, sc.w, sc.h);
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
            hp::Rect c = hp::Place(p, hp::Compute(hp::kCompact, p, sc.w, sc.h), sc.w, sc.h);
            hp::Rect g = hp::Place(p, hp::Compute(hp::kLarge, p, sc.w, sc.h), sc.w, sc.h);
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
            hp::Rect r = hp::Place(p, l, sc.w, sc.h);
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
    hp::Rect r = hp::Place(health, hp::Compute(hp::kCentered, health, uw.w, uw.h), uw.w, uw.h);
    CHECK(std::fabs(r.l - (440 + health.def.l)) <= health.unit + 0.01);
}

TEST_CASE("a part larger than the screen at 125% is sized down to fit") {
    hp::Part p;
    p.valid = true;
    p.def = {10, 10, 1000, 100};
    hp::ScaleAnchor(p.def, 1100, 720, p.px, p.py);
    p.unit = 1;
    hp::Layout l = hp::Compute(hp::kLarge, p, 1100, 720);
    CHECK(l.scale <= 111);
    CHECK(hp::Inside(hp::Place(p, l, 1100, 720), 1100, 720, 0.01));
}

namespace {
// The point of `r` on the same edges as anchor kind (a, b) (the game's rect's thirds).
double At(double lo, double hi, hp::Anchor a) { return a == hp::kStart ? lo : a == hp::kEnd ? hi : (lo + hi) / 2; }
}  // namespace

TEST_CASE("Scale keeps a part's anchor (its corner / edge nearest the screen edge) in place, and on screen") {
    for (auto& sc : kScreens)
        for (auto& s : kSamples)
            for (double scale : {10.0, 50.0, 80.0, 100.0, 125.0, 150.0, 400.0}) {
                CAPTURE(sc.w);
                CAPTURE(sc.h);
                CAPTURE(s.name);
                CAPTURE(scale);
                hp::Part p = PartFor(s, sc);
                hp::Rect r = hp::Place(p, {0, 0, scale}, sc.w, sc.h);
                CHECK(r.w() == doctest::Approx(p.def.w() * scale / 100));
                if (r.w() <= sc.w && r.h() <= sc.h) CHECK(hp::Inside(r, sc.w, sc.h, 0.01));
                // Kept unless the part no longer fits beside its anchor (then the clamp moves it back on screen).
                if (hp::Inside(hp::PlaceFree(p, {0, 0, scale}), sc.w, sc.h)) {
                    CHECK(At(r.l, r.r, hp::AnchorOf(p.def.l, p.def.r, sc.w)) == doctest::Approx(p.px));
                    CHECK(At(r.t, r.b, hp::AnchorOf(p.def.t, p.def.b, sc.h)) == doctest::Approx(p.py));
                }
            }
    // Health (top-left) at 50%: its top-left corner stays (it went off screen when it was scaled about its box origin).
    Screen fhd{1920, 1080};
    hp::Part health = PartFor(kSamples[0], fhd);
    hp::Rect h50 = hp::Place(health, {0, 0, 50}, fhd.w, fhd.h);
    CHECK(h50.l == doctest::Approx(health.def.l));
    CHECK(h50.t == doctest::Approx(health.def.t));
    // Gear (top-right): its top-right corner stays.
    hp::Part gear = PartFor(kSamples[2], fhd);
    hp::Rect g150 = hp::Place(gear, {0, 0, 150}, fhd.w, fhd.h);
    CHECK(g150.r == doctest::Approx(gear.def.r));
    CHECK(g150.t == doctest::Approx(gear.def.t));
}

TEST_CASE("X / Y and Scale can't push a part off screen") {
    for (auto& sc : kScreens)
        for (auto& s : kSamples)
            for (double x : {-hp::kXRange, 0.0, hp::kXRange})
                for (double y : {-hp::kYRange, 0.0, hp::kYRange})
                    for (double scale : {hp::kScaleMin, 100.0, hp::kScaleMax}) {
                        CAPTURE(sc.w);
                        CAPTURE(s.name);
                        hp::Part p = PartFor(s, sc);
                        hp::Rect r = hp::Place(p, {x, y, scale}, sc.w, sc.h);
                        // Fits: fully inside; too big: still covers part of the screen.
                        if (r.w() <= sc.w && r.h() <= sc.h) CHECK(hp::Inside(r, sc.w, sc.h, 0.01));
                        CHECK(r.r > 0);
                        CHECK(r.l < sc.w);
                        CHECK(r.b > 0);
                        CHECK(r.t < sc.h);
                    }
}

namespace {
// The potion slots docked to the health part (PlaceDockedSide), checked against where the health part ends up: the
// game's offset (the mirror image on the right), scaled with the health part, inside the screen, and clear of the gear
// icon. The offset is checked only while the on-screen clamp does not have to move the slots.
void CheckDocked(const hp::Part (&parts)[hp::kParts], const hp::Layout& hl, const hp::Layout& pl, const hp::Layout& gl,
                 const Screen& sc, bool right) {
    CAPTURE(right);
    CAPTURE(hl.x);
    CAPTURE(hl.scale);
    CAPTURE(pl.scale);
    const hp::Part &health = parts[0], &pot = parts[1], &gear = parts[2];
    hp::Rect h = hp::PlaceSide(health, hl, sc.w, sc.h, right);
    hp::Rect p = hp::PlaceDockedSide(pot, pl, health, hl, sc.w, sc.h, right);
    hp::Rect g = hp::PlaceSide(gear, gl, sc.w, sc.h, right);
    // Exactly the mirror image of the left side.
    hp::Rect back = hp::Mirror(p, sc.w), left = hp::PlaceDocked(pot, pl, health, hl, sc.w, sc.h);
    if (right) {
        CHECK(back.l == doctest::Approx(left.l));
        CHECK(back.t == doctest::Approx(left.t));
        CHECK(back.r == doctest::Approx(left.r));
    }
    CHECK(p.w() == doctest::Approx(pot.def.w() * pl.scale / 100));
    if (p.w() <= sc.w && p.h() <= sc.h) CHECK(hp::Inside(p, sc.w, sc.h, 0.01));
    double k = hl.scale / 100;
    double ox = k * (pot.def.l - health.def.l) + pl.x * pot.unit, oy = k * (pot.def.t - health.def.t) + pl.y * pot.unit;
    hp::Rect hl0 = hp::Place(health, hl, sc.w, sc.h);
    hp::Rect free{hl0.l + ox, hl0.t + oy, hl0.l + ox + p.w(), hl0.t + oy + p.h()};
    if (!hp::Inside(free, sc.w, sc.h)) return;  // pushed back on screen by the clamp: not at the docked place
    if (right) CHECK(h.r - p.r == doctest::Approx(ox));  // under the mirrored bars: from the bars' right edge
    else CHECK(p.l - h.l == doctest::Approx(ox));
    CHECK(p.t - h.t == doctest::Approx(oy));
    // On the health part's side, clear of the gear icon (on the other side).
    if (sc.w <= sc.h * 16 / 9 + 0.5 && hl.scale <= 150) CHECK((right ? p.l + p.r > sc.w : p.l + p.r < sc.w));
    if (hl.scale <= 150 && gl.scale <= 150 && pl.scale <= 150)
        CHECK((p.r <= g.l || g.r <= p.l || p.b <= g.t || g.b <= p.t));
}
}  // namespace

TEST_CASE("the potion slots stay docked under the health bars, left and right, in every preset and at every Scale") {
    for (auto& sc : kScreens)
        for (int right = 0; right < 2; ++right) {
            CAPTURE(sc.w);
            CAPTURE(sc.h);
            hp::Part parts[hp::kParts];
            for (int i = 0; i < hp::kParts; ++i) parts[i] = PartFor(kSamples[i], sc);
            for (int level = 0; level < hp::kCount; ++level) {
                CAPTURE(level);
                hp::Layout l[hp::kParts];
                hp::ComputeAll(level, parts, sc.w, sc.h, l);
                if (level != hp::kOriginal) CHECK(l[1].scale == l[0].scale);  // the bars' size, no move of their own
                CHECK(l[1].x == 0);
                CHECK(l[1].y == 0);
                CheckDocked(parts, l[0], l[1], l[2], sc, right);
                for (double dx : {-40.0, 40.0}) CheckDocked(parts, {l[0].x + dx, l[0].y + 10, l[0].scale}, l[1], l[2], sc, right);
            }
            // The hudtest Scale steps (every part at one Scale) and the ends of the range.
            for (double scale : {10.0, 50.0, 80.0, 100.0, 125.0, 150.0, 200.0, 400.0})
                CheckDocked(parts, {0, 0, scale}, {0, 0, scale}, {0, 0, scale}, sc, right);
            // Their own X / Y / Scale move and size them from the docked place.
            CheckDocked(parts, {0, 0, 125}, {12, -6, 80}, {0, 0, 100}, sc, right);
        }
}

TEST_CASE("HealthSide Right at 2560x1440: the potion slots under the bars at the top right (in-game numbers)") {
    // Health 86,20 - 1116,344 and the slot row from 333,226 as the game draws them; mirrored, the slots sit 246 px in
    // from the bars' right end and 206 px down (Large, 125%: 308,258).
    Screen sc{2560, 1440};
    hp::Part parts[hp::kParts];
    for (int i = 0; i < hp::kParts; ++i) parts[i] = PartFor(kSamples[i], sc);
    CHECK(parts[0].def.l == doctest::Approx(86));
    CHECK(parts[1].def.l == doctest::Approx(332).epsilon(0.01));
    for (int level = 0; level < hp::kCount; ++level) {
        CAPTURE(level);
        hp::Layout l[hp::kParts];
        hp::ComputeAll(level, parts, sc.w, sc.h, l);
        hp::Rect h = hp::PlaceSide(parts[0], l[0], sc.w, sc.h, true);
        hp::Rect p = hp::PlaceDockedSide(parts[1], l[1], parts[0], l[0], sc.w, sc.h, true);
        double k = l[0].scale / 100;
        CHECK(h.r - p.r == doctest::Approx(k * (parts[1].def.l - parts[0].def.l)));
        CHECK(p.t - h.t == doctest::Approx(k * (parts[1].def.t - parts[0].def.t)));
        CHECK(p.l > sc.w / 2);
        CHECK(hp::Inside(p, sc.w, sc.h));
    }
    // Every part at 150%: the slots stay under the bars, on screen.
    hp::Rect p = hp::PlaceDockedSide(parts[1], {0, 0, 150}, parts[0], {0, 0, 150}, sc.w, sc.h, true);
    CHECK(hp::Inside(p, sc.w, sc.h));
    CHECK(p.l > sc.w / 2);
}

TEST_CASE("HealthSide Right places health and gear as the exact mirror image, with the same values") {
    for (auto& sc : kScreens)
        for (int level = 0; level < hp::kCount; ++level) {
            CAPTURE(sc.w);
            CAPTURE(sc.h);
            CAPTURE(level);
            hp::Part parts[hp::kParts];
            for (int i = 0; i < hp::kParts; ++i) parts[i] = PartFor(kSamples[i], sc);
            hp::Layout l[hp::kParts];
            hp::ComputeAll(level, parts, sc.w, sc.h, l);
            for (double dx : {0.0, 40.0, -40.0})
                for (double scale : {0.0, 60.0, 150.0}) {
                    hp::Rect r[3];
                    for (int i : {0, 2}) {
                        CAPTURE(i);
                        REQUIRE(hp::MirroredWithHealth(i));
                        hp::Layout li{l[i].x + dx, l[i].y, scale ? scale : l[i].scale};
                        hp::Rect left = hp::PlaceSide(parts[i], li, sc.w, sc.h, false);
                        r[i] = hp::PlaceSide(parts[i], li, sc.w, sc.h, true);
                        hp::Rect back = hp::Mirror(r[i], sc.w);
                        CHECK(back.l == doctest::Approx(left.l));
                        CHECK(back.r == doctest::Approx(left.r));
                        CHECK(back.t == doctest::Approx(left.t));
                        CHECK(back.b == doctest::Approx(left.b));
                        if (left.w() <= sc.w && left.h() <= sc.h) CHECK(hp::Inside(r[i], sc.w, sc.h, 0.01));
                    }
                    if (dx == 0 && scale == 0) {  // health at the top-right, gear at the top-left
                        CHECK(r[0].l + r[0].r > sc.w);
                        CHECK(r[2].l + r[2].r < sc.w);
                    }
                }
            CHECK(hp::MirroredWithHealth(1));
            CHECK_FALSE(hp::MirroredWithHealth(3));
            CHECK_FALSE(hp::MirroredWithHealth(5));
        }
}

TEST_CASE("the gilt and the gem counter (Souls) stay one row in every preset and at every Scale") {
    // Souls = gilt counter (bottom left) + gem / Boatman coin counter right of it on the same baseline (as in the
    // a 2560x1440 screenshot from play: the gem counter ends near 445 units); the group's anchor is its bottom-left.
    for (auto& sc : kScreens) {
        double u = sc.h / 720.0;
        hp::Rect gilt{40 * u, 620 * u, 170 * u, 670 * u}, gem{320 * u, 628 * u, 445 * u, 670 * u};
        hp::Part p;
        p.valid = true;
        p.def = hp::Union(gilt, gem);
        hp::ScaleAnchor(p.def, sc.w, sc.h, p.px, p.py);
        p.unit = u;
        CHECK(p.px == doctest::Approx(gilt.l));
        CHECK(p.py == doctest::Approx(gilt.b));
        std::vector<hp::Layout> layouts;
        for (int level = 0; level < hp::kCount; ++level) layouts.push_back(hp::Compute(level, p, sc.w, sc.h));
        for (double scale : {10.0, 50.0, 80.0, 150.0, 400.0}) layouts.push_back({0, 0, scale});
        layouts.push_back({-hp::kXRange, hp::kYRange, 200});
        for (auto& l : layouts) {
            CAPTURE(sc.w);
            CAPTURE(sc.h);
            CAPTURE(l.x);
            CAPTURE(l.y);
            CAPTURE(l.scale);
            hp::Rect placed = hp::Place(p, l, sc.w, sc.h);
            hp::Rect g = hp::PlacePiece(p.def, placed, l.scale, gilt), c = hp::PlacePiece(p.def, placed, l.scale, gem);
            double k = l.scale / 100;
            CHECK(c.l - g.l == doctest::Approx(k * (gem.l - gilt.l)));
            CHECK(c.b - g.b == doctest::Approx(k * (gem.b - gilt.b)));  // same baseline as in the game
            CHECK(g.w() == doctest::Approx(k * gilt.w()));
            CHECK(c.h() == doctest::Approx(k * gem.h()));
            hp::Rect both = hp::Union(g, c);
            CHECK(both.l == doctest::Approx(placed.l));
            CHECK(both.b == doctest::Approx(placed.b));
            if (placed.w() <= sc.w && placed.h() <= sc.h) {
                CHECK(hp::Inside(g, sc.w, sc.h, 0.01));
                CHECK(hp::Inside(c, sc.w, sc.h, 0.01));
            }
        }
    }
}

TEST_CASE("the HUD layout Preset setting lists the presets and Custom, and its members are the part settings") {
    const settings::Setting* p = Find(L"HUDLayout", L"Preset");
    REQUIRE(p != nullptr);
    REQUIRE(p->choices.size() == hp::kCount + 1);
    for (int i = 0; i <= hp::kCount; ++i) CHECK(std::wstring(p->choices[i]) == hp::kNames[i]);
    CHECK(std::wstring(p->defText) == L"Compact");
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

TEST_CASE("the preset line: a missing line is the default preset while no part was moved") {
    CHECK(hp::kDefault == hp::kCompact);
    CHECK(hp::LineLevel(L"Compact", true) == hp::kCompact);
    CHECK(hp::LineLevel(L"compact", false) == hp::kCompact);  // a preset's own values (fixes/hud.cpp keeps it up to date)
    CHECK(hp::LineLevel(L"Large", true) == hp::kLarge);
    CHECK(hp::LineLevel(L"Custom", true) == hp::kCustom);
    CHECK(hp::LineLevel(L"", true) == hp::kDefault);
    CHECK(hp::LineLevel(nullptr, true) == hp::kDefault);
    CHECK(hp::LineLevel(L"", false) == hp::kCustom);  // an older ini with a part moved: kept as it is
    CHECK(hp::LineLevel(L"Original", true) == hp::kOriginal);
    CHECK(hp::LineLevel(L"Original", false) == hp::kCustom);
    CHECK(hp::LineLevel(L"bogus", true) == hp::kOriginal);
    CHECK(hp::LineLevel(L"bogus", false) == hp::kCustom);
}

// First start with the shipped ini (Preset = Compact, no part values worked out yet): the menu shows Compact, the part
// rows read the game's place (0 / 0 / 100) and stay hidden, and fixes/hud.cpp works Compact out for the screen once
// the parts are first measured (LineLevel is Compact, so UpdatePresets applies it). Without the line the same.
TEST_CASE("a fresh ini comes out as Compact at first start") {
    auto path = std::filesystem::temp_directory_path() / "ds2fix_hudpreset_fresh.ini";
    const settings::Setting* preset = Find(L"HUDLayout", L"Preset");
    const settings::Setting* x = Find(L"HUDLayout", L"HealthX");
    const settings::Setting* sc = Find(L"HUDLayout", L"HealthScale");
    REQUIRE(preset != nullptr);
    REQUIRE(x != nullptr);
    REQUIRE(sc != nullptr);
    for (const char* text : {"[HUDLayout]\nPreset = Compact\n",
                             "[HUDLayout]\nPreset = Compact\nHealthX = 0\nHealthY = 0\nHealthScale = 100\n",
                             "[HUDLayout]\n", ""}) {
        CAPTURE(text);
        std::ofstream(path, std::ios::trunc) << text;
        config::Init(path.wstring());
        CHECK(settings::Read(*preset).text == L"Compact");
        CHECK(hp::LineLevel(config::GetString(L"HUDLayout", L"Preset").c_str(), true) == hp::kCompact);
        CHECK(settings::Read(*x).f == doctest::Approx(0.0f));
        CHECK(settings::Read(*sc).f == doctest::Approx(100.0f));
        CHECK_FALSE(settings::Visible(*x));
        // fixes/hud.cpp applies the line (here without measurements: values kept); a missing line is written down so
        // the preset stays Compact once its values are in.
        settings::ApplyHudLayoutPreset();
        CHECK(config::GetString(L"HUDLayout", L"Preset") == L"Compact");
        CHECK(settings::Read(*preset).text == L"Compact");
    }
    // An older ini without the line but with a part moved keeps its layout (Custom), nothing is worked out.
    std::ofstream(path, std::ios::trunc) << "[HUDLayout]\nHealthX = 40\n";
    config::Init(path.wstring());
    CHECK(settings::Read(*preset).text == L"Custom");
    std::filesystem::remove(path);
}

namespace fixes::hud { extern float g_stubMinimapCorner; }

TEST_CASE("Custom picked on a wide screen keeps the minimap in the corner; the player's own value and the presets' 0 stay") {
    auto path = std::filesystem::temp_directory_path() / "ds2fix_hudpreset_minimap_test.ini";
    const settings::Setting* preset = Find(L"HUDLayout", L"Preset");
    const settings::Setting* mx = Find(L"HUDLayout", L"MinimapX");
    const settings::Setting* hx = Find(L"HUDLayout", L"HealthX");
    REQUIRE(preset != nullptr);
    REQUIRE(mx != nullptr);
    REQUIRE(hx != nullptr);
    auto start = [&](const char* text, float corner) {
        std::ofstream(path, std::ios::trunc) << text;
        config::Init(path.wstring());
        fixes::hud::g_stubMinimapCorner = corner;
    };
    settings::Value custom, v;
    custom.text = L"Custom";
    // The preset row.
    start("[HUDLayout]\nPreset = Compact\n", 220);
    settings::Write(*preset, custom);
    CHECK(settings::Read(*mx).f == doctest::Approx(220.0f));
    CHECK(settings::Read(*preset).text == L"Custom");
    // The player puts it back to 0: stays.
    v.f = 0;
    settings::Write(*mx, v);
    CHECK(settings::Read(*mx).f == 0.0f);
    // Another part moved.
    start("[HUDLayout]\nPreset = Compact\n", 220);
    v.f = 30;
    settings::Write(*hx, v);
    CHECK(settings::Read(*mx).f == doctest::Approx(220.0f));
    CHECK(settings::Read(*preset).text == L"Custom");
    // The minimap itself moved: that value.
    start("[HUDLayout]\nPreset = Compact\n", 220);
    v.f = -300;
    settings::Write(*mx, v);
    CHECK(settings::Read(*mx).f == doctest::Approx(-300.0f));
    // 16:9: nothing written.
    start("[HUDLayout]\nPreset = Compact\n", 0);
    settings::Write(*preset, custom);
    CHECK(settings::Read(*mx).f == 0.0f);
    // Back to a preset: its values are for Custom only.
    start("[HUDLayout]\nPreset = Custom\nMinimapX = 220\n", 0);
    settings::Value o;
    o.text = L"Original";
    settings::Write(*preset, o);
    CHECK(settings::Read(*mx).f == 0.0f);
    CHECK(settings::Read(*preset).text == L"Original");
    std::filesystem::remove(path);
}

TEST_CASE("moving a part by hand turns the HUD preset into Custom (it stays Custom back at the default)") {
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
    CHECK(settings::Visible(*x));  // the part rows show in Custom
    v.f = 0;
    settings::Write(*x, v);
    CHECK(settings::Read(*preset).text == L"Custom");  // rows being edited don't disappear
    CHECK(settings::Visible(*x));
    // Original picked: every part back to the game's place.
    v.f = 55;
    settings::Write(*x, v);
    settings::Value o;
    o.text = L"Original";
    settings::Write(*preset, o);
    CHECK(settings::Read(*x).f == doctest::Approx(0.0f));
    CHECK(settings::Read(*preset).text == L"Original");
    CHECK_FALSE(settings::Visible(*x));  // a preset sets the part rows: hidden
    // The HUD part rows (Auto / Always / Hidden) stay with every preset (reported in play 2026-12-03: Hide Soul Splitter prompt
    // not found with Compact); they apply with any preset (fixes/hud.cpp reads them on their own).
    for (auto* key : {L"HealthBars", L"Potions", L"Gilt", L"GearIcon", L"Minimap", L"ButtonPrompts", L"BossHealth",
                      L"ComboCounter", L"Reticle", L"SplitterPrompt", L"WrathMenu"}) {
        const settings::Setting* h = Find(L"HUD", key);
        REQUIRE(h != nullptr);
        CHECK(h->visible == nullptr);
        CHECK(settings::Visible(*h));
    }
    const settings::Setting* side = Find(L"HUDLayout", L"HealthSide");
    REQUIRE(side != nullptr);
    CHECK(settings::Visible(*side));
    CHECK(std::wstring(side->defText) == L"Top left");
    CHECK(side->choices.size() == 4);
    std::filesystem::remove(path);
}

namespace {
// The HUD as the game draws it at 2560x1440 (in-game run 24, hudtest probe; 720p units = px / 2), in kPartKeys order,
// then the parts that are not movable themselves: the combo counter (follows Health), the Soul Splitter prompt's text
// and the ammo pips (follow Gear) and the minimap. The followers are modelled at their leader's edge on every screen
// (as at 16:9): where the game puts these hudcanvas clips next to an own-SWF box on other aspect ratios is not
// measured.
const Sample kGame[] = {
    {"Health", 17, -25, 558, 187, 0},  // run 26: the medallion's glow runs past the top edge
    {"Potions", 166.5, 113, 269, 164.5, 0},  // modelled at the health part's edge (they are docked to it)
    {"Gear", 1032.5, 14.5, 1241.5, 290.5, 2},
    {"BossHealth", 427, 597, 846, 663, 1},
    {"ButtonPrompts", 982, 557.5, 1322, 595, 1},  // runs past the right edge in the game's own layout
    {"Souls", 91, 613.5, 435.5, 670, 0},          // the gilt + gem counter row
    {"Combo counter", 44.5, 120.5, 289, 303, 0},  // run 26: "x12" with its flames
    {"Splitter prompt", 1011, 157, 1219, 179, 2},
    {"Ammo pips", 944, 61, 1043, 83, 2},
    {"Minimap", 1011, 480, 1184, 653, 1},
    {"Overheat meter", 845, 96, 1050, 138, 2},  // the gun overheat meter left of the ammo pips (follows Gear)
};
// The bars inside the health part (HealthControl_mc.HealthBar_mc + wrathBar_mc; run 26 screenshots, 720p units).
const Sample kBars = {"Bars", 169.5, 45, 460.5, 121.5, 0};
constexpr int kGameRects = static_cast<int>(std::size(kGame));
constexpr int kCombo = 6, kPrompt = 7, kAmmo = 8, kMinimap = 9, kOverheat = 10;
constexpr int kExtras = kGameRects - kCombo;

// Every part of kGame where it ends up with preset `level` (pixels), the health bars on the right or not; `scale` per
// part (the followers': their leader's). `game` = the game's layout (Original, left).
void PlaceGame(int level, const Screen& sc, bool right, hp::Rect (&out)[kGameRects], double (&scale)[kGameRects],
               hp::Rect (&game)[kGameRects]) {
    hp::Part parts[hp::kParts], extra[kGameRects];
    for (int i = 0; i < kGameRects; ++i) extra[i] = PartFor(kGame[i], sc);
    for (int i = 0; i < hp::kParts; ++i) parts[i] = extra[i];
    const int leads[] = {0, 2, 2, -1, 2};  // combo counter, prompt, pips, minimap, overheat meter
    hp::Extra ex[kExtras];
    for (int e = 0; e < kExtras; ++e) ex[e] = {true, extra[kCombo + e].def, leads[e]};
    hp::Layout l[hp::kParts];
    hp::ComputeAll(level, parts, sc.w, sc.h, l, ex, kExtras);
    for (int i = 0; i < hp::kParts; ++i) {
        bool m = right && hp::MirroredWithHealth(i);
        int lead = hp::kLeader[i];
        out[i] = lead >= 0 ? hp::PlaceDockedSide(parts[i], l[i], parts[lead], l[lead], sc.w, sc.h, m)
                           : hp::PlaceSide(parts[i], l[i], sc.w, sc.h, m);
        scale[i] = l[i].scale;
    }
    auto follow = [&](int i, int lead) {
        out[i] = hp::PlaceDockedSide(extra[i], {0, 0, l[lead].scale}, parts[lead], l[lead], sc.w, sc.h, right);
        scale[i] = l[lead].scale;
    };
    follow(kCombo, 0);
    follow(kPrompt, 2);
    follow(kAmmo, 2);
    follow(kOverheat, 2);
    out[kMinimap] = extra[kMinimap].def;
    scale[kMinimap] = 100;
    for (int i = 0; i < kGameRects; ++i) game[i] = extra[i].def;
}
}  // namespace

TEST_CASE("no two HUD parts cover each other more than in the game's layout, every preset, both sides, every screen") {
    for (auto& sc : kScreens)
        for (int right = 0; right < 2; ++right)
            for (int level = 0; level < hp::kCount; ++level) {
                CAPTURE(sc.w);
                CAPTURE(sc.h);
                CAPTURE(right);
                CAPTURE(level);
                hp::Rect r[kGameRects], g[kGameRects];
                double s[kGameRects];
                PlaceGame(level, sc, right, r, s, g);
                for (int a = 0; a < kGameRects; ++a)
                    for (int b = a + 1; b < kGameRects; ++b) {
                        std::string pair = std::string(kGame[a].name) + " / " + kGame[b].name;
                        CAPTURE(pair);
                        CHECK(hp::Clear(r[a], r[b], g[a], g[b], std::max(s[a], s[b]) / 100, 0.5));
                    }
            }
}

TEST_CASE("Large at 2560x1440: the gem counter clear of the boss bar, the combo counter away from the Splitter prompt") {
    Screen sc{2560, 1440};
    for (int right = 0; right < 2; ++right) {
        CAPTURE(right);
        hp::Rect r[kGameRects], g[kGameRects];
        double s[kGameRects];
        PlaceGame(hp::kLarge, sc, right, r, s, g);
        // The boss bar is moved up off the gilt / gem row (it would cover it at 125%), still bottom middle.
        CHECK(r[3].b <= r[5].t + 0.5);
        CHECK((r[3].l + r[3].r) / 2 == doctest::Approx(sc.w / 2).epsilon(0.01));
        CHECK(r[3].t > sc.h / 2);
        CHECK(r[5].w() == doctest::Approx(g[5].w() * 1.25));  // the row keeps its Large size
        // With the bars on the right the combo counter goes with them; the prompt sits under the gear icon.
        CHECK((r[kCombo].l + r[kCombo].r > sc.w) == static_cast<bool>(right));
        CHECK((r[kPrompt].l + r[kPrompt].r < sc.w) == static_cast<bool>(right));
        CHECK(hp::Overlap(r[kCombo].l, r[kCombo].r, r[kPrompt].l, r[kPrompt].r) == 0);
    }
    // The prompt's text mirrored: its left end as far from the left edge as the game's right end is from the right.
    double x0 = 1000, a = -280, b = 240, f = 0.94;
    double x = hp::MirrorTextOrigin(x0, a, b, f, 1280);
    CHECK(x + f * a == doctest::Approx(1280 - (x0 + f * b)));
    CHECK(x + f * b == doctest::Approx(1280 - (x0 + f * a)));
    CHECK(hp::MarginShift(4, 200, 0, 1280, 16) == doctest::Approx(12));
    CHECK(hp::MarginShift(100, 200, 0, 1280, 16) == 0);
}

TEST_CASE("Centered on 21:9 does not push the button prompts further over the minimap than the game has them") {
    // In game Centered pulled the prompts 42 units left and they covered the minimap 513x75 px against the game's
    // 485x75: the minimap's left end lies left of the prompts' left end. Modelled with the minimap there.
    Screen sc{3440, 1440};
    hp::Part parts[hp::kParts];
    for (int i = 0; i < hp::kParts; ++i) parts[i] = PartFor(kGame[i], sc);
    hp::Part mm = PartFor({"Minimap", 830, 480, 1130, 653, 1}, sc);
    hp::Extra ex[1] = {{true, mm.def, -1}};
    hp::Layout plain[hp::kParts], l[hp::kParts];
    for (int i = 0; i < hp::kParts; ++i) plain[i] = hp::Compute(hp::kCentered, parts[i], sc.w, sc.h);
    hp::ComputeAll(hp::kCentered, parts, sc.w, sc.h, l, ex, 1);
    const int bp = 4;
    hp::Rect moved = hp::Place(parts[bp], plain[bp], sc.w, sc.h);
    CHECK_FALSE(hp::Clear(moved, mm.def, parts[bp].def, mm.def, 1, 0.5));  // the plain Centered move covers more
    hp::Rect r = hp::Place(parts[bp], l[bp], sc.w, sc.h);
    CHECK(hp::Clear(r, mm.def, parts[bp].def, mm.def, 1, 0.5));
    CHECK(l[bp].x <= 0);
    CHECK(l[bp].x >= plain[bp].x);
}

TEST_CASE("the Soul Splitter prompt's text is moved off the gear icon when it covers more of it than in the game") {
    hp::Rect icon{100, 0, 300, 200}, gameIcon{900, 0, 1100, 200};
    hp::Rect gameText{800, 150, 1000, 170};  // the game's: 100 wide over the icon, 20 high
    // Mirrored (icon at the left, text running right from under it), at 80%: 80 wide allowed.
    hp::Rect text{120, 130, 280, 146};
    double d = hp::ClearAside(text, icon, gameText, gameIcon, 0.8, 2, 1);
    CHECK(d == doctest::Approx(300 - 80 - 120 + 2));
    hp::Rect moved{text.l + d, text.t, text.r + d, text.b};
    CHECK(hp::Clear(moved, icon, gameText, gameIcon, 0.8));
    // Already no worse than the game's: not moved.
    hp::Rect ok{220, 130, 380, 146};
    CHECK(hp::ClearAside(ok, icon, gameText, gameIcon, 0.8, 2, 1) == 0);
    // The game's side: the text runs left from under the icon.
    hp::Rect left{150, 130, 290, 146};
    double dl = hp::ClearAside(left, icon, gameText, gameIcon, 0.8, 2, -1);
    hp::Rect movedL{left.l - dl, left.t, left.r - dl, left.b};
    CHECK(hp::Clear(movedL, icon, gameText, gameIcon, 0.8));
}

namespace {
// kGame with the cluster in `corner`: every piece where it ends up with preset `level` (pixels), the [HUDLayout] values
// as written to the ini (ComputeCorner) placed as DS2Fix draws them (PlaceCorner / PlaceCornerExtra).
void PlaceGameCorner(int level, int corner, const Screen& sc, hp::Rect (&out)[kGameRects], double (&scale)[kGameRects],
                     hp::Rect (&game)[kGameRects], hp::Layout (&l)[hp::kParts], hp::CornerScene* scene = nullptr) {
    hp::Part parts[hp::kParts], extra[kGameRects];
    for (int i = 0; i < kGameRects; ++i) extra[i] = PartFor(kGame[i], sc);
    for (int i = 0; i < hp::kParts; ++i) parts[i] = extra[i];
    const int leads[] = {0, 2, 2, -1, 2};  // combo counter, prompt, pips, minimap, overheat meter
    hp::Extra ex[kExtras];
    for (int e = 0; e < kExtras; ++e) ex[e] = {true, extra[kCombo + e].def, leads[e]};
    hp::Rect bars = PartFor(kBars, sc).def;
    hp::ComputeCorner(level, corner, parts, sc.w, sc.h, l, ex, kExtras, &bars);
    hp::CornerScene s = hp::SceneOf(corner, parts, ex, kExtras, sc.w, sc.h, &bars);
    if (scene) *scene = s;
    for (int i = 0; i < hp::kParts; ++i) {
        out[i] = hp::PlaceCorner(i, parts, l, s);
        scale[i] = l[i].scale;
    }
    for (int e = 0; e < kExtras; ++e) {
        out[kCombo + e] = hp::PlaceCornerExtra(ex[e], parts, l, s);
        scale[kCombo + e] = leads[e] >= 0 ? l[leads[e]].scale : 100;
    }
    for (int i = 0; i < kGameRects; ++i) game[i] = extra[i].def;
}
}  // namespace

TEST_CASE("HUD corner: the setting's values, old values read as the top corners") {
    CHECK(hp::CornerIndex(L"Top left") == hp::kTopLeft);
    CHECK(hp::CornerIndex(L"bottom RIGHT") == hp::kBottomRight);
    CHECK(hp::CornerIndex(L"Left") == hp::kTopLeft);
    CHECK(hp::CornerIndex(L"Right") == hp::kTopRight);
    CHECK(hp::CornerIndex(L"Middle") == -1);
}

TEST_CASE("HUD corner: Top left / Top right are the game's layout and its mirror image, as HealthSide Left / Right") {
    for (auto& sc : {Screen{1920, 1080}, Screen{1920, 1200}, Screen{2560, 1080}})
        for (int level = 0; level < hp::kCount; ++level)
            for (int right = 0; right < 2; ++right) {
                CAPTURE(sc.w);
                CAPTURE(level);
                CAPTURE(right);
                hp::Rect r[kGameRects], g[kGameRects], r0[kGameRects], g0[kGameRects];
                double s[kGameRects], s0[kGameRects];
                hp::Layout l[hp::kParts];
                PlaceGameCorner(level, right ? hp::kTopRight : hp::kTopLeft, sc, r, s, g, l);
                PlaceGame(level, sc, right, r0, s0, g0);
                for (int i = 0; i < kGameRects; ++i) {
                    CAPTURE(kGame[i].name);
                    CHECK(r[i].l == doctest::Approx(r0[i].l));
                    CHECK(r[i].t == doctest::Approx(r0[i].t));
                    CHECK(r[i].r == doctest::Approx(r0[i].r));
                    CHECK(r[i].b == doctest::Approx(r0[i].b));
                }
            }
}

TEST_CASE("HUD corner: 4 corners x presets x 16:9 / 16:10 / 21:9, on screen and no overlaps beyond the game's own") {
    const Screen screens[] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {1920, 1200}, {2560, 1600}, {2560, 1080}, {3440, 1440}};
    for (auto& sc : screens)
        for (int corner = 0; corner < hp::kCorners; ++corner)
            for (int level = 0; level < hp::kCount; ++level) {
                CAPTURE(sc.w);
                CAPTURE(sc.h);
                CAPTURE(corner);
                CAPTURE(level);
                hp::Rect r[kGameRects], g[kGameRects];
                double s[kGameRects];
                hp::Layout l[hp::kParts];
                hp::CornerScene cs;
                PlaceGameCorner(level, corner, sc, r, s, g, l, &cs);
                for (int i = 0; i < kGameRects; ++i) {
                    CAPTURE(kGame[i].name);
                    // On screen, or no further off it than the game draws it off its own edge (the button prompts
                    // run past the right edge, the medallion's glow past the top: past the bottom when flipped).
                    double over = std::max({0.0, -g[i].l, g[i].r - sc.w, -g[i].t, g[i].b - sc.h}) * std::max(1.0, s[i] / 100);
                    CHECK(r[i].l >= -over - 0.5);
                    CHECK(r[i].r <= sc.w + over + 0.5);
                    CHECK(r[i].t >= -over - 0.5);
                    CHECK(r[i].b <= sc.h + over + 0.5);
                }
                for (int a = 0; a < kGameRects; ++a)
                    for (int b = a + 1; b < kGameRects; ++b) {
                        std::string pair = std::string(kGame[a].name) + " / " + kGame[b].name;
                        CAPTURE(pair);
                        CHECK(hp::Clear(r[a], r[b], g[a], g[b], std::max(s[a], s[b]) / 100, 0.5));
                    }
                if (!hp::CornerBottom(corner)) continue;
                // The cluster at the bottom: the bars in the lower half, the potions above them, the gilt row beside
                // them; the boss bar and the button prompts at the top, the gear icon at the top-left.
                bool right = hp::CornerRight(corner);
                CHECK(r[0].t > sc.h / 2);
                // The potions right on the bars, the combo counter above them, the gilt row beside the bars on their
                // bottom line, all of it on screen.
                hp::Rect bars = hp::PlacePiece(hp::CornerHealth(cs), r[0], s[0], hp::CornerBars(cs));
                CHECK(r[1].b <= bars.t + 0.5);
                CHECK(r[1].b >= bars.t - 12 * sc.h / 720 * s[0] / 100);
                CHECK(r[kCombo].b <= r[1].t + 0.5);
                CHECK((r[5].b == doctest::Approx(bars.b).epsilon(0.01) || r[5].b <= g[kMinimap].t + 0.5));
                CHECK(r[5].b <= sc.h + 0.5);
                CHECK(r[3].b < sc.h / 2);
                CHECK(r[4].b < sc.h / 2);
                CHECK(r[2].r < sc.w / 2);
                CHECK((r[0].l + r[0].r > sc.w) == right);
                CHECK((r[5].l + r[5].r < r[0].l + r[0].r) == right);
                if (corner == hp::kBottomRight) {  // at the bottom edge left of the minimap
                    CHECK(r[0].r <= g[kMinimap].l + 0.5);
                    if (level == hp::kOriginal) CHECK(bars.b <= g[kMinimap].b + 0.5);
                }
            }
}

TEST_CASE("HUD corner: the gear icon stays in line with the health bars on the top edge in every preset") {
    const Screen screens[] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {1920, 1200}, {2560, 1600}, {2560, 1080}, {3440, 1440}};
    for (auto& sc : screens)
        for (int corner : {hp::kTopLeft, hp::kTopRight})
            for (int level = 0; level < hp::kCount; ++level) {
                CAPTURE(sc.w);
                CAPTURE(sc.h);
                CAPTURE(corner);
                CAPTURE(level);
                hp::Rect r[kGameRects], g[kGameRects];
                double s[kGameRects];
                hp::Layout l[hp::kParts];
                PlaceGameCorner(level, corner, sc, r, s, g, l);
                // The tops keep the game's offset, scaled with the parts (same Scale in every preset).
                CHECK(s[0] == s[2]);
                double unit = sc.h / 720.0;
                CHECK(std::fabs((r[2].t - r[0].t) - s[2] / 100 * (g[2].t - g[0].t)) <= unit + 0.5);
            }
}

TEST_CASE("HUD corner: the ammo pips go beside the icon's other side at the game's distance (MirrorBeside)") {
    // The game's layout (hudcanvas stage units): the pips clip at 883 with its pips 60..156 about its origin, left of
    // the gear icon art at 1085..1149 (a 46 unit gap).
    const double baseX = 883, lo = 60, hi = 156, artL = 1085, artR = 1149, cDef = (artL + artR) / 2;
    for (double k : {0.5, 0.8, 1.0, 1.25})
        for (double cNow : {cDef, 100.0, 40.0}) {
            CAPTURE(k);
            CAPTURE(cNow);
            double x = hp::MirrorBeside(baseX, lo, hi, cDef, cNow, k);
            double l = x + k * lo, r = x + k * hi;          // the pips now
            double iconR = cNow + k * (artR - artL) / 2;    // the icon art's right edge now
            CHECK(l > iconR);                                // right of the icon
            CHECK(std::fabs((l - iconR) - k * (artL - (baseX + hi))) < 1e-9);  // the game's gap, scaled
            CHECK(std::fabs((r - l) - k * (hi - lo)) < 1e-9);
        }
    // Same scale, icon in place: the exact mirror image about the icon's centre.
    double x = hp::MirrorBeside(baseX, lo, hi, cDef, cDef, 1.0);
    CHECK(std::fabs((x + lo) - (2 * cDef - (baseX + hi))) < 1e-9);
}

TEST_CASE("the gear icon's measured content stays put through its use flash (SteadyRect)") {
    hp::SteadyRect s;
    const hp::Rect rest{40, 20, 280, 260}, flash{0, 0, 300, 300}, other{50, 30, 290, 270};
    CHECK(s.Step(rest, 0.0));  // the first measure is taken at once
    CHECK(s.cur.t == 20);
    // A measure mid-flash, then rest again: no change.
    CHECK_FALSE(s.Step(flash, 1.0));
    CHECK_FALSE(s.Step(rest, 2.0));
    CHECK(s.cur.t == 20);
    // Flashes caught by two measures in a row (shorter than the hold): no change either.
    CHECK_FALSE(s.Step(flash, 3.0));
    CHECK_FALSE(s.Step(flash, 4.0));
    CHECK_FALSE(s.Step(rest, 5.0));
    CHECK(s.cur.t == 20);
    // Measure noise within the tolerance is the same content.
    CHECK_FALSE(s.Step({40.3, 19.8, 280.2, 260.4}, 6.0));
    CHECK(s.cur.t == 20);
    // A real change (held for the hold time) is taken.
    CHECK_FALSE(s.Step(other, 7.0));
    CHECK_FALSE(s.Step(other, 8.0));
    CHECK(s.Step(other, 9.0));
    CHECK(s.cur.t == 30);
    // A candidate that keeps changing never replaces it.
    CHECK_FALSE(s.Step({0, 0, 300, 300}, 10.0));
    CHECK_FALSE(s.Step({10, 5, 300, 300}, 11.0));
    CHECK_FALSE(s.Step({0, 0, 300, 300}, 12.0));
    CHECK_FALSE(s.Step({10, 5, 300, 300}, 13.0));
    CHECK(s.cur.t == 30);
}

TEST_CASE("HUD corner: the pips' allowed overlap with the gear icon on its other side (FollowerRef)") {
    // Regression suite 2026-12-08 (2560x1440): gear content 2065-2483, art centre 2233, pips 1864-2108, overheat
    // 1662-2122. Mirrored about the art the game's overlaps are 125 and 139 px (measured in the Top right steps).
    hp::Rect gear{2065, 29, 2483, 581}, pips{1864, 112, 2108, 176}, heat{1662, 184, 2122, 287};
    hp::Rect p = hp::FollowerRef(pips, 2233, true), h = hp::FollowerRef(heat, 2233, true);
    CHECK(hp::Overlap(gear.l, gear.r, p.l, p.r) == doctest::Approx(125));
    CHECK(hp::Overlap(gear.l, gear.r, h.l, h.r) == doctest::Approx(139));
    CHECK(p.t == pips.t);
    CHECK(p.b == pips.b);
    // Same side as the game's, or art not measured: the game's rect as it is.
    CHECK(hp::FollowerRef(pips, 2233, false).l == pips.l);
    CHECK(hp::FollowerRef(pips, 0, true).l == pips.l);
}

TEST_CASE("the gear icon's content comes from its art, not from its movie's changing bounds (GearContent)") {
    // Measured in game (2026-12-14, HudActiveGear stage units): the icon art is the same in every pose, the movie's
    // whole bounds are not (rest, after one pause menu, after another).
    const hp::Rect art{143, 48, 207, 112};
    const hp::Rect rest = hp::GearContent({91, 4, 300, 280}, true, art);
    CHECK(hp::Near(rest, hp::GearContent({76.8, 4, 300, 280}, true, art), 0.01));
    CHECK(hp::Near(rest, hp::GearContent({84.7, 0, 300, 276.3}, true, art), 0.01));
    // At rest: the gear icon (91,4..318.4,143) and the Ruin bar (..276.3) around the art.
    CHECK(hp::Near(rest, {91, 4, 318.4, 276.3}, 0.01));
    // Art not measured: the whole movie as before.
    CHECK(hp::Near(hp::GearContent({76.8, 4, 300, 280}, false, art), {76.8, 4, 300, 280}, 0.01));
}

TEST_CASE("wide screens: the gear icon's own place, for the ammo, overheat meter and Soul Splitter prompt beside it") {
    // The game's box for the gear movie in hudcanvas units, as logged 2026-12-18.
    CHECK(hp::GearDrift(941.5, 300, 300, 2560, 1440) == 0);                           // 16:9
    CHECK(hp::GearDrift(1042, 400, 300, 2560, 1080) == doctest::Approx(150.5));       // 21:9: centred in a wider box
    CHECK(hp::GearDrift(1042, 400, 300, 1920, 1200) == 0);                            // narrower than 16:9: the game's own
}

TEST_CASE("wide screens: the potion slots keep their 16:9 distance to the health bars") {
    // The health movie's box as logged 2026-12-17 (600 x 256 stage, centred in it); the slots in the middle 16:9 area.
    struct Case {
        double w, h, boxL, boxW, boxH;
    };
    const double slots = 166.5;  // stage units from the 16:9 area's left edge (kGame)
    for (auto& c : {Case{2560, 1440, -84, 1200, 512}, Case{2560, 1080, -63, 1200, 384}, Case{2560, 1080, -84, 1200, 384},
                    Case{2560, 720, -42, 1200, 256}, Case{3440, 1440, -112, 1612, 512}, Case{1920, 1200, -63, 900, 384}}) {
        CAPTURE(c.w);
        CAPTURE(c.h);
        const double u = c.h / 720, k = std::min(c.boxW / 600, c.boxH / 256);
        const double origin = c.boxL + (c.boxW - 600 * k) / 2, room = (c.w - c.h * 16 / 9) / 2;
        const double drift = hp::HealthDrift(origin, c.w, c.h);
        if (room < 1) {
            CHECK(drift == 0);  // 16:9 and narrower: the game's own distance
            continue;
        }
        hp::Rect f{room + slots * u, 100 * u, room + (slots + 100) * u, 150 * u}, r = hp::BesideHealth(f, drift);
        CHECK((r.l - origin) / u == doctest::Approx(slots - hp::kHealthLeft));
        CHECK(r.w() == doctest::Approx(f.w()));
        CHECK(r.t == f.t);
        // Through the presets: docked under the moved, scaled bars at that distance.
        hp::Part parts[hp::kParts];
        parts[0].valid = parts[1].valid = true;
        parts[0].def = {origin, 10, origin + 600 * u, 10 + 200 * u};
        parts[1].def = f;
        parts[0].unit = parts[1].unit = u;
        parts[0].drift = drift;
        for (auto& p : parts)
            if (p.valid) hp::ScaleAnchor(p.def, c.w, c.h, p.px, p.py);
        hp::Layout l[hp::kParts];
        l[0] = {60, 25, 80};
        l[1] = hp::Follow(l[0]);
        hp::Rect bars = hp::PlaceAny(0, parts, l, c.w, c.h), pot = hp::PlaceAny(1, parts, l, c.w, c.h);
        CHECK((pot.l - bars.l) / (0.8 * u) == doctest::Approx(slots - hp::kHealthLeft));
    }
}
