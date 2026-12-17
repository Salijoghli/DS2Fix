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

TEST_CASE("Minimap in the corner: its 16:9 distance to the real right edge on wide screens, every preset but Centered") {
    CHECK(mv::InCorner(hp::kOriginal));
    CHECK(mv::InCorner(hp::kCompact));
    CHECK(mv::InCorner(hp::kLarge));
    CHECK_FALSE(mv::InCorner(hp::kCentered));
    CHECK_FALSE(mv::InCorner(hp::kCustom));
    const hp::Rect def{968, 428, 1224.5, 686};  // measured: 1936,856 - 2449,1372 at 2560x1440
    for (auto [w, h] : {std::pair{3440., 1440.}, {2560., 1080.}, {3840., 1080.}, {2560., 720.}, {5120., 1440.}}) {
        CAPTURE(w);
        CAPTURE(h);
        const double s = h / 720;
        mv::Xform x = mv::Compute(def, {}, w, h, true);
        CHECK(x.k == 1);
        CHECK(x.ty == 0);
        hp::Rect px = mv::ToPixels(mv::Apply(x, def), w, h);
        CHECK(w - px.r == doctest::Approx((1280 - 1224.5) * s));
        CHECK(h - px.b == doctest::Approx((720 - 686) * s));
        CHECK(px.w() == doctest::Approx(256.5 * s));
        CHECK(mv::Compute(def, {}, w, h, false).Identity());  // Centered: the middle 16:9 area, as the game
        // The markers' ring is on it.
        ml::Circle pass = Pass(x, w, h), drawn = Drawn(x, w, h);
        CHECK(pass.x == doctest::Approx(drawn.x).epsilon(1e-5));
        CHECK(pass.y == doctest::Approx(drawn.y).epsilon(1e-5));
        CHECK(pass.r == doctest::Approx(drawn.r).epsilon(1e-5));
        // The player's own values count from the game's place, with or without the corner.
        mv::Xform own = mv::Compute(def, {-300, -100, 150}, w, h), own2 = mv::Compute(def, {-300, -100, 150}, w, h, true);
        CHECK(own.tx == own2.tx);
        CHECK(own.k == own2.k);
        // Custom taken over from the corner (whole units): the same place within one unit.
        mv::Xform kept = mv::Compute(def, {std::round(mv::CornerShift(w, h)), 0, 100}, w, h);
        CHECK(std::fabs(kept.tx - x.tx) <= 0.5);
    }
}

TEST_CASE("Minimap in the corner: nothing moves at 16:9 and on narrower screens, also after a wide one") {
    for (auto [w, h] : {std::pair{2560., 1440.}, {1920., 1080.}, {1366., 768.}, {1920., 1200.}, {1024., 768.}, {1280., 1024.}}) {
        CAPTURE(w);
        CAPTURE(h);
        CHECK(mv::CornerShift(w, h) == 0);
        mv::Xform x = mv::Compute(kDef, {}, w, h, true);
        CHECK(x.k == 1);
        CHECK(x.tx == 0);
        CHECK(x.ty == 0);
    }
    CHECK(mv::CornerShift(0, 0) == 0);
    // A place measured on one screen, drawn on another; and a drawn rect taken back to the game's place.
    const hp::Rect at1440{1936, 856, 2449, 1372};
    hp::Rect wide = mv::DrawnAt(at1440, 2560, 1440, {}, true, 3440, 1440);
    CHECK(wide.r == doctest::Approx(3440 - 111));
    CHECK(wide.t == doctest::Approx(856));
    hp::Rect back = mv::DrawnAt({2376, 856, 2889, 1372}, 3440, 1440, {}, true, 2560, 1440);
    CHECK(back.l == doctest::Approx(1936));
    CHECK(back.r == doctest::Approx(2449));
    mv::Xform m = mv::Compute(kDef, {-300, -100, 150}, 3440, 1440);
    hp::Rect u = mv::Undo(m, mv::Apply(m, kDef));
    CHECK(u.l == doctest::Approx(kDef.l));
    CHECK(u.b == doctest::Approx(kDef.b));
}

TEST_CASE("Minimap in the corner: the presets keep the button prompts as they are, Bottom right goes left of it") {
    // Measured in game at 3440x1440 (2026-12-17).
    const double w = 3440, h = 1440;
    auto part = [&](hp::Rect d) {
        hp::Part p;
        p.valid = true;
        p.def = d;
        p.unit = 2;
        hp::ScaleAnchor(d, w, h, p.px, p.py);
        return p;
    };
    hp::Part parts[hp::kParts];
    parts[0] = part({94, -50, 1294, 374});
    parts[4] = part({2404, 1115, 3084, 1190});
    const hp::Rect game{2376, 856, 2889, 1372};
    hp::Extra ex[1] = {{true, game, -1}};
    for (int level : {hp::kCompact, hp::kLarge}) {
        CAPTURE(level);
        hp::Layout before[hp::kParts], after[hp::kParts];
        ex[0].placed = false;
        hp::ComputeAll(level, parts, w, h, before, ex, 1);
        ex[0].placed = true;
        ex[0].at = mv::DrawnAt(game, w, h, {}, true, w, h);
        CHECK(ex[0].at.r == doctest::Approx(3440 - 111));
        hp::ComputeAll(level, parts, w, h, after, ex, 1);
        CHECK(after[4].x == before[4].x);
        CHECK(after[4].y == before[4].y);
        hp::Rect r = hp::Place(parts[4], after[4], w, h);
        CHECK(hp::Clear(r, ex[0].at, parts[4].def, game, after[4].scale > 100 ? after[4].scale / 100 : 1, 0.5));
    }
    hp::CornerScene sc = hp::SceneOf(hp::kBottomRight, parts, ex, 1, w, h);
    CHECK(sc.minimap.r == doctest::Approx(3440 - 111));
    CHECK(hp::CornerHealth(sc).r <= sc.minimap.l);
    CHECK(hp::CornerHealth(sc).r > game.l);  // no longer left of where the game has it
}
