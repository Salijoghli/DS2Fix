#include <doctest/doctest.h>

#include "anisologic.h"

using namespace anisologic;

TEST_CASE("anisotropy setting text") {
    CHECK(Parse(L"Game") == 0);
    CHECK(Parse(L"2") == 2);
    CHECK(Parse(L"4") == 4);
    CHECK(Parse(L"8") == 8);
    CHECK(Parse(L"16") == 16);
    CHECK(Parse(L"16x") == 16);
    CHECK(Parse(L"1") == 0);
    CHECK(Parse(L"160") == 0);
    CHECK(Parse(L"") == 0);
    CHECK(Parse(nullptr) == 0);
}

TEST_CASE("anisotropy level clamped to the device") {
    CHECK(Clamp(16, 16, true) == 16);
    CHECK(Clamp(16, 8, true) == 8);
    CHECK(Clamp(4, 16, true) == 4);
    CHECK(Clamp(16, 16, false) == 0);  // no anisotropic minification
    CHECK(Clamp(16, 1, true) == 0);
    CHECK(Clamp(0, 16, true) == 0);
}

TEST_CASE("which textures are filtered") {
    CHECK(Classify(kRtypeTexture, 10, 0) == kWorld);
    CHECK(Classify(kRtypeTexture, 1, 0) == kOneLevel);          // UI, fonts, lookup / noise textures
    CHECK(Classify(kRtypeTexture, 1, kUsageRenderTarget) == kRenderTarget);  // screen buffers, depth buffer
    CHECK(Classify(kRtypeTexture, 9, kUsageRenderTarget) == kRenderTarget);  // even with mips (shadow maps, bloom)
    CHECK(Classify(kRtypeTexture, 1, kUsageDepthStencil) == kRenderTarget);
    CHECK(Classify(kRtypeTexture, 8, kUsageDynamic) == kDynamic);  // videos, glyph caches
    CHECK(Classify(5 /* cube */, 8, 0) == kNotTexture2D);
    CHECK(Classify(4 /* volume: colour grading */, 1, 0) == kNotTexture2D);
}

TEST_CASE("sampler state the device gets") {
    // World texture, game LINEAR: anisotropic at the level.
    Want w = For(kTexfLinear, 1, true, 16);
    CHECK(w.minFilter == kTexfAnisotropic);
    CHECK(w.maxAniso == 16);
    // Game (0): the game's own state, whatever it is.
    w = For(kTexfLinear, 1, true, 0);
    CHECK(w.minFilter == kTexfLinear);
    CHECK(w.maxAniso == 1);
    // Not a world texture: unchanged.
    w = For(kTexfLinear, 1, false, 16);
    CHECK(w.minFilter == kTexfLinear);
    // POINT stays POINT (lookup tables, depth reads).
    w = For(kTexfPoint, 1, true, 16);
    CHECK(w.minFilter == kTexfPoint);
    CHECK(w.maxAniso == 1);
    // The game's own anisotropic state is left as it is.
    w = For(kTexfAnisotropic, 4, true, 16);
    CHECK(w.minFilter == kTexfAnisotropic);
    CHECK(w.maxAniso == 4);
}
