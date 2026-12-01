#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

#include "projmath.h"

using namespace projmath;

TEST_CASE("god rays fade as the sun leaves the view, none behind the camera") {
    CHECK(GodRayFade(0.0f, 0.0f, 1.0f) == 1.0f);      // screen centre
    CHECK(GodRayFade(1.0f, -1.0f, 1.0f) == 1.0f);     // screen corner
    CHECK(GodRayFade(4.0f, 0.0f, 2.0f) == 1.0f);      // 2 half-widths out: still full
    CHECK(GodRayFade(3.0f, 0.0f, 1.0f) == doctest::Approx(0.5f));
    CHECK(GodRayFade(0.0f, 5.0f, 1.0f) == 0.0f);
    CHECK(GodRayFade(0.0f, 0.0f, -1.0f) == 0.0f);     // behind: the mirrored point
    CHECK(GodRayFade(0.0f, 0.0f, 0.0f) == 0.0f);
    CHECK(GodRayFade(1.0f, 1.0f, std::nanf("")) == 0.0f);
}

TEST_CASE("row-vector projection of a point") {
    float m[16] = {2, 0, 0, 0, 0, 3, 0, 0, 0, 0, 1, -1, 5, 6, 0, 0};  // m23 = -1: w = -z (right-handed view)
    float p[3] = {1, 1, -10};
    ClipXYW c = ProjectRow(p, m);
    CHECK(c.x == 7.0f);
    CHECK(c.y == 9.0f);
    CHECK(c.w == 10.0f);
}

namespace {
// What PerspectiveFovRH (0x14074F938) writes: m00 = cot / aspect, m11 = cot, m22 = far / (near - far), m23 = -1,
// m32 = near * far / (near - far), the rest 0.
void PerspectiveFovRH(float m[16], float fovYDeg, float aspect, float zn, float zf) {
    for (int i = 0; i < 16; ++i) m[i] = 0;
    float cot = 1.0f / std::tan(fovYDeg * 0.5f * kDegToRad);
    m[0] = cot / aspect;
    m[5] = cot;
    m[10] = zf / (zn - zf);
    m[11] = -1.0f;
    m[14] = zn * zf / (zn - zf);
}
}  // namespace

TEST_CASE("the AO's FOV follows the projection at any FOV scale") {
    const float aspect = 16.0f / 9.0f;
    for (float k : {0.5f, 1.0f, 1.7f, 2.0f, 2.5f}) {
        CAPTURE(k);
        float fov = ScaleFov(45.0f, k);
        float m[16];
        PerspectiveFovRH(m, fov, aspect, 10.0f, 20000.0f);
        HalfTan t = FromProjection(m);
        REQUIRE(t.ok);
        CHECK(FovDeg(t.y) == doctest::Approx(fov).epsilon(1e-4));
        CHECK(t.x / t.y == doctest::Approx(aspect).epsilon(1e-4));
        // The same as the camera-FOV path (fallback) gives.
        HalfTan c = FromVerticalFov(fov, aspect);
        REQUIRE(c.ok);
        CHECK(c.x == doctest::Approx(t.x).epsilon(1e-4));
        CHECK(c.y == doctest::Approx(t.y).epsilon(1e-4));
    }
}

TEST_CASE("the FOV scale works through the tangent") {
    CHECK(ScaleFov(45.0f, 1.0f) == doctest::Approx(45.0f));
    // tan(22.5) * 1.7 = 0.7041 -> 70.3 degrees (the "70 degree" FOV x1.7 of session 7c); x2.5: 92.0.
    CHECK(ScaleFov(45.0f, 1.7f) == doctest::Approx(70.30f).epsilon(1e-3));
    CHECK(ScaleFov(45.0f, 2.5f) == doctest::Approx(92.00f).epsilon(1e-3));
    // Scales compose: x2 then x1.25 = x2.5.
    CHECK(ScaleFov(ScaleFov(45.0f, 2.0f), 1.25f) == doctest::Approx(ScaleFov(45.0f, 2.5f)).epsilon(1e-4));
}

TEST_CASE("only a perspective projection gives a FOV") {
    float m[16];
    PerspectiveFovRH(m, 70.0f, 16.0f / 9.0f, 10.0f, 20000.0f);
    CHECK(FromProjection(m).ok);
    float lh[16];
    std::copy(m, m + 16, lh);
    lh[11] = 1.0f;  // left-handed is still a perspective
    CHECK(FromProjection(lh).ok);

    float zero[16] = {};
    CHECK_FALSE(FromProjection(zero).ok);
    // Orthographic (a shadow or UI pass): w column (0, 0, 0, 1).
    float ortho[16] = {2.0f / 1920, 0, 0, 0, 0, 2.0f / 1080, 0, 0, 0, 0, 1.0f / 100, 0, 0, 0, 0, 1};
    CHECK_FALSE(FromProjection(ortho).ok);
    // Half-written: the matrix entries out of range.
    float bad[16];
    std::copy(m, m + 16, bad);
    bad[0] = 0;
    CHECK_FALSE(FromProjection(bad).ok);
    bad[0] = NAN;
    CHECK_FALSE(FromProjection(bad).ok);
    CHECK_FALSE(FromVerticalFov(0.0f, 1.78f).ok);  // fov.cpp before the first camera
    CHECK_FALSE(FromVerticalFov(70.0f, 0.0f).ok);
}
