#include <doctest/doctest.h>

#include <cmath>

#include "aimpitchlogic.h"

using namespace aimpitch;

namespace {
// The aim camera's matrix as the game builds it (TargetCameraState update): T(side, up, dist) * Rx(pitch) * Rz(yaw) *
// T(focus), row vectors.
void GameMatrix(float* m, float yawDeg, float pitchDeg, float side, float up, float dist, const float* focus) {
    float cy = std::cos(yawDeg * kRad), sy = std::sin(yawDeg * kRad);
    float cp = std::cos(pitchDeg * kRad), sp = std::sin(pitchDeg * kRad);
    float r0[3] = {cy, sy, 0}, r1[3] = {-sy, cy, 0}, r2[3] = {0, 0, 1};
    for (int i = 0; i < 3; ++i) {
        m[i] = r0[i];
        m[4 + i] = cp * r1[i] + sp * r2[i];
        m[8 + i] = -sp * r1[i] + cp * r2[i];
        m[12 + i] = focus[i] + side * m[i] + up * m[4 + i] + dist * m[8 + i];
    }
    m[3] = m[7] = m[11] = 0;
    m[15] = 1;
}
}  // namespace

TEST_CASE("aim pitch: raised limit") {
    CHECK(RaisedMax(125.0f, 80.0f) == doctest::Approx(170.0f));
    CHECK(RaisedMax(125.0f, 200.0f) == doctest::Approx(kLevel + kMaxUp));  // clamped, never past straight up
    CHECK(RaisedMax(125.0f, 0.0f) == doctest::Approx(125.0f));             // never below the game's own
    CHECK(RaisedMax(170.0f, 40.0f) == doctest::Approx(170.0f));            // a wider game limit stays
}

TEST_CASE("aim pitch: pitch of the game's matrix") {
    const float focus[3] = {100, -50, 300};
    float m[16];
    for (float p : {60.0f, 90.0f, 125.0f, 160.0f, 170.0f}) {
        GameMatrix(m, 37.0f, p, 20, 5, 200, focus);
        CHECK(PitchOf(m) == doctest::Approx(p).epsilon(1e-4));
        Offset o = OffsetOf(m, focus);
        CHECK(o.side == doctest::Approx(20).epsilon(1e-4));
        CHECK(o.up == doctest::Approx(5).epsilon(1e-4));
        CHECK(o.dist == doctest::Approx(200).epsilon(1e-4));
    }
}

TEST_CASE("aim pitch: orbit limit keeps the camera above the feet") {
    // Camera height over the focus at pitch q: up sin q + dist cos q; feet are focusAbove under the focus.
    for (float dist : {80.0f, 200.0f, 300.0f}) {
        for (float above : {60.0f, 100.0f}) {
            float q = OrbitLimit(0.0f, dist, above);
            float h = above + dist * std::cos(q * kRad);
            if (q > kLevel && q < 180.0f) CHECK(h == doctest::Approx(kFloor).epsilon(1e-3));
            CHECK(h >= kFloor - 0.01f);
        }
    }
    // The game's own aim camera (distance 80, focus 60): at its 35 degrees up it is 60 - 80 sin 35 = 14 above the
    // feet, under the floor, so the orbit stops at 90 + acos(-35 / 80) = 115.9.
    CHECK(OrbitLimit(0.0f, 80.0f, 60.0f) == doctest::Approx(115.94f).epsilon(1e-3));
    // DS2Fix's on-foot distance (200) reaches the floor sooner.
    CHECK(OrbitLimit(0.0f, 200.0f, 60.0f) < OrbitLimit(0.0f, 80.0f, 60.0f));
    // Short distance: never reaches the floor.
    CHECK(OrbitLimit(0.0f, 20.0f, 60.0f) == doctest::Approx(180.0f));
    // Focus under the floor: level stays the game's.
    CHECK(OrbitLimit(0.0f, 200.0f, 10.0f) == doctest::Approx(kLevel));
    // Unknown focus height or no distance: no limit.
    CHECK(OrbitLimit(0.0f, 200.0f, NAN) == doctest::Approx(180.0f));
    CHECK(OrbitLimit(0.0f, 0.0f, 60.0f) == doctest::Approx(180.0f));
}

TEST_CASE("aim pitch: above the orbit limit only the view turns") {
    const float focus[3] = {-400, 250, 1000};
    float m[16], ref[16], d[3];
    // Below / at the limit: nothing changes.
    GameMatrix(m, 120.0f, 110.0f, 20, 0, 200, focus);
    for (int i = 0; i < 16; ++i) ref[i] = m[i];
    CHECK_FALSE(KeepOrbit(m, focus, 125.0f, d));
    for (int i = 0; i < 16; ++i) CHECK(m[i] == ref[i]);
    // Above: position = the game's own at the limit, rows = the full pitch.
    for (float p : {126.0f, 150.0f, 170.0f, 175.0f}) {
        for (float yaw : {0.0f, 90.0f, 211.0f}) {
            GameMatrix(m, yaw, p, 20, 6, 200, focus);
            GameMatrix(ref, yaw, 125.0f, 20, 6, 200, focus);
            float rows[12];
            for (int i = 0; i < 12; ++i) rows[i] = m[i];
            float pos[3] = {m[12], m[13], m[14]};
            CHECK(KeepOrbit(m, focus, 125.0f, d));
            for (int i = 0; i < 12; ++i) CHECK(m[i] == rows[i]);
            for (int i = 0; i < 3; ++i) {
                CHECK(m[12 + i] == doctest::Approx(ref[12 + i]).epsilon(1e-4));
                CHECK(d[i] == doctest::Approx(m[12 + i] - pos[i]).epsilon(1e-4));
            }
            CHECK(PitchOf(m) == doctest::Approx(p).epsilon(1e-4));
        }
    }
}
