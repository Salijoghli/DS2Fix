#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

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

// ---- colour difference for the colour-blind filter checks (test only)
// Display values 0..1 are linearised with 2.2 as the shader does; linear sRGB (D65) -> XYZ -> CIELAB; colour difference
// CIEDE2000 (Sharma, Wu, Dalal 2005, "The CIEDE2000 Color-Difference Formula: Implementation Notes"). A difference
// around 2 is just noticeable, above ~10 clearly different colours.
struct Lab {
    double L, a, b;
};
Rgb Lin(Rgb c) {
    for (float& v : c) v = std::pow(std::max(v, 0.0f), 2.2f);
    return c;
}
Lab ToLab(Rgb c) {
    double r = c[0], g = c[1], b = c[2];
    double x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047;
    double y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    double z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883;
    auto f = [](double t) { return t > 216.0 / 24389 ? std::cbrt(t) : (24389.0 / 27 * t + 16) / 116; };
    return {116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z))};
}
double DeltaE2000(Lab p, Lab q) {
    const double kPi = 3.14159265358979323846, deg = kPi / 180;
    double c1 = std::hypot(p.a, p.b), c2 = std::hypot(q.a, q.b), cb = (c1 + c2) / 2;
    double g = 0.5 * (1 - std::sqrt(std::pow(cb, 7) / (std::pow(cb, 7) + std::pow(25.0, 7))));
    double a1 = (1 + g) * p.a, a2 = (1 + g) * q.a;
    double c1p = std::hypot(a1, p.b), c2p = std::hypot(a2, q.b);
    auto hue = [&](double b, double a) {
        double h = std::atan2(b, a) / deg;
        return h < 0 ? h + 360 : h;
    };
    double h1 = (a1 == 0 && p.b == 0) ? 0 : hue(p.b, a1), h2 = (a2 == 0 && q.b == 0) ? 0 : hue(q.b, a2);
    double dL = q.L - p.L, dC = c2p - c1p, dh = 0;
    if (c1p * c2p != 0) dh = h2 - h1 > 180 ? h2 - h1 - 360 : (h2 - h1 < -180 ? h2 - h1 + 360 : h2 - h1);
    double dH = 2 * std::sqrt(c1p * c2p) * std::sin(dh / 2 * deg);
    double lb = (p.L + q.L) / 2, cbp = (c1p + c2p) / 2, hb = h1 + h2;
    if (c1p * c2p != 0) hb = std::abs(h1 - h2) <= 180 ? hb / 2 : (hb < 360 ? (hb + 360) / 2 : (hb - 360) / 2);
    double t = 1 - 0.17 * std::cos((hb - 30) * deg) + 0.24 * std::cos(2 * hb * deg) + 0.32 * std::cos((3 * hb + 6) * deg) -
               0.20 * std::cos((4 * hb - 63) * deg);
    double dth = 30 * std::exp(-((hb - 275) / 25) * ((hb - 275) / 25));
    double rc = 2 * std::sqrt(std::pow(cbp, 7) / (std::pow(cbp, 7) + std::pow(25.0, 7)));
    double sl = 1 + 0.015 * (lb - 50) * (lb - 50) / std::sqrt(20 + (lb - 50) * (lb - 50)), sc = 1 + 0.045 * cbp,
           sh = 1 + 0.015 * cbp * t, rt = -std::sin(2 * dth * deg) * rc;
    return std::sqrt((dL / sl) * (dL / sl) + (dC / sc) * (dC / sc) + (dH / sh) * (dH / sh) + rt * (dC / sc) * (dH / sh));
}
// What a viewer with deficiency t sees of linear colour c (Machado 2009 at severity 1, the header's Simulate).
Lab Seen(Cvd t, Rgb c) { return ToLab(Clamp01(Apply(Simulate(t), c))); }
// The shader: filter matrix in linear light, then saturate.
Rgb Filtered(Cvd t, float s, Rgb c) { return Clamp01(Apply(Daltonize(t, s), c)); }
// The same correction mapped into the gamut without clipping: toward the colour's own luminance until every channel
// fits (hue direction and luminance kept). Reference for the clipping check only.
Rgb FilteredInGamut(Cvd t, Rgb c) {
    Rgb o = Apply(Daltonize(t, 1.0f), c);
    float y = std::clamp(Luma(o[0], o[1], o[2]), 0.0f, 1.0f), k = 1.0f;
    for (float v : o) {
        if (v < 0) k = std::min(k, y / (y - v));
        if (v > 1) k = std::min(k, (1 - y) / (v - y));
    }
    for (float& v : o) v = y + (v - y) * k;
    return Clamp01(o);
}
// Confusable pairs per type (display values, found by searching a 0.05 grid for the colour of the named hue that the
// simulated viewer sees closest to the first one, at a normal-vision difference above 25).
struct CvdPair {
    Cvd t;
    const char* name;
    Rgb a, b;
};
constexpr CvdPair kCvdPairs[] = {
    {Cvd::Protanopia, "red / green", {0.80f, 0.15f, 0.10f}, {0.15f, 0.35f, 0.10f}},
    {Cvd::Protanopia, "orange / yellow-green", {0.95f, 0.55f, 0.10f}, {0.30f, 0.65f, 0.05f}},
    {Cvd::Protanopia, "purple / blue", {0.55f, 0.20f, 0.75f}, {0.05f, 0.35f, 0.65f}},
    {Cvd::Deuteranopia, "red / green", {0.80f, 0.15f, 0.10f}, {0.20f, 0.55f, 0.05f}},
    {Cvd::Deuteranopia, "orange / yellow-green", {0.95f, 0.55f, 0.10f}, {0.55f, 0.75f, 0.05f}},
    {Cvd::Deuteranopia, "purple / blue", {0.55f, 0.20f, 0.75f}, {0.15f, 0.40f, 0.75f}},
    {Cvd::Tritanopia, "blue / green", {0.20f, 0.30f, 0.70f}, {0.20f, 0.40f, 0.35f}},
    {Cvd::Tritanopia, "yellow / pink", {0.95f, 0.90f, 0.30f}, {0.95f, 0.75f, 0.85f}},
    {Cvd::Tritanopia, "yellow / violet", {0.85f, 0.80f, 0.20f}, {0.85f, 0.70f, 0.90f}},
};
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

