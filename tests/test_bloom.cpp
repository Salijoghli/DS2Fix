#include <doctest/doctest.h>

#include <utility>

#include "bloomlogic.h"

using namespace bloomlogic;

namespace {
bool Same(Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
float MaxOf(Rgb c) { return std::max({c.r, c.g, c.b}); }
float MinOf(Rgb c) { return std::min({c.r, c.g, c.b}); }
float Saturation(Rgb c) { return MaxOf(c) > 0.0f ? (MaxOf(c) - MinOf(c)) / MaxOf(c) : 0.0f; }
// Hue in degrees for colours with red the largest channel (lava: red > green > blue).
float HueRedMax(Rgb c) { return 60.0f * (c.g - c.b) / (c.r - MinOf(c)); }
// A few frame / bloom pairs: dark wall, dim halo next to a light, orange glow, the Forge lava (near white already at
// the game's 1x), a saturated light.
const Rgb kBases[] = {{0.02f, 0.02f, 0.03f}, {0.15f, 0.08f, 0.04f}, {0.5f, 0.25f, 0.05f}, {0.7f, 0.5f, 0.1f},
                      {0.95f, 0.9f, 0.6f}};
const Rgb kBlooms[] = {{0.0f, 0.0f, 0.0f}, {0.01f, 0.006f, 0.002f}, {0.1f, 0.05f, 0.01f}, {0.4f, 0.25f, 0.05f},
                       {0.9f, 0.6f, 0.15f}, {1.0f, 1.0f, 1.0f}};
}  // namespace

TEST_CASE("Bloom: 1.0 is the game's bloom exactly, below 1 a plain scale") {
    for (bool limit : {false, true}) {
        for (Rgb base : kBases)
            for (Rgb x : kBlooms) {
                Rgb game = Clamp01({base.r + x.r, base.g + x.g, base.b + x.b});
                CHECK(Same(Output(base, x, 1.0f, limit), game));
                Rgb half = Clamp01({base.r + 0.5f * x.r, base.g + 0.5f * x.g, base.b + 0.5f * x.b});
                CHECK(Same(Output(base, x, 0.5f, limit), half));
                CHECK(Same(Output(base, x, 0.0f, limit), Clamp01(base)));
            }
        Split s = SplitBloom(1.0f, limit);
        CHECK(s.gameMul == 1.0f);
        CHECK(s.extra == 0.0f);
        CHECK(SplitBloom(0.5f, limit).gameMul == 0.5f);
        CHECK(SplitBloom(0.5f, limit).extra == 0.0f);
    }
}

TEST_CASE("Bloom: without the limit above 1 is the old plain scale") {
    Split s = SplitBloom(3.0f, false);
    CHECK(s.gameMul == 3.0f);
    CHECK(s.extra == 0.0f);
    Rgb o = Output({0.2f, 0.1f, 0.0f}, {0.1f, 0.1f, 0.1f}, 3.0f, false);
    CHECK(o.r == doctest::Approx(0.5f));
    CHECK(o.b == doctest::Approx(0.3f));
}

TEST_CASE("Bloom: with the limit the game keeps 1x and the rest goes through the knee") {
    Split s = SplitBloom(3.0f, true);
    CHECK(s.gameMul == 1.0f);
    CHECK(s.extra == doctest::Approx(2.0f));
}

TEST_CASE("Bloom: the ceiling grows with the setting, ever slower above 2.0") {
    CHECK(Cap(0.0f) == 0.0f);
    CHECK(Cap(0.5f) == doctest::Approx(0.5f * kKnee));
    CHECK(Cap(1.0f) == doctest::Approx(kKnee));
    CHECK(Cap(2.0f) == doctest::Approx(kKnee * std::sqrt(2.0f)));
    float last = 0.0f;
    for (float d = 0.05f; d <= 2.0f + 1e-6f; d += 0.05f) {
        CHECK(Cap(d) > last);
        last = Cap(d);
    }
    // Up to 2.0 the knee is the earlier one.
    for (float m : {0.01f, 0.2f, 1.0f})
        CHECK(ExtraGlow(m, 0.6f) == doctest::Approx(0.6f * kKnee * (1.0f - std::exp(-m / kKnee))));
}

TEST_CASE("Bloom: the extra glow stays under the ceiling and is never paler than the bloom") {
    for (float k : {1.2f, 2.0f, 3.0f})
        for (float v = 0.0f; v <= 4.0f; v += 0.05f)
            for (Rgb hue : {Rgb{1.0f, 0.5f, 0.1f}, Rgb{1.0f, 0.92f, 0.7f}, Rgb{1.0f, 1.0f, 1.0f}}) {
                Rgb x{v * hue.r, v * hue.g, v * hue.b};
                Rgb e = ExtraBloom(x, k - 1.0f);
                CHECK(MaxOf(e) <= Cap(k - 1.0f) + 1e-6f);
                CHECK(MinOf(e) >= 0.0f);
                CHECK(MinOf(e) <= kWhiteCap + 1e-6f);  // the white part's own ceiling
                if (v > 0.0f) CHECK(Saturation(e) >= Saturation(x) - 1e-5f);
            }
    // Orange bloom keeps its hue (its small white part is barely touched).
    Rgb e = ExtraBloom({1.0f, 0.5f, 0.1f}, 2.0f);
    CHECK(HueRedMax(e) == doctest::Approx(HueRedMax({1.0f, 0.5f, 0.1f})).epsilon(0.05));
}

TEST_CASE("Bloom: faint glow (halos) on a dark pixel still grows close to the setting") {
    Rgb base{0.02f, 0.02f, 0.02f};
    for (float k : {1.5f, 2.0f, 3.0f}) {
        // A coloured halo nearly like the plain scale, a white one a little less (its white part is held back).
        for (auto [x, share] : {std::pair{Rgb{0.01f, 0.006f, 0.002f}, 0.9f}, std::pair{Rgb{0.01f, 0.01f, 0.01f}, 0.8f}}) {
            float plain = Output(base, x, k, false).r - base.r;  // k * x
            float limited = Output(base, x, k, true).r - base.r;
            CHECK(limited > share * plain);
            CHECK(limited <= plain + 1e-6f);
        }
    }
}

TEST_CASE("Bloom: bright pixels (Forge lava) don't clip to white at any setting") {
    // The lava at the game's 1x: base + bloom = (0.95, 0.80, 0.25), its bloom strong orange.
    Rgb base{0.5f, 0.45f, 0.18f}, x{0.45f, 0.35f, 0.07f};
    Rgb game = Output(base, x, 1.0f, true);
    for (float k = 1.0f; k <= 3.0f + 1e-6f; k += 0.1f) {
        Rgb o = Output(base, x, k, true);
        // Below the cap: red rises by at most (1 - 0.95) * 2 * knee, blue stays far from white.
        CHECK(o.r <= game.r + (1.0f - game.r) * 2.0f * kKnee + 1e-6f);
        CHECK(o.r < 0.97f);
        CHECK(o.g < 0.87f);
        CHECK(o.b < 0.32f);
    }
    // The old curve (per channel, added) clipped red and green and lifted blue: the white blob.
    Rgb plain = Output(base, x, 2.0f, false);
    CHECK(plain.r == 1.0f);
    CHECK(plain.g == 1.0f);
    // Generally: a channel below full brightness at the game's 1x never reaches it, and a bright channel gains little.
    for (Rgb b : kBases)
        for (Rgb bx : kBlooms)
            for (float k : {1.5f, 2.0f, 3.0f}) {
                Rgb g1 = Output(b, bx, 1.0f, true), o = Output(b, bx, k, true);
                for (int c = 0; c < 3; ++c) {
                    float gv = (&g1.r)[c], ov = (&o.r)[c];
                    if (gv < 1.0f) CHECK(ov < 1.0f);
                    CHECK(ov - gv <= (1.0f - gv) * (k - 1.0f) * kKnee + 1e-6f);
                }
            }
}

TEST_CASE("Bloom: mid-bright orange lava next to a strong source keeps its colour at 3.0") {
    // Next to the near fall's white-hot core: the lava surface is orange at the game's 1x, but the game's 8-bit bloom
    // there is pale (cream). The first rework (colour-keeping knee, screen, ceiling 0.30 at 3.0) covered it in a cream
    // haze.
    Rgb base{0.2f, 0.0f, 0.0f}, x{0.7f, 0.6f, 0.3f};  // game 1x: (0.9, 0.6, 0.3)
    Rgb game = Output(base, x, 1.0f, true);
    for (float k = 1.0f; k <= 3.0f + 1e-6f; k += 0.1f) {
        Rgb o = Output(base, x, k, true);
        CHECK(Saturation(o) >= 0.92f * Saturation(game));
        CHECK(std::fabs(HueRedMax(o) - HueRedMax(game)) < 5.0f);  // degrees
    }
    // The first rework at 3.0, for comparison: colour-keeping knee with ceiling (k - 1) * kKnee, no white limit.
    auto firstRework = [](Rgb dst, Rgb bloom) {
        float m = MaxOf(bloom), s = 2.0f * kKnee * (1.0f - std::exp(-m / kKnee)) / m;
        return Screen(dst, Rgb{bloom.r * s, bloom.g * s, bloom.b * s});
    };
    Rgb now = Output(base, x, 3.0f, true), old = firstRework(game, x);
    CHECK(Saturation(old) < 0.9f * Saturation(game));
    CHECK(now.b - game.b < 0.5f * (old.b - game.b));
    // Near-white lava (1, 0.85, 0.6) under bloom saturated to white: blue rises by little (the first rework: +0.11).
    Rgb hotBase{0.0f, 0.0f, 0.0f}, hotX{1.0f, 0.85f, 0.6f};
    Rgb hotGame = Output(hotBase, hotX, 1.0f, true);
    Rgb hot = Screen(hotGame, ExtraBloom({1.0f, 1.0f, 0.9f}, 2.0f));
    CHECK(hot.b - hotGame.b < 0.03f);
    CHECK(firstRework(hotGame, {1.0f, 1.0f, 0.9f}).b - hotGame.b > 0.1f);
    // Orange lava under bloom saturated to white: still clearly orange.
    Rgb o = Output({0.0f, 0.0f, 0.0f}, {0.85f, 0.5f, 0.15f}, 1.0f, true);
    CHECK(Saturation(Screen(o, ExtraBloom({1.0f, 1.0f, 1.0f}, 2.0f))) >= 0.9f * Saturation(o));
}

TEST_CASE("Bloom: the result rises with the bloom and with the setting (monotonic)") {
    for (Rgb base : kBases) {
        for (float k : {1.5f, 3.0f}) {
            Rgb last{-1.0f, -1.0f, -1.0f};
            for (float v = 0.0f; v <= 1.0f; v += 0.02f) {
                Rgb o = Output(base, {v, 0.6f * v, 0.15f * v}, k, true);
                CHECK(o.r >= last.r);
                CHECK(o.g >= last.g);
                CHECK(o.b >= last.b);
                last = o;
            }
        }
        for (Rgb x : kBlooms) {
            Rgb last{-1.0f, -1.0f, -1.0f};
            for (float k = 0.0f; k <= 3.0f + 1e-6f; k += 0.1f) {
                Rgb o = Output(base, x, k, true);
                CHECK(o.r >= last.r);
                CHECK(o.g >= last.g);
                CHECK(o.b >= last.b);
                last = o;
            }
        }
    }
    // A dark pixel with some glow gets visibly more at 3 than at 2 (2 and 3 no longer look alike).
    Rgb base{0.05f, 0.03f, 0.02f}, x{0.3f, 0.18f, 0.05f};
    CHECK(Output(base, x, 3.0f, true).r > Output(base, x, 2.0f, true).r + 0.03f);
}

TEST_CASE("Bloom: bad input adds nothing extra") {
    CHECK(ExtraGlow(-1.0f, 2.0f) == 0.0f);
    CHECK(ExtraGlow(0.5f, 0.0f) == 0.0f);
    CHECK(ExtraGlow(0.5f, 2.0f, 0.0f) == 0.0f);
    CHECK(SplitBloom(-1.0f, true).gameMul == 0.0f);
    CHECK(Same(ExtraBloom({-1.0f, -1.0f, -1.0f}, 2.0f), {0.0f, 0.0f, 0.0f}));
    CHECK(Same(ExtraBloom({std::nanf(""), 0.0f, 0.0f}, 2.0f), {0.0f, 0.0f, 0.0f}));
}
