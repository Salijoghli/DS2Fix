#include <doctest/doctest.h>

#include <cmath>

#include "horseaimlogic.h"

using namespace horseaim;

TEST_CASE("horse aim: the riding camera's distance with the game's side offset kept") {
    // Camera 300 from the focus point, side 60, up 0: along the back axis sqrt(300^2 - 60^2).
    CHECK(DistanceFor(300.0f, 60.0f, 0.0f) == doctest::Approx(293.94f).epsilon(1e-4));
    CHECK(DistanceFor(300.0f, 60.0f, 20.0f) == doctest::Approx(std::sqrt(300.0f * 300.0f - 3600.0f - 400.0f)));
    // The kept offsets put the camera exactly that far from the focus point.
    float d = DistanceFor(250.0f, 60.0f, 10.0f);
    CHECK(std::sqrt(d * d + 60.0f * 60.0f + 10.0f * 10.0f) == doctest::Approx(250.0f));
    // Bad samples: none.
    CHECK(std::isnan(DistanceFor(NAN, 60.0f, 0.0f)));
    CHECK(std::isnan(DistanceFor(0.0f, 60.0f, 0.0f)));
    CHECK(std::isnan(DistanceFor(5000.0f, 60.0f, 0.0f)));
    CHECK(std::isnan(DistanceFor(50.0f, 60.0f, 0.0f)));  // the side offset alone is farther
}

TEST_CASE("horse aim: no zoom, no FOV change, the over-the-shoulder offset stays") {
    const View game{150.0f, 60.0f, 0.0f, 55.0f};
    View v = Targets(game, 290.0f, 62.0f, 200.0f);
    CHECK(v.zoom == doctest::Approx(290.0f));  // the riding camera's distance
    CHECK(v.fov == doctest::Approx(62.0f));    // ... and FOV
    CHECK(v.side == 60.0f);                    // the game's side offset: the aim ray clears Death and Despair
    CHECK(v.up == 0.0f);
    // A riding camera closer or narrower than the game's aim camera: kept as it is too (no change at all).
    v = Targets(game, 100.0f, 40.0f, 200.0f);
    CHECK(v.zoom == doctest::Approx(100.0f));
    CHECK(v.fov == doctest::Approx(40.0f));
    // A FOV sample out of range: the game's.
    CHECK(Targets(game, 290.0f, 5.0f, 200.0f).fov == doctest::Approx(55.0f));
    // No riding sample: the on-foot distance, the game's FOV.
    v = Targets(game, NAN, NAN, 200.0f);
    CHECK(v.zoom == doctest::Approx(200.0f));
    CHECK(v.fov == doctest::Approx(55.0f));
    v = Targets(game, NAN, 300.0f, NAN);  // nothing usable at all: the game's own values
    CHECK(v.zoom == doctest::Approx(150.0f));
    CHECK(v.fov == doctest::Approx(55.0f));
}
