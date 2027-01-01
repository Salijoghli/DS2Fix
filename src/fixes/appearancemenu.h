#pragma once
#include <cstddef>

namespace fixes::appearancemenu {
// Looks chosen in the inventory: the game's item popup (Accept on an armor piece or weapon) gets "Use this look"
// (another item's look for the equipped item of that slot, applied and saved at once), "Default look" and "All looks";
// and the catalog: the slot categories of the inventory grid show every look as item tiles (icons, Death next to
// them), Accept applies one. See appearancemenu.cpp. After itemhelp and appearance.
void Install();

// The "Appearance..." button (Mod Settings / F2 menu): shows the catalog, closing the menus and opening the game
// menu's Inventory page first when it isn't in front (any thread; OpenCatalogAction also closes the F2 menu when called from
// it). Available: a game is loaded.
void OpenCatalog();
void OpenCatalogAction();
bool CatalogAvailable();
// Direct closing (menu/menuclose.h): always on; off (Esc presses, the pause menu shows for a moment) only for the
// probe camedtest, which compares both ways. Any thread.
bool DirectClose();
void SetDirectClose(bool on);

// ---- For the in-game check. Game thread. ----
struct CatalogEntry {
    int look = -3;         // appearancelist::kLooks index; -1 Default look, -3 not a catalog tile
    bool current = false;  // the look the slot shows now (the "E" mark)
    bool dim = false;      // a look of an item the player doesn't hold
    char icon[96] = {};
    char name[64] = {};
};
bool CatalogOn();
void ShowItems();  // as Back in the catalog: the inventory's own items again
void Refresh();    // the grid is filled again at the next draw (another look was put on)
// What Accept does on the highlighted tile of the looks page, for the text under its name (itemhelp.cpp). False: no such tile.
bool TileText(void* root, char* out, size_t size);
void DeleteSet(int choice);
// The grid shows the catalog of `slot` (the inventory is in front).
bool CatalogShown(int& slot);
// The grid's entries (up to max; not the empty tiles after them); `catalog`: they are catalog tiles. -1 if the grid isn't
// readable.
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
// The grid list's entries in order: each one's containerIndex (its item's index in its container; -1 if it has
// none). Only the item entries: the empty tiles after them (inventorygrid's padding) are not counted. Up to max; -1 if
// the list isn't readable (inventory not in front).
int GridContainerIndices(int* out, int max);
// Runs item popup action `id` ("equip", "unequip", ...) on grid entry `index` the way clicking that popup row does:
// highlights the entry and calls the movie's onSelectionPopupClick({item: {id}, itemIndex: index}), which sends
// parent.doItemAction(container, containerIndex, id) to the game (and the game refreshes the grid).
bool ItemAction(int index, const char* id);
// Catalog tiles picked so far.
int CatalogPicks();
// The inventory page finished opening (its OnPageLoop ran, 1 s ago): category switches now stay.
bool PageSettled();
// The opening under way / the last one: closing the menus (before the menu key), how it closed them.
struct OpenStatus {
    bool busy = false, closing = false, direct = false;
    int escTaps = 0, pageBacks = 0, listBacks = 0;
};
OpenStatus GetOpenStatus();
// The last "Appearance..." got to the Inventory page by itself (key + tab switch, or it was already in front).
bool OpenedInventory();
// The game's tabbed menu (Chronicle / Character menu, any page) is in front: clicks the first tab whose category or
// item is one of `names` (in that order of preference), the way the tab row does (as "Appearance..." switches to
// Inventory). For the probes. `tabs` gets the tab names for the log, `index` the tab found (-1 none). Returns 1
// clicked, 2 that tab is selected already, 0 the tab row was not seen drawn yet (call again on the next frames), -1
// no such tab, -2 the click failed.
int ClickMenuTab(const char* const* names, int count, char* tabs, size_t cap, int* index);
// What the grid draws, read from the movie's view (not from DS2Fix's own bookkeeping).
struct GridView {
    int category = -1;       // slot of the category the movie has selected (-1 another one or unreadable)
    char categoryType[32] = {};
    int listed = -1;         // entries in the list's own dataProvider (what the tiles are drawn from)
    int renderers = 0;       // tile clips in the grid
    int visible = 0;         // tiles shown
    int catalogTiles = 0;    // shown tiles drawing a catalog entry
    int imageMismatch = 0;   // shown tiles whose slot shows another image than their entry's
    char first[64] = {};     // name and image of the first shown tile
    char firstImage[96] = {};
};
bool ReadGridView(GridView& out);
}  // namespace fixes::appearancemenu
