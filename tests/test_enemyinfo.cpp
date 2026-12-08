#include <doctest/doctest.h>

#include <string>

#include "enemyinfologic.h"

using namespace enemyinfo;

TEST_CASE("Boss name: settings text") {
    CHECK(ParseName(L"Top") == NameMode::Top);
    CHECK(ParseName(L"top") == NameMode::Top);
    CHECK(ParseName(L"Game") == NameMode::Game);
    CHECK(ParseName(L"game") == NameMode::Game);
    CHECK(ParseName(L"") == NameMode::Top);  // missing: the default
    CHECK(ParseName(L"Always") == NameMode::Top);  // unknown: the default, as the menu shows it
    CHECK(ParseName(nullptr) == NameMode::Top);
    for (auto c : kNameChoices) CHECK(std::wcscmp(c, kNameChoices[static_cast<int>(ParseName(c))]) == 0);
}

TEST_CASE("Boss name: only for a boss with its bar on screen") {
    CHECK(ShowLabel(NameMode::Top, true, false, true, true));
    CHECK_FALSE(ShowLabel(NameMode::Game, true, false, true, true));
    CHECK_FALSE(ShowLabel(NameMode::Top, false, false, true, true));  // menu, dialogue, cutscene, loading
    CHECK_FALSE(ShowLabel(NameMode::Top, true, true, true, true));    // HUD hidden
    CHECK_FALSE(ShowLabel(NameMode::Top, true, false, false, true));  // no boss (regular enemies: never)
    CHECK_FALSE(ShowLabel(NameMode::Top, true, false, true, false));  // boss bar not shown / hidden
}

namespace {
// A HUD part on screen (pixels) from its place in HUD stage units on a W x H screen (as the HUD layout draws it).
PxRect Px(double w, double h, double l, double t, double r, double b) {
    StageMap m(w, h);
    return {true, l * m.s + m.ox, t * m.s + m.oy, r * m.s + m.ox, b * m.s + m.oy};
}
double Centre(const Placement& p) { return p.y + kLabelHeight * p.scale / 2; }
StageRect Label(const Placement& p, double textW) {
    return {kStageW / 2 - textW * p.scale / 2, p.y, kStageW / 2 + textW * p.scale / 2, p.y + kLabelHeight * p.scale};
}
struct Screen {
    const char* name;
    double w, h;
};
constexpr Screen kScreens[] = {{"16:9", 1920, 1080}, {"16:10", 1920, 1200}, {"21:9", 2560, 1080}, {"4:3", 1600, 1200}};
}  // namespace

TEST_CASE("Boss name: on the top row with the health bars (top corners), every screen and preset scale") {
    const double textW = 140;
    for (auto& sc : kScreens)
        for (double scale : {80.0, 100.0, 130.0})  // Compact, Original, Large
            for (bool right : {false, true}) {     // top left / top right corner
                CAPTURE(sc.name);
                CAPTURE(scale);
                CAPTURE(right);
                double k = scale / 100;
                // Health at one top corner (medallion + bars), gear icon at the other, potions under the health.
                PxRect health = right ? Px(sc.w, sc.h, 1270 - 300 * k, 20, 1270, 20 + 70 * k)
                                      : Px(sc.w, sc.h, 10, 20, 10 + 300 * k, 20 + 70 * k);
                PxRect gear = right ? Px(sc.w, sc.h, 10, 20, 10 + 60 * k, 20 + 60 * k)
                                    : Px(sc.w, sc.h, 1270 - 60 * k, 20, 1270, 20 + 60 * k);
                PxRect potions = right ? Px(sc.w, sc.h, 1270 - 120 * k, 100, 1270, 140)
                                       : Px(sc.w, sc.h, 10, 100, 10 + 120 * k, 140);
                PxRect minimap = Px(sc.w, sc.h, 1100, 560, 1270, 710);
                PxRect avoid[] = {health, potions, gear, minimap};
                StageRect bar{440, 610, 840, 640};  // the game's boss bar: bottom centre
                Placement p = PlaceLabel(sc.w, sc.h, health, scale, gear, scale, avoid, 4, &bar, textW);
                CHECK(p.aligned == AlignedTo::Health);
                CHECK(p.scale == doctest::Approx(k));
                CHECK_FALSE(p.moved);
                CHECK(Centre(p) == doctest::Approx(20 + 35 * k).epsilon(0.001));  // the health part's centre line
                StageMap m(sc.w, sc.h);
                for (auto& r : avoid) CHECK_FALSE(Label(p, textW).Overlaps(m.ToStage(r)));
                CHECK_FALSE(Label(p, textW).Overlaps(bar));
            }
}

