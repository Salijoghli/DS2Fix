#pragma once
#include <string>
#include <string_view>

// Rules of possessed armor (fixes/possessedarmor.cpp).
namespace possessedarmor {
inline constexpr int kArmorSlots = 4;  // appearancelist::kSlots: shoulders, chest, gloves, boots; then the weapons
inline constexpr int kChance = 5;      // what the game's Weapons table gives weapons
inline constexpr int kLegendary = 4, kPossessed = 5;

inline bool IsArmor(int slot) { return slot >= 0 && slot < kArmorSlots; }

// What the game's "can this be possessed" test answers. `game` = its own answer (weapons only). Legendary armor stays out,
// as legendary weapons do.
inline bool CanPossess(bool game, bool on, int slot, int rarity) {
    return game || (on && IsArmor(slot) && rarity >= 0 && rarity < kLegendary);
}

// The chance for a rolled item in percent. `table` = what its loot table says: below 0 nothing (all armor entries), 0 never.
inline int Chance(bool on, int slot, int table, int test) {
    if (!on || !IsArmor(slot)) return table;
    if (test >= 0) return test;
    return table < 0 ? kChance : table;
}

// The name of possessed armor, like the game's "Possessed Mace" ("" = leave it: a text key, or it says so already).
inline std::string Name(std::string_view made) {
    constexpr std::string_view kWord = "Possessed ";
    if (made.empty() || made.front() == '$' || made.starts_with(kWord)) return {};
    return std::string(kWord) + std::string(made);
}
}  // namespace possessedarmor
