#include <doctest/doctest.h>

#include <cmath>
#include <utility>

#include "minimaplogic.h"

using namespace minimaplogic;

namespace {
// The game's defaults (HudMinimap constructor 0x14028929C).
Fields Raw() {
    Fields f;
    f.radiusOffset = -0.00078125f;  // -1 / 1280
    f.mapRadius = 189.0f;
    f.offX = 1044.0f;
    f.offY = 482.0f;
    return f;
}

// The game's init at w x h, then what the fix would put in (false: nothing, the game's numbers stay).
bool FixAt(float w, float h, Placement& game, Placement& fixed) {
    Fields f = GameInit(Raw(), w, h);
    game = Of(f);
    REQUIRE(Correct(f, w, h, fixed));
    return Differs(game, fixed);
}

// The circle the markers are drawn in (pass) against the circle the movie draws the minimap in (stage), pixels.
void CheckOnMinimap(const Placement& p, double w, double h, double tol = 1e-3) {
    Circle pass = PassCircle(p);
    Circle real = StageCircle(1044, 482, 189, -1.0, w, h);
    CHECK(std::fabs(pass.x - real.x) <= tol);
    CHECK(std::fabs(pass.y - real.y) <= tol);
    CHECK(std::fabs(pass.r - real.r) <= tol);
}
}  // namespace

TEST_CASE("Minimap markers: 16:9 keeps the game's numbers untouched") {
    for (auto [w, h] : {std::pair{1280.f, 720.f}, {1920.f, 1080.f}, {2560.f, 1440.f}, {3840.f, 2160.f}, {1600.f, 900.f},
                        {1366.f, 768.f}, {1360.f, 768.f}}) {
        CAPTURE(w);
        CAPTURE(h);
        Placement game, fixed;
        CHECK_FALSE(FixAt(w, h, game, fixed));
        CheckOnMinimap(game, w, h, 0.5);  // the game is right there (1366x768, a hair wider: 0.2 px)
    }
}

TEST_CASE("Minimap markers: narrower than 16:9 (16:10, 4:3, 5:4) the game is right and nothing changes") {
    for (auto [w, h] : {std::pair{1920.f, 1200.f}, {2560.f, 1600.f}, {1680.f, 1050.f}, {1024.f, 768.f}, {1280.f, 1024.f}}) {
        CAPTURE(w);
        CAPTURE(h);
        Placement game, fixed;
        CHECK_FALSE(FixAt(w, h, game, fixed));
        CheckOnMinimap(game, w, h);
    }
}

TEST_CASE("Minimap markers: 16:10 values (vertically centred stage)") {
    Placement game, fixed;
    FixAt(1920, 1200, game, fixed);
    CHECK(game.radius == doctest::Approx(283.5));        // 1.5 * 189
    CHECK(game.x == doctest::Approx(1566.0));            // 1.5 * 1044
    CHECK(game.y == doctest::Approx(723.0 + 60.0));      // 1.5 * 482 + (1200 - 1080) / 2
    CHECK(game.radiusOffset == doctest::Approx(-1.5));   // -1/1280 * 1920
}

TEST_CASE("Minimap markers: 21:9 is corrected onto the minimap") {
    for (auto [w, h] : {std::pair{2560.f, 1080.f}, {3440.f, 1440.f}, {1920.f, 800.f}}) {
        CAPTURE(w);
        CAPTURE(h);
        Placement game, fixed;
        CHECK(FixAt(w, h, game, fixed));
        CheckOnMinimap(fixed, w, h);
        // The game's markers: too far right, ring too large, not on the minimap.
        Circle g = PassCircle(game), real = StageCircle(1044, 482, 189, -1.0, w, h);
        CHECK(g.x > real.x + 50);
        CHECK(g.r > real.r * 1.2);
    }
    Placement game, fixed;
    FixAt(2560, 1080, game, fixed);
    // 2560x1080: the stage is 1.5x and centred (320 px each side); the game used 2x and 180 px up.
    CHECK(fixed.radius == doctest::Approx(283.5));
    CHECK(fixed.x == doctest::Approx(320.0 + 1.5 * 1044));
    CHECK(fixed.y == doctest::Approx(1.5 * 482));
    CHECK(fixed.radiusOffset == doctest::Approx(-1.5));
    CHECK(game.radius == doctest::Approx(378.0));
    CHECK(game.x == doctest::Approx(2088.0));
    CHECK(game.y == doctest::Approx(964.0 - 180.0));
}

TEST_CASE("Minimap markers: 32:9 is corrected onto the minimap") {
    for (auto [w, h] : {std::pair{3840.f, 1080.f}, {5120.f, 1440.f}}) {
        CAPTURE(w);
        CAPTURE(h);
        Placement game, fixed;
        CHECK(FixAt(w, h, game, fixed));
        CheckOnMinimap(fixed, w, h);
    }
    Placement game, fixed;
    FixAt(5120, 1440, game, fixed);
    CHECK(fixed.x == doctest::Approx(1280.0 + 2.0 * 1044));
    CHECK(fixed.radius == doctest::Approx(378.0));
    CHECK(game.radius == doctest::Approx(756.0));  // twice the minimap's size
}

TEST_CASE("Minimap markers: other MapOffset / MapRadius / RadiusOffset values are kept in proportion") {
    Fields raw;
    raw.radiusOffset = 0.004f;
    raw.mapRadius = 150.0f;
    raw.offX = 100.0f;
    raw.offY = 40.0f;
    Fields f = GameInit(raw, 2560, 1080);
    Placement p;
    REQUIRE(Correct(f, 2560, 1080, p));
    Circle pass = PassCircle(p), real = StageCircle(100, 40, 150, 0.004 * 1280, 2560, 1080);
    CHECK(pass.x == doctest::Approx(real.x));
    CHECK(pass.y == doctest::Approx(real.y));
    CHECK(pass.r == doctest::Approx(real.r));
}

