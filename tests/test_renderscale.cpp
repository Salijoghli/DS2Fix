#include <doctest/doctest.h>

#include <cmath>

#include "renderscalelogic.h"

using namespace renderscale;

TEST_CASE("render scale: the setting is clamped to 50..100, nonsense is full size") {
    CHECK(ClampPct(100) == 100);
    CHECK(ClampPct(77) == 77);
    CHECK(ClampPct(66.6f) == 67);
    CHECK(ClampPct(50) == 50);
    CHECK(ClampPct(20) == 50);
    CHECK(ClampPct(150) == 100);
    CHECK(ClampPct(0) == 100);
    CHECK(ClampPct(-5) == 100);
    CHECK(ClampPct(std::nanf("")) == 100);
}

TEST_CASE("render scale: upscaler names") {
    CHECK(ParseUpscaler(L"FSR") == Upscaler::Fsr);
    CHECK(ParseUpscaler(L"Bilinear") == Upscaler::Bilinear);
    CHECK(ParseUpscaler(L"") == Upscaler::Fsr);
    CHECK(ParseUpscaler(nullptr) == Upscaler::Fsr);
}

TEST_CASE("render scale: scene sizes") {
    Size s = Scaled(2560, 1440, 100);
    CHECK(s.w == 2560);
    CHECK(s.h == 1440);
    s = Scaled(2560, 1440, 50);
    CHECK(s.w == 1280);
    CHECK(s.h == 720);
    s = Scaled(2560, 1440, 77);
    CHECK(s.w == 1971);
    CHECK(s.h == 1109);
    s = Scaled(1920, 1080, 67);
    CHECK(s.w == 1286);
    CHECK(s.h == 724);
    s = Scaled(1, 1, 50);  // never 0
    CHECK(s.w == 1);
    CHECK(s.h == 1);
}

TEST_CASE("render scale: rectangles follow the target, inside it") {
    // A full-screen viewport on the half-size stand-in.
    Rect r = ScaleRect({0, 0, 2560, 1440}, {2560, 1440}, {1280, 720});
    CHECK(r.l == 0);
    CHECK(r.t == 0);
    CHECK(r.r == 1280);
    CHECK(r.b == 720);
    // A light's scissor in the middle.
    r = ScaleRect({1000, 400, 1600, 900}, {2560, 1440}, {1280, 720});
    CHECK(r.l == 500);
    CHECK(r.t == 200);
    CHECK(r.r == 800);
    CHECK(r.b == 450);
    // Off the edge: clamped.
    r = ScaleRect({-10, -10, 3000, 2000}, {2560, 1440}, {1971, 1109});
    CHECK(r.l == 0);
    CHECK(r.t == 0);
    CHECK(r.r == 1971);
    CHECK(r.b == 1109);
    // Unknown full size: unchanged.
    r = ScaleRect({1, 2, 3, 4}, {0, 0}, {10, 10});
    CHECK(r.r == 3);
}

TEST_CASE("render scale: EASU constants map output pixel centres onto input texels") {
    EasuCon k = EasuConstants({1280, 720}, {2560, 1440});
    CHECK(k.c[0][0] == doctest::Approx(0.5f));
    CHECK(k.c[0][2] == doctest::Approx(-0.25f));
    CHECK(k.c[1][0] == doctest::Approx(1.0f / 1280));
    CHECK(k.c[1][2] == doctest::Approx(1280.0f));
    // Output pixel 0 (centre 0.5) lands a quarter texel left of input texel 0's centre, as the shader computes it:
    // pp = uv * size - 0.5 with uv = 0.5 / 2560.
    float pp = (0.5f / 2560) * k.c[1][2] - 0.5f;
    CHECK(pp == doctest::Approx(0 * k.c[0][0] + k.c[0][2]));
}

