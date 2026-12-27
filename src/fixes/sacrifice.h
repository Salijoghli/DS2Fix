#pragma once
// Possessed weapon sacrifice: a small chance that a sacrificed weapon's special ability carries over to the possessed
// weapon (always on, sacrificelogic::kChance), with a note in the sacrifice panel. See sacrifice.cpp.
#include <string>
#include <vector>

namespace fixes::sacrifice {
void Install();
// From itemhelp's item details builder hook (game thread): rows were just built for `item`. Only used while the
// possessed helper's getFeedItemDetails runs, i.e. for the highlighted sacrifice candidate.
void OnItemDetails(const void* item);
// True while the possessed helper's getFeedItemDetails builds a sacrifice candidate's rows (game thread): itemhelp
// leaves the inventory panel's explanation alone then (it is the possessed weapon's panel).
bool InFeedDetails();
// From itemhelp's item details builder hook, before the rows are built (game thread): on a possessed weapon, its
// special ability modifiers are moved after its stats (level-ups append stats after a carried-over ability), so the
// panel lists them last as on the game's legendaries. Also puts older saves in order.
void BeforeItemDetails(const void* item);

// ---- For the in-game check. Game thread only. ----
struct Ability {
    void* modifier = nullptr;  // the item's ItemModifier (borrowed)
    std::string key;           // $Item.Attributes.Legendary.<Name>
    bool transferable = false; // the modifier carries the effect itself and can be copied
    const char* why = "";      // why not: "nothing to copy", "scripted modifier class"
    bool script = false;       // a script ability (sacrificescript runs its source class)
};
bool Ready();                                   // every game function was found
bool IsPossessed(void* item);                   // has a PossessedItemComponent
bool CanFeed(void* item);                       // the game's canFeed, through DS2Fix's hook (sacrifice list filter)
bool GameCanFeed(void* item);                   // the game's canFeed without DS2Fix's change
std::vector<Ability> Abilities(void* item);     // its special abilities, in modifier order
int ModifierCount(void* item);                  // item+0x340 (-1 if unreadable)
int RowCount(void* item);  // attribute rows its item panel shows (stats and special abilities; -1 unreadable)
int AbilitiesLast(void* item);  // BeforeItemDetails' reorder on any item: abilities moved (0 = in order, -1 = unreadable)
std::string ClassName(const void* object);      // script class name, e.g. "weapons/weapon_tonfa_lich_spines"
std::string AbilityLabel(const std::string& key);  // the game's translation of the key ("Lich Lightning")
std::string NoteFor(void* possessed, void* candidate);  // the sacrifice panel line for this pair ("" = none)
// The text of the game's sacrifice question when `candidate` is a legendary (a special ability, not possessed), ""
// when DS2Fix leaves the question to the game (sacrificelogic::WarnBeforeSacrifice / WarnText).
std::string WarnFor(void* possessed, void* candidate);
bool WarnLegendary();  // the game's sacrifice question also before a legendary: always on; dev sw=sacwarn=0 (session only)
void SetWarnLegendary(bool on);
// The sacrifice decision and copy, exactly as a sacrifice runs them, with the roll forced to win. Returns the copied
// modifier now attached to `possessed`, or nullptr (verdict logged).
// `ignoreLimit`: test only, the 4 attribute rows limit is not applied.
void* SacrificeAbility(void* possessed, const Ability& ability, bool forceWin, bool ignoreLimit = false);
// Test only: takes a copy made by SacrificeAbility off the weapon again (detach, remove, release).
bool RemoveCopiedAbility(void* possessed, void* copy);
void* CopyOwner(void* copy);  // the copy's owner item (modifier+0x370)
int AttributeCount(void* modifier);
int EffectCount(void* modifier);

// ---- Possessed level through drop and pickup. Game thread only. ----
bool PickupHooked();  // the onPickup fix is installed
// The possessed component's level, cap and XP (false: not a possessed weapon).
bool PossessedLevel(void* item, int& level, int& cap, int& xp);
bool SetPossessedLevel(void* item, int level, int cap);  // test only
// Runs the game's EquippableItem::onPickup on `item`: through DS2Fix's fix, or the unpatched original (`vanilla`).
bool SimulatePickup(void* item, bool vanilla);
// Test only (dev possess= / itemdump=): the game's own possessItem on `item`, and what the item is made of.
int PossessItem(void* item);  // 1 done, 0 the game refused, -1 not found / fault
std::string Describe(void* item);
// All stats of an item as text, with the numbers its panel shows (or without them, for one that grows with Death's level): the same text =
// the same stats. Game thread.
std::string Stats(void* item, bool numbers);
}  // namespace fixes::sacrifice
