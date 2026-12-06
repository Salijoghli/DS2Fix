#include <doctest/doctest.h>

#include "campauselogic.h"

using namespace campause;

namespace {
void Mat(float* m, float z, float pitch) {
    for (int i = 0; i < 16; ++i) m[i] = 0.0f;
    m[0] = m[5] = m[10] = m[15] = 1.0f;
    m[9] = pitch;  // any element: the matrix only has to differ
    m[14] = z;
}
}  // namespace

TEST_CASE("camera pause: a paused game (same matrix) gets the last rendered view back, the clock stops") {
    Freeze f;
    float m[16], out[16];
    bool resumed = false;
    double t = 0;
    // Live frames: the game's camera moves; what DS2Fix rendered (game + 20 side offset, say) is remembered.
    for (int i = 0; i < 10; ++i, t += 1.0 / 60) {
        Mat(m, 100.0f + i, 0.1f);
        CHECK_FALSE(f.Step(t, m, true, true, resumed));
        Mat(out, 120.0f + i, 0.1f);
        f.Rendered(out);
    }
    // The clock as of the last live frame (t has already moved on one frame): the frame interval that ends in the first
    // frozen frame is paused time too (the view stood still through it).
    double clock = f.Now(t - 1.0 / 60);
    // Paused 5 s: the game's matrix stays the same; every frame gets the last rendered one back.
    for (int i = 0; i < 300; ++i, t += 1.0 / 60) {
        CHECK(f.Step(t, m, true, true, resumed));
        CHECK(f.out[14] == 129.0f);
        CHECK(f.Now(t) == doctest::Approx(clock).epsilon(1e-9));  // the camera clock stands still
    }
    // Resume: the first live frame is flagged, the clock goes on from where it stopped.
    Mat(m, 110.0f, 0.1f);
    CHECK_FALSE(f.Step(t, m, true, true, resumed));
    CHECK(resumed);
    CHECK(f.resumes == 1u);
    CHECK(f.Now(t) == doctest::Approx(clock).epsilon(1e-6));
    t += 1.0 / 60;
    Mat(m, 111.0f, 0.1f);
    CHECK_FALSE(f.Step(t, m, true, true, resumed));
    CHECK_FALSE(resumed);
    CHECK(f.Now(t) == doctest::Approx(clock + 1.0 / 60).epsilon(1e-6));
}

TEST_CASE("camera pause: no freeze while not allowed (camera editor, cinematic) or on the first frame") {
    Freeze f;
    float m[16];
    bool resumed = false;
    Mat(m, 100.0f, 0.0f);
    CHECK_FALSE(f.Step(0.0, m, true, true, resumed));  // nothing to compare with yet
    f.Rendered(m);
    CHECK_FALSE(f.Step(0.1, m, false, true, resumed));  // the editor is open: live (its values change while paused)
    CHECK_FALSE(f.Step(0.2, m, true, true, resumed));   // ... and the next allowed frame starts fresh
    f.Rendered(m);
    CHECK(f.Step(0.3, m, true, true, resumed));
}

TEST_CASE("camera pause: a still camera in gameplay (aiming without turning, standing) is never frozen") {
    // 2026-12-03: the aim camera starts at DS2Fix's values, so aiming without turning gives the same matrix bit for bit
    // every frame. Frozen, those frames returned the view from before the aim and the aim side offset never eased in.
    Freeze f;
    float m[16], out[16];
    bool resumed = false;
    double t = 0;
    Mat(m, 100.0f, 0.1f);
    for (int i = 0; i < 120; ++i, t += 1.0 / 60) {
        CHECK_FALSE(f.Step(t, m, true, false, resumed));  // not paused: live however still the camera is
        CHECK_FALSE(resumed);
        Mat(out, 100.0f, 0.1f);
        out[12] = 20.0f * i / 119;  // the aim side offset easing in on top of the still game camera
        f.Rendered(out);
        CHECK(f.Now(t) == doctest::Approx(t).epsilon(1e-9));  // the camera clock runs
    }
    CHECK(f.paused == 0.0);
    CHECK(f.resumes == 0u);
    CHECK(f.out[12] == 20.0f);
    // Then the pause menu opens: the next frame with the same matrix is frozen right away, with the eased view.
    CHECK(f.Step(t, m, true, true, resumed));
    CHECK(f.out[12] == 20.0f);
    double clock = f.Now(t);
    t += 1.0 / 60;
    CHECK(f.Step(t, m, true, true, resumed));
    CHECK(f.Now(t) == doctest::Approx(clock).epsilon(1e-9));
    // The game runs again with the camera still where it was: live (nothing frozen), flagged as resumed once.
    t += 1.0 / 60;
    CHECK_FALSE(f.Step(t, m, true, false, resumed));
    CHECK(resumed);
    t += 1.0 / 60;
    CHECK_FALSE(f.Step(t, m, true, false, resumed));
    CHECK_FALSE(resumed);
    CHECK(f.resumes == 1u);
}

TEST_CASE("camera pause: paused but the game's camera moves: live") {
    Freeze f;
    float m[16];
    bool resumed = false;
    Mat(m, 100.0f, 0.0f);
    CHECK_FALSE(f.Step(0.0, m, true, true, resumed));
    f.Rendered(m);
    Mat(m, 101.0f, 0.0f);
    CHECK_FALSE(f.Step(0.1, m, true, true, resumed));  // the frame the world still updated in
    f.Rendered(m);
    CHECK(f.Step(0.2, m, true, true, resumed));
}

TEST_CASE("camera pause: the matrix read several times a frame (render view, picking) is live in gameplay") {
    // 2026-12-03 (report 23:37): every repeated read of a frame matched the first and counted as paused, so the camera
    // clock stood still all through gameplay.
    Freeze f;
    float m[16], out[16];
    bool resumed = false;
    double t = 0;
    for (int i = 0; i < 180; ++i, t += 1.0 / 60) {
        Mat(m, 100.0f + i, 0.1f);  // Death moving: a new matrix each frame
        for (int read = 0; read < 3; ++read) {
            CHECK_FALSE(f.Step(t + read * 0.001, m, true, false, resumed));
            CHECK_FALSE(resumed);
            Mat(out, 100.0f + i, 0.1f);
            f.Rendered(out);
        }
    }
    CHECK(f.paused == 0.0);
    CHECK(f.Now(t) == doctest::Approx(t).epsilon(1e-9));
    // Paused for 2 s, still read three times a frame: all frozen, the clock stops; the resume reports how long.
    double clock = f.Now(t - 1.0 / 60 + 0.002);
    for (int i = 0; i < 120; ++i, t += 1.0 / 60)
        for (int read = 0; read < 3; ++read) CHECK(f.Step(t + read * 0.001, m, true, true, resumed));
    CHECK(f.Now(t - 1.0 / 60 + 0.002) == doctest::Approx(clock).epsilon(1e-9));  // as of the last paused read
    Mat(m, 500.0f, 0.1f);
    CHECK_FALSE(f.Step(t, m, true, false, resumed));
    CHECK(resumed);
    CHECK(f.heldFor == doctest::Approx(2.0).epsilon(0.02));
    CHECK(f.Now(t) == doctest::Approx(clock).epsilon(1e-9));
}
