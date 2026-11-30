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

// ---- The inventory screen's item grid (fixes/inventorygrid.cpp) ------------------------------------------------
// The grid is a 7 x 3 TileList. A gear category's list is padded with empty entries to its full capacity, so every
// gear category shows 42 slots (6 rows, 3 on screen) and always scrolls; a longer list (a save holding more than the
// capacity) is padded to a full last row.
constexpr int kGridColumns = 7;

// The movie's item type of a gear category (its container's name; the short forms are the ones other parts of the
// movie use). Other categories (the overview, quest items, the look catalog) are not padded.
inline bool IsGearCategory(const char* type) {
    if (!type || !*type) return false;
    static const char* const kGear[] = {"PrimaryWeapon", "SecondaryWeapon", "Shoulder", "BodyArmor", "Gauntlet",
                                        "Boot", "Talisman", "Primary", "Secondary", "Shoulders", "Body", "Gauntlets",
                                        "Boots", "Talismans"};
    for (const char* g : kGear) {
        const char *a = type, *b = g;
        while (*a && *b && (*a | 0x20) == (*b | 0x20)) ++a, ++b;
        if (!*a && !*b) return true;
    }
    return false;
}

// Entries a gear category's list gets for `real` items: the full capacity, or a full last row past it.
inline int PaddedLength(int real) {
    if (real < 0) return real;
    int rows = (real + kGridColumns - 1) / kGridColumns;
    int full = rows * kGridColumns;
    return full > kSlots ? full : kSlots;
}

// The grid selection after it landed on an empty (padding) entry: the game's own grid "sticks" at its last item
// (TileList wrapping "stick" clamps to length - 1), so the selection goes to the last real entry; with no items there
// is nothing to select (-1, as a click on an empty slot leaves it). Unchanged if it is on a real entry (or padding is
// not in use: real >= length).
inline int ClampSelection(int selected, int real, int length) {
    if (real >= length || selected < real) return selected;
    return real > 0 ? real - 1 : -1;
}

// Scroll indicator placement, all in the grid's own (movie) coordinates: moves the indicator by this much in x so that
// its bar column (track and arrows) starts `gap` right of the grid's right edge.
inline double IndicatorDx(double gridRight, double gap, double columnLeft) { return gridRight + gap - columnLeft; }

// How far the inventory panel moves left: as far as the placed indicator reaches past the grid's right edge, so the
// indicator ends where the game's grid ended and nothing of the panel reaches further right than in the game.
inline double PanelShift(double indicatorRight, double gridRight) {
    double d = indicatorRight - gridRight;
    return d > 0 ? d : 0;
}

}  // namespace inventorylogic
