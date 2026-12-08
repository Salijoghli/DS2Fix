// Button prompts kept off the subtitle line (hudpresetlogic.h KeepOff / SubtitleZone, subtitlelogic.h TextOnStage /
// StageToPixels): the line's place on screen, the 2026-12-08 report (Compact put the "Skip" prompt on the line) and
// a sweep over layouts, subtitle sizes, line counts and screens where the prompts never end up on the line.
#include <doctest/doctest.h>

#include <algorithm>

#include "hudpresetlogic.h"
#include "subtitlelogic.h"

namespace {
namespace hp = hudpresets;
namespace sl = subtitlelogic;

bool Meet(const hp::Rect& a, const hp::Rect& b) { return a.l < b.r && a.r > b.l && a.t < b.b && a.b > b.t; }
hp::Rect H(const sl::Rect& r) { return {r.l, r.t, r.r, r.b}; }

// The subtitle movie (1280 x 150) as the game draws it on a w x h screen: full width at the bottom (the viewport
// 2560 x 299 at y 1192 on 2560x1440 in the v0.6 logs / shots; scaled with the screen here).
struct SubViewport {
    double l, t, w, h;
};
SubViewport SubVp(double w, double h) {
    double s = w / 1284.0;  // Stage.visibleRect 1284 x 150 on 16:9
    return {0, h * 1192.0 / 1440.0, w, 150 * s};
}

// The line's text in pixels for size factor k and `lines` lines (the game's clip chain, as fixes/subtitles.cpp reads it).
hp::Rect Line(double w, double h, double k, int lines, double textW) {
    sl::Rect vis = sl::Visible(true, -2, 0, 1284, 150);
    double fieldW = k == 1 ? sl::kBoxW : sl::FieldWidth(vis, k);
    double textH = lines * 25.3;
    sl::Placement p = sl::Place(vis, k, fieldW, textH);
    sl::Xform chain[4] = {{2, 10.7}, {2, 1}, {0, 0}, {p.x, p.y, p.xscale, p.yscale}};
    sl::Rect st = sl::TextOnStage(chain, 4, fieldW, std::min(textW, fieldW - 4), textH);
    SubViewport v = SubVp(w, h);
    return H(sl::StageToPixels(st, vis, v.l, v.t, v.w, v.h));
}

// The button prompts' content where the game puts it (cinemaHelper: icon + "Skip" field, hudcanvas units
// 981.8,557.6 - 1321.75,595.1), in pixels on a 16:9 w x h screen.
hp::Part Prompts(double w, double h) {
    double u = h / 720.0, ox = (w - 1280 * u) / 2;
    hp::Part p;
    p.valid = true;
    p.def = {ox + 981.8 * u, 557.6 * u, ox + 1321.75 * u, 595.1 * u};
    p.unit = u;
    hp::ScaleAnchor(p.def, w, h, p.px, p.py);
    return p;
}
}  // namespace

TEST_CASE("subtitles: the line's text on the stage and on screen") {
    sl::Xform chain[2] = {{10, 20}, {100, 50, 200, 50}};
    sl::Rect r = sl::TextOnStage(chain, 2, 1000, 396, 30);  // text centred in the field, 2 units inside
    CHECK(r.l == doctest::Approx(100 + 2 * (10 + 300)));
    CHECK(r.r == doctest::Approx(100 + 2 * (10 + 700)));
    CHECK(r.t == doctest::Approx(50 + 0.5 * 20));
    CHECK(r.b == doctest::Approx(50 + 0.5 * (20 + 34)));
    sl::Rect px = sl::StageToPixels({0, 0, 1280, 150}, {-2, 0, 1282, 150}, 0, 1192, 2568, 300);
    CHECK(px.l == doctest::Approx(4));
    CHECK(px.r == doctest::Approx(2564));
    CHECK(px.t == doctest::Approx(1192));
    CHECK(px.b == doctest::Approx(1492));
}

