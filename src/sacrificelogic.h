#pragma once
// Possessed weapon sacrifice: special ability carry-over (src/fixes/sacrifice.cpp). The decisions and the player-facing
// texts, pure and unit tested (tests/test_sacrifice.cpp) without a game.
//
// When a weapon with a special ability (an item modifier labelled $Item.Attributes.SpecialAbility, ability key
// $Item.Attributes.Legendary.<Name>) is fed to a possessed weapon, there is a small chance (setting, default 10 %)
// that the possessed weapon gains that ability. Not when:
//   - the ability is not carried by the modifier itself: Midas Touch, Execution, Fate, ... are written in the weapon's
//     own script (goldRoll, executioner buff, ...); their modifier is only a label, so copying it would show the name
//     without the effect. Those are listed here (ScriptDriven), and the game code also checks that the modifier has
//     something to copy (an attribute or a combat effect);
//   - the possessed weapon already has that ability;
//   - the possessed weapon already has kMaxAbilities special abilities (the game's limit of 4, from the user).

#include <cctype>
#include <cstring>
#include <string>

namespace sacrificelogic {

constexpr int kMaxAbilities = 4;
constexpr int kDefaultChance = 10;  // percent
constexpr int kMinChance = 1, kMaxChance = 100;

// Abilities whose effect is in the weapon's (or talisman's) script, not in the special ability modifier
// (docs/item-property-help.md section 4). Searing Venom's modifier adds Fire damage, but its healing is the
// script's, so it is left out too rather than carrying over half of it.
inline constexpr const char* kScriptDriven[] = {
    "MidasTouch", "Execution", "Fate",  "MightOfSaron", "GazeOfSaron", "Gnomad",      "BlackenedHeart", "Mortis",
    "Skeletal",   "SearingVenom", "DarkTalons", "Grim", "Demonheart", "Hoardseeker", "Blademaster",
};

// "$Item.Attributes.Legendary.MidasTouch" -> "MidasTouch" (text after the last dot; the whole text without one).
inline std::string AbilityName(const char* key) {
    if (!key) return {};
    const char* dot = std::strrchr(key, '.');
    return dot ? std::string(dot + 1) : std::string(key);
}

inline bool ScriptDriven(const char* key) {
    std::string n = AbilityName(key);
    for (const char* s : kScriptDriven)
        if (n == s) return true;
    return false;
}

inline int ClampChance(int pct) { return pct < kMinChance ? kMinChance : pct > kMaxChance ? kMaxChance : pct; }

// A roll in [0, 100) succeeds when it is below the chance in percent.
inline bool RollWins(int roll, int chancePct) { return roll >= 0 && roll < ClampChance(chancePct); }

enum class Verdict {
    kOff,              // setting off
    kNotTransferable,  // script ability / nothing to copy
    kAlreadyHas,       // the possessed weapon has this ability
    kFull,             // the possessed weapon has kMaxAbilities special abilities
    kLost,             // the roll failed
    kCarriedOver,      // the roll won: copy the ability
};

// One sacrificed ability. `abilities` = special abilities the possessed weapon has now; `roll` in [0, 100).
inline Verdict Decide(bool enabled, bool transferable, bool alreadyHas, int abilities, int chancePct, int roll) {
    if (!enabled) return Verdict::kOff;
    if (!transferable) return Verdict::kNotTransferable;
    if (alreadyHas) return Verdict::kAlreadyHas;
    if (abilities >= kMaxAbilities) return Verdict::kFull;
    return RollWins(roll, chancePct) ? Verdict::kCarriedOver : Verdict::kLost;
}

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::kOff: return "off";
        case Verdict::kNotTransferable: return "can't carry over";
        case Verdict::kAlreadyHas: return "already has it";
        case Verdict::kFull: return "weapon full";
        case Verdict::kLost: return "no luck";
        case Verdict::kCarriedOver: return "carried over";
    }
    return "?";
}

// The line in the sacrifice panel for the highlighted item (empty: no line). `ability` is the shown ability name.
inline std::string NoteText(bool enabled, bool hasAbility, bool transferable, bool alreadyHas, int abilities,
                            const std::string& ability, int chancePct) {
    if (!enabled || !hasAbility) return {};
    if (!transferable) return ability + " can't carry over (it belongs to this weapon)";
    if (alreadyHas) return "Your possessed weapon already has " + ability;
    if (abilities >= kMaxAbilities)
        return "Your possessed weapon has " + std::to_string(kMaxAbilities) +
               " special abilities and can't gain more";
    return std::to_string(ClampChance(chancePct)) + "% chance that " + ability + " carries over";
}

inline std::string CarriedText(const std::string& ability) { return ability + " carried over to your possessed weapon!"; }

}  // namespace sacrificelogic
