#pragma once
// Accessibility picture options (src/fixes/postfx.cpp, [Vision]): the colour-blind filter's matrix, the flash
// reduction's limit curve and the centre dot's size. Pure, unit tested (tests/test_accvisual.cpp) without a game; the
// shaders (shaders/colorfilter.hlsl, flash_tiles.hlsl, flash_apply.hlsl, flash_adapt.hlsl, dot.hlsl) do the same
// maths per pixel.
//
// Colour-blind filter (daltonization). For each type the colours a viewer with that deficiency sees are simulated with
// Machado, Oliveira and Fernandes' matrices (2009, severity 1.0, linear RGB): Sim. What gets lost is the error
// e = c - Sim * c; it is moved into channels the viewer still tells apart (Fidler's daltonize: for red-green types the
// lost red goes into green and blue, for tritanopia the lost blue into red and green), and added back:
//   out = c + s * E * (I - Sim) * c  =  M * c,  M = I + s * E * (I - Sim)
// one 3x3 matrix per type and strength s (0..1), applied in linear light (the shader linearises with 2.2). Every row
// of Sim sums to 1, so greys (and black / white) come out unchanged at any strength.
//
// Flash reduction. A temporal limit on how fast regions of the picture may brighten. The frame (before the HUD) is
// reduced to a small grid of tile luminances (kTilesX x kTilesY, gamma-space luma 0..1), and each tile keeps an
// adapted level A that drops at once when the tile gets darker and rises toward its luminance with time constant
// `tau` (Adapt). A tile may be at most `rise` brighter than A (Allowed); above that the whole tile region (bilinear
// between tiles) is scaled down by Gain = allowed / luminance, colours kept. A white flash, lightning or an explosion
// that lights the screen for a few frames is held near the brightness before it; a lasting change (walking out into
// daylight) comes through within a few tau. Darkening is never limited. Strength 0..1 sets rise (0.5 down to 0.08)
// and tau (0.1 to 0.5 s): FlashFor.
//
// Centre dot: a round dot (with a thin dark rim, so it shows on white too) at the screen centre, radius in pixels
// scaled from a 1080 p size.

#include <algorithm>
#include <array>
#include <cmath>

namespace accvisual {

// ---- colour-blind filter

enum class Cvd { Off = 0, Protanopia, Deuteranopia, Tritanopia };
inline constexpr int kCvdCount = 4;

using Mat3 = std::array<std::array<float, 3>, 3>;

inline constexpr Mat3 Identity() { return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}; }

// Machado et al. 2009, severity 1.0 (linear RGB).
inline Mat3 Simulate(Cvd t) {
    switch (t) {
        case Cvd::Protanopia:
            return {{{0.152286f, 1.052583f, -0.204868f}, {0.114503f, 0.786281f, 0.099216f}, {-0.003882f, -0.048116f, 1.051998f}}};
        case Cvd::Deuteranopia:
            return {{{0.367322f, 0.860646f, -0.227968f}, {0.280085f, 0.672501f, 0.047413f}, {-0.011820f, 0.042940f, 0.968881f}}};
        case Cvd::Tritanopia:
            return {{{1.255528f, -0.076749f, -0.178779f}, {-0.078411f, 0.930809f, 0.147602f}, {0.004733f, 0.691367f, 0.303900f}}};
        default: return Identity();
    }
}

// Where the lost information goes (Fidler's daltonize). Red-green types: the red error into green and blue (plus each
// channel's own error); tritanopia: the blue error into red and green.
inline Mat3 ErrorShift(Cvd t) {
    if (t == Cvd::Tritanopia) return {{{1, 0, 0.7f}, {0, 1, 0.7f}, {0, 0, 0}}};
    return {{{0, 0, 0}, {0.7f, 1, 0}, {0.7f, 0, 1}}};
}

inline Mat3 Mul(const Mat3& a, const Mat3& b) {
    Mat3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) r[i][j] += a[i][k] * b[k][j];
    return r;
}

inline std::array<float, 3> Apply(const Mat3& m, std::array<float, 3> c) {
    return {m[0][0] * c[0] + m[0][1] * c[1] + m[0][2] * c[2], m[1][0] * c[0] + m[1][1] * c[1] + m[1][2] * c[2],
            m[2][0] * c[0] + m[2][1] * c[1] + m[2][2] * c[2]};
}

// The filter matrix for type `t` at strength s (0..1): I + s * E * (I - Sim). Off or s <= 0 = identity.
inline Mat3 Daltonize(Cvd t, float s) {
    s = std::clamp(s, 0.0f, 1.0f);
    if (t == Cvd::Off || s <= 0.0f) return Identity();
    Mat3 lost = Identity(), sim = Simulate(t);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) lost[i][j] -= sim[i][j];
    Mat3 e = Mul(ErrorShift(t), lost), m = Identity();
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) m[i][j] += s * e[i][j];
    return m;
}

// ---- flash reduction

inline constexpr int kTilesX = 32, kTilesY = 18;  // the luminance grid (16:9 tiles on a 16:9 screen)
inline constexpr float kLumaFloor = 1e-3f;        // below this a tile counts as black (no division by ~0)

struct Flash {
    float rise;  // how much brighter than its adapted level a tile may get at once (gamma-space luma, 0..1)
    float tau;   // seconds: how fast the adapted level follows a brighter tile
};

// Strength 0..1 (0 = off: nothing limited).
inline Flash FlashFor(float strength) {
    float s = std::clamp(strength, 0.0f, 1.0f);
    if (s <= 0.0f) return {1.0f, 0.0f};
    return {0.5f + (0.08f - 0.5f) * s, 0.1f + (0.5f - 0.1f) * s};
}

// The brightest a tile may be this frame, from its adapted level.
inline float Allowed(float adapted, const Flash& f) { return std::clamp(adapted, 0.0f, 1.0f) + f.rise; }

// The tile's scale this frame: 1 when within the limit, else allowed / luminance (colours kept).
inline float Gain(float luma, float adapted, const Flash& f) {
    float a = Allowed(adapted, f);
    return luma > a && luma > kLumaFloor ? a / luma : 1.0f;
}

// Per-frame blend toward a brighter tile for a frame of dt seconds (the shader gets it as a constant).
inline float AdaptRate(float dt, float tau) {
    if (!(tau > 0.0f)) return 1.0f;
    return 1.0f - std::exp(-std::max(dt, 0.0f) / tau);
}

// The adapted level after this frame: down at once, up by `rate` of the way; rate 1 starts over from this frame
// (whatever the level was, even undefined).
inline float Adapt(float adapted, float luma, float rate) {
    if (rate >= 1.0f || luma <= adapted) return luma;
    return adapted + (luma - adapted) * std::max(rate, 0.0f);
}

// A gap this long without a limiter frame (menus, loading, the option switched off) starts the adapted levels over
// from the current picture, so coming back to the game is not taken for a flash.
inline constexpr double kFlashResetGap = 0.25;

// Gamma-space luma (Rec. 709 weights), as the shaders compute it.
inline float Luma(float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; }

// ---- centre dot

inline constexpr float kDotMin = 1, kDotMax = 10;  // [Vision] CenterDotSize, radius in pixels at 1080 p

// Radius in pixels for a back buffer `height` pixels tall (at least 1).
inline float DotRadius(float size, float height) {
    return std::max(1.0f, std::clamp(size, kDotMin, kDotMax) * std::max(height, 1.0f) / 1080.0f);
}
// Width of the dark rim around the dot, in pixels.
inline float DotRim(float radius) { return std::max(1.0f, radius * 0.35f); }

}  // namespace accvisual
