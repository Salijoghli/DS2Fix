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
    // Held kHoldSamples, then still waiting out the flash time (kFlashSec = 75 frames at 60 fps).
    CHECK(Feed(d, 100, 100 + kHoldSamples, 25, 0, 15, &e) == 0);
    CHECK(Feed(d, 100 + kHoldSamples, 170, 25, 0, 15, &e) == 0);
    CHECK(Feed(d, 170, 180, 25, 0, 15, &e) == 1);
    CHECK(e.heldSamples >= 75);
    // Spread over two frames (47 -> 36 -> 25): against the frame two back.
    Detector two;
    Feed(two, 1, 100, 47, 0, 15, nullptr, true);
    Event e2;
    Feed(two, 100, 101, 36, 0, 15, &e2);
    CHECK(Feed(two, 101, 200, 25, 0, 15, &e2) == 1);
    CHECK(e2.before.frame == 99);
    CHECK(e2.after.frame == 101);
    CHECK(e.dir == -1);
    CHECK(e.before.luma == 47);
    CHECK(e.after.luma == 25);
    CHECK(e.before.frame == 99);
    CHECK(e.after.frame == 100);
    CHECK(Feed(d, 180, 400, 25, 0) == 0);  // it stays dark: no second event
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
    CHECK(Feed(d, 200, 300, 20, 0) == 1);  // settled: logged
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
    CHECK(Feed(r, 100, 200, 25, 0) == 1);
    CHECK(Feed(r, 200, 300, 47, 0) == 0);  // the rise back is a step too, inside the gap
    CHECK(r.suppressed == 1);
    CHECK(Feed(r, 300, 400, 47, 0) == 0);
    Feed(r, 1290, 1300, 47, 0);
    CHECK(Feed(r, 1300, 1400, 25, 0) == 1);  // 20 s later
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
    for (uint64_t f = 1; f < 120; ++f, col += 5, yaw += 8) {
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
    for (uint64_t f = 1; f < 120; ++f, col += 12, yaw += 20) {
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

namespace {
// The Vulgrim picture: the top-right third sunlit (rock and sky, ~150), the rest in shade (`shade`, textured).
double Vulgrim(int x, int y, double shade, int slide = 0) {
    int c = x + slide;
    if (c >= 20 && y < 8) return 150 + 5 * ((c * 3 + y) % 4);
    return shade * (1.0 + 0.2 * ((c * 7 + y * 3) % 5) / 4.0);
}
}  // namespace

TEST_CASE("darken: the shaded half") {
    Sample a = P(1, [](int x, int y) { return Vulgrim(x, y, 30); }, 127);
    SetShade(a);
    CHECK(a.shade == doctest::Approx(30 * 1.1).epsilon(0.05));
    CHECK(ShadeStep(33, 20) == -1);
    CHECK(ShadeStep(33, 25) == 0);   // 0.76
    CHECK(ShadeStep(20, 33) == 1);
    CHECK(ShadeStep(2, 20) == 0);    // from black
    CHECK(ShadeHolds(-1, 33, 25));
    CHECK_FALSE(ShadeHolds(-1, 33, 28));
}

TEST_CASE("darken: a step in the shaded half only (Vulgrim, 2026-12-12)") {
    // The shade goes 30 -> 18 (x0.6), the sunlit third stays: the whole picture only ~x0.77, under the 0.6 step.
    auto run = [](double after, uint64_t from, int hold, float strafe, int* kind, double* whole) {
        Detector d;
        d.run = kSettleSamples;
        Event e;
        int n = 0;
        double first = 0, last = 0;
        for (uint64_t f = 1; f < 160; ++f) {
            double sh = f >= from && f < from + hold ? after : 30;
            Sample s = P(f, [&](int x, int y) { return Vulgrim(x, y, sh); }, 127, -1, 19105 + strafe * f);
            SetShade(s);
            if (f == from - 1) first = s.luma;
            if (f == from) last = s.luma;
            if (d.Add(s, f / 60.0, e)) {
                ++n;
                *kind = e.kind;
            }
        }
        *whole = last / first;
        return n;
    };
    int kind = -1;
    double whole = 0;
    CHECK(run(18, 20, 200, 3, &kind, &whole) == 1);  // strafing 3 units a frame
    CHECK(kind == kShaded);
    CHECK(whole > kDropRatio);  // the whole-picture check alone would not have seen it
    CHECK(run(50, 20, 200, 3, &kind, &whole) == 1);  // brighter
    CHECK(kind == kShaded);
    CHECK(run(18, 20, 3, 3, &kind, &whole) == 0);    // a 3-frame dip: doesn't hold
    CHECK(run(18, 20, 40, 3, &kind, &whole) == 0);   // back after 0.67 s: a flash
    // x0.8 with every shaded tile moving together: logged since 2026-12-15 (the Tree switch was x0.81, the narrow 0.7x
    // step missed it); x0.88 is under the smaller step too. Shade changes of x0.8 that only some tiles make: the
    // partial cases below.
    CHECK(run(24, 20, 200, 3, &kind, &whole) == 1);
    CHECK(run(26.4, 20, 200, 3, &kind, &whole) == 0);  // x0.88: too small
    // The same step with the camera cut (moving 200 units a frame): not compared.
    CHECK(run(18, 20, 200, 200, &kind, &whole) == 0);
    // Slow change (dusk-like): 30 -> 18 over 40 frames, never 0.7x in one or two frames.
    Detector d;
    d.run = kSettleSamples;
    Event e;
    int n = 0;
    for (uint64_t f = 1; f < 80; ++f) {
        double sh = f < 20 ? 30 : f < 60 ? 30 - 12.0 * (f - 20) / 40 : 18;
        Sample s = P(f, [&](int x, int y) { return Vulgrim(x, y, sh); }, 127, -1);
        SetShade(s);
        n += d.Add(s, f / 60.0, e);
    }
    CHECK(n == 0);
}

TEST_CASE("darken: the camera jumping past a pillar is not a light") {
    // DLC2_Rm10: the shaded half 8.2 -> 16.1 at once; the camera moved 58 units in one frame, `lead` frames before the picture shows it.
    auto run = [](float jump, int lead, float walk) {
        Detector d;
        d.run = kSettleSamples;
        Event e;
        int n = 0;
        for (uint64_t f = 1; f < 200; ++f) {
            Sample s = P(f, [&](int x, int y) { return Vulgrim(x, y, f >= 40 ? 16.1 : 8.2); }, 127, -1,
                         7063 + walk * f + (f + lead >= 40 ? jump : 0));
            SetShade(s);
            n += d.Add(s, f / 60.0, e);
        }
        return n;
    };
    CHECK(run(0, 0, 2) == 1);  // the same step with the camera steady: a light
    for (int lead : {0, 1, 2}) CHECK(run(58, lead, 2) == 0);
    CHECK(run(58, 20, 2) == 1);   // a jump long before
    CHECK(run(25, 1, 2) == 1);    // a small one doesn't change the view that much
    CHECK(run(30, 1, 15) == 1);   // a gallop's uneven frame (15 -> 45)
    CHECK(Snapped(3, 58));
    CHECK_FALSE(Snapped(20, 58));
}

TEST_CASE("darken: the shaded half with no lighting change") {
    // Strafing slides the picture a tile a frame; the shade stays: nothing. Also the door sweep with SetShade.
    Detector d;
    d.run = kSettleSamples;
    Event e;
    int n = 0;
    for (uint64_t f = 1; f < 300; ++f) {
        int p = static_cast<int>((f / 3) % 46);
        int slide = p < 23 ? p : 46 - p;  // back and forth over the sunlit edge, a tile every 3 frames
        Sample s = P(f, [&](int x, int y) { return Vulgrim(x, y, 30, slide); }, 127, -1, 19105 + 3.0f * (f % 60));
        SetShade(s);
        n += d.Add(s, f / 60.0, e);
    }
    CHECK(n == 0);
    Detector q;
    q.run = kSettleSamples;
    n = 0;
    int col = 0;
    float yaw = 0;
    for (uint64_t f = 1; f < 600; ++f, col += 8, yaw += 13) {
        Sample s = P(f, [&](int x, int y) { return Door(col, x, y); }, yaw);
        SetShade(s);
        n += q.Add(s, f / 60.0, e);
    }
    CHECK(n == 0);
}

namespace {
// The Tree picture (shadow hunt, 2026-12-13): a sunlit top half (sky and lit bark, ~100) and a shaded bottom half
// (`shade`, textured); the switch scales the shaded half and part of the lit half (whole picture x0.85 / x0.90).
double Tree(int x, int y, double shade, double lit = 100) {
    if (y < 9) return lit * (1.0 + 0.1 * ((x * 5 + y) % 3));
    return shade * (1.0 + 0.3 * ((x * 7 + y * 3) % 5) / 4.0);
}
// A slow camera turn (~0.3 degrees a frame, as camsweep's mouse turn) with the shaded half `sh(f)` and the lit `lit(f)`.
template <class Sh, class Lit>
int TreeRun(Sh sh, Lit lit, uint64_t frames, Event* out, double* wholeStep = nullptr) {
    Detector d;
    d.run = kSettleSamples;
    int n = 0;
    double prev = 0;
    for (uint64_t f = 1; f < frames; ++f) {
        double a = sh(f), b = lit(f);
        Sample s = P(f, [&](int x, int y) { return Tree(x, y, a, b); }, 60 + 0.3f * f, 0, -8114);
        SetShade(s);
        if (wholeStep && prev > 0 && std::abs(std::log(s.luma / prev)) > std::abs(std::log(*wholeStep)))
            *wholeStep = s.luma / prev;
        prev = s.luma;
        Event e;
        if (d.Add(s, f / 60.0, e)) {
            ++n;
            if (out) *out = e;
        }
    }
    return n;
}
}  // namespace

TEST_CASE("darken: the Tree switch (shaded half x0.77 / x0.81, whole x0.85 / x0.90) is logged") {
    Event e;
    double whole = 1;
    // x0.77 in the shade, the lit half x0.95: the whole picture about x0.85.
    CHECK(TreeRun([](uint64_t f) { return f < 200 ? 36.3 : 27.9; }, [](uint64_t f) { return f < 200 ? 100.0 : 95.0; },
                  400, &e, &whole) == 1);
    CHECK(whole > kDropRatio);
    CHECK(e.kind == kShaded);
    CHECK(e.wide);
    CHECK(e.dir == -1);
    CHECK(e.after.frame == 200);
    CHECK(e.tiles.share >= kShadeTileShareWide);
    // x0.81 / x0.90 (tree2), and the way back (x1.25).
    whole = 1;
    CHECK(TreeRun([](uint64_t f) { return f < 200 ? 64.5 : 52.1; }, [](uint64_t) { return 100.0; }, 400, &e, &whole) ==
          1);
    CHECK(e.dir == -1);
    CHECK(TreeRun([](uint64_t f) { return f < 200 ? 36.2 : 45.3; }, [](uint64_t) { return 100.0; }, 400, &e) == 1);
    CHECK(e.dir == 1);
    // Only half of the shaded tiles x0.8 (a shadow edge crossing part of the ground): not all together, not logged.
    Detector d;
    d.run = kSettleSamples;
    int n = 0;
    for (uint64_t f = 1; f < 400; ++f) {
        double sh = f < 200 ? 36.3 : 29.0;
        Sample s = P(f, [&](int x, int y) { return Tree(x, y, x < 16 ? sh : 36.3); }, 60 + 0.3f * f, 0, -8114);
        SetShade(s);
        n += d.Add(s, f / 60.0, e);
    }
    CHECK(n == 0);
}

TEST_CASE("darken: Earth's lightning (x1.8-2.7 for 0.2-1 s) is not logged") {
    // 100 s at Z3_Earth_07: a flash every 3-5 s, x1.8..x2.7 of the whole picture (shaded half x1.4..x2.7), lasting
    // 12..60 frames, each ending with a decay over a few frames (or at once), the camera turning slowly. The old
    // 8-sample hold logged 7 "brighter" steps in a sweep like this.
    Detector d;
    d.run = kSettleSamples;
    int n = 0, flashes = 0;
    uint64_t next = 100, end = 0, decay = 0;
    double gain = 1, k = 2.1;
    for (uint64_t f = 1; f < 6000; ++f) {
        if (f == next) {
            ++flashes;
            k = 1.8 + 0.3 * (flashes % 4);                        // 1.8, 2.1, 2.4, 2.7
            end = f + 12 + 16 * (flashes % 4);                    // 12, 28, 44, 60 frames
            decay = flashes % 2 ? 0 : 6;                          // at once, or over 6 frames
            next = f + 180 + 60 * (flashes % 3);                  // every 3-5 s
        }
        gain = f < end ? k : f < end + decay ? 1 + (k - 1) * (end + decay - f) / (decay + 1.0) : 1.0;
        double g = gain;
        Sample s = P(f, [&](int x, int y) { return Tree(x, y, 40 * (1 + (g - 1) * 0.9), 70 * g); }, 0.3f * f, 0, 5000);
        SetShade(s);
        Event e;
        n += d.Add(s, f / 60.0, e);
    }
    CHECK(flashes >= 20);
    CHECK(n == 0);
    // A real step right after a flash still counts (its new level differs from the level before the flash too).
    Detector r;
    r.run = kSettleSamples;
    n = 0;
    for (uint64_t f = 1; f < 400; ++f) {
        double g = f >= 100 && f < 130 ? 2.4 : f >= 160 ? 0.5 : 1.0;  // a flash, then the light halves at 160
        Sample s = P(f, [&](int x, int y) { return Tree(x, y, 40 * g, 70 * g); }, 0.3f * f, 0, 5000);
        SetShade(s);
        Event e;
        n += r.Add(s, f / 60.0, e);
    }
    CHECK(n == 1);
}

TEST_CASE("darken: walking into shade and a held step cut short by a menu") {
    // Walking (5 units a frame) into a shaded area: the dark side slides in a column every 2 frames, never all tiles
    // at once.
    Detector d;
    d.run = kSettleSamples;
    Event e;
    int n = 0;
    for (uint64_t f = 1; f < 300; ++f) {
        int edge = 32 - static_cast<int>(std::min<uint64_t>(f / 2, 32));
        Sample s = P(f, [&](int x, int y) { return Tree(x, y, x >= edge ? 20.0 : 36.0, x >= edge ? 60.0 : 100.0); }, 60,
                     0, 1000 + 5.0f * f);
        SetShade(s);
        n += d.Add(s, f / 60.0, e);
    }
    CHECK(n == 0);
    // A step that held kHoldSamples and then the pause menu came up before kFlashSec: logged (not a flash).
    Detector m;
    Feed(m, 1, 100, 47, 0, 15, nullptr, true);
    CHECK(Feed(m, 100, 120, 25, 0) == 0);
    CHECK(m.Add(S(120, 25, 15000, -168, false), 2.0, e));
    CHECK(e.dir == -1);
    // ... but not one still inside its first kHoldSamples.
    Detector q;
    Feed(q, 1, 100, 47, 0, 15, nullptr, true);
    CHECK(Feed(q, 100, 103, 25, 0) == 0);
    CHECK_FALSE(q.Add(S(103, 25, 15000, -168, false), 2.0, e));
}