TEST_CASE("render scale: RCAS strength follows Sharpen") {
    CHECK(RcasStops(0) == doctest::Approx(0.5f));
    CHECK(RcasStops(1) == doctest::Approx(0.0f));
    CHECK(RcasAmount(0) == doctest::Approx(1.0f));
    CHECK(RcasAmount(1) == doctest::Approx(0.5f));
    CHECK(RcasAmount(RcasStops(0)) == doctest::Approx(0.7071f).epsilon(0.001));
    CHECK(RcasAmount(-1) == doctest::Approx(1.0f));
}

TEST_CASE("render scale: only exactly screen-sized targets are scaled") {
    CHECK(IsScreenTarget(2560, 1440, 2560, 1440));
    CHECK_FALSE(IsScreenTarget(1280, 720, 2560, 1440));
    CHECK_FALSE(IsScreenTarget(1024, 1024, 2560, 1440));
    CHECK_FALSE(IsScreenTarget(2560, 1440, 0, 0));
}

TEST_CASE("render scale: ScreenDimensions of a scaled target go back to full size outside the view render") {
    Size scene{1971, 1109}, full{2560, 1440};
    float c[12] = {1971, 1109, 1.0f / 1971, 1.0f / 1109,  // the engine's constant (trace 2026-12-15, doll pass at 77 %)
                   1, 1, 1, 1,
                   1024, 1024, 1.0f / 1024, 1.0f / 1024};
    CHECK(IsScreenDims(c, scene));
    CHECK_FALSE(IsScreenDims(c + 4, scene));
    CHECK_FALSE(IsScreenDims(c + 8, scene));
    CHECK(PatchScreenDims(c, 3, scene, full) == 1);
    CHECK(c[0] == 2560);
    CHECK(c[1] == 1440);
    CHECK(c[2] == doctest::Approx(1.0f / 2560));
    CHECK(c[3] == doctest::Approx(1.0f / 1440));
    CHECK(c[4] == 1);
    CHECK(c[8] == 1024);
    CHECK_FALSE(IsScreenDims(c, scene));
    // Nothing to do at full size or without a size.
    float d[4] = {2560, 1440, 1.0f / 2560, 1.0f / 1440};
    CHECK(PatchScreenDims(d, 1, full, full) == 0);
    CHECK_FALSE(IsScreenDims(d, Size{}));
    CHECK_FALSE(IsScreenDims(nullptr, scene));
    // Only the exact size: one pixel off is another constant.
    float e[4] = {1970, 1109, 1.0f / 1970, 1.0f / 1109};
    CHECK_FALSE(IsScreenDims(e, scene));
}

TEST_CASE("render scale: gViewport of the whole target is 1 at every scale") {
    const Size full{2560, 1440};
    for (int pct : {50, 67, 75, 77, 99}) {
        Size scene = Scaled(full.w, full.h, pct);
        float up[4] = {0, 0, static_cast<float>(full.w) / scene.w, static_cast<float>(full.h) / scene.h};
        float down[4] = {0, 0, static_cast<float>(scene.w) / full.w, static_cast<float>(scene.h) / full.h};
        CHECK(FixViewportShare(up, scene, full));
        CHECK(up[2] == 1.0f);
        CHECK(up[3] == 1.0f);
        CHECK(FixViewportShare(down, scene, full));
        CHECK(down[2] == 1.0f);
    }
    Size half = Scaled(full.w, full.h, 50);
    float whole[4] = {0, 0, 1, 1}, part[4] = {0, 0, 0.25f, 0.25f}, moved[4] = {0.5f, 0, 0.5f, 0.5f}, off[4] = {0, 0, 2, 2};
    CHECK_FALSE(FixViewportShare(whole, half, full));  // already right
    CHECK_FALSE(FixViewportShare(part, half, full));   // some other share
    CHECK_FALSE(FixViewportShare(moved, half, full));  // a part of the picture
    CHECK_FALSE(FixViewportShare(off, full, full));    // no scale in effect
}
