#pragma once
// Camera turn speed (fixes/turnspeed.cpp). Pure, unit tested.
//
// The game's stick step (0x14014D4A4) turns the camera at 150 * x * |x| degrees a second (tilt: 120 * y * |y|) and eases the speed
// toward that by a fixed amount a second. The stick scaled by the root and the time by the factor itself give exactly the game's
// motion, `speed` times as fast, without touching what the step keeps from frame to frame.
#include <cmath>

namespace turnspeed {
inline constexpr float kMin = 0.5f, kMax = 3.0f;
inline float Clamp(float speed) { return !(speed >= kMin) ? (speed < kMin ? kMin : 1.f) : speed > kMax ? kMax : speed; }
inline float Stick(float value, float speed) { return value * std::sqrt(speed); }
}  // namespace turnspeed
