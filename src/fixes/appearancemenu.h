#pragma once

namespace fixes::appearancemenu {
// Looks chosen in the inventory: the game's item popup (Accept on an armor piece or weapon) gets "Use this look"
// (another item's look for the equipped item of that slot, applied and saved at once), "Default look" and "All looks";
// and the catalog: the slot categories of the inventory grid show every look as item tiles (icons, Death next to
// them), Accept applies one. See appearancemenu.cpp. After itemhelp and appearance.
void Install();

// The "Appearance..." button (Mod Settings / F2 menu): shows the catalog, closing the menus and opening the character
// menu's inventory first when it isn't in front (any thread; OpenCatalogAction also closes the F2 menu when called from
// it). Available: a game is loaded.
void OpenCatalog();
void OpenCatalogAction();
bool CatalogAvailable();

// ---- For the in-game check (appearancetest.cpp). Game thread. ----
struct CatalogEntry {
    int look = -3;         // appearancelist::kLooks index; -1 Default look, -2 Show my items, -3 not a catalog tile
    bool current = false;  // the look the slot shows now (the "E" mark)
    bool dim = false;      // a look of an item the player doesn't hold
    char icon[96] = {};
    char name[64] = {};
};
bool CatalogOn();
// The grid shows the catalog of `slot` (the inventory is in front).
bool CatalogShown(int& slot);
// The grid's entries (up to max); `catalog`: they are catalog tiles. -1 if the grid isn't readable.
int ReadCatalog(CatalogEntry* out, int max, bool& catalog);
// Of the first `tiles` grid tiles, how many are shown (`checked`) and how many of those show a loaded icon.
int IconsLoaded(int tiles, int& checked);
// Shows the slot's category (the movie's ShowItemInventory), as clicking its tab does.
bool ShowSlot(int slot);
// The inventory's category tabs in the movie's order (its m_CategoryListDataProvider): each entry's itemType ("overview",
// "Gauntlet", ...; "" when an entry has none). Up to max; -1 if the list isn't readable (inventory not in front).
int ReadCategories(char (*out)[32], int max);
// The item type of the movie's last category request (parent.updateInventoryItems; "" before one): the category the
// grid shows.
const char* LastCategoryRequest();
// Shows the category with this item type (the movie's ShowItemInventory, which selects the tab by itemType).
bool ShowCategory(const char* type);
// Highlights grid entry `index` and presses Accept on it (the movie's showSelectedInventoryPopup).
bool PickEntry(int index);
// Catalog tiles picked so far.
int CatalogPicks();
}  // namespace fixes::appearancemenu