TEST_CASE("Colour-blind filter: CIEDE2000 helper matches the published test data") {
    // Sharma et al. 2005, table 1, pairs 1, 7 and 17.
    CHECK(DeltaE2000({50, 2.6772, -79.7751}, {50, 0, -82.7485}) == doctest::Approx(2.0425).epsilon(1e-4));
    CHECK(DeltaE2000({50, 0, 0}, {50, -1, 2}) == doctest::Approx(2.3669).epsilon(1e-4));
    CHECK(DeltaE2000({50, 2.5, 0}, {73, 25, -18}) == doctest::Approx(27.1492).epsilon(1e-4));
}

TEST_CASE("Colour-blind filter: confusable pairs per type become distinct for the simulated viewer (CIEDE2000)") {
    // Without the filter the simulated viewer sees each pair as nearly the same colour (dE00 < 12.5); with it at 100 %
    // the difference at least doubles and grows by at least 6. Measured (2026-12-08), dE00 normal / simulated / simulated
    // with the filter: protan red-green 59.4 / 0.6 / 44.0, orange-yellowgreen 45.9 / 0.1 / 28.2, purple-blue
    // 25.5 / 3.2 / 19.1; deutan 66.9 / 2.2 / 27.0, 39.8 / 1.1 / 13.4, 25.1 / 0.2 / 7.3; tritan blue-green
    // 34.5 / 10.7 / 35.7, yellow-pink 48.9 / 11.8 / 30.4, yellow-violet 55.9 / 11.1 / 30.3.
    for (const auto& p : kCvdPairs) {
        CAPTURE(p.name);
        CAPTURE(static_cast<int>(p.t));
        Rgb a = Lin(p.a), b = Lin(p.b);
        double normal = DeltaE2000(ToLab(a), ToLab(b));
        double before = DeltaE2000(Seen(p.t, a), Seen(p.t, b));
        double half = DeltaE2000(Seen(p.t, Filtered(p.t, 0.5f, a)), Seen(p.t, Filtered(p.t, 0.5f, b)));
        double after = DeltaE2000(Seen(p.t, Filtered(p.t, 1.0f, a)), Seen(p.t, Filtered(p.t, 1.0f, b)));
        CAPTURE(normal);
        CAPTURE(before);
        CAPTURE(half);
        CAPTURE(after);
        CHECK(normal > 25);
        CHECK(before < 12.5);
        CHECK(after >= 2 * before);
        CHECK(after >= before + 6);
        CHECK(half > before);  // 50 % already helps, less than 100 %
        CHECK(half < after);
    }
}

