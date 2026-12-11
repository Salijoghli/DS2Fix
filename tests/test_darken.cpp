#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>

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

namespace {
// A sample with a picture: `pic(x, y)` per tile, the camera at `x` turned to `yaw` / `pitch`.
template <class F>
Sample P(uint64_t frame, F pic, float yaw, float pitch = -8, float x = 18665) {
    Sample s = S(frame, 0, x, yaw);
    s.pitch = pitch;
    s.hasTiles = true;
    double sum = 0;
    for (int ty = 0; ty < kTilesH; ++ty)
        for (int tx = 0; tx < kTilesW; ++tx) sum += s.tiles[ty * kTilesW + tx] = static_cast<float>(pic(tx, ty));
    s.luma = sum / kTiles;
    return s;
}
// A scene panorama: bright on one side, dark on the other, with some texture; `col` is the picture's left edge in
// panorama tiles (a yaw turn slides it).
double Pano(int col, int x, int y, double scale = 1.0) {
    int c = col + x;
    double base = (c / 24) % 2 == 0 ? 100 : 12;
    return scale * (base + 6 * ((c * 7 + y * 3) % 5));
}
// A dark panorama with one bright doorway 10 tiles wide every 64 tiles (sliding it out of view halves the average).
double Door(int col, int x, int y) {
    int c = ((col + x) % 64 + 64) % 64;
    return (c < 10 ? 200 : 10) + 3 * ((c * 7 + y * 3) % 5);
}
}  // namespace

TEST_CASE("darken: tiles compared at the best shift") {
    // The picture slid 5 tiles (a turn of ~8 degrees): at the matching shift nothing changed.
    Sample a = P(10, [](int x, int y) { return Pano(0, x, y); }, 0);
    Sample b = P(11, [](int x, int y) { return Pano(5, x, y); }, 8);
    TileCheck t = CompareTiles(a, b, -1);
    CHECK(t.ok);
    CHECK(t.share == doctest::Approx(0));
    CHECK(std::abs(t.dx) == 5);
    // The same slide with the whole picture at half: most tiles darker at every shift.
    Sample c = P(11, [](int x, int y) { return Pano(5, x, y, 0.5); }, 8);
    t = CompareTiles(a, c, -1);
    CHECK(t.ok);
    CHECK(t.share > kTileShare);
    // No tiles (a copy without them): no check.
    Sample d = S(11, 20);
    CHECK_FALSE(CompareTiles(a, d, -1).ok);
}

TEST_CASE("darken: a step while the camera turns") {
    // A slow pad sweep (8 degrees a frame, the picture slides 5 tiles) and the whole picture halves: logged, as turning.
    Detector d;
    d.run = kSettleSamples;
    int col = 0;
    float yaw = 0;
    Event e;
    int n = 0;
    for (uint64_t f = 1; f < 40; ++f, col += 5, yaw += 8) {
        double scale = f >= 20 ? 0.4 : 1.0;
        n += d.Add(P(f, [&](int x, int y) { return Pano(col, x, y, scale); }, yaw), f / 60.0, e);
    }
    CHECK(n == 1);
    CHECK(e.kind == kTurning);
    CHECK(e.dir == -1);
    CHECK(e.after.frame == 20);
    CHECK(e.tiles.share > kTileShare);
    // A sweep past a bright doorway without a lighting change (13 degrees a frame, 8 tiles): the average halves in a
    // frame as the doorway slides out, never logged.
    Detector q;
    q.run = kSettleSamples;
    col = 0, yaw = 0;
    n = 0;
    double minStep = 1;
    double prev = 0;
    for (uint64_t f = 1; f < 600; ++f, col += 8, yaw += 13) {
        Sample s = P(f, [&](int x, int y) { return Door(col, x, y); }, yaw);
        if (prev > 0) minStep = std::min(minStep, s.luma / prev);
        prev = s.luma;
        n += q.Add(s, f / 60.0, e);
    }
    CHECK(minStep < kDropRatio);  // the averages alone would have stepped
    CHECK(n == 0);
    // A faster spin (20 degrees a frame) is not checked.
    Detector fast;
    fast.run = kSettleSamples;
    col = 0, yaw = 0;
    n = 0;
    for (uint64_t f = 1; f < 40; ++f, col += 12, yaw += 20) {
        double scale = f >= 20 ? 0.4 : 1.0;
        n += fast.Add(P(f, [&](int x, int y) { return Pano(col, x, y, scale); }, yaw), f / 60.0, e);
    }
    CHECK(n == 0);
}

TEST_CASE("darken: a dark state the step checks missed") {
    // Level ~55 for 4 s, then a drop to 12 during a fast spin (not checked), then it stays dark at the same spot.
    auto run = [](float walk, int darkFrames, Event* out) {
        Detector d;
        int n = 0;
        uint64_t f = 1;
        for (; f < 360; ++f) {
            Event e;
            n += d.Add(S(f, 55, 18665, -120), f / 60.0, e);
        }
        Event e;
        n += d.Add(S(f, 12, 18665, -100), f / 60.0, e);  // 20 degrees in a frame
        ++f;
        for (int i = 0; i < darkFrames; ++i, ++f)
            if (d.Add(S(f, 12, 18665 + walk * static_cast<float>(i), -100), f / 60.0, e)) {
                ++n;
                if (out) *out = e;
            }
        return n;
    };
    Event e;
    CHECK(run(0, kStuckSamples + 60, &e) == 1);
    CHECK(e.kind == kStuck);
    CHECK(e.dir == -1);
    CHECK(e.level == doctest::Approx(55));
    CHECK(e.before.luma == 55);
    CHECK(e.after.luma == 12);
    CHECK(run(0, 600, nullptr) == 1);              // once while it lasts
    CHECK(run(0, kStuckSamples - 30, nullptr) == 0);  // back before ~3 s
    CHECK(run(5, 600, nullptr) == 0);              // walking (5 units a frame) into a dark place leaves the radius
}

TEST_CASE("darken: a dark state needs the settle time and a level") {
    // Arrival in a dark place right after a load: the level starts there.
    Detector d;
    int n = 0;
    for (uint64_t f = 1; f < 30; ++f) {
        Event e;
        n += d.Add(S(f, 100, 18665), f / 60.0, e);
    }
    for (uint64_t f = 30; f < 900; ++f) {
        Event e;
        n += d.Add(S(f, 12, 18665), f / 60.0, e);
    }
    CHECK(n == 0);
    // A held darker step under the dark level is logged once by the step check, not again by the dark state.
    Detector s;
    n = 0;
    for (uint64_t f = 1; f < 400; ++f) {
        Event e;
        n += s.Add(S(f, 55, 18665), f / 60.0, e);
    }
    int kinds[3] = {};
    for (uint64_t f = 400; f < 1400; ++f) {
        Event e;
        if (s.Add(S(f, 12, 18665), f / 60.0, e)) ++n, ++kinds[e.kind];
    }
    CHECK(n == 1);
    CHECK(kinds[kStill] == 1);
}
