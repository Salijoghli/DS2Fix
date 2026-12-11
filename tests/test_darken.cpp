#include <doctest/doctest.h>

#include "darkenlogic.h"

using namespace darkenlogic;

namespace {
Sample S(uint64_t frame, double luma, float x = 15461, float yaw = -168, bool eligible = true) {
    Sample s;
    s.frame = frame;
    s.luma = luma;
    s.eligible = eligible;
    s.cam[0] = x, s.cam[1] = -288, s.cam[2] = 12871;
    s.yaw = yaw, s.pitch = -16;
    return s;
}
// Feeds frames [from, to) at `luma`, the camera moving `step` units a frame; returns the events.
// `settled`: as if gameplay had already run for the settle time (kSettleSamples) before `from`.
int Feed(Detector& d, uint64_t from, uint64_t to, double luma, double t0, float step = 15, Event* ev = nullptr,
         bool settled = false) {
    int n = 0;
    if (settled) d.run = kSettleSamples;
    for (uint64_t f = from; f < to; ++f) {
        Event e;
        if (d.Add(S(f, luma, 15000 + step * static_cast<float>(f)), t0 + f / 60.0, e)) {
            ++n;
            if (ev) *ev = e;
        }
    }
    return n;
}
}  // namespace

TEST_CASE("darken: the step thresholds") {
    CHECK(Step(47, 25) == -1);  // the crag ride: 47 -> 25 in one frame
    CHECK(Step(47, 30) == 0);   // 0.64: not enough
    CHECK(Step(25, 47) == 1);
    CHECK(Step(25, 38) == 0);
    CHECK(Step(40, 3) == 0);    // to black: a fade or a loading screen
    CHECK(Step(2, 40) == 0);
    CHECK(Holds(-1, 47, 30));
    CHECK_FALSE(Holds(-1, 47, 40));
    CHECK(Holds(1, 25, 40));
    CHECK_FALSE(Holds(1, 25, 30));
}

TEST_CASE("darken: the camera must barely move between the two frames") {
    Sample a = S(10, 47), b = S(11, 25);
    CHECK(CameraStill(b, a));
    b.cam[0] += 50;  // a gallop frame
    CHECK(CameraStill(b, a));
    b.cam[0] += 100;  // a cut
    CHECK_FALSE(CameraStill(b, a));
    b = S(12, 25);
    b.cam[0] += 100;  // two frames apart: twice the room
    CHECK(CameraStill(b, a));
    b = S(11, 25, 15461, -168 + 3);
    CHECK(CameraStill(b, a));
    b = S(11, 25, 15461, -168 + 10);  // a fast turn
    CHECK_FALSE(CameraStill(b, a));
    CHECK(WrapDeg(179 - (-179)) == doctest::Approx(-2));
    b = S(11, 25, 15461, 179);
    a = S(10, 47, 15461, -179);  // across +-180
    CHECK(CameraStill(b, a));
}

TEST_CASE("darken: the crag ride step is logged once it holds") {
    Detector d;
    CHECK(Feed(d, 1, 100, 47, 0, 15, nullptr, true) == 0);
    Event e;
    CHECK(Feed(d, 100, 100 + kHoldSamples - 1, 25, 0, 15, &e) == 0);  // not held long enough yet
    CHECK(Feed(d, 100 + kHoldSamples - 1, 100 + kHoldSamples, 25, 0, 15, &e) == 1);
    // Spread over two frames (47 -> 36 -> 25): against the frame two back.
    Detector two;
    Feed(two, 1, 100, 47, 0, 15, nullptr, true);
    Event e2;
    Feed(two, 100, 101, 36, 0, 15, &e2);
    CHECK(Feed(two, 101, 120, 25, 0, 15, &e2) == 1);
    CHECK(e2.before.frame == 99);
    CHECK(e2.after.frame == 101);
    CHECK(e.dir == -1);
    CHECK(e.before.luma == 47);
    CHECK(e.after.luma == 25);
    CHECK(e.before.frame == 99);
    CHECK(e.after.frame == 100);
    CHECK(Feed(d, 120, 300, 25, 0) == 0);  // it stays dark: no second event
}

TEST_CASE("darken: flashes, cuts, menus and slow changes are not logged") {
    Detector d;
    Feed(d, 1, 100, 47, 0, 15, nullptr, true);
    CHECK(Feed(d, 100, 103, 120, 0) == 0);  // a 3 frame flash
    CHECK(Feed(d, 103, 200, 47, 0) == 0);
    // A slow fade into a cave: 47 -> 20 over a second.
    int n = 0;
    for (uint64_t f = 200; f < 260; ++f) {
        Event e;
        n += d.Add(S(f, 47 - (f - 200) * 0.45, 15000), f / 60.0, e);
    }
    CHECK(n == 0);
    // A camera cut with a darker view: moved 2000 units in a frame.
    Detector c;
    Feed(c, 1, 100, 47, 0, 15, nullptr, true);
    Event e;
    CHECK_FALSE(c.Add(S(100, 20, 20000), 2.0, e));
    CHECK(Feed(c, 101, 140, 20, 0, 0) == 0);
    // Not eligible (a menu came up): no step across it.
    Detector m;
    Feed(m, 1, 100, 47, 0, 15, nullptr, true);
    CHECK_FALSE(m.Add(S(100, 20, 15000, -168, false), 2.0, e));
    CHECK(Feed(m, 101, 140, 20, 0) == 0);
}

TEST_CASE("darken: not in the first seconds of gameplay (a load's arrival settling)") {
    Detector d;
    CHECK(Feed(d, 1, 30, 103, 0) == 0);
    CHECK(Feed(d, 30, 60, 42, 0) == 0);  // 103 -> 42 half a second after the loading screen
    CHECK(Feed(d, 60, 200, 42, 0) == 0);
    CHECK(Feed(d, 200, 220, 20, 0) == 1);  // settled: logged
}

TEST_CASE("darken: a gap of more than two frames is not a step; rate limit") {
    Detector d;
    Feed(d, 1, 100, 47, 0, 15, nullptr, true);
    Event e;
    CHECK_FALSE(d.Add(S(103, 25), 2.0, e));  // three frames after the last sample
    CHECK(Feed(d, 104, 140, 25, 0) == 0);
    // Two steps 2 s apart: only the first is logged, the second counted as suppressed.
    Detector r;
    Feed(r, 1, 100, 47, 0, 15, nullptr, true);
    CHECK(Feed(r, 100, 120, 25, 0) == 1);
    CHECK(Feed(r, 120, 200, 47, 0) == 0);  // the rise back is a step too, inside the gap
    CHECK(r.suppressed == 1);
    CHECK(Feed(r, 200, 300, 47, 0) == 0);
    Feed(r, 1290, 1300, 47, 0);
    CHECK(Feed(r, 1300, 1320, 25, 0) == 1);  // 20 s later
}
