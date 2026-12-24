#pragma once
// Junk: the inventory's item menu has "Mark as junk" / "Not junk"; while something is marked, "Sell junk" in the bar at the
// bottom sells it all on the spot for 40 % of what a merchant pays, after the game's own Yes / No box. See junk.cpp.
#include <string>
#include <vector>

namespace fixes::junk {
void Install(const std::wstring& gameDir);  // after itemhelp, rename, inventorygrid and cheats
void Reload();                              // [Shop] JunkPercent (0 = off)

// For the item menu (fixes/appearancemenu.cpp, game thread): the rows for `item` (canDrop: the game offers Drop for it), and a
// choice of one of them (true: it was one).
struct PopupRow {
    const char *label, *id;
};
std::vector<PopupRow> PopupRows(void* item, bool canDrop);
bool OnPopupRow(const char* id);
}  // namespace fixes::junk
