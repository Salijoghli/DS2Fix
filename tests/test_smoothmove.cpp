#include <doctest/doctest.h>

#include <cmath>

#include "smoothmove.h"

namespace {
using smoothmove::Easer;
using smoothmove::HeadingDeg;
using smoothmove::HeadingDiff;

// The game's keyboard stick: x = right - left, y = back - forward.
struct Keys {
    bool w = false, a = false, s = false, d = false;
    float X() const { return (d ? 1.0f : 0.0f) - (a ? 1.0f : 0.0f); }
    float Y() const { return (s ? 1.0f : 0.0f) - (w ? 1.0f : 0.0f); }
};

struct Out {
    float x = 0, y = 0;
    float Heading() const { return HeadingDeg(x, y); }
    float Len() const { return std::sqrt(x * x + y * y); }
};

// Steps the easer at `fps` for `seconds` with fixed keys, starting at time t (advanced). Returns the last output.
Out Run(Easer& e, double& t, Keys k, int fps, double seconds, float speed) {
    Out o;
    int frames = static_cast<int>(std::lround(seconds * fps));
    for (int i = 0; i < frames; ++i) {
        t += 1.0 / fps;
        e.Step(k.X(), k.Y(), t, speed, o.x, o.y);
    }
    return o;
}
}  // namespace

TEST_CASE("headings: W forward, D right, S back, A left") {
    CHECK(HeadingDeg(0, -1) == doctest::Approx(0.0f));
    CHECK(HeadingDeg(1, 0) == doctest::Approx(90.0f));
    CHECK(std::fabs(HeadingDeg(0, 1)) == doctest::Approx(180.0f));
    CHECK(HeadingDeg(-1, 0) == doctest::Approx(-90.0f));
    CHECK(HeadingDeg(1, -1) == doctest::Approx(45.0f));
    CHECK(HeadingDiff(170, -170) == doctest::Approx(-20.0f));
    CHECK(HeadingDiff(-170, 170) == doctest::Approx(20.0f));
}

TEST_CASE("first press goes straight to the keys' direction, at the game's length") {
    Easer e;
    Out o;
    e.Step(1, -1, 10.0, 540, o.x, o.y);  // W+D from rest
    CHECK(o.x == 1.0f);
    CHECK(o.y == -1.0f);
}

TEST_CASE("a 90 degree turn sweeps at the set speed, frame-rate independent") {
    const float speed = 270;  // 90 degrees take 1/3 s
    for (int fps : {30, 60, 144, 240}) {
        CAPTURE(fps);
        Easer e;
        double t = 0;
        Keys w{.w = true}, d{.d = true};
        Run(e, t, w, fps, 0.5, speed);
        Out half = Run(e, t, d, fps, 1.0 / 6, speed);  // half the time: half the angle
        CHECK(half.Heading() == doctest::Approx(45.0f).epsilon(0.01));
        CHECK(half.Len() == doctest::Approx(1.0f));
        Out done = Run(e, t, d, fps, 1.0 / 6 + 0.05, speed);
        CHECK(done.x == 1.0f);  // exactly the game's value once there
        CHECK(done.y == 0.0f);
    }
}

TEST_CASE("the sweep never overshoots and turns the short way") {
    Easer e;
    double t = 0;
    Run(e, t, Keys{.a = true}, 120, 0.3, 360);  // A: -90
    float prev = -90;
    for (int i = 0; i < 60; ++i) {              // to W: 0, turning right (heading rising)
        Out o = Run(e, t, Keys{.w = true}, 120, 1.0 / 120, 360);
        CHECK(o.Heading() >= prev - 1e-3f);
        CHECK(o.Heading() <= 1e-3f);
        prev = o.Heading();
    }
    CHECK(prev == doctest::Approx(0.0f));
    // Across the back (S+A at -135 to S+D at +135 is 90 degrees through 180, not 270 through 0).
    Run(e, t, Keys{.a = true, .s = true}, 120, 0.3, 360);
    Out mid = Run(e, t, Keys{.s = true, .d = true}, 120, 0.125, 360);  // 45 degrees on
    CHECK(std::fabs(mid.Heading()) == doctest::Approx(180.0f).epsilon(0.02));
}

