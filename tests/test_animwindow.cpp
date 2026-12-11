#include <doctest/doctest.h>

#include "animwindowlogic.h"

using animwindow::Cache;

namespace {
int a, b;  // keys
constexpr float kLo = 13 / 30.f, kHi = 15 / 30.f;  // the ceiling hook's release: transition frame 13, fire frame 15
}  // namespace

TEST_CASE("animwindow: a range sampled at 20 fps is left to the game") {
    Cache c;
    float t = 0;
    for (uint64_t f = 1; f < 20; ++f, t += 0.05f) CHECK_FALSE(c.Step(&a, t, f, kLo, kHi, true));
}

TEST_CASE("animwindow: one 0.1 s frame over the range is caught once") {
    Cache c;
    CHECK_FALSE(c.Step(&a, 0.40f, 10, kLo, kHi, true));
    CHECK(c.Step(&a, 0.51f, 11, kLo, kHi, true));
    CHECK_FALSE(c.Step(&a, 0.55f, 12, kLo, kHi, true));  // already past
}

TEST_CASE("animwindow: a steady 12 fps step over it is caught, landing on its end is the game's") {
    Cache c;
    c.Step(&a, 0.419f, 10, kLo, kHi, true);
    CHECK(c.Step(&a, 0.502f, 11, kLo, kHi, true));
    Cache d;
    d.Step(&a, 0.40f, 10, kLo, kHi, true);
    CHECK_FALSE(d.Step(&a, 0.50f, 11, kLo, kHi, true));  // a steady 10 fps lands on the fire frame: the game takes it
}

TEST_CASE("animwindow: nothing without the check, after a gap, or on a new animation") {
    Cache c;
    c.Step(&a, 0.40f, 10, kLo, kHi, false);  // a sample from the window check
    CHECK_FALSE(c.Step(&a, 0.51f, 11, kLo, kHi, false));
    Cache g;
    g.Step(&a, 0.40f, 10, kLo, kHi, true);
    CHECK_FALSE(g.Step(&a, 0.51f, 12, kLo, kHi, true));  // a frame missing in between
    Cache n;
    n.Step(&a, 2.30f, 10, kLo, kHi, true);
    CHECK_FALSE(n.Step(&a, 0.51f, 11, kLo, kHi, true));  // time went back: a new animation
    Cache first;
    CHECK_FALSE(first.Step(&a, 0.51f, 11, kLo, kHi, true));  // no earlier sample
}

TEST_CASE("animwindow: a sample noted by the window check counts as the previous frame") {
    Cache c;
    c.Step(&a, 0.40f, 10, 0, 0, false);  // seen this frame (window check)
    CHECK(c.Step(&a, 0.51f, 11, kLo, kHi, true));  // fire check next frame
}

TEST_CASE("animwindow: a frame landing inside the range or starting in it is the game's") {
    Cache c;
    c.Step(&a, 0.40f, 10, kLo, kHi, true);
    CHECK_FALSE(c.Step(&a, 0.45f, 11, kLo, kHi, true));  // inside: the game takes it
    Cache d;
    d.Step(&a, kLo, 10, kLo, kHi, true);
    CHECK_FALSE(d.Step(&a, 0.60f, 11, kLo, kHi, true));  // the previous frame was in it already
}

TEST_CASE("animwindow: several conditionals in a frame and repeated samples") {
    Cache c;
    c.Step(&a, 0.40f, 10, kLo, kHi, true);
    c.Step(&b, 1.00f, 10, 0.2f, 0.3f, true);
    c.Step(&a, 0.40f, 10, kLo, kHi, true);  // sampled twice in one frame: still one sample for frame 10
    CHECK(c.Step(&a, 0.51f, 11, kLo, kHi, true));
    CHECK_FALSE(c.Step(&b, 1.05f, 11, 0.2f, 0.3f, true));
}

TEST_CASE("animwindow: the cache reuses the oldest entry") {
    Cache c;
    static int keys[animwindow::kEntries + 4];
    for (size_t i = 0; i < animwindow::kEntries + 4; ++i) c.Step(&keys[i], 0.1f, 1 + i, kLo, kHi, true);
    c.Step(&keys[animwindow::kEntries + 3], 0.40f, 100, kLo, kHi, true);
    CHECK(c.Step(&keys[animwindow::kEntries + 3], 0.51f, 101, kLo, kHi, true));
}
