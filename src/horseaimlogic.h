#pragma once
// Aiming on Despair (fixes/camera.cpp "Aim on the horse"): what the horse's aim camera (TargetCameraState with the
// ruintargetcamerastate desc: distance 150, side 60, up 0, FOV 55) blends to. On foot DS2Fix keeps the normal view
// while aiming (the on-foot camera's distance and FOV, no side / up offset); on the horse the same would centre the
// camera right behind Death, and the game's aim ray (from the camera through the reticle, parallel to the view and as
// far beside Death as the camera's side offset puts it) then runs through him and Despair's head (2026-12-02). So on
// the horse only the zoom and the FOV change are left out: the distance and FOV are the riding camera's as it was
// just before the aim, while the game's own side and up offset stay, the over-the-shoulder offset that keeps the ray
// clear of Death and the horse at any distance (the ray's distance beside them is the side offset itself, so pulling
// the camera back doesn't bring it closer). Pure, unit-tested in tests/test_horseaim.cpp.
#include <algorithm>
#include <cmath>

namespace horseaim {

constexpr float kMaxDistance = 600.0f;           // a riding camera farther than this is taken as a bad sample
constexpr float kMinFov = 20.0f, kMaxFov = 120.0f;  // FOV outside this: a bad sample

struct View {
    float zoom = 0, side = 0, up = 0, fov = 0;  // distance along the view's back axis, offsets, vertical FOV
};

// The aim camera's distance (along its back axis, with the side / up offset kept) that puts it as far from the focus
// point as the riding camera was (`camToFocus`, straight-line). NaN when that can't be had (bad sample, or the offsets
// alone reach farther).
inline float DistanceFor(float camToFocus, float side, float up) {
    if (!std::isfinite(camToFocus) || camToFocus <= 0.0f || camToFocus > kMaxDistance) return NAN;
    float d2 = camToFocus * camToFocus - side * side - up * up;
    return d2 > 0.0f ? std::sqrt(d2) : NAN;
}

// What the horse's aim camera blends to: the game's side / up offset; the riding camera's distance and FOV as they
// were (no zoom, no FOV change). Without a riding sample (`rideDist` / `rideFov` NaN or out of range) the distance
// falls back to `fallbackZoom` (the on-foot one) and the FOV to the game's.
inline View Targets(const View& game, float rideDist, float rideFov, float fallbackZoom) {
    View v = game;
    float zoom = std::isfinite(rideDist) ? rideDist : fallbackZoom;
    if (std::isfinite(zoom) && zoom > 0.0f) v.zoom = zoom;
    if (std::isfinite(rideFov) && rideFov >= kMinFov && rideFov <= kMaxFov) v.fov = rideFov;
    return v;
}

}  // namespace horseaim
