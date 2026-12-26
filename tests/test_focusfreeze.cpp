#include <doctest/doctest.h>
#include <limits>
#include "focusfreezelogic.h"

namespace {
constexpr float kNan = std::numeric_limits<float>::quiet_NaN(), kInf = std::numeric_limits<float>::infinity();
}

TEST_CASE("the final boss freeze: an invalid target point or yaw is noticed") {
    const float good[3] = {-1042.88f, -6748.34f, 406.5f}, bad[3] = {kNan, kNan, 0}, inf[3] = {0, 0, kInf};
    CHECK(focusfreeze::Valid(good, 3));
    CHECK_FALSE(focusfreeze::Valid(bad, 3));
    CHECK_FALSE(focusfreeze::Valid(inf, 3));
    const float boss[3] = {-1062.32f, -6610.5f, 406.5f}, chest[3] = {-1050, -6600, 560}, zero[3] = {0, 0, 2.3432f};
    CHECK(focusfreeze::OnTarget(chest, boss));
    CHECK_FALSE(focusfreeze::OnTarget(zero, boss));  // the world's zero point: a direction away from him
    CHECK_FALSE(focusfreeze::OnTarget(bad, boss));
    CHECK(focusfreeze::SafeYaw(178.3f, 10) == 178.3f);
    CHECK(focusfreeze::SafeYaw(kNan, 178.3f) == 178.3f);
    CHECK(focusfreeze::SafeYaw(kNan, kNan) == 0);
}

TEST_CASE("the lock-on camera's search ends, with the distance it started from") {
    CHECK_FALSE(focusfreeze::SearchLost(100));  // 5000 units: still a real search
    CHECK(focusfreeze::SearchLost(1000));
    // As the game adds: from 400, 50 a step. It used to stand still at 2^30, where + 50 no longer changes a float.
    float d = 400;
    int n = 0;
    while (!focusfreeze::SearchLost(n)) d += 50.0f, ++n;
    CHECK(focusfreeze::StartDistance(d, n, 1, 50) == 400.0f);
    CHECK(focusfreeze::StartDistance(kNan, n, 1, 50) == 0);
    float far = 1073741824.0f;
    CHECK(far + 50.0f == far);
}
