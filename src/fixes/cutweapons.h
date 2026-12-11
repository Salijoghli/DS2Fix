#pragma once
// Cut weapons in chests ([Loot] CutWeapons, off by default): five finished generic weapons the game never hands out
// (axe L01, claws L01, the Noss hammer, polearm and tonfa: docs/development.md, "Cut content") can come out of
// chests. In a chest's roll, when the weapon table picks a base model of the cut weapon's level band, the cut weapon
// takes its place with an equal share of the band; everything else of the roll (rarity, level, the kind's random
// stats, possession) is the game's. Only chests: enemy drops, shops and Vulgrim's boxes are unchanged. Logic in
// src/cutweaponslogic.h; see cutweapons.cpp.
#include <string>
#include <vector>

#include "cutweaponslogic.h"

namespace fixes::cutweapons {
void Install();
void Reload();   // settings changed
bool Enabled();  // [Loot] CutWeapons as last read

// ---- For the in-game check (src/cutweaponstest.cpp). Game thread only.
// force: a picked sibling is always replaced; anyRoll: also outside chest rolls.
void SetTestMode(bool force, bool anyRoll);
void SetEnabledForTest(bool on);  // this session only (Reload() reads the ini again)
struct Counts {
    int picked[cutweaponslogic::kCount] = {};    // a sibling picked in a roll that was looked at
    int replaced[cutweaponslogic::kCount] = {};  // the cut weapon took its place
};
Counts GetCounts();
bool Installed();
// Rolls a loaded item generator (by ID) once at `level` as a chest's dropLoot does (the player as owner) and returns the
// items it made (one reference each, for the caller; Release() when not given away). Empty if the table isn't loaded.
std::vector<void*> Roll(const char* table, int level);
void Release(void* obj);
std::string ClassOf(void* item);  // the item's class ("weapons/weapon_axe_l01")
std::string NameOf(void* item);   // the item's name as shown (translated)
int RarityOf(void* item);         // 0 Common .. 4 Legendary, 5 Possessed (-1 unreadable)
bool Give(void* item);            // Inventory::addItem (takes the caller's reference)
bool Equip(void* item);           // the item's equipExclusive (as a script's item.equipExclusive())
std::string Localize(const char* key);  // the game's text for a $ key ("" if none)
}  // namespace fixes::cutweapons
