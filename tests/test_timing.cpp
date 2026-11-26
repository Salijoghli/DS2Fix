#include <doctest/doctest.h>

#include <cmath>

#include "timing.h"

TEST_CASE("Seconds is monotonic and fine-grained") {
    double a = timing::Seconds(), b = a;
    for (int i = 0; i < 1000000 && b == a; ++i) b = timing::Seconds();
    CHECK(b > a);
    CHECK(b - a < 0.001);  // far finer than GetTickCount64's ~15.6 ms
}

TEST_CASE("DeltaTimer: first step 0, then the elapsed time, clamped") {
    timing::DeltaTimer t;
    CHECK(t.Step(10.0) == 0.0f);
    CHECK(t.Step(10.004) == doctest::Approx(0.004f));
    CHECK(t.Step(15.0) == doctest::Approx(0.1f));        // hitch: clamped
    CHECK(t.Step(14.0) == 0.0f);                         // never negative
    CHECK(t.Step(14.5, 1.0f) == doctest::Approx(0.5f));  // custom clamp
    t.Reset();
    CHECK(t.Step(20.0) == 0.0f);
}

TEST_CASE("SmoothFactor is frame-rate independent") {
    const float rate = 24.0f;
    auto run = [&](int fps, double seconds) {
        float x = 0;
        float dt = 1.0f / fps;
        int frames = static_cast<int>(std::lround(seconds * fps));
        for (int i = 0; i < frames; ++i) x += (1.0f - x) * timing::SmoothFactor(rate, dt);
        return x;
    };
    float at60 = run(60, 0.1), at144 = run(144, 0.1), at240 = run(240, 0.1), at30 = run(30, 0.1);
    CHECK(at144 == doctest::Approx(at60).epsilon(0.01));
    CHECK(at240 == doctest::Approx(at60).epsilon(0.01));
    CHECK(at30 == doctest::Approx(at60).epsilon(0.01));
    CHECK(at60 == doctest::Approx(1.0 - std::exp(-2.4)).epsilon(0.001));
    CHECK(timing::SmoothFactor(rate, 0.0f) == 0.0f);
    CHECK(timing::SmoothFactor(rate, -1.0f) == 0.0f);
    CHECK(timing::SmoothFactor(rate, 10.0f) <= 1.0f);
}

TEST_CASE("Sustain needs both the frames and the time") {
    timing::Sustain s;
    // 240 fps: 3 frames are only 8 ms, not yet 50 ms.
    double t = 0;
    CHECK_FALSE(s.Update(true, t, 3, 0.05));
    int frames = 1;
    while (!s.Update(true, t += 1.0 / 240, 3, 0.05)) ++frames;
    CHECK(t >= 0.05);
    CHECK(t < 0.05 + 1.0 / 240 + 1e-9);
    // 20 fps: 50 ms pass in one frame, but 3 frames are still needed.
    s.Reset();
    t = 0;
    CHECK_FALSE(s.Update(true, t, 3, 0.05));
    CHECK_FALSE(s.Update(true, t += 0.05, 3, 0.05));
    CHECK(s.Update(true, t += 0.05, 3, 0.05));
    // A false update starts over.
    CHECK_FALSE(s.Update(false, t += 0.05, 3, 0.05));
    CHECK_FALSE(s.Update(true, t += 0.05, 1, 0.05));
    CHECK(s.Update(true, t += 0.06, 1, 0.05));
}

TEST_CASE("Period changes at the given rate") {
    CHECK(timing::Period(0.0, 30) == 0);
    CHECK(timing::Period(1.0 / 30 - 1e-6, 30) == 0);
    CHECK(timing::Period(1.0 / 30 + 1e-6, 30) == 1);
    CHECK(timing::Period(1.0, 30) == 30);
    // At 240 fps the value changes on about one frame in eight.
    int changes = 0;
    int64_t last = timing::Period(0.0, 30);
    for (int i = 1; i <= 240; ++i) {
        int64_t p = timing::Period(i / 240.0, 30);
        if (p != last) ++changes;
        last = p;
    }
    CHECK(changes == 30);
}