TEST_CASE("Boss name: bottom corners line up with the gear icon and keep clear of the boss bar at the top") {
    const double textW = 140;
    for (auto& sc : kScreens)
        for (double scale : {80.0, 100.0, 130.0}) {
            CAPTURE(sc.name);
            CAPTURE(scale);
            double k = scale / 100;
            PxRect health = Px(sc.w, sc.h, 10, 640 - 70 * k, 10 + 300 * k, 640);  // bottom left
            PxRect gear = Px(sc.w, sc.h, 10, 20, 10 + 60 * k, 20 + 60 * k);        // top left
            PxRect avoid[] = {health, gear};
            // Boss bar at the top, clear of the gear icon's line: the name stays on that line.
            StageRect barAside{440, 120, 840, 150};
            Placement p = PlaceLabel(sc.w, sc.h, health, scale, gear, scale, avoid, 2, &barAside, textW);
            CHECK(p.aligned == AlignedTo::Gear);
            CHECK(p.scale == doctest::Approx(k));
            CHECK_FALSE(p.moved);
            CHECK(Centre(p) == doctest::Approx(20 + 30 * k).epsilon(0.001));
            // Boss bar right on that line: the name goes under it, never over it.
            StageRect barOn{440, 30, 840, 60};
            Placement q = PlaceLabel(sc.w, sc.h, health, scale, gear, scale, avoid, 2, &barOn, textW);
            CHECK(q.moved);
            CHECK_FALSE(Label(q, textW).Overlaps(barOn));
            CHECK(q.y == doctest::Approx(60 + kLabelGap));
        }
}

TEST_CASE("Boss name: Custom edits and odd places") {
    const double textW = 200;
    // Health moved by hand to the top centre: the name lines up with it, then moves under it (it would overlap).
    PxRect health = Px(1920, 1080, 500, 20, 800, 90);
    PxRect avoid[] = {health};
    Placement p = PlaceLabel(1920, 1080, health, 100, {}, 100, avoid, 1, nullptr, textW);
    CHECK(p.aligned == AlignedTo::Health);
    CHECK(p.moved);
    CHECK(p.y == doctest::Approx(90 + kLabelGap));
    // Nothing measured yet: plain top, scale 1.
    Placement none = PlaceLabel(1920, 1080, {}, 100, {}, 100, nullptr, 0, nullptr, textW);
    CHECK(none.aligned == AlignedTo::None);
    CHECK(none.y == kLabelTop);
    CHECK(none.scale == 1);
    // Scales out of range are clamped (50 .. 200 %).
    PxRect h2 = Px(1920, 1080, 10, 20, 100, 60);
    CHECK(PlaceLabel(1920, 1080, h2, 10, {}, 100, nullptr, 0, nullptr, textW).scale == doctest::Approx(0.5));
    CHECK(PlaceLabel(1920, 1080, h2, 400, {}, 100, nullptr, 0, nullptr, textW).scale == doctest::Approx(2));
    // 16:10: the stage starts below the screen's top edge; a part above the stage still lines up (y < 0 allowed).
    PxRect high = Px(1920, 1200, 10, -40, 300, -10);
    Placement hp = PlaceLabel(1920, 1200, high, 100, {}, 100, nullptr, 0, nullptr, textW);
    StageMap m(1920, 1200);
    CHECK(hp.y >= m.TopVisible());
}

