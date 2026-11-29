#pragma once
// Inventory size (src/fixes/inventory.cpp): the slot count DS2Fix lets a container use. Pure, unit tested
// (tests/test_inventory.cpp) without a game.

namespace inventorylogic {

// The game's bag size: Death's script sets NumSlots = 21 on his seven gear containers (PrimaryWeapon,
// SecondaryWeapon, Shoulder, BodyArmor, Gauntlet, Boot, Talisman; one 3 x 7 page each). Containers the script
// doesn't size keep the engine default of 1000 (consumables, skills, quest items, ...).
constexpr int kGameSlots = 21;
constexpr int kUnlimited = 1000;
// Setting range. 21 = the game's own size.
constexpr int kMinSlots = kGameSlots;
constexpr int kMaxSlots = 210;

inline int ClampSetting(int v) { return v < kMinSlots ? kMinSlots : v > kMaxSlots ? kMaxSlots : v; }

// Slots a container may use: its own NumSlots, raised to the setting for the sized (bag) containers only. A
// container that is unsized (1000) or already larger than the setting keeps its own value; never lowered.
inline int EffectiveSlots(int numSlots, int setting) {
    if (numSlots <= 0 || numSlots >= kUnlimited) return numSlots;
    return setting > numSlots ? setting : numSlots;
}

// The game's check (Item::canAddTo, 0x1405C2600): another item fits while count < slots.
inline bool HasRoom(int count, int numSlots, int setting) { return count < EffectiveSlots(numSlots, setting); }

}  // namespace inventorylogic
