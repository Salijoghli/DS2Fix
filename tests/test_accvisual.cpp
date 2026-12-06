#include <doctest/doctest.h>

#include <cmath>

#include "accvisuallogic.h"

using namespace accvisual;

namespace {
using Rgb = std::array<float, 3>;
Rgb Clamp01(Rgb c) {
    for (float& v : c) v = std::clamp(v, 0.0f, 1.0f);
    return c;
}
float Dist(Rgb a, Rgb b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
constexpr Cvd kTypes[] = {Cvd::Protanopia, Cvd::Deuteranopia, Cvd::Tritanopia};
}  // namespace

TEST_CASE("Colour-blind filter: off and strength 0 leave the picture as it is") {
    CHECK(Daltonize(Cvd::Off, 1.0f) == Identity());
    for (Cvd t : kTypes) CHECK(Daltonize(t, 0.0f) == Identity());
}

TEST_CASE("Colour-blind filter: the simulations keep greys, and so does the filter at any strength") {
    for (Cvd t : kTypes) {
        Mat3 sim = Simulate(t);
        for (auto& row : sim) CHECK(row[0] + row[1] + row[2] == doctest::Approx(1.0f).epsilon(1e-4));
        for (float s : {0.25f, 0.5f, 1.0f})
            for (float g : {0.0f, 0.18f, 0.5f, 1.0f}) {
                Rgb out = Apply(Daltonize(t, s), {g, g, g});
                for (float v : out) CHECK(v == doctest::Approx(g).epsilon(1e-4));
            }
    }
}

TEST_CASE("Colour-blind filter: colours a viewer confuses are told apart better after it") {
    // Pairs that look alike with each deficiency (linear RGB): for red-green types an orange-red and an olive green,
    // a red and a grey-green; for tritanopia a sky blue and a sea green, a violet-blue and a teal.
    struct Pair {
        Cvd t;
        Rgb a, b;
    } pairs[] = {
        {Cvd::Protanopia, {0.6f, 0.3f, 0.1f}, {0.3f, 0.4f, 0.1f}},
        {Cvd::Protanopia, {0.8f, 0.1f, 0.1f}, {0.35f, 0.35f, 0.1f}},
        {Cvd::Deuteranopia, {0.6f, 0.3f, 0.1f}, {0.3f, 0.4f, 0.1f}},
        {Cvd::Deuteranopia, {0.8f, 0.1f, 0.1f}, {0.35f, 0.35f, 0.1f}},
        {Cvd::Tritanopia, {0.1f, 0.4f, 0.6f}, {0.1f, 0.5f, 0.4f}},
        {Cvd::Tritanopia, {0.2f, 0.2f, 0.7f}, {0.2f, 0.45f, 0.35f}},
    };
    for (auto& p : pairs) {
        CAPTURE(static_cast<int>(p.t));
        Mat3 sim = Simulate(p.t);
        float before = Dist(Apply(sim, p.a), Apply(sim, p.b));
        float after = Dist(Apply(sim, Clamp01(Apply(Daltonize(p.t, 1.0f), p.a))), Apply(sim, Clamp01(Apply(Daltonize(p.t, 1.0f), p.b))));
        CHECK(after > before * 1.5f);
    }
}

TEST_CASE("Colour-blind filter: red-green types keep red, tritanopia keeps blue") {
    // The channel whose information is moved elsewhere is left as it was.
    for (Cvd t : {Cvd::Protanopia, Cvd::Deuteranopia}) {
        Mat3 m = Daltonize(t, 1.0f);
        CHECK(m[0][0] == 1.0f);
        CHECK(m[0][1] == 0.0f);
        CHECK(m[0][2] == 0.0f);
    }
    Mat3 m = Daltonize(Cvd::Tritanopia, 1.0f);
    CHECK(m[2][2] == 1.0f);
    CHECK(m[2][0] == 0.0f);
    CHECK(m[2][1] == 0.0f);
}

TEST_CASE("Flash reduction: off limits nothing; stronger allows less rise and adapts slower") {
    Flash off = FlashFor(0.0f);
    for (float a : {0.0f, 0.3f, 1.0f})
        for (float l : {0.0f, 0.5f, 1.0f}) CHECK(Gain(l, a, off) == 1.0f);
    CHECK(AdaptRate(1.0f / 60, off.tau) == 1.0f);
    Flash prev = FlashFor(0.01f);
    for (float s : {0.25f, 0.5f, 0.75f, 1.0f}) {
        Flash f = FlashFor(s);
        CHECK(f.rise < prev.rise);
        CHECK(f.tau > prev.tau);
        prev = f;
    }
    CHECK(FlashFor(1.0f).rise == doctest::Approx(0.08f));
    CHECK(FlashFor(1.0f).tau == doctest::Approx(0.5f));
}

TEST_CASE("Flash reduction: a white flash over a dark scene is held near the scene's brightness") {
    Flash f = FlashFor(1.0f);
    float adapted = 0.15f;
    // Flash frame: the tile jumps to white. Its output luma is the allowed level, not 1.
    float g = Gain(1.0f, adapted, f);
    CHECK(1.0f * g == doctest::Approx(adapted + f.rise));
    CHECK(g < 0.3f);
    // Within the limit, or darker: unchanged.
    CHECK(Gain(adapted + f.rise * 0.9f, adapted, f) == 1.0f);
    CHECK(Gain(0.05f, adapted, f) == 1.0f);
    // Black tiles never divide by zero.
    CHECK(Gain(0.0f, 0.0f, f) == 1.0f);
}

TEST_CASE("Flash reduction: a short flash stays dimmed, a lasting change comes through within a few tau") {
    for (float s : {0.5f, 1.0f}) {
        Flash f = FlashFor(s);
        const float dt = 1.0f / 60;
        float rate = AdaptRate(dt, f.tau);
        // Lightning: 6 frames (0.1 s) of white over a dark scene. Its brightest output stays well below white.
        float a = 0.1f, brightest = 0;
        for (int i = 0; i < 6; ++i) {
            brightest = std::max(brightest, 1.0f * Gain(1.0f, a, f));
            a = Adapt(a, 1.0f, rate);
        }
        CAPTURE(s);
        CHECK(brightest < 0.75f);
        // It drops back at once after the flash.
        a = Adapt(a, 0.1f, rate);
        CHECK(a == doctest::Approx(0.1f));
        // Walking out into daylight (0.1 -> 0.7 for good): full brightness within 4 tau.
        int frames = 0;
        while (Gain(0.7f, a, f) < 0.99f && frames < 1000) {
            a = Adapt(a, 0.7f, rate);
            ++frames;
        }
        CHECK(frames * dt < 4.0f * f.tau);
    }
}

TEST_CASE("Flash reduction: the adaptation is the same in time at any frame rate") {
    Flash f = FlashFor(0.75f);
    auto after = [&](float fps, float seconds) {
        float a = 0.1f, rate = AdaptRate(1.0f / fps, f.tau);
        for (int i = 0; i < static_cast<int>(fps * seconds + 0.5f); ++i) a = Adapt(a, 0.9f, rate);
        return a;
    };
    CHECK(after(30, 0.2f) == doctest::Approx(after(144, 0.2f)).epsilon(0.01));
    CHECK(after(60, 0.5f) == doctest::Approx(after(240, 0.5f)).epsilon(0.01));
}

TEST_CASE("Centre dot: radius follows the screen height, at least one pixel, with a rim") {
    CHECK(DotRadius(4, 1080) == doctest::Approx(4.0f));
    CHECK(DotRadius(4, 2160) == doctest::Approx(8.0f));
    CHECK(DotRadius(1, 480) == 1.0f);
    CHECK(DotRadius(100, 1080) == doctest::Approx(kDotMax));
    CHECK(DotRim(2) >= 1.0f);
    CHECK(DotRim(10) < 10.0f);
}
