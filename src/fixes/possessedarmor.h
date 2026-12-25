#pragma once
#include <string>

// Possessed armor ([Loot] PossessedArmor, off by default): shoulders, chest pieces, gloves and boots can come out of a
// roll possessed, by the game's own rules for weapons. See possessedarmor.cpp.
namespace fixes::possessedarmor {
void Install();  // after appearance (slots) and sacrifice
void Reload();
bool Enabled();
// Test only (dev loot=): the chance for armor in percent (-1 = the normal one), and what was rolled so far.
void SetTestChance(int percent);
std::string Counts();
}  // namespace fixes::possessedarmor
