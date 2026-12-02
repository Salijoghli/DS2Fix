#pragma once
// Bloom above the game's strength (src/fixes/postfx.cpp, [PostFX] Bloom > 1): how much glow is added. Pure, unit tested
// (tests/test_bloom.cpp) without a game; shaders/bloom_add.hlsl is the same curve per pixel.
//
// The game's HDR final pass adds its bloom texture times a scale (pixel shader c6). Up to 1.0 DS2Fix scales that scale
// (1.0 = the game exactly, 0 = none). Above 1.0 a plain scale turns wide bright areas (lava in the Forge / the Black
// Stone at 3.0) into a flat sheet: their bloom is large everywhere, and 3x of it clips. So with the soft limit the game
// keeps its own 1x and DS2Fix adds the rest in a second, additive pass right after it, through a soft knee: where the
// game's bloom x (in output units) is small (halos around lights, sparks) the extra is close to (k - 1) * x, as before;
// where it is large the extra levels off at (k - 1) * kKnee.

#include <algorithm>
#include <cmath>

namespace bloomlogic {

// The extra glow's ceiling per unit of (k - 1), in output units (0..1 of full brightness).
inline constexpr float kKnee = 0.15f;

struct Split {
    float gameMul;  // multiplies the game's bloom scale
    float extra;    // k - 1 added through the knee (0 = no extra pass)
};
// k: [PostFX] Bloom (0..3). limit: the soft limit is on (and its pass works).
inline Split SplitBloom(float k, bool limit) {
    k = std::max(k, 0.0f);
    if (!limit || k <= 1.0f) return {k, 0.0f};
    return {1.0f, k - 1.0f};
}

// Extra glow for the game's bloom x (its bloom texture times its scale, one colour channel).
inline float ExtraGlow(float x, float extra, float knee = kKnee) {
    if (!(x > 0.0f) || !(extra > 0.0f) || !(knee > 0.0f)) return 0.0f;
    return extra * knee * (1.0f - std::exp(-x / knee));
}

// All the bloom added to a pixel at setting k.
inline float Total(float x, float k, bool limit) {
    Split s = SplitBloom(k, limit);
    return s.gameMul * x + ExtraGlow(x, s.extra);
}

}  // namespace bloomlogic
