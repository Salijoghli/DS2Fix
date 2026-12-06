#pragma once
// Aim higher (fixes/camera.cpp applies it): the aim camera (TargetCameraState: Redemption, pickup guns, Deathgrip,
// Voidwalker, ...) keeps its pitch within TargetCameraStateDesc MinTiltAngle .. MaxTiltAngle. Pitch is in the game's
// units: degrees from straight down, 90 = level, more = looking up. base/targetcamerastate (every aimed gear on foot)
// has 55 .. 125, i.e. 35 degrees down and 35 up; the camera on Despair (ruintargetcamerastate) 75 .. 150; the engine
// default is 45 .. 145.
//
// The game builds the camera matrix (rows right, up, back, position; Z up) as an orbit around its focus point
// (Death + focus height): rotation = pitch around the local right axis, then yaw around Z; position = focus + side *
// right + up offset * up + distance * back. Above level the orbit drops the camera under the focus point, so a high
// limit alone would put the camera into the ground and in front of Death's legs. Instead, above the orbit limit only
// the view turns: the position stays where the orbit put it at the limit and the rows keep the full pitch. The
// game's aim ray (reticle -> world) is computed from this matrix, so the shot goes where the view looks.
//
// The orbit limit is the game's own MaxTiltAngle, lowered further where the orbit would bring the camera closer than
// kFloor to the height of Death's feet (focus height above them; DS2Fix keeps the on-foot distance while aiming, so
// the orbit reaches the ground sooner than with the game's aim distance).
//
// Death in the frame (2026-12-04, reported in play: aiming the demon gun steeply up pushed Death to the very bottom edge, only his
// head and shoulder left): with the camera standing still above the orbit limit, every degree the view turns further
// up moves Death a degree down the screen. The camera can't go lower (the floor), so the one way to keep him in view is
// to come closer under him: once his focus point would sink more than kFrameKeep of the half vertical FOV below the
// view's centre, KeepInFrame slides the camera horizontally toward him at the same height (so never into the ground),
// just far enough to keep him there, down to kFrameMinDist from the focus point. Closer than that the camera would be
// in his back, so at the very top of the range the view turns on alone and Death leaves the frame from the bottom
// (on-foot distance, focus 60 above the feet, FOV 45: closest from about 50 degrees up, out of view from about 57). The view (rows) and the reachable pitch are never changed, and
// the game's aim ray is built from this matrix, so the reticle still shows where shots go. Pure math, unit-tested.
#include <algorithm>
#include <cmath>