TEST_CASE("Boss name: the reticle name's style") {
    CHECK(std::string(kReticleFont) == "$MenuFontMedium");  // reticule_focus txtName's font
    CHECK(kReticleNameColor == 0xFF0000);                    // its colour
    CHECK(kNameSize > 10);
    CHECK(kLabelHeight >= kNameSize);
    CHECK(kNameSize == doctest::Approx(34).epsilon(0.02));  // larger than the reticle look (reviewed in game twice)
}

TEST_CASE("Lock-on target only while the reticle is on screen") {
    CHECK(ReticleOn(true, 1.f));
    CHECK_FALSE(ReticleOn(false, 1.f));  // kept a target while hidden
    CHECK_FALSE(ReticleOn(true, 0.f));   // faded out
}

TEST_CASE("Boss name: glyph check tells letters from boxes") {
    CHECK(GlyphsDrawn(96, 30));        // a real font: M much wider than i
    CHECK_FALSE(GlyphsDrawn(54, 54));  // the same box for every letter
    CHECK_FALSE(GlyphsDrawn(60, 50));
    CHECK_FALSE(GlyphsDrawn(0, 0));
}

TEST_CASE("Boss name: horizontally centred between the health part and the gear icon") {
    using namespace enemyinfo;
    // 2560x1440: stage scale 2. Health 40..640 px (stage 20..320), gear 2000..2200 px (stage 1000..1100), both on top.
    PxRect health{true, 40, 20, 640, 160}, gear{true, 2000, 30, 2200, 150};
    Placement p = PlaceLabel(2560, 1440, health, 100, gear, 100, nullptr, 0, nullptr, 100);
    CHECK(p.cx == doctest::Approx((320 + 1000) / 2.0));
    // Mirrored (health on the right): the gap is gear.r .. health.l.
    PxRect healthR{true, 1920, 20, 2520, 160}, gearL{true, 360, 30, 560, 150};
    Placement q = PlaceLabel(2560, 1440, healthR, 100, gearL, 100, nullptr, 0, nullptr, 100);
    CHECK(q.cx == doctest::Approx((280 + 960) / 2.0));
    // Gear at the bottom: plain stage centre.
    PxRect gearB{true, 2000, 1300, 2200, 1420};
    Placement r = PlaceLabel(2560, 1440, health, 100, gearB, 100, nullptr, 0, nullptr, 100);
    CHECK(r.cx == doctest::Approx(kStageW / 2));
}

TEST_CASE("Boss name: the gap's health side is the bars' end, not the whole health part") {
    using namespace enemyinfo;
    // run35 (2560x1440): bars end at 762 px, the health part's box reaches further right; gear icon 2266..2368 px.
    PxRect health{true, 150, 70, 900, 250}, bars{true, 330, 130, 762, 210}, gear{true, 2266, 120, 2368, 230};
    Placement p = PlaceLabel(2560, 1440, health, 100, gear, 100, nullptr, 0, nullptr, 100, &bars);
    CHECK(p.gapL == doctest::Approx(762 / 2.0));
    CHECK(p.gapR == doctest::Approx(2266 / 2.0));
    CHECK(p.cx == doctest::Approx((762 + 2266) / 4.0));  // 757 stage = 1514 px, the gap's middle
    // Without the bars' rect: the health part's edge (as before).
    Placement q = PlaceLabel(2560, 1440, health, 100, gear, 100, nullptr, 0, nullptr, 100);
    CHECK(q.cx == doctest::Approx((900 + 2266) / 4.0));
    // An invalid bars rect counts as none.
    PxRect none;
    CHECK(PlaceLabel(2560, 1440, health, 100, gear, 100, nullptr, 0, nullptr, 100, &none).cx == doctest::Approx(q.cx));
}
