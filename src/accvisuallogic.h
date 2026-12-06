#pragma once
// Accessibility picture options (src/fixes/postfx.cpp, [Vision]): the colour-blind filter's matrix. Pure, unit tested
// (tests/test_accvisual.cpp) without a game; shaders/colorfilter.hlsl applies it per pixel.
//
// Colour-blind filter (daltonization). For each type the colours a viewer with that deficiency sees are simulated with
// Machado, Oliveira and Fernandes' matrices (2009, severity 1.0, linear RGB): Sim. What gets lost is the error
// e = c - Sim * c; it is moved into channels the viewer still tells apart (Fidler's daltonize: for red-green types the
// lost red goes into green and blue, for tritanopia the lost blue into red and green), and added back:
//   out = c + s * E * (I - Sim) * c  =  M * c,  M = I + s * E * (I - Sim)
// one 3x3 matrix per type and strength s (0..1), applied in linear light (the shader linearises with 2.2). Every row
// of Sim sums to 1, so greys (and black / white) come out unchanged at any strength.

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

}  // namespace accvisual
