#include <doctest/doctest.h>

#include <cmath>
#include <limits>

#include "shadowlogic.h"

using shadowlogic::PulledNear;

TEST_CASE("sun cascade near plane: pulled back toward the shadow camera") {
    CHECK(PulledNear(19500.0f, 1e30f) == 0.0f);   // the fix: all the way to the shadow camera
    CHECK(PulledNear(19500.0f, 4000.0f) == 15500.0f);
    CHECK(PulledNear(300.0f, 4000.0f) == 0.0f);   // never behind the shadow camera
}

TEST_CASE("sun cascade near plane: the game's value kept when there is nothing to do") {
    CHECK(PulledNear(0.0f, 1e30f) == 0.0f);        // already at the shadow camera
    CHECK(PulledNear(19500.0f, 0.0f) == 19500.0f);  // no pull
    CHECK(PulledNear(19500.0f, -1.0f) == 19500.0f);
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(std::isnan(PulledNear(nan, 1e30f)));      // a bad fit is left to the game
    CHECK(PulledNear(19500.0f, nan) == 19500.0f);
}