TEST_CASE("Colour-blind filter: black, white and greys come out unchanged after the shader's clamp") {
    for (Cvd t : kTypes)
        for (float s : {0.1f, 0.5f, 1.0f})
            for (float g : {0.0f, 0.05f, 0.18f, 0.5f, 0.8f, 1.0f}) {
                Rgb in = Lin({g, g, g}), out = Filtered(t, s, in), raw = Apply(Daltonize(t, s), in);
                for (int i = 0; i < 3; ++i) {
                    CHECK(raw[i] == doctest::Approx(in[i]).epsilon(1e-4));  // no clipping needed either
                    CHECK(out[i] == doctest::Approx(in[i]).epsilon(1e-4));
                }
            }
}

TEST_CASE("Colour-blind filter: the shader's clamp costs no distinctness against an in-gamut mapping") {
    // Fidler's daltonize is a linear map and pushes saturated colours out of the gamut (at 100 % about 30 % of the RGB
    // cube overshoots by more than 0.05 linear for the red-green types, 15 % for tritanopia; greens lose blue below 0).
    // The shader clamps. Against mapping the result into the gamut toward its own luminance the clamp keeps at least
    // 90 % of the difference for every confusable pair (measured on random confusable pairs: clamp 8.35 / 6.43 / 5.64
    // vs in-gamut 8.61 / 6.46 / 5.83 dE00 for P / D / T; nothing to gain from replacing the clamp).
    for (const auto& p : kCvdPairs) {
        CAPTURE(p.name);
        Rgb a = Lin(p.a), b = Lin(p.b);
        double clamp = DeltaE2000(Seen(p.t, Filtered(p.t, 1.0f, a)), Seen(p.t, Filtered(p.t, 1.0f, b)));
        double gamut = DeltaE2000(Seen(p.t, FilteredInGamut(p.t, a)), Seen(p.t, FilteredInGamut(p.t, b)));
        CAPTURE(clamp);
        CAPTURE(gamut);
        CHECK(clamp >= 0.9 * gamut);
    }
    // Colours of low saturation stay inside the gamut (no clamp at all): every display colour whose channels lie within
    // 0.05 of each other, from 0.3 up, moves by less than 0.02 out of range.
    for (Cvd t : kTypes)
        for (float base = 0.3f; base <= 0.95f; base += 0.05f)
            for (int i = 0; i < 27; ++i) {
                Rgb c = {base + 0.025f * (i % 3 - 1), base + 0.025f * (i / 3 % 3 - 1), base + 0.025f * (i / 9 - 1)};
                Rgb o = Apply(Daltonize(t, 1.0f), Lin(c));
                for (float v : o) {
                    CHECK(v > -0.02f);
                    CHECK(v < 1.02f);
                }
            }
}

