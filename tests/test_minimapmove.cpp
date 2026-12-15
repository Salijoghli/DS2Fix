#include <doctest/doctest.h>

#include <cmath>
#include <utility>

#include "hudpresetlogic.h"
#include "minimaplogic.h"
#include "minimapmovelogic.h"

namespace mv = minimapmove;
namespace ml = minimaplogic;
namespace hp = hudpresets;

namespace {
// The game's HudMinimap properties (constructor 0x14028929C) and the minimap clip's content, stage units (the box
// MapOffset .. MapOffset + MapRadius; the real clip is measured live, any box works the same).
ml::Fields Raw() {
    ml::Fields f;
    f.radiusOffset = -0.00078125f;  // -1 / 1280
    f.mapRadius = 189.0f;
    f.offX = 1044.0f;
    f.offY = 482.0f;
    return f;
}
const hp::Rect kDef{1044, 482, 1044 + 189, 482 + 189};

constexpr std::pair<double, double> kSizes[] = {{2560, 1440}, {1920, 1080}, {1920, 1200}, {3440, 1440},
                                                {2560, 1080}, {3840, 1080}, {1280, 1024}};

// Where the markers' circle lands (pixels) for a w x h window with the minimap moved by `x`.
ml::Circle Pass(const mv::Xform& x, double w, double h) {
    ml::Fields f = ml::GameInit(Raw(), static_cast<float>(w), static_cast<float>(h));
    ml::Placement p;
    REQUIRE(ml::Correct(f, w, h, p, x.k, x.tx, x.ty));
    return ml::PassCircle(p);
}
// The minimap's own circle (pixels) as the movie draws the moved clip.
ml::Circle Drawn(const mv::Xform& x, double w, double h) {
    mv::Circle c = mv::Apply(x, mv::Circle{1044, 482, 189, -1.0});
    return ml::StageCircle(c.offX, c.offY, c.mapRadius, c.ro1280, w, h);
}
}  // namespace

TEST_CASE("Movable minimap: the default values leave the minimap where the game puts it") {
    for (auto [w, h] : kSizes) {
        CAPTURE(w);
        CAPTURE(h);
        mv::Xform x = mv::Compute(kDef, {0, 0, 100}, w, h);
        CHECK(x.Identity());
        // The marker placement is exactly the one without a move (at 16:9: the game's own numbers).
        ml::Fields f = ml::GameInit(Raw(), static_cast<float>(w), static_cast<float>(h));
        ml::Placement a, b;
        REQUIRE(ml::Correct(f, w, h, a));
        REQUIRE(ml::Correct(f, w, h, b, x.k, x.tx, x.ty));
        CHECK_FALSE(ml::Differs(a, b, 0));
    }
    // A default move changes nothing about the clip either.
    mv::ClipXform c = mv::Apply(mv::Xform{}, mv::ClipXform{1044, 482, 100, 100});
    CHECK(c.x == 1044);
    CHECK(c.y == 482);
    CHECK(c.sx == 100);
    CHECK(c.sy == 100);
}

TEST_CASE("Movable minimap: only Custom uses the ini values; the scale is clamped to the settings' range") {
    hp::Layout ini{-300, -100, 150};
    CHECK(mv::IsDefault(mv::InUse(false, ini)));
    hp::Layout l = mv::InUse(true, ini);
    CHECK(l.x == -300);
    CHECK(l.y == -100);
    CHECK(l.scale == 150);
    CHECK(mv::InUse(true, {0, 0, 1000}).scale == hp::kScaleMax);
    CHECK(mv::InUse(true, {0, 0, 1}).scale == hp::kScaleMin);
    CHECK(mv::InUse(true, {NAN, 0, NAN}).scale == 100);
    CHECK(mv::InUse(true, {NAN, 0, 100}).x == 0);
}

TEST_CASE("Movable minimap: X / Y move it by that many stage units") {
    for (auto [w, h] : kSizes) {
        CAPTURE(w);
        CAPTURE(h);
        mv::Xform x = mv::Compute(kDef, {-500, -200, 100}, w, h);
        CHECK(x.k == doctest::Approx(1));
        CHECK(x.tx == doctest::Approx(-500));
        CHECK(x.ty == doctest::Approx(-200));
        hp::Rect r = mv::Apply(x, kDef);
        CHECK(r.l == doctest::Approx(kDef.l - 500));
        CHECK(r.t == doctest::Approx(kDef.t - 200));
    }
}

