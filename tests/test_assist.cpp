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
    CHECK(Factor(NAN, kSpeedMin, kSpeedMax) == 1.0f);
    CHECK(Factor(INFINITY, kSpeedMin, kSpeedMax) == 1.0f);
    CHECK(Factor(-5, kSpeedMin, kSpeedMax) == doctest::Approx(0.5f));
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

TEST_CASE("assist: game speed scales the world's frame time") {
    CHECK(ScaledDt(1.0f / 60, 1.0f) == 1.0f / 60);
    CHECK(ScaledDt(1.0f / 60, 0.5f) == doctest::Approx(1.0f / 120));
    CHECK(ScaledDt(1.0f / 144, 0.75f) == doctest::Approx(0.75f / 144));
    CHECK(ScaledDt(1.0f / 60, 1.25f) == doctest::Approx(1.25f / 60));
    // sped up, a slow frame never goes past the game's own limit (0.1 s); one the game already allowed stays
    CHECK(ScaledDt(0.09f, 1.25f) == doctest::Approx(kGameMaxDt));
    CHECK(ScaledDt(0.1f, 1.25f) == doctest::Approx(0.1f));
    CHECK(ScaledDt(0.1f, 0.5f) == doctest::Approx(0.05f));
    // nothing to scale
    CHECK(ScaledDt(0.0f, 0.5f) == 0.0f);
    CHECK(ScaledDt(-1.0f, 0.5f) == -1.0f);
    CHECK(ScaledDt(0.016f, 0.0f) == 0.016f);
    for (float pct = kSpeedMin; pct <= kSpeedMax; pct += 5) {
        CAPTURE(pct);
        float dt = ScaledDt(1.0f / 60, pct / 100);
        CHECK(dt > 0);
        CHECK(dt <= kGameMaxDt);
    }
}

TEST_CASE("assist: the speed eases toward the target, back to normal at once") {
    float s = 1.0f;
    s = Approach(s, 0.5f, 0.1f, 2.0f);
    CHECK(s == doctest::Approx(0.8f));
    s = Approach(s, 0.5f, 0.1f, 2.0f);
    CHECK(s == doctest::Approx(0.6f));
    s = Approach(s, 0.5f, 0.1f, 2.0f);
    CHECK(s == doctest::Approx(0.5f));  // stops at the target
    s = Approach(s, 0.5f, 0.1f, 2.0f);
    CHECK(s == doctest::Approx(0.5f));
    CHECK(Approach(0.5f, 1.0f, 0.001f, 2.0f) == 1.0f);  // a cutscene starts: normal speed this frame
    CHECK(Approach(1.0f, 1.25f, 0.05f, 2.0f) == doctest::Approx(1.1f));  // speeding up eases too
    CHECK(Approach(0.7f, 0.5f, 10.0f, 2.0f) == doctest::Approx(0.5f));  // a long frame counts as at most 0.25 s
    CHECK(Approach(1.0f, 0.5f, 0.0f, 2.0f) == 0.5f);  // no time measured yet: straight to the target
    CHECK(Approach(NAN, 0.5f, 0.1f, 2.0f) == 0.5f);
}

TEST_CASE("assist: the sound's slow-motion ratio leaves DS2Fix's speed out") {
    CHECK(SoundRatio(0.5f, 0.5f) == doctest::Approx(1.0f));        // only DS2Fix slows the world
    CHECK(SoundRatio(0.15f, 0.5f) == doctest::Approx(0.3f));       // the game's own slow motion stays
    CHECK(SoundRatio(1.25f, 1.25f) == doctest::Approx(1.0f));
    CHECK(SoundRatio(0.4f, 1.0f) == 0.4f);
    CHECK(SoundRatio(0.4f, 0.0f) == 0.4f);
}