TEST_CASE("Minimap markers: a stale init (made at another size) is corrected for the current size") {
    Fields f = GameInit(Raw(), 2560, 1080);  // the window changed to 16:9 without a new init
    Placement p;
    REQUIRE(Correct(f, 1920, 1080, p));
    CHECK(Differs(Of(f), p));
    CheckOnMinimap(p, 1920, 1080);
    CHECK_FALSE(Differs(Of(GameInit(Raw(), 1920, 1080)), p));  // = what a fresh init at 1920x1080 gives
}

TEST_CASE("Minimap markers: unreadable fields are left alone") {
    Fields f = GameInit(Raw(), 2560, 1080);
    Placement p;
    Fields zero = f;
    zero.mapRadius = 0;
    CHECK_FALSE(Correct(zero, 2560, 1080, p));
    zero = f;
    zero.radius = 0;
    CHECK_FALSE(Correct(zero, 2560, 1080, p));
    CHECK_FALSE(Correct(f, 0, 1080, p));
}

TEST_CASE("Minimap probe: visibleRect mapping and outside test") {
    // 2560x1080 with the 1280x720 stage shown whole: visibleRect -213.3, 0, 1706.7 x 720.
    StageMap m = FromVisibleRect(-1280.0 / 6, 0, 1280.0 * 4 / 3, 720, 2560, 1080);
    StageMap s = ShowAll(2560, 1080);
    CHECK(m.X(1044) == doctest::Approx(s.X(1044)));
    CHECK(m.Y(482) == doctest::Approx(s.Y(482)));
    Circle c{100, 100, 50};
    CHECK_FALSE(Outside(140, 100, c, 2));
    CHECK_FALSE(Outside(151, 100, c, 2));
    CHECK(Outside(153, 100, c, 2));
}

TEST_CASE("Minimap markers: aspect check (16:10 and 16:9 are not wide)") {
    CHECK_FALSE(Wide(1920, 1200));
    CHECK_FALSE(Wide(2560, 1600));
    CHECK_FALSE(Wide(1920, 1080));
    CHECK_FALSE(Wide(2560, 1440));
    CHECK_FALSE(Wide(1366, 768));
    CHECK(Wide(2560, 1080));
    CHECK(Wide(3440, 1440));
    CHECK(Wide(3840, 1080));
}

TEST_CASE("Minimap markers: after a live change to 16:10 the fix gives the game's fresh 16:10 placement") {
    // Started at 2560x1440, changed live to 1920x1200: the game keeps its 2560x1440 values.
    Fields kept = GameInit(Raw(), 2560, 1440);
    Placement fresh, fixed;
    REQUIRE(FreshGame(kept, 1920, 1200, fresh));
    REQUIRE(Correct(kept, 1920, 1200, fixed));
    CHECK(Differs(Of(kept), fixed));  // the kept values are wrong for 16:10: the fix writes
    CHECK_FALSE(Differs(fresh, fixed, 1e-3));  // and what it writes is exactly the fresh init's
    Placement direct = Of(GameInit(Raw(), 1920, 1200));
    CHECK_FALSE(Differs(direct, fresh, 1e-3));
    // Started fresh at 16:10: nothing to do.
    Fields started = GameInit(Raw(), 1920, 1200);
    REQUIRE(Correct(started, 1920, 1200, fixed));
    CHECK_FALSE(Differs(Of(started), fixed));
    // 16:9 sizes the same way, 2560x1440 -> 1920x1080 -> 1280x720.
    for (auto [w, h] : {std::pair{1920.f, 1080.f}, {1280.f, 720.f}, {1024.f, 768.f}}) {
        CAPTURE(w);
        REQUIRE(FreshGame(kept, w, h, fresh));
        REQUIRE(Correct(kept, w, h, fixed));
        CHECK_FALSE(Differs(fresh, fixed, 1e-3));
    }
}

TEST_CASE("the probe's live sizes fit the monitor and keep their shape") {
    // The regression run's sizes on a 2560x1440 monitor: 21:9 and 16:10 fit, 32:9 becomes 2560x720.
    FitSize a = FitToMonitor(2560, 1080, 2560, 1440), b = FitToMonitor(3840, 1080, 2560, 1440),
            c = FitToMonitor(1920, 1200, 2560, 1440);
    CHECK((a.w == 2560 && a.h == 1080 && !a.changed));
    CHECK((b.w == 2560 && b.h == 720 && b.changed));
    CHECK((c.w == 1920 && c.h == 1200 && !c.changed));
    // A 1920x1080 monitor: every size shrinks to fit, the aspect within 1 %.
    for (auto [w, h] : {std::pair{2560, 1080}, {3840, 1080}, {1920, 1200}, {2560, 1440}}) {
        FitSize f = FitToMonitor(w, h, 1920, 1080);
        CAPTURE(w);
        CHECK(f.w <= 1920);
        CHECK(f.h <= 1080);
        CHECK(f.w % 2 == 0);
        CHECK(f.h % 2 == 0);
        CHECK(static_cast<double>(f.w) / f.h == doctest::Approx(static_cast<double>(w) / h).epsilon(0.01));
        CHECK(f.changed);
    }
    // Unknown monitor: as asked.
    FitSize u = FitToMonitor(3840, 1080, 0, 0);
    CHECK((u.w == 3840 && u.h == 1080 && !u.changed));
}
