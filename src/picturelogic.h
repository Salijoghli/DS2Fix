#pragma once
// Gameplay picture options of [PostFX] (fixes/postfx.cpp). Pure, unit tested (tests/test_picture.cpp).
//
// Brightness / Contrast / Saturation: the photo mode grade (shaders/photo.hlsl, PhotoConstants) with no look, drawn on
// the 3D picture before the HUD. 1.0 each = the game's picture, and then the pass doesn't run at all. In photo mode the
// photo look is drawn instead (at Present, as before) with the photo values multiplied by the gameplay ones, so the
// picture keeps the player's adjustment and the photo sliders work on top of it.
//
// Antialiasing: Off or SMAA (DS2Fix's SMAA 1x, shaders/smaa.hlsl), after the game's tonemap and its own post AA, before
// the HUD.

#include <algorithm>
#include <cwchar>

namespace picturelogic {
constexpr float kAdjustMin = 0.5f, kAdjustMax = 1.5f;

struct Adjust {
    float brightness = 1, contrast = 1, saturation = 1;
};
inline float ClampAdjust(float v) { return std::clamp(v, kAdjustMin, kAdjustMax); }
inline Adjust Clamped(Adjust a) { return {ClampAdjust(a.brightness), ClampAdjust(a.contrast), ClampAdjust(a.saturation)}; }
// Whether the gameplay pass has anything to do (all three at 1.0 = skipped, zero cost).
inline bool Changes(const Adjust& a) { return a.brightness != 1.0f || a.contrast != 1.0f || a.saturation != 1.0f; }
// Photo mode: the photo look's values on top of the gameplay ones.
inline Adjust Combine(const Adjust& gameplay, const Adjust& photo) {
    return {gameplay.brightness * photo.brightness, gameplay.contrast * photo.contrast, gameplay.saturation * photo.saturation};
}

enum class Aa { Off, Smaa };
inline Aa ParseAa(const wchar_t* s) { return s && _wcsicmp(s, L"SMAA") == 0 ? Aa::Smaa : Aa::Off; }
}  // namespace picturelogic
