#pragma once
// Accessibility > Text: [MenuText] Size (bigger menu text where it can grow without breaking a layout) and the item
// name tags of [ItemPanel] (the rarity word, "level too high"). The values are read here; itemhelp (item names, More
// Info, DS2Fix's panel text) and the Mod Settings page (tooltips) use them; this module zooms the game's list dialog
// (the pause menu).
namespace fixes::menutext {
void Install();
void Reload();  // re-read the settings (menu)
double TextScale();   // [MenuText] Size / 100: 1.0 (the game's) .. 1.5
bool RarityName();    // [ItemPanel] RarityName
bool LevelMarker();   // [ItemPanel] LevelMarker
// The item name tags are not checked in game yet: while false RarityName / LevelMarker are always off ([ItemPanel] in
// DS2Fix.ini is ignored) and their Mod Settings rows are greyed out. Set to true once checked in game.
constexpr bool kItemTagsAvailable = false;
inline bool ItemTagsAvailable() { return kItemTagsAvailable; }
// Counts up whenever Reload changed something: screens that applied the size re-apply it.
int Serial();
}  // namespace fixes::menutext
