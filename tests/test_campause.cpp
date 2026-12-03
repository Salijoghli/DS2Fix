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
        CHECK_FALSE(f.Step(t, m, true, resumed));
        Mat(out, 120.0f + i, 0.1f);
        f.Rendered(out);
    }
    // The clock as of the last live frame (t has already moved on one frame): the frame interval that ends in the first
    // frozen frame is paused time too (the view stood still through it).
    double clock = f.Now(t - 1.0 / 60);
    // Paused 5 s: the game's matrix stays the same; every frame gets the last rendered one back.
    for (int i = 0; i < 300; ++i, t += 1.0 / 60) {
        CHECK(f.Step(t, m, true, resumed));
        CHECK(f.out[14] == 129.0f);
        CHECK(f.Now(t) == doctest::Approx(clock).epsilon(1e-9));  // the camera clock stands still
    }
    // Resume: the first live frame is flagged, the clock goes on from where it stopped.
    Mat(m, 110.0f, 0.1f);
    CHECK_FALSE(f.Step(t, m, true, resumed));
    CHECK(resumed);
    CHECK(f.resumes == 1u);
    CHECK(f.Now(t) == doctest::Approx(clock).epsilon(1e-6));
    t += 1.0 / 60;
    Mat(m, 111.0f, 0.1f);
    CHECK_FALSE(f.Step(t, m, true, resumed));
    CHECK_FALSE(resumed);
    CHECK(f.Now(t) == doctest::Approx(clock + 1.0 / 60).epsilon(1e-6));
}

TEST_CASE("camera pause: no freeze while not allowed (camera editor, cinematic) or on the first frame") {
    Freeze f;
    float m[16];
    bool resumed = false;
    Mat(m, 100.0f, 0.0f);
    CHECK_FALSE(f.Step(0.0, m, true, resumed));  // nothing to compare with yet
    f.Rendered(m);
    CHECK_FALSE(f.Step(0.1, m, false, resumed));  // the editor is open: live (its values change while paused)
    CHECK_FALSE(f.Step(0.2, m, true, resumed));   // ... and the next allowed frame starts fresh
    f.Rendered(m);
    CHECK(f.Step(0.3, m, true, resumed));
}
