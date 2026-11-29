#pragma once
// The armor looks DS2Fix's appearance override can show, as pure data (unit tested in tests/test_appearance.cpp).
//
// Each look is one armor family with the Visual name of its piece per slot, taken from the armor descriptions in
// media/scripts.obsp (armor/armor_<slot>_<family>_<variant>: EquippableItemDesc, Container BodyArmor / Shoulder /
// Gauntlet / Boot, Visual = the name of the mesh the game streams and merges into Death). The strings are exactly the
// ones in scripts.obsp (case included): the game's Name hash (gearlist::NameHash) of each one is in the file's string
// tables, which is how an equipped item's visual (its description's Visual, desc+0x10) is matched to a look.
//
// Labels: the pre-order / DLC sets by the names in their localization keys ($Items.Armor.PreOrder.<Name>.Body ...),
// the generic families (randomly named loot) by family and variant. "Darksiders" is a shoulder piece only.

#include <array>
#include <cstdint>
#include <string_view>

#include "gearlist.h"

namespace appearancelist {

// Death's armor slots, in the order of the inventory screen.
enum Slot { kShoulders, kChest, kGloves, kBoots, kSlotCount };

struct SlotInfo {
    const wchar_t* key;        // [Appearance] key in DS2Fix.ini
    const char* label;         // menu label
    std::string_view container;  // the item description's Container (desc+0x1D8, a Name)
};
inline constexpr SlotInfo kSlots[kSlotCount] = {
    {L"Shoulders", "Shoulders", "Shoulder"},
    {L"Chest", "Chest", "BodyArmor"},
    {L"Gloves", "Gloves", "Gauntlet"},
    {L"Boots", "Boots", "Boot"},
};

struct Look {
    const wchar_t* label;                // menu / ini text
    const char* visual[kSlotCount];      // Visual name per slot, nullptr = the family has no piece for that slot
};

inline constexpr const wchar_t* kDefault = L"Default";  // the equipped item's own look

inline constexpr Look kLooks[] = {
    {L"Abyssal", {"abyssala01_shoulder", "abyssala01_body", "abyssala01_gloves", "abyssala01_boots"}},
    {L"Angel of Death", {"DLCA01_shoulder", "DLCA01_body", "DLCA01_gloves", "DLCA01_boots"}},
    {L"Ghoul", {"DLCB01_shoulder", "DLCB01_body", "DLCB01_gloves", "DLCB01_boots"}},
    {L"Crow", {"DLCc01_shoulder", "DLCc01_body", "DLCc01_gloves", "DLCc01_boots"}},
    {L"Maker", {"DLCd01_shoulder", "DLCd01_body", "DLCd01_gloves", "DLCd01_boots"}},
    {L"Darksiders", {"ds1a01_shoulder", nullptr, nullptr, nullptr}},
    {L"Slayer A01", {"SlayerA01_shoulder", "SlayerA01_body", "SlayerA01_gloves", "SlayerA01_boots"}},
    {L"Slayer A02", {"SlayerA02_shoulder", "SlayerA02_body", "SlayerA02_gloves", "SlayerA02_boots"}},
    {L"Slayer A03", {"SlayerA03_shoulder", "SlayerA03_body", "SlayerA03_gloves", "SlayerA03_boots"}},
    {L"Slayer B01", {"SlayerB01_shoulder", "SlayerB01_body", "SlayerB01_gloves", "SlayerB01_boots"}},
    {L"Slayer B02", {"SlayerB02_shoulder", "SlayerB02_body", "SlayerB02_gloves", "SlayerB02_boots"}},
    {L"Slayer B03", {"SlayerB03_shoulder", "SlayerB03_body", "SlayerB03_gloves", "SlayerB03_boots"}},
    {L"Slayer C01", {"SlayerC01_shoulder", "SlayerC01_body", "SlayerC01_gloves", "SlayerC01_boots"}},
    {L"Slayer C02", {"SlayerC02_shoulder", "SlayerC02_body", "SlayerC02_gloves", "SlayerC02_boots"}},
    {L"Slayer C03", {"SlayerC03_shoulder", "SlayerC03_body", "SlayerC03_gloves", "SlayerC03_boots"}},
    {L"Slayer D01", {"SlayerD01_shoulder", "SlayerD01_body", "SlayerD01_gloves", "SlayerD01_boots"}},
    {L"Slayer D02", {"SlayerD02_shoulder", "SlayerD02_body", "SlayerD02_gloves", "SlayerD02_boots"}},
    {L"Slayer D03", {"SlayerD03_shoulder", "SlayerD03_body", "SlayerD03_gloves", "SlayerD03_boots"}},
    {L"Necromancer A01", {"NecroA01_shoulder", "NecroA01_body", "NecroA01_gloves", "NecroA01_boots"}},
    {L"Necromancer A02", {"NecroA02_shoulder", "NecroA02_body", "NecroA02_gloves", "NecroA02_boots"}},
    {L"Necromancer A03", {"NecroA03_shoulder", "NecroA03_body", "NecroA03_gloves", "NecroA03_boots"}},
    {L"Necromancer B01", {"NecroB01_shoulder", "NecroB01_body", "NecroB01_gloves", "NecroB01_boots"}},
    {L"Necromancer B02", {"NecroB02_shoulder", "NecroB02_body", "NecroB02_gloves", "NecroB02_boots"}},
    {L"Necromancer B03", {"NecroB03_shoulder", "NecroB03_body", "NecroB03_gloves", "NecroB03_boots"}},
    {L"Necromancer C01", {"NecroC01_shoulder", "NecroC01_body", "NecroC01_gloves", "NecroC01_boots"}},
    {L"Necromancer C02", {"NecroC02_shoulder", "NecroC02_body", "NecroC02_gloves", "NecroC02_boots"}},
    {L"Necromancer C03", {"NecroC03_shoulder", "NecroC03_body", "NecroC03_gloves", "NecroC03_boots"}},
    {L"Necromancer D01", {"NecroD01_shoulder", "NecroD01_body", "NecroD01_gloves", "NecroD01_boots"}},
    {L"Necromancer D02", {"NecroD02_shoulder", "NecroD02_body", "NecroD02_gloves", "NecroD02_boots"}},
    {L"Necromancer D03", {"NecroD03_shoulder", "NecroD03_body", "NecroD03_gloves", "NecroD03_boots"}},
    {L"Wanderer A01", {"WandererA01_shoulder", "wandererA01_Body", "WandererA01_gloves", "WandererA01_boots"}},
    {L"Wanderer A02", {"WandererA02_shoulder", "wandererA02_Body", "WandererA02_gloves", "WandererA02_boots"}},
    {L"Wanderer A03", {"WandererA03_shoulder", "wandererA03_Body", "WandererA03_gloves", "WandererA03_boots"}},
    {L"Wanderer B01", {"WandererB01_shoulder", "WandererB01_Body", "WandererB01_gloves", "WandererB01_boots"}},
    {L"Wanderer B02", {"WandererB02_shoulder", "WandererB02_Body", "WandererB02_gloves", "WandererB02_boots"}},
    {L"Wanderer B03", {"WandererB03_shoulder", "WandererB03_Body", "WandererB03_gloves", "WandererB03_boots"}},
    {L"Wanderer C01", {"WandererC01_shoulder", "WandererC01_Body", "WandererC01_gloves", "WandererC01_boots"}},
    {L"Wanderer C02", {"WandererC02_shoulder", "WandererC02_Body", "WandererC02_gloves", "WandererC02_boots"}},
    {L"Wanderer C03", {"WandererC03_shoulder", "WandererC03_Body", "WandererC03_gloves", "WandererC03_boots"}},
    {L"Wanderer D01", {"WandererD01_shoulder", "WandererD01_Body", "WandererD01_gloves", "WandererD01_boots"}},
    {L"Wanderer D02", {"WandererD02_shoulder", "WandererD02_Body", "WandererD02_gloves", "WandererD02_boots"}},
    {L"Wanderer D03", {"WandererD03_shoulder", "WandererD03_Body", "WandererD03_gloves", "WandererD03_boots"}},
    {L"DLC E01", {"DLCE01_shoulder", "DLCE01_Body", "DLCE01_Gloves", "DLCE01_Boots"}},
    {L"DLC E02", {"DLCE02_shoulder", "DLCE02_Body", "DLCE02_Gloves", "DLCE02_Boots"}},
    {L"DLC E03", {"DLCE03_shoulder", "DLCE03_Body", "DLCE03_Gloves", "DLCE03_Boots"}},
    {L"DLC F01", {"DLCF01_shoulder", "DLCF01_Body", "DLCF01_Gloves", "DLCF01_Boots"}},
    {L"DLC F02", {"DLCF02_shoulder", "DLCF02_Body", "DLCF02_Gloves", "DLCF02_Boots"}},
    {L"DLC F03", {"DLCF03_shoulder", "DLCF03_Body", "DLCF03_Gloves", "DLCF03_Boots"}},
    {L"DLC G01", {"DLCG01_shoulder", "DLCG01_Body", "DLCG01_Gloves", "DLCG01_Boots"}},
    {L"DLC G02", {"DLCG02_shoulder", "DLCG02_Body", "DLCG02_Gloves", "DLCG02_Boots"}},
    {L"DLC G03", {"DLCG03_shoulder", "DLCG03_Body", "DLCG03_Gloves", "DLCG03_Boots"}},
};
inline constexpr int kLookCount = static_cast<int>(sizeof(kLooks) / sizeof(kLooks[0]));

// Slot of an item description's Container name hash, -1 if it isn't an armor slot.
constexpr int SlotOfContainer(uint64_t containerHash) {
    for (int s = 0; s < kSlotCount; ++s)
        if (gearlist::NameHash(kSlots[s].container) == containerHash) return s;
    return -1;
}

// Look index (into kLooks) by label, case-insensitive; -1 for "Default" or an unknown label.
inline int LookByLabel(std::wstring_view label) {
    auto lower = [](wchar_t c) { return c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c; };
    for (int i = 0; i < kLookCount; ++i) {
        std::wstring_view l = kLooks[i].label;
        if (l.size() != label.size()) continue;
        bool same = true;
        for (size_t k = 0; k < l.size() && same; ++k) same = lower(l[k]) == lower(label[k]);
        if (same) return i;
    }
    return -1;
}

// Look index whose piece for `slot` has this Visual name hash, -1 if none.
constexpr int LookByVisual(int slot, uint64_t visualHash) {
    if (slot < 0 || slot >= kSlotCount) return -1;
    for (int i = 0; i < kLookCount; ++i)
        if (kLooks[i].visual[slot] && gearlist::NameHash(kLooks[i].visual[slot]) == visualHash) return i;
    return -1;
}
}  // namespace appearancelist
