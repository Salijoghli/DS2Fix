#include <doctest/doctest.h>

#include <cmath>
#include <cstring>

#include "splitcamlogic.h"

using namespace splitcam;

namespace {
// Camera 160 behind / 30 above a body at (x, y, 0) looking along +X (rows right, up, back, position).
void Cam(float* m, float x, float y) {
    for (int i = 0; i < 16; ++i) m[i] = 0.0f;
    m[1] = -1.0f;              // right = -Y
    m[6] = 1.0f;               // up = Z
    m[8] = -1.0f;              // back = -X
    m[12] = x - 160.0f, m[13] = y, m[14] = 30.0f, m[15] = 1.0f;
}
float Dist(const float* c, const float* p) {
    float dx = c[0] - p[0], dy = c[1] - p[1], dz = c[2] - p[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// One frame: m = the matrix the last update left, pos = this frame's position before the clamp (starts as m's).
Keep::Result Frame(Keep& k, double t, uintptr_t st, uintptr_t bd, const float* p, const float* m, float* pos,
                   bool splitter, bool on, bool blending = false) {
    pos[0] = m[12], pos[1] = m[13], pos[2] = m[14];
    return k.Step(t, st, bd, p, m, pos, splitter, on, blending);
}
}  // namespace

TEST_CASE("split camera: the new state starts from the old position moved with the body") {
    Keep k;
    float m[16], pos[3], death[3] = {0, 0, 0}, soul[3] = {0, 50, 0};
    Cam(m, 0, 0);
    for (int i = 0; i < 10; ++i) CHECK_FALSE(Frame(k, i / 60.0, 1, 100, death, m, pos, false, true).kept);
    const float before = Dist(pos, death);
    // The split: a new state, the soul in focus, the camera where it was (the game's start pose).
    auto r = Frame(k, 11 / 60.0, 2, 200, soul, m, pos, true, true);
    CHECK(r.kept);
    CHECK(Dist(pos, soul) == doctest::Approx(before));
    CHECK(pos[1] == doctest::Approx(50.0f));
    CHECK(r.distBefore == doctest::Approx(before));
    // Later frames of the same state: left alone.
    Cam(m, 5, 50);
    CHECK_FALSE(Frame(k, 12 / 60.0, 2, 200, soul, m, pos, true, true).kept);
    CHECK(pos[0] == doctest::Approx(-155.0f));
}

TEST_CASE("split camera: a rejoin after the 0.4 s focus camera snap is kept too") {
    Keep k;
    float m[16], pos[3], soul[3] = {0, 50, 0}, death[3] = {0, 0, 0};
    Cam(m, 0, 50);
    Frame(k, 0.0, 2, 200, soul, m, pos, false, true);
    float snapped[16];
    Cam(snapped, 300, 300);  // what the focus object camera left
    auto r = Frame(k, 0.42, 3, 100, death, snapped, pos, true, true);
    CHECK(r.kept);
    CHECK(pos[0] == doctest::Approx(-160.0f));
    CHECK(pos[1] == doctest::Approx(0.0f));
}

TEST_CASE("split camera: other switches are the game's") {
    float m[16], pos[3], a[3] = {0, 0, 0}, b[3] = {0, 50, 0}, far[3] = {5000, 0, 0};
    Cam(m, 0, 0);
    SUBCASE("switch off") {
        Keep k;
        Frame(k, 0, 1, 100, a, m, pos, false, false);
        CHECK_FALSE(Frame(k, 0.02, 2, 200, b, m, pos, true, false).kept);
    }
    SUBCASE("not a Soul Splitter switch") {
        Keep k;
        Frame(k, 0, 1, 100, a, m, pos, false, true);
        CHECK_FALSE(Frame(k, 0.02, 2, 200, b, m, pos, false, true).kept);
    }
    SUBCASE("same body (a desc change)") {
        Keep k;
        Frame(k, 0, 1, 100, a, m, pos, false, true);
        CHECK_FALSE(Frame(k, 0.02, 2, 100, b, m, pos, true, true).kept);
    }
    SUBCASE("too long a gap") {
        Keep k;
        Frame(k, 0, 1, 100, a, m, pos, false, true);
        CHECK_FALSE(Frame(k, kMaxGap + 0.1, 2, 200, b, m, pos, true, true).kept);
    }
    SUBCASE("the body moved far (level load)") {
        Keep k;
        Frame(k, 0, 1, 100, a, m, pos, false, true);
        CHECK_FALSE(Frame(k, 0.02, 2, 200, far, m, pos, true, true).kept);
        CHECK(pos[0] == m[12]);
    }
}

TEST_CASE("split camera: the old min distance caps the new state's for a while") {
    Keep k;
    float m[16], pos[3], a[3] = {0, 0, 0}, b[3] = {0, 50, 0};
    auto yes = [] { return true; };
    auto no = [] { return false; };
    Cam(m, 0, 0);
    Frame(k, 0, 1, 100, a, m, pos, false, true);
    CHECK(k.Min(1, 0.0, 120.0f, true, no) == 120.0f);
    CHECK(k.Min(2, 0.02, 150.0f, true, yes) == 120.0f);
    CHECK(k.Min(2, 0.02, 150.0f, true, no) == 150.0f);
    CHECK(Frame(k, 0.02, 2, 200, b, m, pos, true, true).kept);
    CHECK(k.Min(2, 0.5, 150.0f, true, no) == 120.0f);
    CHECK(k.Min(2, 0.5, 150.0f, false, no) == 150.0f);
    CHECK(k.Min(2, 0.5 + kMinCarry, 150.0f, true, no) == 150.0f);
    CHECK(k.Min(2, 0.6, 100.0f, true, no) == 100.0f);  // never raises it
}

TEST_CASE("split camera: the kept target holds while the game's blend runs, moving with the body") {
    Keep k;
    float m[16], pos[3], death[3] = {0, 0, 0}, soul[3] = {0, 50, 0};
    Cam(m, 0, 0);
    Frame(k, 0.0, 1, 100, death, m, pos, false, true);
    CHECK(Frame(k, 1 / 60.0, 2, 200, soul, m, pos, true, true, true).kept);
    // The blend moved the camera only a little: the target stays the kept pose.
    m[13] = 2.7f;
    auto r = Frame(k, 2 / 60.0, 2, 200, soul, m, pos, true, true, true);
    CHECK(r.held);
    CHECK(pos[0] == doctest::Approx(-160.0f));
    CHECK(pos[1] == doctest::Approx(50.0f));
    // The soul walks on: the target goes with it.
    float walked[3] = {10, 50, 0};
    CHECK(Frame(k, 3 / 60.0, 2, 200, walked, m, pos, true, true, true).held);
    CHECK(pos[0] == doctest::Approx(-150.0f));
    // The blend is over: the state carries on from the camera.
    CHECK_FALSE(Frame(k, 4 / 60.0, 2, 200, walked, m, pos, true, true, false).held);
    CHECK(pos[1] == doctest::Approx(2.7f));
    // ... and a blend later in the same state is left alone.
    CHECK_FALSE(Frame(k, 5 / 60.0, 2, 200, walked, m, pos, true, true, true).held);
}

TEST_CASE("split camera: the hold ends after kHoldMax and with the switch off") {
    Keep k;
    float m[16], pos[3], death[3] = {0, 0, 0}, soul[3] = {0, 50, 0};
    Cam(m, 0, 0);
    Frame(k, 0.0, 1, 100, death, m, pos, false, true);
    CHECK(Frame(k, 0.02, 2, 200, soul, m, pos, true, true, true).kept);
    CHECK_FALSE(Frame(k, 0.04, 2, 200, soul, m, pos, true, false, true).held);
    Keep k2;
    Frame(k2, 0.0, 1, 100, death, m, pos, false, true);
    CHECK(Frame(k2, 0.02, 2, 200, soul, m, pos, true, true, true).kept);
    CHECK_FALSE(Frame(k2, 0.02 + kHoldMax + 0.01, 2, 200, soul, m, pos, true, true, true).held);
}

TEST_CASE("split camera: the rejoin's focus object camera keeps the last platform view") {
    Freeze f;
    float plat[16], m[16];
    Cam(plat, 0, 50);
    std::memcpy(m, plat, sizeof m);
    CHECK_FALSE(f.Frame(0.0, 2, kPlatform, false, m, true));
    // The rejoin: the focus object camera starts on Death's body and turns the view.
    Cam(m, 300, 300);
    CHECK(f.Frame(1 / 60.0, 5, kFocusObject, true, m, true));
    CHECK(m[12] == doctest::Approx(plat[12]));
    CHECK(m[13] == doctest::Approx(plat[13]));
    Cam(m, 300, 300);
    CHECK(f.Frame(0.3, 5, kFocusObject, false, m, true));  // held once decided
    CHECK(m[13] == doctest::Approx(50.0f));
    CHECK(f.freezes == 1);
    Cam(m, 300, 300);
    CHECK_FALSE(f.Frame(1 / 60.0 + kFreezeMax + 0.01, 5, kFocusObject, true, m, true));
    CHECK_FALSE(f.Frame(1.2, 3, kPlatform, false, m, true));
}

TEST_CASE("split camera: other focus object cameras are the game's") {
    float plat[16], m[16];
    Cam(plat, 0, 50);
    SUBCASE("not on a split body (a puzzle's door)") {
        Freeze f;
        std::memcpy(m, plat, sizeof m);
        f.Frame(0.0, 2, kPlatform, false, m, true);
        Cam(m, 300, 300);
        CHECK_FALSE(f.Frame(0.02, 5, kFocusObject, false, m, true));
        CHECK_FALSE(f.Frame(0.2, 5, kFocusObject, false, m, true));
        CHECK(m[13] == doctest::Approx(300.0f));
    }
    SUBCASE("seen too late") {
        Freeze f;
        std::memcpy(m, plat, sizeof m);
        f.Frame(0.0, 2, kPlatform, false, m, true);
        Cam(m, 300, 300);
        f.Frame(0.02, 5, kFocusObject, false, m, true);
        CHECK_FALSE(f.Frame(0.02 + kRejoinWindow + 0.01, 5, kFocusObject, true, m, true));
    }
    SUBCASE("switch off") {
        Freeze f;
        std::memcpy(m, plat, sizeof m);
        f.Frame(0.0, 2, kPlatform, false, m, false);
        Cam(m, 300, 300);
        CHECK_FALSE(f.Frame(0.02, 5, kFocusObject, true, m, false));
    }
    SUBCASE("another state kind") {
        Freeze f;
        std::memcpy(m, plat, sizeof m);
        f.Frame(0.0, 2, kPlatform, false, m, true);
        Cam(m, 300, 300);
        CHECK_FALSE(f.Frame(0.02, 5, kOther, true, m, true));
    }
}

TEST_CASE("split camera: after a rejoin keep the camera doesn't drop next to the focus") {
    Near n;
    float m[16], f[3] = {0, 0, 30};
    n.Kept(7, 1.0, nullptr);
    Cam(m, 160, 150);
    CHECK_FALSE(n.Frame(1.0, 7, f, m, true));
    Cam(m, 160, 2);  // next to Death
    f[0] = 5;
    CHECK(n.Frame(1.1, 7, f, m, true));
    CHECK(m[12] == doctest::Approx(5.0f));
    CHECK(m[13] == doctest::Approx(150.0f));
    CHECK(n.guards == 1);
    Cam(m, 160, 2);
    CHECK_FALSE(n.Frame(1.0 + kNearWindow + 0.01, 7, f, m, true));  // window over
    CHECK(m[13] == doctest::Approx(2.0f));
    SUBCASE("another state, or switch off") {
        Near n2;
        n2.Kept(7, 1.0, nullptr);
        Cam(m, 160, 150);
        n2.Frame(1.0, 7, f, m, true);
        Cam(m, 160, 2);
        CHECK_FALSE(n2.Frame(1.1, 8, f, m, true));
        Near n3;
        n3.Kept(7, 1.0, nullptr);
        Cam(m, 160, 150);
        n3.Frame(1.0, 7, f, m, false);
        Cam(m, 160, 2);
        CHECK_FALSE(n3.Frame(1.1, 7, f, m, false));
    }
    SUBCASE("no good frame yet") {
        Near n4;
        n4.Kept(7, 1.0, nullptr);
        Cam(m, 160, 2);
        CHECK_FALSE(n4.Frame(1.0, 7, f, m, true));
    }
    SUBCASE("next to the focus from the first frame: the kept pose") {
        Near n5;
        float kept[16];
        Cam(kept, 160, 140);
        n5.Kept(7, 1.0, kept);
        Cam(m, 160, 2);
        CHECK(n5.Frame(1.0, 7, f, m, true));
        CHECK(m[13] == doctest::Approx(140.0f));
        f[1] = 10;  // the focus moves: the held pose moves with it
        Cam(m, 160, 12);
        CHECK(n5.Frame(1.1, 7, f, m, true));
        CHECK(m[13] == doctest::Approx(150.0f));
    }
}