TEST_CASE("Movable minimap: Scale grows it from its bottom-right corner (its anchor, as for the other parts)") {
    for (auto [w, h] : kSizes) {
        CAPTURE(w);
        CAPTURE(h);
        for (double sc : {50.0, 75.0, 150.0, 200.0}) {
            CAPTURE(sc);
            mv::Xform x = mv::Compute(kDef, {0, 0, sc}, w, h);
            hp::Rect r = mv::Apply(x, kDef);
            CHECK(x.k == doctest::Approx(sc / 100));
            CHECK(r.r == doctest::Approx(kDef.r));
            CHECK(r.b == doctest::Approx(kDef.b));
            CHECK(r.w() == doctest::Approx(kDef.w() * sc / 100));
        }
    }
}

TEST_CASE("Movable minimap: it never leaves the screen") {
    for (auto [w, h] : kSizes) {
        CAPTURE(w);
        CAPTURE(h);
        for (hp::Layout l : {hp::Layout{1280, 720, 100}, hp::Layout{-1280, -720, 100}, hp::Layout{-1280, 0, 300},
                             hp::Layout{300, 300, 250}}) {
            CAPTURE(l.x);
            CAPTURE(l.y);
            CAPTURE(l.scale);
            hp::Rect px = mv::ToPixels(mv::Apply(mv::Compute(kDef, l, w, h), kDef), w, h);
            CHECK(hp::Inside(px, w, h, 1e-6));
        }
    }
}

TEST_CASE("Movable minimap: the markers' circle stays on the moved minimap at every place, scale and screen shape") {
    for (auto [w, h] : kSizes) {
        CAPTURE(w);
        CAPTURE(h);
        for (hp::Layout l : {hp::Layout{0, 0, 100}, hp::Layout{-900, 0, 100}, hp::Layout{0, -400, 100},
                             hp::Layout{-1000, -450, 60}, hp::Layout{0, 0, 180}, hp::Layout{-400, -200, 140},
                             hp::Layout{200, 200, 300}}) {
            CAPTURE(l.x);
            CAPTURE(l.y);
            CAPTURE(l.scale);
            mv::Xform x = mv::Compute(kDef, l, w, h);
            ml::Circle pass = Pass(x, w, h), drawn = Drawn(x, w, h);
            CHECK(pass.x == doctest::Approx(drawn.x).epsilon(1e-5));
            CHECK(pass.y == doctest::Approx(drawn.y).epsilon(1e-5));
            CHECK(pass.r == doctest::Approx(drawn.r).epsilon(1e-5));
            // and the circle sits in the moved clip's content, centred as at the game's place
            hp::Rect px = mv::ToPixels(mv::Apply(x, kDef), w, h);
            CHECK(pass.x == doctest::Approx((px.l + px.r) / 2).epsilon(1e-5));
            CHECK(pass.y == doctest::Approx((px.t + px.b) / 2).epsilon(1e-5));
            CHECK(pass.r <= px.w() / 2 + 1e-3);
        }
    }
}

TEST_CASE("Movable minimap: a moved minimap uses DS2Fix's placement at 16:9 too; the clip's transform goes through M") {
    mv::Xform x = mv::Compute(kDef, {-600, 0, 100}, 2560, 1440);
    ml::Fields f = ml::GameInit(Raw(), 2560, 1440);
    ml::Placement p;
    REQUIRE(ml::Correct(f, 2560, 1440, p, x.k, x.tx, x.ty));
    CHECK(ml::Differs(ml::Of(f), p));
    CHECK(p.x == doctest::Approx(2 * (1044 - 600)));  // 2 px per stage unit at 1440p
    // A point of the clip in its own units lands where M puts the same point of the stage.
    mv::Xform m = mv::Compute(kDef, {-300, -100, 150}, 3440, 1440);
    mv::ClipXform base{1000, 450, 80, 80}, c = mv::Apply(m, base);
    double lx = 50, ly = 30;  // clip-local
    double sx = base.x + base.sx / 100 * lx, sy = base.y + base.sy / 100 * ly;
    CHECK(c.x + c.sx / 100 * lx == doctest::Approx(m.X(sx)));
    CHECK(c.y + c.sy / 100 * ly == doctest::Approx(m.Y(sy)));
}

TEST_CASE("Movable minimap: its keys count as HUD layout members (moving it shows Custom)") {
    CHECK(hp::IsMember(L"HUDLayout", L"MinimapX"));
    CHECK(hp::IsMember(L"HUDLayout", L"MinimapY"));
    CHECK(hp::IsMember(L"HUDLayout", L"MinimapScale"));
    CHECK_FALSE(hp::IsMember(L"HUDLayout", L"Minimap"));
    CHECK_FALSE(hp::IsMember(L"HUD", L"MinimapX"));
}
