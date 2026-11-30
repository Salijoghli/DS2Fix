#pragma once
// Probe for the inventory size (fixes::inventory: 3 more rows of 7 per gear category) and its grid (itemhelp: scroll
// indicator and wheel); one section of a combined test session. Inactive unless the flag file DS2Fix_invtest is in
// the game folder at launch: then it deletes the flag file and logs "InvTest:" lines.
//   1. Gameplay (once Death has been in gameplay for 2 s, one frame): every container of Death's inventory with the
//      game's NumSlots, item count and the slots DS2Fix allows; then, in the gear category with the most items,
//      fresh copies of its last item go in through Inventory::addItem until it is 2 past the game's NumSlots and
//      come out again with Container::removeItem in the same frame (no autosave can catch them).
//   2. Inventory (waits up to 180 s for the inventory to be opened; the game is paused there): reads the movie's
//      category tabs (their itemType), shows the fullest gear category by that name (ShowItemInventory) and checks
//      the movie asked the game for that category; adds copies of a listed item (the equipped one if listed: the
//      list builder leaves out every item of the category's base class, e.g. the armor categories' hidden base
//      item, so copies of that one would never show) until its list has 2 entries past one screen (3 x 7),
//      refreshes the list and checks it grew by the copies, its last entry is the last copy (container index past
//      the game's NumSlots), the scroll indicator is shown, selecting the last entry scrolls to the last row with
//      that entry (past slot 21) on a tile of it and brings up its item details rows (compare), the indicator
//      follows, and one wheel step (the TileList's scrollWheel, what DS2Fix's wheel calls) scrolls one row; then
//      equips that last copy through the item popup's Equip action, checks it is equipped, equips the previous item
//      again the same way, removes the copies, refreshes, and checks the list and item count are back and the
//      indicator is hidden again. If the inventory closes during it, the copies are removed at once (an equipped
//      copy is never taken out; it would stay in the inventory and the log says so).
//   3. "InvTest: RESULT PASS|FAIL|SKIP gameplay: ...; UI PASS|FAIL|SKIP: ...". The UI part is SKIP (and doesn't
//      fail the result) when the inventory isn't opened in time.
// Nothing is ever saved. Flag file content: "logonly" (only the container list), "openkey=<hex VK>" (presses that
// key once after part 1 to open the menu, e.g. the session's inventory key). Needs a loaded save with an item in a
// gear category and room for 2 entries past one screen in the fullest one.
#include <string>

namespace invtest {
// After fixes::inventory and itemhelp. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace invtest
