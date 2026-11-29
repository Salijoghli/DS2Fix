#pragma once
// Keyboard movement easing ([Movement] SmoothKeyboard). Pure and unit tested; the hook is in fixes/keymove.cpp.
//
// The game turns W A S D into a stick of -1 / 0 / +1 per axis (InputMap::GetMoveStick, 0x14016B66C), so Death's
// direction jumps in 45 / 90 degree steps. The Easer turns the direction it sends toward the keys' direction at a
// fixed angular speed (kTurnDegPerSec), the way an analog stick sweeps round, and keeps the keys' own length
// (1 for one key, 1.41 for a diagonal, as the game has it). That is frame-rate independent by construction: the
// angle covered is speed * elapsed time, however the time is split into frames.
//  - No key (or opposite keys only, which the game adds up to 0): zero at once, so Death stops as promptly as
//    without easing, and the next press starts in the keys' direction (no sweep from an old direction).
//  - A turn of kSnapDeg or more (W -> S, W -> S+D) happens at once, like a stick flicked through its centre: a
//    sweep would walk Death in a wide sideways arc instead of the game's own turn-around.
//  - Reads more than kGapSeconds apart (menu, pause, loading) start over.
#include <algorithm>
#include <cmath>

namespace smoothmove {
constexpr float kPi = 3.14159265358979f;
constexpr float kTurnDegPerSec = 480.0f;  // turn speed (fixed by user choice): 90 degrees in 0.1875 s
constexpr float kDeadLen = 1e-3f;     // below this the keys count as released
constexpr float kSnapDeg = 135.0f;    // turns this large or larger are not eased
constexpr double kGapSeconds = 0.25;  // a longer pause between reads starts over
constexpr float kMaxDt = 0.1f;        // longest step one read may turn by (a hitch doesn't make a huge jump)

// Angle in (-pi, pi].
inline float WrapPi(float a) {
    a = std::remainder(a, 2.0f * kPi);
    return a <= -kPi ? a + 2.0f * kPi : a;
}

// Direction of a game stick vector as a heading in degrees: 0 = forward (W), +90 = right (D), +-180 = back (S),
// -90 = left (A). The game's keyboard stick has x = right - left and y = back - forward.
inline float HeadingDeg(float x, float y) { return std::atan2(x, -y) * (180.0f / kPi); }

// Smallest difference a - b between two headings in degrees, in (-180, 180].
inline float HeadingDiff(float a, float b) { return WrapPi((a - b) * (kPi / 180.0f)) * (180.0f / kPi); }

struct Easer {
    bool moving = false;  // a direction is being sent
    float angle = 0;      // radians (atan2(y, x) of the game's vector), the direction being sent
    double last = -1;     // time of the previous Step

    // x, y: the game's keyboard stick for this read; now: seconds; turnDegPerSec: turn speed (<= 0: no easing).
    // Writes the stick to send in ox, oy.
    void Step(float x, float y, double now, float turnDegPerSec, float& ox, float& oy) {
        float dt = 0;
        if (last >= 0) {
            double d = now - last;
            if (!(d >= 0) || d > kGapSeconds) moving = false;
            else dt = static_cast<float>(std::min(d, static_cast<double>(kMaxDt)));
        }
        last = now;
        float len = std::sqrt(x * x + y * y);
        if (!(len > kDeadLen)) {  // released (also NaN): stop now
            moving = false;
            ox = oy = 0;
            return;
        }
        float target = std::atan2(y, x);
        if (!moving || !(turnDegPerSec > 0)) {
            moving = true;
            angle = target;
            ox = x;
            oy = y;
            return;
        }
        float diff = WrapPi(target - angle);
        float step = turnDegPerSec * (kPi / 180.0f) * dt;
        if (std::fabs(diff) >= kSnapDeg * (kPi / 180.0f) - 1e-4f || std::fabs(diff) <= step) {
            angle = target;
            ox = x;  // the game's own values once the direction is reached
            oy = y;
            return;
        }
        angle = WrapPi(angle + std::copysign(step, diff));
        ox = std::cos(angle) * len;
        oy = std::sin(angle) * len;
    }

    void Reset() {
        moving = false;
        last = -1;
    }
};
}  // namespace smoothmove