TEST_CASE("diagonals keep the game's length while turning") {
    Easer e;
    double t = 0;
    Run(e, t, Keys{.w = true, .d = true}, 60, 0.3, 300);
    Out o = Run(e, t, Keys{.s = true, .d = true}, 60, 0.1, 300);  // 90 degrees: eased
    CHECK(o.Len() == doctest::Approx(std::sqrt(2.0f)));
    CHECK(o.Heading() > 45.0f);
    CHECK(o.Heading() < 135.0f);
}

TEST_CASE("releasing all keys stops at once, and the next press starts fresh") {
    Easer e;
    double t = 0;
    Run(e, t, Keys{.w = true}, 60, 0.3, 200);
    Run(e, t, Keys{.d = true}, 60, 0.05, 200);  // mid-turn
    Out o = Run(e, t, Keys{}, 60, 1.0 / 60, 200);
    CHECK(o.x == 0.0f);
    CHECK(o.y == 0.0f);
    o = Run(e, t, Keys{.a = true}, 60, 1.0 / 60, 200);
    CHECK(o.x == -1.0f);
    CHECK(o.y == 0.0f);
}

TEST_CASE("opposite keys add up to zero in the game: treated as released") {
    Easer e;
    double t = 0;
    Run(e, t, Keys{.w = true}, 60, 0.3, 200);
    Out o = Run(e, t, Keys{.a = true, .d = true}, 60, 1.0 / 60, 200);
    CHECK(o.Len() == 0.0f);
    // W held with A+D: just W.
    o = Run(e, t, Keys{.w = true, .a = true, .d = true}, 60, 1.0 / 60, 200);
    CHECK(o.y == -1.0f);
}

TEST_CASE("reversals and 135 degree turns are not eased") {
    for (Keys to : {Keys{.s = true}, Keys{.s = true, .d = true}, Keys{.a = true, .s = true}}) {
        Easer e;
        double t = 0;
        Run(e, t, Keys{.w = true}, 60, 0.3, 200);
        Out o = Run(e, t, to, 60, 1.0 / 60, 200);
        CHECK(o.x == to.X());
        CHECK(o.y == to.Y());
    }
}

TEST_CASE("a long gap between reads starts over") {
    Easer e;
    double t = 0;
    Run(e, t, Keys{.w = true}, 60, 0.3, 200);
    t += 1.0;  // menu
    Out o = Run(e, t, Keys{.d = true}, 60, 1.0 / 60, 200);
    CHECK(o.x == 1.0f);
}

TEST_CASE("a hitch turns by at most kMaxDt worth") {
    Easer e;
    double t = 0;
    Run(e, t, Keys{.w = true}, 60, 0.3, 90);
    t += 0.2;  // a 200 ms frame (under the gap limit)
    Out o;
    e.Step(1, 0, t, 90, o.x, o.y);
    CHECK(o.Heading() == doctest::Approx(90.0f * smoothmove::kMaxDt).epsilon(0.01));
}

TEST_CASE("turn speed 0 or less means no easing") {
    Easer e;
    double t = 0;
    Run(e, t, Keys{.w = true}, 60, 0.3, 0);
    Out o = Run(e, t, Keys{.d = true}, 60, 1.0 / 60, 0);
    CHECK(o.x == 1.0f);
}

TEST_CASE("the fixed turn speed: 480 deg/s, a 90 degree turn in 0.1875 s") {
    CHECK(smoothmove::kTurnDegPerSec == 480.0f);
    for (int fps : {50, 100, 200}) {  // 0.1 s is a whole number of frames
        CAPTURE(fps);
        Easer e;
        double t = 0;
        Run(e, t, Keys{.w = true}, fps, 0.3, smoothmove::kTurnDegPerSec);
        Out o = Run(e, t, Keys{.d = true}, fps, 0.1, smoothmove::kTurnDegPerSec);  // 48 degrees on
        CHECK(o.Heading() == doctest::Approx(48.0f).epsilon(0.01));
        o = Run(e, t, Keys{.d = true}, fps, 0.0875 + 0.02, smoothmove::kTurnDegPerSec);
        CHECK(o.x == 1.0f);
        CHECK(o.y == 0.0f);
    }
}