TEST_CASE("Colour-blind filter: strength scales linearly; 50 % is halfway between off and full") {
    for (Cvd t : kTypes) {
        Mat3 full = Daltonize(t, 1.0f), half = Daltonize(t, 0.5f), id = Identity();
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) CHECK(half[i][j] == doctest::Approx((id[i][j] + full[i][j]) / 2).epsilon(1e-5));
        Rgb c = Lin({0.7f, 0.4f, 0.2f}), h = Apply(half, c), f = Apply(full, c);
        for (int i = 0; i < 3; ++i) CHECK(h[i] == doctest::Approx((c[i] + f[i]) / 2).epsilon(1e-5));
        CHECK(Daltonize(t, 2.0f) == full);  // clamped to 0..1
        CHECK(Daltonize(t, -1.0f) == id);
    }
}

TEST_CASE("Colour-blind filter: the simulation matrices are Machado et al. 2009 at severity 1.0") {
    // Machado, Oliveira, Fernandes, "A Physiologically-based Model for Simulation of Color Vision Deficiency", IEEE TVCG
    // 15(6), 2009; matrices from the authors' table (www.inf.ufrgs.br/~oliveira/pubs_files/CVD_Simulation), severity 1.0.
    // The header's copy is checked against the table (and its rows against the confusion axis: the deficient cone's
    // primary is what the viewer loses).
    const float p[3][3] = {{0.152286f, 1.052583f, -0.204868f}, {0.114503f, 0.786281f, 0.099216f}, {-0.003882f, -0.048116f, 1.051998f}};
    const float d[3][3] = {{0.367322f, 0.860646f, -0.227968f}, {0.280085f, 0.672501f, 0.047413f}, {-0.011820f, 0.042940f, 0.968881f}};
    const float tr[3][3] = {{1.255528f, -0.076749f, -0.178779f}, {-0.078411f, 0.930809f, 0.147602f}, {0.004733f, 0.691367f, 0.303900f}};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            CHECK(Simulate(Cvd::Protanopia)[i][j] == p[i][j]);
            CHECK(Simulate(Cvd::Deuteranopia)[i][j] == d[i][j]);
            CHECK(Simulate(Cvd::Tritanopia)[i][j] == tr[i][j]);
        }
    // Each type loses the right axis: protan/deutan see pure red and green as close, tritan pure blue and green.
    auto seenDiff = [](Cvd t, Rgb a, Rgb b) { return DeltaE2000(Seen(t, Lin(a)), Seen(t, Lin(b))); };
    CHECK(seenDiff(Cvd::Protanopia, {0.8f, 0.15f, 0.10f}, {0.15f, 0.35f, 0.10f}) < 2.5);
    CHECK(seenDiff(Cvd::Tritanopia, {0.8f, 0.15f, 0.10f}, {0.15f, 0.35f, 0.10f}) > 20);
}

TEST_CASE("Colour-blind filter: the shader does what the header's maths assumes") {
    // colorfilter.hlsl gets Daltonize's rows as c0..c2 (postfx.cpp ColorFilter) and must linearise with 2.2, apply the
    // three rows, clamp and re-encode with 1/2.2 - the steps the tests above model (Lin, Apply, Clamp01).
    std::ifstream f(std::filesystem::path(DS2FIX_SOURCE_DIR) / "src/fixes/shaders/colorfilter.hlsl");
    REQUIRE(f);
    std::stringstream ss;
    ss << f.rdbuf();
    std::string hlsl = ss.str();
    CHECK(hlsl.find("pow(max(f.rgb, 0.0), 2.2)") != std::string::npos);
    CHECK(hlsl.find("float3(dot(c, M0.rgb), dot(c, M1.rgb), dot(c, M2.rgb))") != std::string::npos);
    CHECK(hlsl.find("pow(saturate(c), 1.0 / 2.2)") != std::string::npos);
    CHECK(hlsl.find("register(c0)") != std::string::npos);
    CHECK(hlsl.find("register(c2)") != std::string::npos);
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
