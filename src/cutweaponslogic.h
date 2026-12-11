#pragma once
// Cut weapons in chests (fixes/cutweapons.cpp): which cut weapon can take a base model's place, and when.
//
// Five weapons in media/scripts.obsp are complete generic weapons that no loot table, script or level refers to
// (docs/development.md, "Cut content"): name generator, per-rarity icons, the kind's normal item actor, Cost 43 and
// no fixed modifiers, like every rolled base model; none is a legendary (no Rarity 4, no fixed Modifiers, no special
// ability, no LegendaryAutoPickup actor). In a chest roll each one gets an equal share of its kind's level band
// (Weapon_<kind> is a Type 1 table: one base model per roll, picked among those whose level band holds the drop
// level): when one of its siblings is picked, the cut weapon takes its place with 1 / (siblings + 1), so each of the
// siblings and the cut weapon comes out 1 / (siblings + 1) of the time. The rest of the roll (rarity, item level, the
// kind's ModifierTable, possession) is the sibling entry's, so it rolls random stats like any base model.
// Bands: the axe and claws L01 sit between K01 (17-23) and M01 (24-30) by name; hammer, polearm and tonfa already
// have an L01 in their 17-23 band, so axe_l01 / claws_l01 go to 17-23. The Noss models have no letter in the series;
// they go to the top band (24-30), next to M01..O01 (a choice, not from the data).
#include <cctype>
#include <cstring>

namespace cutweaponslogic {
struct Cut {
    const char* cls;          // the cut weapon's class
    const char* label;        // short name for the log
    const char* siblings[3];  // the base models of its band (entries of Weapon_<kind>)
    int nSiblings;
    int minLevel, maxLevel;  // the band (the siblings' MinLevel / MaxLevel)
};

inline constexpr Cut kCuts[] = {
    {"weapons/weapon_axe_l01", "Axe L01", {"weapons/weapon_axe_j01", "weapons/weapon_axe_k01", nullptr}, 2, 17, 23},
    {"weapons/weapon_claws_l01", "Claws L01", {"weapons/weapon_claws_j01", "weapons/weapon_claws_k01", nullptr}, 2, 17,
     23},
    {"weapons/weapon_noss_hammer_c01", "Noss hammer C01",
     {"weapons/weapon_hammer_m01", "weapons/weapon_hammer_n01", "weapons/weapon_hammer_o01"}, 3, 24, 30},
    {"weapons/weapon_noss_polearm_a01", "Noss polearm A01",
     {"weapons/weapon_polearm_m01", "weapons/weapon_polearm_n01", "weapons/weapon_polearm_o01"}, 3, 24, 30},
    {"weapons/weapon_noss_tonfa_a01", "Noss tonfa A01",
     {"weapons/weapon_tonfa_m01", "weapons/weapon_tonfa_n01", "weapons/weapon_tonfa_o01"}, 3, 24, 30},
};
inline constexpr int kCount = static_cast<int>(sizeof(kCuts) / sizeof(kCuts[0]));

// The chest generators (the chests' ItemGenerator: chest_normal / chest_rare and the Death Tomb chests).
inline constexpr const char* kChestTables[] = {"Loot_ChestSmall",           "Loot_ChestMedium",
                                               "Loot_ChestLarge",           "Loot_DeathTomb_ChestSmall",
                                               "Loot_DeathTomb_ChestMedium", "Loot_DeathTomb_ChestLarge"};
inline constexpr int kChestCount = static_cast<int>(sizeof(kChestTables) / sizeof(kChestTables[0]));

inline bool IEq(const char* a, const char* b) {
    if (!a || !b) return false;
    for (; *a && *b; ++a, ++b)
        if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) return false;
    return *a == *b;
}

// The cut weapon whose band sibling `entryClass` is (index into kCuts), -1 for any other item.
inline int CutFor(const char* entryClass) {
    if (!entryClass || !*entryClass) return -1;
    for (int i = 0; i < kCount; ++i)
        for (int k = 0; k < kCuts[i].nSiblings; ++k)
            if (IEq(entryClass, kCuts[i].siblings[k])) return i;
    return -1;
}

// The cut weapon with this class (index into kCuts), -1 if none.
inline int IndexOf(const char* cls) {
    for (int i = 0; i < kCount; ++i)
        if (IEq(cls, kCuts[i].cls)) return i;
    return -1;
}

// A sibling of cut weapon `cut` was picked: does the cut weapon take its place? r01 = a uniform number in [0, 1).
// force (the test probe): always.
inline bool Replace(int cut, double r01, bool force = false) {
    if (cut < 0 || cut >= kCount) return false;
    if (force) return true;
    return r01 * (kCuts[cut].nSiblings + 1) < 1.0;
}

// The roll is part of a chest's generator (a chest table at any depth of the current roll).
inline bool IsChestTable(const char* id) {
    for (const char* t : kChestTables)
        if (IEq(id, t)) return true;
    return false;
}

// Should this item roll be looked at? Option on and inside a chest roll (depth > 0); the probe can count any roll.
inline bool Active(bool enabled, int chestDepth, bool anyRoll = false) { return enabled && (chestDepth > 0 || anyRoll); }
}  // namespace cutweaponslogic
