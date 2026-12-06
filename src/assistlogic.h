#pragma once
// Assist options (fixes/assist.cpp, the damage hooks in fixes/cheats.cpp): damage taken / dealt.
// Pure math, unit tested (tests/test_assist.cpp).

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace assistlogic {
// Setting ranges, in percent (100 = the game's own).
constexpr float kTakenMin = 25, kTakenMax = 200;
constexpr float kDealtMin = 50, kDealtMax = 300;

// A percent setting as a factor, clamped to its range; anything not a number reads as 1 (the game's own).
inline float Factor(float percent, float lo, float hi) {
    if (!std::isfinite(percent)) return 1.0f;
    return std::clamp(percent, lo, hi) / 100.0f;
}

// DamageEvent +0x21 = 4: the player's damage pre-step (0x14049C91C) replaces the damage with one of the victim's
// attributes (a set-to-value hit, not an attack's damage). Never scaled.
constexpr int kKindSetToAttribute = 4;

// One hit as the damage hooks see it.
struct Hit {
    float damage = 0;     // the game's damage (event +0x28)
    int kind = 0;         // event +0x21
    bool counts = false;  // the hit is in the scaled direction (damage taken: an enemy character hit Death; damage
                          // dealt: Death, his Soul Splitter bodies or a character on his side hit another character)
    float maxHealth = 0;  // the victim's maximum health, 0 = unknown
};

// The damage to apply. The game's damage is kept when the factor is 1, when the hit isn't in the scaled direction,
// for set-to-value hits, when it isn't a positive number (scaling never turns a hit into a heal and 0 stays 0), and,
// when the factor lowers the damage, for hits of at least twice the victim's maximum health (scripted kills stay
// kills). The result is never below 0 and never infinite.
inline float ScaleHit(const Hit& h, float factor) {
    if (!(factor > 0) || factor == 1.0f || !h.counts || h.kind == kKindSetToAttribute) return h.damage;
    if (!(h.damage > 0) || !std::isfinite(h.damage)) return h.damage;
    if (factor < 1.0f && h.maxHealth > 0 && h.damage >= 2.0f * h.maxHealth) return h.damage;
    return std::min(h.damage * factor, FLT_MAX);
}
}  // namespace assistlogic
