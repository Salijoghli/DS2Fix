#pragma once
// Assist options (fixes/assist.cpp, the damage hooks in fixes/cheats.cpp): damage taken / dealt and game speed.
// Pure math, unit tested (tests/test_assist.cpp).

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace assistlogic {
// Setting ranges, in percent (100 = the game's own).
constexpr float kTakenMin = 25, kTakenMax = 200;
constexpr float kDealtMin = 50, kDealtMax = 300;
constexpr float kSpeedMin = 50, kSpeedMax = 125;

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

// ---- game speed

// The world's frame time at `speed` (a factor): dt * speed, at most the game's own frame time limit (0.1 s) when
// sped up (a slow frame is never stretched past what the game allows), never negative.
constexpr float kGameMaxDt = 0.1f;
inline float ScaledDt(float dt, float speed) {
    if (!(dt > 0) || !std::isfinite(dt)) return dt;
    if (!(speed > 0) || speed == 1.0f) return dt;
    float v = dt * speed;
    if (speed > 1.0f) v = std::min(v, std::max(dt, kGameMaxDt));
    return v;
}

// The speed in use moves to the target at `rate` (speed units per real second): a toggle or the end of a cutscene
// eases in over a fraction of a second instead of jumping. Going back to the game's own speed (target 1) is
// immediate, so cutscenes and dialogue start in sync with their voices.
inline float Approach(float current, float target, float realDt, float rate) {
    if (target == 1.0f || !(realDt > 0) || !(rate > 0) || !std::isfinite(current)) return target;
    float step = rate * std::min(realDt, 0.25f);
    if (current < target) return std::min(current + step, target);
    return std::max(current - step, target);
}

// The game sets its sound's "Slowmo" parameter to world dt / frame dt each frame (its own slow motion lowers the
// pitch). With the world slowed by DS2Fix that ratio includes DS2Fix's speed: it is taken out again, so only the
// game's own slow motion changes the sound.
inline float SoundRatio(float gameRatio, float speed) {
    if (!(speed > 0) || speed == 1.0f || !std::isfinite(gameRatio)) return gameRatio;
    return gameRatio / speed;
}
}  // namespace assistlogic
