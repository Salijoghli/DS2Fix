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
//
// Weapons: one look per weapon mesh (weapons/weapon_<class>_<variant>: WeaponDesc, Container PrimaryWeapon /
// SecondaryWeapon), labelled "<class> <variant>" (D = DLC, N = the Noss variants) or by the legendary's package name,
// with the weapon class (from the package name) as `family`: a weapon only takes looks of its own class (scythes for
// the primary slot; hammer, axe, mace, glaive, bracers, claws, gauntlets or tonfas for the secondary), so the moves,
// the stowing and the attachment points fit. Packages sharing a mesh are listed once (the first one), test packages
// are left out.

#include <array>
#include <cstdint>
#include <string_view>

#include "gearlist.h"

namespace appearancelist {

// Death's armor slots in the order of the inventory screen, then the two weapon slots.
enum Slot { kShoulders, kChest, kGloves, kBoots, kPrimary, kSecondary, kSlotCount };
inline constexpr int kArmorSlots = 4;
constexpr bool IsWeaponSlot(int slot) { return slot == kPrimary || slot == kSecondary; }

// Weapon class of a look (kAnyFamily for armor: any piece of the slot fits).
enum Family { kAnyFamily, kScythes, kAxe, kHammer, kMace, kGlaive, kBracers, kClaws, kGauntlet, kTonfa, kFamilyCount };
inline constexpr const char* kFamilyNames[kFamilyCount] = {"armor", "scythes", "axe", "hammer", "mace", "glaive",
                                                           "bracers", "claws", "gauntlets", "tonfa"};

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
    {L"Primary", "Primary weapon", "PrimaryWeapon"},
    {L"Secondary", "Secondary weapon", "SecondaryWeapon"},
};

