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
