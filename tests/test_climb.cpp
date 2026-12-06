#include <doctest/doctest.h>

#include <cmath>
#include <cstring>
#include <limits>

#include "climblogic.h"

using namespace climblogic;

namespace {
bool SameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }
}  // namespace

TEST_CASE("climb: the thresholds are the game's own at 60 FPS and below") {
    // Bit-identical to the game's constant for every frame of 1/60 s or longer (60 FPS, 50, 30, the engine's 0.1 s
    // clamp): the fixed game behaves exactly like the original there.
    const float dts[] = {1.f / 60.f, 0.0167f, 0.017f, 1.f / 50.f, 1.f / 45.f, 1.f / 30.f, 1.f / 20.f, 0.1f};
    for (float dt : dts) {
        CHECK(SameBits(ClimbStuckSq(dt, true), kClimbStuckSq));
        CHECK(SameBits(MoveStuckSq(dt, true), kMoveStuckSq));
        CHECK(SameBits(ClimbStuckSq(dt, true), ClimbStuckSq(dt, false)));
        CHECK(SameBits(MoveStuckSq(dt, true), MoveStuckSq(dt, false)));
    }
}

TEST_CASE("climb: above 60 FPS the threshold means the same speed") {
    // 1.22 units per 1/60 s = 73.5 units/s, at any frame rate.
    for (float fps : {72.f, 120.f, 144.f, 165.f, 240.f, 360.f, 500.f}) {
        float dt = 1.f / fps;
        float limitSpeed = std::sqrt(ClimbStuckSq(dt, true)) / dt;
        CHECK(limitSpeed == doctest::Approx(std::sqrt(kClimbStuckSq) * 60.f).epsilon(0.001));
        float moveLimit = std::sqrt(MoveStuckSq(dt, true)) / dt;
        CHECK(moveLimit == doctest::Approx(std::sqrt(kMoveStuckSq) * 60.f).epsilon(0.001));
        // Never stricter than the game's check.
        CHECK(ClimbStuckSq(dt, true) <= kClimbStuckSq);
        CHECK(MoveStuckSq(dt, true) <= kMoveStuckSq);
    }
}

TEST_CASE("climb: no time passed means nothing looks stuck") {
    CHECK(Scale(0.f) == 0.f);
    CHECK(Scale(-0.01f) == 0.f);
    CHECK(Scale(std::numeric_limits<float>::quiet_NaN()) == 0.f);
}

TEST_CASE("climb: the 60 FPS counter runs are unchanged by the fix") {
    // Every speed from standing still to a fast climb: the stuck counter and the frame the direction locks are the
    // same with and without the fix at 60 FPS (and at 30).
    for (float fps : {60.f, 30.f}) {
        for (float speed = 0.f; speed <= 300.f; speed += 2.5f) {
            for (bool climb : {true, false}) {
                Run vanilla = Simulate(climb, speed, fps, 3.f, false);
                Run fixed = Simulate(climb, speed, fps, 3.f, true);
                CHECK(vanilla.lockFrame == fixed.lockFrame);
                CHECK(vanilla.maxStuck == fixed.maxStuck);
            }
        }
    }
}

TEST_CASE("climb: the reported lock-ups are gone at high frame rates") {
    // A slow vine climb (90 units/s): fine at 60 FPS in the game, locks after 11 frames at 144 FPS without the fix.
    CHECK(Simulate(true, 90.f, 60.f, 3.f, false).lockFrame == 0);
    CHECK(Simulate(true, 90.f, 144.f, 3.f, false).lockFrame == 11);
    CHECK(Simulate(true, 90.f, 144.f, 3.f, true).lockFrame == 0);
    // A normal climb (~170 units/s) at 240 FPS: locks without the fix (the "> 140 FPS" report), not with it.
    CHECK(Simulate(true, 170.f, 240.f, 3.f, false).lockFrame == 11);
    CHECK(Simulate(true, 170.f, 240.f, 3.f, true).lockFrame == 0);
    // Walking slowly (40 units/s) at 240 FPS: blocked without the fix, not with it.
    CHECK(Simulate(false, 40.f, 240.f, 3.f, false).lockFrame == 11);
    CHECK(Simulate(false, 40.f, 240.f, 3.f, true).lockFrame == 0);
}

TEST_CASE("climb: pushing into a wall still counts as stuck at every frame rate") {
    // Standing still / barely moving (5 units/s) locks within 11 frames at 60, 144 and 240 FPS with the fix, as the
    // game intends (the check exists to stop running in place against a wall).
    for (float fps : {60.f, 144.f, 240.f}) {
        CHECK(Simulate(true, 0.f, fps, 1.f, true).lockFrame == 11);
        CHECK(Simulate(true, 5.f, fps, 1.f, true).lockFrame == 11);
        CHECK(Simulate(false, 0.f, fps, 1.f, true).lockFrame == 11);
    }
}

TEST_CASE("climb: a speed slower than the limit locks at every frame rate, a faster one never") {
    // With the fix the outcome depends on the speed only (73.5 units/s for the climb), not on the frame rate.
    for (float fps : {60.f, 90.f, 144.f, 240.f, 360.f}) {
        CHECK(Simulate(true, 60.f, fps, 2.f, true).lockFrame != 0);
        CHECK(Simulate(true, 80.f, fps, 2.f, true).lockFrame == 0);
        CHECK(Simulate(false, 15.f, fps, 2.f, true).lockFrame != 0);
        CHECK(Simulate(false, 22.f, fps, 2.f, true).lockFrame == 0);
    }
}
