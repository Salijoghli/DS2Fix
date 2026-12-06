#pragma once
// Bloom above the game's strength (src/fixes/postfx.cpp, [PostFX] Bloom > 1): how much glow is added and how it lands
// on the frame. Pure, unit tested (tests/test_bloom.cpp) without a game; shaders/bloom_add.hlsl is the same curve per
// pixel and the pass's blend state (screen) is Screen() below.
//
// The game's HDR final pass adds its bloom texture times a scale (pixel shader c6) into an 8-bit target (A8R8G8B8, no
// sRGB write: output units 0..1). Up to 1.0 DS2Fix scales that scale (1.0 = the game exactly, 0 = none). Above 1.0 a
// plain scale turns bright areas (lava in the Forge, the Black Stone) into a flat white sheet. So with the soft limit
// the game keeps its own 1x and DS2Fix adds the rest in a second pass right after it, in two steps:
//
//  1. The extra glow (ExtraBloom): the game's bloom there, x (rgb, output units), through a soft knee on its brightest
//     channel m: E(m) = cap * (1 - exp(-(k - 1) * m / cap)), extra = x * E(m) / m. Faint halos (small m) get close to
//     the plain (k - 1) * x; strong bloom levels off at the cap. The cap is kKnee * (k - 1) up to 2.0 and grows only
//     with the square root above (Cap(): 0.15 at 2.0, 0.21 at 3.0, not 0.30). The knee scales all three channels by
//     the same factor, so the glow keeps the bloom's colour. (The first version compressed each channel on its own:
//     orange bloom (1, 0.5, 0.1) became a near-white (0.15, 0.14, 0.07), which turned the lava white.)
//  2. The white part is held back (LimitWhite): the share of the extra that all three channels have in common (its
//     smallest channel) goes through its own soft knee with ceiling kWhiteCap; the coloured rest is kept. Next to a
//     very bright source the game's 8-bit bloom texture is near white in every channel (cream), so even a
//     colour-keeping extra was pale; at 3.0 it covered the mid-bright orange lava next to the near fall in a cream
//     haze. Coloured bloom (orange halos) has a small white part and is barely touched.
//  3. The blend (Screen): out = dst + extra * (1 - dst) per channel, instead of a plain add. A dark pixel next to the
//     lava gets almost all of the extra (the glow grows into the dark), a pixel that is already bright (the lava
//     itself) gets almost none, and nothing that was below full brightness reaches it. (The first version added it,
//     ONE, ONE: the lava, already close to 1 at the game's own 1x, clipped to white at 2.0.)

#include <algorithm>
#include <cmath>

namespace bloomlogic {

// The extra glow's ceiling per unit of (k - 1) up to 2.0, in output units (0..1 of full brightness).
inline constexpr float kKnee = 0.15f;
// Ceiling of the extra's white part (what all three channels share).
inline constexpr float kWhiteCap = 0.06f;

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

// The extra glow's ceiling for extra = k - 1: kKnee * extra up to 1, kKnee * sqrt(extra) above (rises ever slower).
inline float Cap(float extra, float knee = kKnee) {
    if (!(extra > 0.0f)) return 0.0f;
    return knee * (extra <= 1.0f ? extra : std::sqrt(extra));
}

// The knee: extra glow for bloom of brightness m (the brightest channel of the game's bloom). Slope (k - 1) at 0,
// ceiling Cap(k - 1). Up to 2.0 this is extra * knee * (1 - exp(-m / knee)), as before.
inline float ExtraGlow(float m, float extra, float knee = kKnee) {
    if (!(m > 0.0f) || !(extra > 0.0f) || !(knee > 0.0f)) return 0.0f;
    float cap = Cap(extra, knee);
    return cap * (1.0f - std::exp(-extra * m / cap));
}

struct Rgb {
    float r, g, b;
};

inline float Clamp01(float v) { return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f; }  // NaN -> 0
inline Rgb Clamp01(Rgb c) { return {Clamp01(c.r), Clamp01(c.g), Clamp01(c.b)}; }

// The white part through its own knee: w = the smallest channel of e, kept as kWhiteCap * (1 - exp(-w / kWhiteCap)).
inline Rgb LimitWhite(Rgb e, float whiteCap = kWhiteCap) {
    float w = std::min({e.r, e.g, e.b});
    if (!(w > 0.0f) || !(whiteCap > 0.0f)) return e;
    float d = w - whiteCap * (1.0f - std::exp(-w / whiteCap));  // what is taken off every channel
    return {e.r - d, e.g - d, e.b - d};
}

// The extra pass's shader output for the game's bloom x (its bloom texture times its scale): x scaled by E(m) / m,
// then its white part held back.
inline Rgb ExtraBloom(Rgb x, float extra, float knee = kKnee) {
    x = {x.r > 0.0f ? x.r : 0.0f, x.g > 0.0f ? x.g : 0.0f, x.b > 0.0f ? x.b : 0.0f};
    float m = std::max({x.r, x.g, x.b});
    float e = ExtraGlow(m, extra, knee);
    if (!(e > 0.0f)) return {0.0f, 0.0f, 0.0f};
    float s = e / m;
    return LimitWhite({x.r * s, x.g * s, x.b * s});
}

// The extra pass's blend (SRCBLEND INVDESTCOLOR, DESTBLEND ONE): screen, per channel.
inline float Screen(float dst, float add) { return dst + add * (1.0f - dst); }
inline Rgb Screen(Rgb dst, Rgb add) { return {Screen(dst.r, add.r), Screen(dst.g, add.g), Screen(dst.b, add.b)}; }

// The final pixel at setting k: base = the game's frame before its bloom, x = the game's bloom at 1x (output units).
// Assumes the game adds its bloom and clamps to the 8-bit target, as its pass does.
inline Rgb Output(Rgb base, Rgb x, float k, bool limit) {
    Split s = SplitBloom(k, limit);
    Rgb game = Clamp01({base.r + s.gameMul * x.r, base.g + s.gameMul * x.g, base.b + s.gameMul * x.b});
    if (!(s.extra > 0.0f)) return game;
    return Clamp01(Screen(game, ExtraBloom(x, s.extra)));
}

}  // namespace bloomlogic
