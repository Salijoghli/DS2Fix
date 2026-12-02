#include <doctest/doctest.h>

#include "bloomlogic.h"

using namespace bloomlogic;

TEST_CASE("Bloom: 1.0 is the game's bloom exactly, below 1 a plain scale") {
    for (bool limit : {false, true}) {
        for (float x : {0.0f, 0.01f, 0.2f, 0.8f, 2.0f}) {
            CHECK(Total(x, 1.0f, limit) == x);
            CHECK(Total(x, 0.5f, limit) == doctest::Approx(0.5f * x));
            CHECK(Total(x, 0.0f, limit) == 0.0f);
        }
        Split s = SplitBloom(1.0f, limit);
        CHECK(s.gameMul == 1.0f);
        CHECK(s.extra == 0.0f);
    }
}

TEST_CASE("Bloom: without the limit above 1 is the old plain scale") {
    CHECK(Total(0.5f, 3.0f, false) == doctest::Approx(1.5f));
    Split s = SplitBloom(3.0f, false);
    CHECK(s.gameMul == 3.0f);
    CHECK(s.extra == 0.0f);
}

TEST_CASE("Bloom: with the limit the game keeps 1x and the rest goes through the knee") {
    Split s = SplitBloom(3.0f, true);
    CHECK(s.gameMul == 1.0f);
    CHECK(s.extra == doctest::Approx(2.0f));
}

TEST_CASE("Bloom: faint glow (halos) still grows close to the setting") {
    for (float k : {1.5f, 2.0f, 3.0f}) {
        float x = 0.01f;
        CHECK(Total(x, k, true) > 0.95f * k * x);
        CHECK(Total(x, k, true) <= k * x);
    }
}

TEST_CASE("Bloom: wide bright areas level off instead of clipping (lava at 3x)") {
    // The game's own bloom over lava around 0.5: plain 3x adds 1.5 (clips to a flat sheet), the limit adds at most
    // 2 * kKnee more than the game.
    float x = 0.5f;
    CHECK(Total(x, 3.0f, false) == doctest::Approx(1.5f));
    CHECK(Total(x, 3.0f, true) < x + 2.0f * kKnee + 1e-6f);
    CHECK(Total(x, 3.0f, true) > x + 0.9f * 2.0f * kKnee);
    // Never more than the plain scale, never less than the game's 1x.
    for (float k : {1.2f, 2.0f, 3.0f})
        for (float v = 0.0f; v <= 2.0f; v += 0.05f) {
            CHECK(Total(v, k, true) <= Total(v, k, false) + 1e-6f);
            CHECK(Total(v, k, true) >= v);
        }
}

TEST_CASE("Bloom: the curve rises with the bloom and with the setting") {
    for (float k : {1.5f, 3.0f}) {
        float last = -1.0f;
        for (float v = 0.0f; v <= 2.0f; v += 0.02f) {
            float t = Total(v, k, true);
            CHECK(t > last);
            last = t;
        }
    }
    for (float x : {0.05f, 0.5f}) CHECK(Total(x, 2.0f, true) < Total(x, 3.0f, true));
}

TEST_CASE("Bloom: bad input adds nothing extra") {
    CHECK(ExtraGlow(-1.0f, 2.0f) == 0.0f);
    CHECK(ExtraGlow(0.5f, 0.0f) == 0.0f);
    CHECK(ExtraGlow(0.5f, 2.0f, 0.0f) == 0.0f);
    CHECK(SplitBloom(-1.0f, true).gameMul == 0.0f);
}
