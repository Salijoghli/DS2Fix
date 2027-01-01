#include <doctest/doctest.h>

#include <cmath>
#include <limits>

#include "turnspeedlogic.h"

namespace {
// The game's stick step for one axis (0x14014D4A4).
float Game(float stick, float dt, float now) {
    const float want = 150.f * stick * std::fabs(stick), step = 900.f * dt;
    if (std::fabs(now - want) <= 0.0001f) return now;
    return now > want ? std::fmax(now - step, want) : std::fmin(now + step, want);
}
}  // namespace

TEST_CASE("Camera turn speed: the game's motion, so many times as fast") {
    for (float speed : {0.5f, 1.f, 1.5f, 3.f})
        for (float stick : {-1.f, -0.4f, 0.f, 0.5f, 1.f}) {
            float game = 0, ours = 0;
            for (int i = 0; i < 20; ++i) {
                game = Game(stick, 1 / 60.f, game);
                ours = Game(turnspeed::Stick(stick, speed), speed / 60.f, ours);
                CHECK(ours == doctest::Approx(game * speed).epsilon(0.001));
            }
        }
}

TEST_CASE("Camera turn speed: its range") {
    CHECK(turnspeed::Clamp(1.f) == 1.f);
    CHECK(turnspeed::Clamp(0.1f) == 0.5f);
    CHECK(turnspeed::Clamp(9.f) == 3.f);
    CHECK(turnspeed::Clamp(std::numeric_limits<float>::quiet_NaN()) == 1.f);
}
