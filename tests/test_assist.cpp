#include <doctest/doctest.h>

#include <cfloat>
#include <cmath>

#include "assistlogic.h"

using namespace assistlogic;

namespace {
Hit EnemyHit(float damage, float maxHealth = 1000) {
    Hit h;
    h.damage = damage;
    h.counts = true;
    h.maxHealth = maxHealth;
    return h;
}
}  // namespace

TEST_CASE("assist: percent settings become factors within their range") {
    CHECK(Factor(100, kTakenMin, kTakenMax) == doctest::Approx(1.0f));
    CHECK(Factor(50, kTakenMin, kTakenMax) == doctest::Approx(0.5f));
    CHECK(Factor(10, kTakenMin, kTakenMax) == doctest::Approx(0.25f));  // clamped to the range
    CHECK(Factor(500, kDealtMin, kDealtMax) == doctest::Approx(3.0f));
    CHECK(Factor(NAN, kDealtMin, kDealtMax) == 1.0f);
    CHECK(Factor(INFINITY, kDealtMin, kDealtMax) == 1.0f);
    CHECK(Factor(-5, kDealtMin, kDealtMax) == doctest::Approx(0.5f));
}

TEST_CASE("assist: hits in the scaled direction are scaled at every factor of the range") {
    for (float pct = kTakenMin; pct <= kDealtMax; pct += 5) {
        float f = pct / 100.0f;
        CAPTURE(pct);
        CHECK(ScaleHit(EnemyHit(200), f) == doctest::Approx(200 * f));
        CHECK(ScaleHit(EnemyHit(0.5f), f) > 0);  // never 0 from a real hit
    }
}

TEST_CASE("assist: the game's damage is kept where scaling must not apply") {
    // factor 1, or a hit not in the scaled direction (falls, traps: no enemy character behind them)
    CHECK(ScaleHit(EnemyHit(200), 1.0f) == 200);
    Hit world = EnemyHit(200);
    world.counts = false;
    CHECK(ScaleHit(world, 0.25f) == 200);
    CHECK(ScaleHit(world, 3.0f) == 200);
    // set-to-value hits
    Hit set = EnemyHit(200);
    set.kind = kKindSetToAttribute;
    CHECK(ScaleHit(set, 0.5f) == 200);
    // never a heal, 0 stays 0, not a number stays as it is
    CHECK(ScaleHit(EnemyHit(-50), 0.5f) == -50);
    CHECK(ScaleHit(EnemyHit(-50), 3.0f) == -50);
    CHECK(ScaleHit(EnemyHit(0), 3.0f) == 0);
    CHECK(std::isnan(ScaleHit(EnemyHit(NAN), 0.5f)));
    CHECK(ScaleHit(EnemyHit(INFINITY), 0.5f) == INFINITY);
    // a bad factor
    CHECK(ScaleHit(EnemyHit(200), 0.0f) == 200);
    CHECK(ScaleHit(EnemyHit(200), NAN) == 200);
}

TEST_CASE("assist: scripted kills stay kills when damage is lowered") {
    // at least twice the victim's maximum health: kept when lowering, still raised when raising
    CHECK(ScaleHit(EnemyHit(2000, 1000), 0.25f) == 2000);
    CHECK(ScaleHit(EnemyHit(99999, 1000), 0.5f) == 99999);
    CHECK(ScaleHit(EnemyHit(2000, 1000), 2.0f) == doctest::Approx(4000));
    // a big regular hit (less than twice the maximum) is lowered: a boss hit that would take most of the health bar
    CHECK(ScaleHit(EnemyHit(1500, 1000), 0.5f) == doctest::Approx(750));
    // maximum health unknown: scaled
    CHECK(ScaleHit(EnemyHit(5000, 0), 0.5f) == doctest::Approx(2500));
}

TEST_CASE("assist: huge hits don't overflow") {
    CHECK(ScaleHit(EnemyHit(FLT_MAX, 0), 3.0f) == FLT_MAX);
    CHECK(std::isfinite(ScaleHit(EnemyHit(3e38f, 0), 3.0f)));
}
