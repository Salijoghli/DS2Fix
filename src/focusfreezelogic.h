#pragma once
// The final boss freeze (fixes/focusfreeze.cpp). Pure, unit tested (tests/test_focusfreeze.cpp).
#include <cmath>

namespace focusfreeze {
inline bool Valid(const float* v, int n) {
    for (int i = 0; i < n; ++i)
        if (!std::isfinite(v[i])) return false;
    return true;
}

// A point on a target lies near the target. A collision box without a place yet can also give one at the world's zero point (seen: 0, 0, 2.3
// with the boss 6800 units away), a direction of its own that Death then aims and shoots in. No creature is 2000 units wide.
constexpr float kMaxFromTarget = 2000.0f;
inline bool OnTarget(const float* point, const float* target) {
    if (!Valid(point, 3) || !Valid(target, 3)) return false;
    float x = point[0] - target[0], y = point[1] - target[1], z = point[2] - target[2];
    return x * x + y * y + z * z <= kMaxFromTarget * kMaxFromTarget;
}

// The yaw to turn to: the wanted one, else the one he has, else 0.
inline float SafeYaw(float wanted, float now) { return std::isfinite(wanted) ? wanted : std::isfinite(now) ? now : 0.0f; }

// The lock-on camera's search for a distance at which Death and the target fit on the screen moves by 50 units a step. A search
// that long (50000 units, further than any arena) never ends.
constexpr int kMaxSteps = 1000;
inline bool SearchLost(int steps) { return steps >= kMaxSteps; }
// The distance before the search's steps (0 when that isn't a number).
inline float StartDistance(float now, int steps, float direction, float step) {
    float d = now - static_cast<float>(steps) * direction * step;
    return std::isfinite(d) ? d : 0.0f;
}
}  // namespace focusfreeze