TEST_CASE("prompts off the subtitles: up or down, the shorter move that fits; apart = unchanged") {
    hp::Rect zone{500, 600, 1400, 650};
    CHECK(hp::KeepOff({1500, 610, 1600, 640}, zone, 720, 8).t == 610);  // beside the line
    CHECK(hp::KeepOff({1300, 500, 1600, 590}, zone, 720, 8).t == 500);  // above, out of the gap
    hp::Rect up = hp::KeepOff({1300, 590, 1600, 630}, zone, 720, 8);
    CHECK(up.b == doctest::Approx(592));
    CHECK(up.h() == doctest::Approx(40));
    hp::Rect down = hp::KeepOff({1300, 640, 1600, 680}, zone, 720, 8);  // mostly below: down is shorter
    CHECK(down.t == doctest::Approx(658));
    hp::Rect top = hp::KeepOff({1300, 640, 1600, 700}, {500, 40, 1400, 700}, 720, 8);  // no room: the edge with more
    CHECK(top.t == doctest::Approx(0));
}

TEST_CASE("prompts off the subtitles: the zone holds a run of lines, then lets go") {
    hp::SubtitleZone z;
    z.Step(true, {600, 1280, 1900, 1330}, 0.0);
    z.Step(true, {400, 1280, 2200, 1376}, 2.0);  // the next line, wider and two lines
    CHECK(z.have);
    CHECK(z.r.l == 400);
    CHECK(z.r.r == 2200);
    CHECK(z.r.b == 1376);
    z.Step(false, {}, 2.6);  // between lines
    CHECK(z.have);
    z.Step(true, {1000, 1280, 1500, 1330}, 2.8);  // a short line keeps the run's area
    CHECK(z.r.r == 2200);
    z.Step(false, {}, 3.5);
    CHECK(z.have);
    z.Step(false, {}, 3.9);
    CHECK_FALSE(z.have);
    z.Step(true, {1000, 1280, 1500, 1330}, 5.0);  // a new run starts from its own line
    CHECK(z.r.l == 1000);
}

TEST_CASE("prompts off the subtitles: the 2026-12-08 report (Compact -42 / 62 / 80 % on 2560x1440)") {
    double w = 2560, h = 1440;
    hp::Part p = Prompts(w, h);
    hp::Rect game = hp::Place(p, {}, w, h);
    hp::Rect user = hp::Place(p, {-42, 62, 80}, w, h);
    hp::Rect line = Line(w, h, 1, 1, 980);  // a long line ("... and rot in the grip of ...")
    CHECK(game.b == doctest::Approx(1190.2));
    CHECK(line.t > game.b + 60);  // the game's layout: the prompts well above the line
    CHECK_FALSE(Meet(game, line));
    CHECK(user.t == doctest::Approx(1255).epsilon(0.002));  // Compact: moved 125 px down, onto the line
    CHECK(Meet(user, line));
    hp::Rect fixed = hp::KeepOff(user, line, h, 8);
    CHECK_FALSE(Meet(fixed, line));
    CHECK(fixed.b <= line.t - 8 + 1e-9);
    CHECK(fixed.l == user.l);  // moved straight up only
    // The same Compact values come from the preset itself.
    hp::Layout c = hp::Compute(hp::kCompact, p, w, h);
    CHECK(c.x == -42);
    CHECK(c.y == 62);
}

TEST_CASE("prompts off the subtitles: never on the line, any layout, size, line count or screen") {
    const double screens[][2] = {{1280, 720}, {1920, 1080}, {2560, 1440}, {3840, 2160}, {1920, 1200}, {1024, 768}};
    int moved = 0;
    for (auto& s : screens) {
        double w = s[0], h = s[1];
        hp::Part p = Prompts(w, h);
        for (double k : {1.0, 1.25, 1.5, 2.0})
            for (int lines = 1; lines <= 4; ++lines)
                for (double x : {-1280.0, -600.0, -42.0, 0.0, 300.0})
                    for (double y : {-720.0, -300.0, 0.0, 30.0, 62.0, 120.0, 720.0})
                        for (double sc : {40.0, 80.0, 100.0, 125.0, 200.0}) {
                            hp::Rect line = Line(w, h, k, lines, 2000);
                            hp::Rect n = hp::Place(p, {x, y, sc}, w, h);
                            double gap = 4 * h / 720;
                            hp::Rect f = hp::KeepOff(n, line, h, gap);
                            CHECK(f.h() == doctest::Approx(n.h()));
                            CHECK(f.l == n.l);
                            CHECK(f.t >= -1e-9);
                            CHECK(f.b <= h + 1e-9);
                            if (f.t != n.t) ++moved;
                            // Room above or below the line for the prompts: they never meet it.
                            if (line.t - gap >= n.h() || h - line.b - gap >= n.h()) CHECK_FALSE(Meet(f, line));
                        }
    }
    CHECK(moved > 0);
}
