#pragma once
// Inventory size (src/fixes/inventory.cpp): the slot count DS2Fix lets a container use. Pure, unit tested
// (tests/test_inventory.cpp) without a game.

namespace inventorylogic {

// The game's bag size: Death's script sets NumSlots = 21 on his seven gear containers (PrimaryWeapon,
// SecondaryWeapon, Shoulder, BodyArmor, Gauntlet, Boot, Talisman; one 3 x 7 screen each). Saves can carry 22 for
// the armor containers, whose invisible base item (armor_*_base, hidden by the menu's HideBaseItems) takes a slot.
// Containers the script doesn't size keep the engine default of 1000 (consumables, skills, quest items, ...).
constexpr int kGameSlots = 21;
constexpr int kUnlimited = 1000;
// DS2Fix adds 3 rows of 7 to every gear category: 42 visible items. Fixed (not a setting).
constexpr int kExtraSlots = 3 * 7;
constexpr int kSlots = kGameSlots + kExtraSlots;

// Slots a container may use: its own NumSlots plus the 3 extra rows for the sized (bag) containers, so a category
// whose NumSlots counts a hidden base item still shows 42 items. Unsized containers (1000) keep their value.
inline int EffectiveSlots(int numSlots) {
    if (numSlots <= 0 || numSlots >= kUnlimited) return numSlots;
    return numSlots + kExtraSlots;
}

// The game's check (Item::canAddTo, 0x1405C2600): another item fits while count < slots.
inline bool HasRoom(int count, int numSlots) { return count < EffectiveSlots(numSlots); }

}  // namespace inventorylogic