namespace aimpitch {
constexpr float kLevel = 90.0f;       // game pitch of a level view
constexpr float kMinUp = 35.0f, kMaxUp = 85.0f, kDefaultUp = 80.0f;  // degrees above level (slider range, default)
constexpr float kFloor = 25.0f;       // the orbit keeps the camera at least this high above Death's feet (units)
constexpr float kRad = 0.017453293f;
constexpr float kFrameKeep = 0.65f;      // Death's focus point at most this far down from the centre (of the half FOV)
constexpr float kFrameMinDist = 50.0f;   // the camera comes no closer to the focus point than this (horizontal units)

// The up limit to use: the game's own, raised to `upDeg` above level (never lowered).
inline float RaisedMax(float gameMax, float upDeg) {
    return std::max(gameMax, kLevel + std::clamp(upDeg, kMinUp, kMaxUp));
}

// The view's pitch (game units) of a camera matrix: up.z = sin(pitch), back.z = cos(pitch).
inline float PitchOf(const float* m) { return std::atan2(m[6], m[10]) / kRad; }

// The highest orbit pitch (game units) at which the camera (up offset `up`, distance `dist` along back) stays at least
// `floor` above Death's feet, with the focus point `focusAbove` above them. Camera height over the focus at pitch q is
// up * sin q + dist * cos q = R cos(q - phi). Never below level (the game's view there is left alone); 180 = no limit.
inline float OrbitLimit(float up, float dist, float focusAbove, float floor = kFloor) {
    float r = std::hypot(up, dist);
    if (!(r > 1e-3f) || !std::isfinite(focusAbove)) return 180.0f;
    float ratio = -(focusAbove - floor) / r;  // cos(q - phi) >= ratio
    if (ratio <= -1.0f) return 180.0f;
    float phi = std::atan2(up, dist) / kRad;
    float q = phi + std::acos(std::min(ratio, 1.0f)) / kRad;
    return std::clamp(q, kLevel, 180.0f);
}

// The camera's offset from the focus point in the view's own axes (side along right, up along up, distance along back).
struct Offset {
    float side = 0, up = 0, dist = 0;
};
inline Offset OffsetOf(const float* m, const float* focus) {
    float o[3] = {m[12] - focus[0], m[13] - focus[1], m[14] - focus[2]};
    auto dot = [&](int row) { return o[0] * m[row * 4] + o[1] * m[row * 4 + 1] + o[2] * m[row * 4 + 2]; };
    return {dot(0), dot(1), dot(2)};
}

// When the view's pitch is above `orbitMax`, moves the camera position to where the orbit puts it at `orbitMax`
// (same focus, yaw and offsets); the rows (the view direction) are kept. `delta` gets the position change. False (and
// nothing changed) at or below the limit.
inline bool KeepOrbit(float* m, const float* focus, float orbitMax, float* delta) {
    delta[0] = delta[1] = delta[2] = 0.0f;
    float p = PitchOf(m);
    if (!(p > orbitMax + 0.01f)) return false;
    Offset o = OffsetOf(m, focus);
    const float* up = m + 4;
    const float* back = m + 8;
    // The horizontal axis the pitch turns through: cos p * up - sin p * back (the yaw's forward-right axis).
    float h[3];
    for (int i = 0; i < 3; ++i) h[i] = back[2] * up[i] - up[2] * back[i];
    float hl = std::sqrt(h[0] * h[0] + h[1] * h[1] + h[2] * h[2]);
    if (!(hl > 1e-4f)) return false;
    for (float& v : h) v /= hl;
    float s = std::sin(orbitMax * kRad), c = std::cos(orbitMax * kRad);
    const float z[3] = {0.0f, 0.0f, 1.0f};
    for (int i = 0; i < 3; ++i) {
        float upQ = c * h[i] + s * z[i];     // the up axis at pitch orbitMax
        float backQ = -s * h[i] + c * z[i];  // the back axis at pitch orbitMax
        float pos = focus[i] + o.side * m[i] + o.up * upQ + o.dist * backQ;
        delta[i] = pos - m[12 + i];
        m[12 + i] = pos;
    }
    return true;
}

// After KeepOrbit: when Death's focus point sits more than kFrameKeep of the half vertical FOV (`vFovDeg`, the camera's
// vertical FOV) below the view's centre, moves the camera horizontally toward it (along the view's flattened back axis,
// same height, same side offset) until it sits there again, no closer than `minDist`. The rows are kept. `delta` gets
// the position change. False (nothing changed) when Death is high enough in the frame or the camera isn't below and
// behind the focus point.
inline bool KeepInFrame(float* m, const float* focus, float vFovDeg, float* delta, float minDist = kFrameMinDist) {
    delta[0] = delta[1] = delta[2] = 0.0f;
    float a = PitchOf(m) - kLevel;  // the view's elevation (degrees above level)
    float bx = m[8], by = m[9];
    float bl = std::sqrt(bx * bx + by * by);
    if (!(a > 0.0f) || !(bl > 1e-4f) || !(vFovDeg > 1.0f && vFovDeg < 170.0f)) return false;
    bx /= bl;
    by /= bl;
    float h0 = (m[12] - focus[0]) * bx + (m[13] - focus[1]) * by;  // how far behind the focus point (horizontal)
    float below = focus[2] - m[14];                                 // how far under it
    if (!(h0 > minDist) || !(below > 0.0f)) return false;
    float keep = kFrameKeep * 0.5f * vFovDeg;
    float elev = std::atan2(below, h0) / kRad;  // the focus point's elevation seen from the camera
    if (!(a - elev > keep)) return false;
    float want = std::min(a - keep, 89.0f);
    float h = std::clamp(below / std::tan(want * kRad), minDist, h0);
    float move = h0 - h;
    if (!(move > 0.01f)) return false;
    delta[0] = -move * bx;
    delta[1] = -move * by;
    m[12] += delta[0];
    m[13] += delta[1];
    return true;
}
}  // namespace aimpitch
