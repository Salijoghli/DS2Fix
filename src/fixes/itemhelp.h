#pragma once
#include <string>

namespace fixes::itemhelp {
// Item info panels: explains an item's special ability, and says when an item keeps scaling with Death's level, at the
// end of its description (More Info) and under its property rows (inventory, merchants and the other item screens);
// drops the comparison rows for properties only the compared (equipped) item has.
void Install();
// True while the inventory item grid is the active menu window (game thread).
bool InventoryOpen();
// True while the possessed weapon upgrade's sacrifice list is shown (More Info closed); the wheel may scroll it.
bool FeedListOpen();
// The game's Name -> C string (0x1400C1BFC), nullptr before Install found it. Other modules use this instead of
// resolving kItemListEntry again: the hook installed here changes the bytes that pattern matches.
const char* NameString(const void* name);
// The inventory movie's root once found (nullptr until then / after a window switch), and the item whose details the
// inventory panel last showed (the highlighted item; nullptr outside the inventory). Game thread; the item pointer is
// only valid while the inventory holds it, so check it against the inventory before using it.
void* InventoryRoot();
void* HighlightedItem();
// Changes on every menu window switch (game thread): a movie root found by probing drawn movies must be found again.
int WindowSerial();
// F2 Dev > Testing "Possessed names in red" (session only, on until confirmed): possessed weapons' names in the
// possessed red in every item list (itemhelplogic::PossessedNameColour) instead of the game's cream gold.
bool PossessedRed();
void SetPossessedRed(bool on);
// The inventory's item header back at the game's size (a tagged name may have been made smaller to fit), for the rename
// editor before it measures the header. Game thread, inventory movie root.
void HeaderToGameSize(void* root);

// ---- For the in-game check (itemhelptest.cpp). Game thread. ----
std::string HelpText(const void* item);                        // the help DS2Fix adds for the item ("" none)
bool ScalesWithLevel(const void* item, bool* onLevelUp = nullptr);  // its class keeps it at Death's level
std::string ItemClassName(const void* item);                   // script class ("weapons/weapon_scythe_chaos_fang")
// How often the help text was shown under the rows of a screen other than the inventory, and that screen's window.
int OtherPanelShows(std::string* window = nullptr);
// Exceptions caught in the panel code (inventory, other screens) since the start; for the probe.
int PanelFaults(bool otherScreens);
}
