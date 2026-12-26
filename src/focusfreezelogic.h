#pragma once
// The final boss freeze (fixes/focusfreeze.cpp). Pure, unit tested (tests/test_focusfreeze.cpp).
#include <cmath>

namespace focusfreeze {
inline bool Valid(const float* v, int n) {
    for (int i = 0; i < n; ++i)
        if (!std::isfinite(v[i])) return false;
    return true;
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
