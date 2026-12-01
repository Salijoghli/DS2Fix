#pragma once
// Perspective projection math shared by the FOV fix (fixes/fov.cpp), the ambient occlusion (fixes/postfx.cpp) and
// their unit tests. No game or D3D dependencies.
//
// The engine builds its camera projection with PerspectiveFovRH (0x14074F938): a 4x4 row-major matrix (D3D row
// vectors) with m[0][0] = cot(fovY/2) / aspect, m[1][1] = cot(fovY/2), m[2][3] = -1 and m[3][3] = 0. The vertical
// FOV is the camera's (World::GetFOV, degrees); the engine is Hor+, so the aspect only widens the horizontal FOV.

#include <cmath>

namespace projmath {
constexpr float kDegToRad = 3.14159265358979f / 180.0f;

// tan of the half FOV across (x) and up (y): what a shader needs to rebuild view-space positions from depth.
struct HalfTan {
    float x = 0, y = 0;
    bool ok = false;
};

// From a projection matrix as the engine stores it (16 floats, row-major). Only a plain perspective passes: the
// w column must be (0, 0, +-1, 0) and both tangents in a sane range (FOV about 3 to 175 degrees), so an
// orthographic matrix (a shadow or UI pass), a zero matrix or a half-written one is rejected.
inline HalfTan FromProjection(const float m[16]) {
    HalfTan t;
    const float p00 = m[0], p11 = m[5], w2 = m[11], w3 = m[15];
    if (!(std::fabs(std::fabs(w2) - 1.0f) < 1e-3f && std::fabs(w3) < 1e-3f && std::fabs(m[3]) < 1e-3f && std::fabs(m[7]) < 1e-3f))
        return t;
    if (!(p00 > 0.04f && p00 < 40.0f && p11 > 0.04f && p11 < 40.0f)) return t;
    t.x = 1.0f / p00;
    t.y = 1.0f / p11;
    t.ok = true;
    return t;
}

// From a vertical FOV in degrees and the frame's width / height, the way PerspectiveFovRH builds it.
inline HalfTan FromVerticalFov(float fovYDeg, float aspect) {
    HalfTan t;
    if (!(fovYDeg > 1.0f && fovYDeg < 179.0f && aspect > 0.1f && aspect < 10.0f)) return t;
    t.y = std::tan(fovYDeg * 0.5f * kDegToRad);
    t.x = t.y * aspect;
    t.ok = true;
    return t;
}

// The full FOV in degrees for a half-FOV tangent.
inline float FovDeg(float halfTan) { return 2.0f * std::atan(halfTan) / kDegToRad; }

// DS2Fix's FOV scale: through the tangent, f' = 2 * atan(tan(f/2) * k), so the zooms built into camera states keep
// their proportions. Unclamped (fov.cpp clamps).
inline float ScaleFov(float fovDeg, float k) { return FovDeg(std::tan(fovDeg * 0.5f * kDegToRad) * k); }

// God rays (#75): the ray pass blurs the sky towards the sun's point on screen, projected from a point 100 units
// along the sun's direction with the frame's view-projection (row vectors: clip = p * M). The game uses the projected
// x / y whatever the clip w: with the sun beside or behind the camera (w near 0 or below) the point flies off to
// infinity and comes back mirrored, and the shafts swing round or point the wrong way ("light shafts jump").
// Strength of the rays for a clip-space sun point: full while the point is within kGodRayFullAt screen half-widths of
// the centre (on screen = 1), fading to 0 at kGodRayZeroAt, 0 with the sun beside or behind the camera.
inline constexpr float kGodRayFullAt = 2.0f, kGodRayZeroAt = 4.0f;
inline float GodRayFade(float x, float y, float w) {
    if (!(w > 1e-4f)) return 0.0f;  // beside / behind the camera (and NaN)
    float d = std::fmax(std::fabs(x / w), std::fabs(y / w));
    if (!(d < kGodRayZeroAt)) return 0.0f;
    if (d <= kGodRayFullAt) return 1.0f;
    return (kGodRayZeroAt - d) / (kGodRayZeroAt - kGodRayFullAt);
}
// Clip-space x, y, w of a point (x, y, z, 1) for a row-major 4x4 matrix (D3D row vectors).
struct ClipXYW {
    float x, y, w;
};
inline ClipXYW ProjectRow(const float* p, const float* m) {
    auto col = [&](int c) { return p[0] * m[c] + p[1] * m[4 + c] + p[2] * m[8 + c] + m[12 + c]; };
    return {col(0), col(1), col(3)};
}
}  // namespace projmath