struct Look {
    const wchar_t* label;                // menu / ini text
    const char* visual[kSlotCount];      // Visual name per slot, nullptr = the family has no piece for that slot
    Family family = kAnyFamily;          // weapons: their class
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
    {L"Scythes A01", {nullptr, nullptr, nullptr, nullptr, "doublescythea01", nullptr}, kScythes},
    {L"Scythes B01", {nullptr, nullptr, nullptr, nullptr, "doublescytheb01", nullptr}, kScythes},
    {L"Scythes C01", {nullptr, nullptr, nullptr, nullptr, "doublescythec01", nullptr}, kScythes},
    {L"Scythes D01", {nullptr, nullptr, nullptr, nullptr, "doublescythed01", nullptr}, kScythes},
    {L"Scythes DA01", {nullptr, nullptr, nullptr, nullptr, "dlc_doublescythea01", nullptr}, kScythes},
    {L"Scythes DB01", {nullptr, nullptr, nullptr, nullptr, "dlc_doublescytheb01", nullptr}, kScythes},
    {L"Scythes DC01", {nullptr, nullptr, nullptr, nullptr, "dlc_doublescythec01", nullptr}, kScythes},
    {L"Scythes DD01", {nullptr, nullptr, nullptr, nullptr, "dlc_doublescythed01", nullptr}, kScythes},
    {L"Scythes DE01", {nullptr, nullptr, nullptr, nullptr, "DLC_DoubleScytheE01", nullptr}, kScythes},
    {L"Scythes DF01", {nullptr, nullptr, nullptr, nullptr, "DLC_DoubleScytheF01", nullptr}, kScythes},
    {L"Scythes E01", {nullptr, nullptr, nullptr, nullptr, "doublescythee01", nullptr}, kScythes},
    {L"Scythes F01", {nullptr, nullptr, nullptr, nullptr, "doublescythef01", nullptr}, kScythes},
    {L"Scythes G01", {nullptr, nullptr, nullptr, nullptr, "doublescytheg01", nullptr}, kScythes},
    {L"Scythes H01", {nullptr, nullptr, nullptr, nullptr, "doublescytheh01", nullptr}, kScythes},
    {L"Scythes I01", {nullptr, nullptr, nullptr, nullptr, "doublescythei01", nullptr}, kScythes},
    {L"Scythes J01", {nullptr, nullptr, nullptr, nullptr, "doublescythej01", nullptr}, kScythes},
    {L"Scythes K01", {nullptr, nullptr, nullptr, nullptr, "doublescythek01", nullptr}, kScythes},
    {L"Scythes L01", {nullptr, nullptr, nullptr, nullptr, "doublescythel01", nullptr}, kScythes},
    {L"Scythes M01", {nullptr, nullptr, nullptr, nullptr, "doublescythem01", nullptr}, kScythes},
    {L"Scythes N01", {nullptr, nullptr, nullptr, nullptr, "doublescythen01", nullptr}, kScythes},
    {L"Scythes O01", {nullptr, nullptr, nullptr, nullptr, "doublescytheo01", nullptr}, kScythes},
    {L"Scythes Q01", {nullptr, nullptr, nullptr, nullptr, "doublescytheq01", nullptr}, kScythes},
    {L"Scythes R01", {nullptr, nullptr, nullptr, nullptr, "doublescyther01", nullptr}, kScythes},
    {L"Scythes S01", {nullptr, nullptr, nullptr, nullptr, "doublescythes01", nullptr}, kScythes},
    {L"Scythes X01", {nullptr, nullptr, nullptr, nullptr, "doublescythex01", nullptr}, kScythes},
    {L"Barbed Defilers", {nullptr, nullptr, nullptr, nullptr, "doublescythew01", nullptr}, kScythes},
    {L"Bheithir Talons", {nullptr, nullptr, nullptr, nullptr, "noss_doublescythea01", nullptr}, kScythes},
    {L"Black Demise", {nullptr, nullptr, nullptr, nullptr, "doublescythev01", nullptr}, kScythes},
    {L"Chaos Fang", {nullptr, nullptr, nullptr, nullptr, "ds1_doublescythea01", nullptr}, kScythes},
    {L"Demon Storm", {nullptr, nullptr, nullptr, nullptr, "DLC_DoubleScytheG01", nullptr}, kScythes},
    {L"Demonflame", {nullptr, nullptr, nullptr, nullptr, "doublescytheu01", nullptr}, kScythes},
    {L"Gnomad", {nullptr, nullptr, nullptr, nullptr, "gnome_doublescythea01", nullptr}, kScythes},
    {L"Goldbringer", {nullptr, nullptr, nullptr, nullptr, "doublescythep01", nullptr}, kScythes},
    {L"Lifebane", {nullptr, nullptr, nullptr, nullptr, "doublescythet01", nullptr}, kScythes},
    {L"Static Blades", {nullptr, nullptr, nullptr, nullptr, "doublescythey01", nullptr}, kScythes},
    {L"Axe A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axea01"}, kAxe},
    {L"Axe B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axeb01"}, kAxe},
    {L"Axe C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axec01"}, kAxe},
    {L"Axe D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axed01"}, kAxe},
    {L"Axe DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_AxeA01"}, kAxe},
    {L"Axe DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_AxeB01"}, kAxe},
    {L"Axe DC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_AxeC01"}, kAxe},
    {L"Axe DP01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axep01"}, kAxe},
    {L"Axe E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axee01"}, kAxe},
    {L"Axe F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axef01"}, kAxe},
    {L"Axe G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axeg01"}, kAxe},
    {L"Axe H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axeh01"}, kAxe},
    {L"Axe I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axei01"}, kAxe},
    {L"Axe J01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axej01"}, kAxe},
    {L"Axe K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axek01"}, kAxe},
    {L"Axe L01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axel01"}, kAxe},
    {L"Axe M01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axem01"}, kAxe},
    {L"Axe N01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axen01"}, kAxe},
    {L"Axe O01", {nullptr, nullptr, nullptr, nullptr, nullptr, "axeo01"}, kAxe},
    {L"Absolution", {nullptr, nullptr, nullptr, nullptr, nullptr, "noss_axea01"}, kAxe},
    {L"Skeletal Axe", {nullptr, nullptr, nullptr, nullptr, nullptr, "axed02"}, kAxe},
    {L"Hammer A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammera01"}, kHammer},
    {L"Hammer B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerb01"}, kHammer},
    {L"Hammer C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerc01"}, kHammer},
    {L"Hammer D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerd01"}, kHammer},
    {L"Hammer DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_HammerB01"}, kHammer},
    {L"Hammer DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_HammerA01"}, kHammer},
    {L"Hammer DC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_HammerC01"}, kHammer},
    {L"Hammer DP01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerq01"}, kHammer},
    {L"Hammer DQ01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerp01"}, kHammer},
    {L"Hammer E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammere01"}, kHammer},
    {L"Hammer F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerf01"}, kHammer},
    {L"Hammer G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerg01"}, kHammer},
    {L"Hammer H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerh01"}, kHammer},
    {L"Hammer I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammeri01"}, kHammer},
    {L"Hammer J01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerj01"}, kHammer},
    {L"Hammer K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerk01"}, kHammer},
    {L"Hammer L01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerl01"}, kHammer},
    {L"Hammer M01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammerm01"}, kHammer},
    {L"Hammer N01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammern01"}, kHammer},
    {L"Hammer NB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "Noss_HammerB01"}, kHammer},
    {L"Hammer NC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "Noss_HammerC01"}, kHammer},
    {L"Hammer O01", {nullptr, nullptr, nullptr, nullptr, nullptr, "hammero01"}, kHammer},
    {L"Aftermath", {nullptr, nullptr, nullptr, nullptr, nullptr, "noss_hammera01"}, kHammer},
    {L"Gorewood Maul", {nullptr, nullptr, nullptr, nullptr, nullptr, "noss_maceb01"}, kHammer},
    {L"Mace A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macea01"}, kMace},
    {L"Mace B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "maceb01"}, kMace},
    {L"Mace C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macec01"}, kMace},
    {L"Mace D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "maced01"}, kMace},
    {L"Mace DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_MaceA01"}, kMace},
    {L"Mace DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_MaceB01"}, kMace},
    {L"Mace DC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_MaceC01"}, kMace},
    {L"Mace DP01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macep01"}, kMace},
    {L"Mace E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macee01"}, kMace},
    {L"Mace F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macef01"}, kMace},
    {L"Mace G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "maceg01"}, kMace},
    {L"Mace H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "maceh01"}, kMace},
    {L"Mace I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macei01"}, kMace},
    {L"Mace J01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macej01"}, kMace},
    {L"Mace K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macek01"}, kMace},
    {L"Mace L01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macel01"}, kMace},
    {L"Mace M01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macem01"}, kMace},
    {L"Mace N01", {nullptr, nullptr, nullptr, nullptr, nullptr, "macen01"}, kMace},
    {L"Mace O01", {nullptr, nullptr, nullptr, nullptr, nullptr, "maceo01"}, kMace},
    {L"King's Scepter", {nullptr, nullptr, nullptr, nullptr, nullptr, "noss_macea01"}, kMace},
    {L"Glaive A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearma01"}, kGlaive},
    {L"Glaive B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmb01"}, kGlaive},
    {L"Glaive C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmc01"}, kGlaive},
    {L"Glaive D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmd01"}, kGlaive},
    {L"Glaive DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_PoleArmA01"}, kGlaive},
    {L"Glaive DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_PoleArmB01"}, kGlaive},
    {L"Glaive DC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_PoleArmC01"}, kGlaive},
    {L"Glaive E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearme01"}, kGlaive},
    {L"Glaive F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmf01"}, kGlaive},
    {L"Glaive G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmg01"}, kGlaive},
    {L"Glaive H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmh01"}, kGlaive},
    {L"Glaive I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmi01"}, kGlaive},
    {L"Glaive K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmk01"}, kGlaive},
    {L"Glaive L01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearml01"}, kGlaive},
    {L"Glaive M01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmm01"}, kGlaive},
    {L"Glaive N01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmn01"}, kGlaive},
    {L"Glaive O01", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmo01"}, kGlaive},
    {L"Belial", {nullptr, nullptr, nullptr, nullptr, nullptr, "Noss_PoleArmA01"}, kGlaive},
    {L"Sunder", {nullptr, nullptr, nullptr, nullptr, nullptr, "polearmj01"}, kGlaive},
    {L"Bracers A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklera01"}, kBracers},
    {L"Bracers B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerb01"}, kBracers},
    {L"Bracers C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerc01"}, kBracers},
    {L"Bracers D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerd01"}, kBracers},
    {L"Bracers DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_BucklerA01"}, kBracers},
    {L"Bracers DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_BucklerB01"}, kBracers},
    {L"Bracers DC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_BucklerC01"}, kBracers},
    {L"Bracers E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklere01"}, kBracers},
    {L"Bracers F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerf01"}, kBracers},
    {L"Bracers G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerg01"}, kBracers},
    {L"Bracers H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerh01"}, kBracers},
    {L"Bracers I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "buckleri01"}, kBracers},
    {L"Bracers J01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerj01"}, kBracers},
    {L"Bracers K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerk01"}, kBracers},
    {L"Bracers L01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerl01"}, kBracers},
    {L"Bracers M01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklerm01"}, kBracers},
    {L"Bracers N01", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklern01"}, kBracers},
    {L"Dark Avenger", {nullptr, nullptr, nullptr, nullptr, nullptr, "bucklero01"}, kBracers},
    {L"Claws A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsa01"}, kClaws},
    {L"Claws B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsb01"}, kClaws},
    {L"Claws C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsc01"}, kClaws},
    {L"Claws D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsd01"}, kClaws},
    {L"Claws DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_ClawsA01"}, kClaws},
    {L"Claws DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_ClawsB01"}, kClaws},
    {L"Claws DC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_ClawsC01"}, kClaws},
    {L"Claws E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawse01"}, kClaws},
    {L"Claws F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsf01"}, kClaws},
    {L"Claws G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsg01"}, kClaws},
    {L"Claws H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsh01"}, kClaws},
    {L"Claws I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsi01"}, kClaws},
    {L"Claws J01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsj01"}, kClaws},
    {L"Claws K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsk01"}, kClaws},
    {L"Claws L01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsl01"}, kClaws},
    {L"Claws M01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsm01"}, kClaws},
    {L"Claws O01", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawso01"}, kClaws},
    {L"Achidnas Fangs", {nullptr, nullptr, nullptr, nullptr, nullptr, "noss_clawsa01"}, kClaws},
    {L"Dark Talons", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsm02"}, kClaws},
    {L"Exec Hooks", {nullptr, nullptr, nullptr, nullptr, nullptr, "clawsn01"}, kClaws},
    {L"Gauntlet A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsa01"}, kGauntlet},
    {L"Gauntlet B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsb01"}, kGauntlet},
    {L"Gauntlet C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsc01"}, kGauntlet},
    {L"Gauntlet D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsd01"}, kGauntlet},
    {L"Gauntlet DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_GauntletsA01"}, kGauntlet},
    {L"Gauntlet DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_GauntletsB01"}, kGauntlet},
    {L"Gauntlet DC01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_GauntletsC01"}, kGauntlet},
    {L"Gauntlet E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletse01"}, kGauntlet},
    {L"Gauntlet F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsf01"}, kGauntlet},
    {L"Gauntlet G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsg01"}, kGauntlet},
    {L"Gauntlet H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsh01"}, kGauntlet},
    {L"Gauntlet I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsi01"}, kGauntlet},
    {L"Gauntlet J01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsj01"}, kGauntlet},
    {L"Gauntlet K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsk01"}, kGauntlet},
    {L"Gauntlet L01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsl01"}, kGauntlet},
    {L"Gauntlet N01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsn01"}, kGauntlet},
    {L"Gauntlet O01", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletso01"}, kGauntlet},
    {L"Fists of Saron", {nullptr, nullptr, nullptr, nullptr, nullptr, "gauntletsm01"}, kGauntlet},
    {L"Tonfa A01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfaa01"}, kTonfa},
    {L"Tonfa B01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfab01"}, kTonfa},
    {L"Tonfa C01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfac01"}, kTonfa},
    {L"Tonfa D01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfad01"}, kTonfa},
    {L"Tonfa DA01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_TonfaA01"}, kTonfa},
    {L"Tonfa DB01", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_TonfaB01"}, kTonfa},
    {L"Tonfa E01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfae01"}, kTonfa},
    {L"Tonfa F01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfaf01"}, kTonfa},
    {L"Tonfa G01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfag01"}, kTonfa},
    {L"Tonfa H01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfah01"}, kTonfa},
    {L"Tonfa I01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfai01"}, kTonfa},
    {L"Tonfa J01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfaj01"}, kTonfa},
    {L"Tonfa K01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfak01"}, kTonfa},
    {L"Tonfa M01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfam01"}, kTonfa},
    {L"Tonfa N01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfan01"}, kTonfa},
    {L"Tonfa O01", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfao01"}, kTonfa},
    {L"Ice Reaver", {nullptr, nullptr, nullptr, nullptr, nullptr, "DLC_TonfaC01"}, kTonfa},
    {L"Ice Dragon", {nullptr, nullptr, nullptr, nullptr, nullptr, "Noss_TonfaA01"}, kTonfa},
    {L"Omega Blades", {nullptr, nullptr, nullptr, nullptr, nullptr, "tonfal01"}, kTonfa},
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

// Whether look `look` can be shown in `slot` on a piece whose own look is `ownLook`: the look has a piece for the slot
// and, for weapons, is of the same class as the piece (an unknown own look takes no weapon look).
constexpr bool Fits(int look, int slot, int ownLook) {
    if (look < 0 || look >= kLookCount || slot < 0 || slot >= kSlotCount || !kLooks[look].visual[slot]) return false;
    if (kLooks[look].family == kAnyFamily) return true;
    return ownLook >= 0 && ownLook < kLookCount && kLooks[ownLook].family == kLooks[look].family;
}

// Look index whose piece for `slot` has this Visual name hash, -1 if none.
constexpr int LookByVisual(int slot, uint64_t visualHash) {
    if (slot < 0 || slot >= kSlotCount) return -1;
    for (int i = 0; i < kLookCount; ++i)
        if (kLooks[i].visual[slot] && gearlist::NameHash(kLooks[i].visual[slot]) == visualHash) return i;
    return -1;
}
}  // namespace appearancelist
