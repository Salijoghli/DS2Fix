#pragma once
// Probe for the inventory size (fixes::inventory: 3 more rows of 7 per gear category) and its grid (inventorygrid: full
// capacity lists, empty tiles, layout; itemhelp: scroll indicator and wheel); one section of a combined test session. Inactive unless the flag file DS2Fix_invtest is in
// the game folder at launch: then it deletes the flag file and logs "InvTest:" lines.
//   Items are only touched with "items=1" in the flag file (default 0: adding copies makes the game show its "new
//   item" popups after the inventory closes, which blocks unattended runs). With items=0 everything that needs no
//   extra item is still checked and the RESULT line says the capacity part was skipped (items=0). With items=1 the
//   copies are marked as already seen (the byte at item+0x302 that the list builder turns into isNew), which
//   removes the "new" markers in the list; whether it also stops the popups is not known.
//   1. Gameplay (once Death has been in gameplay for 2 s, one frame): every container of Death's inventory with the
//      game's NumSlots, item count and the slots DS2Fix allows; then (items=1 only), in the gear category with the
//      most items, fresh copies of its last item go in through Inventory::addItem until it is 2 past the game's
//      NumSlots and come out again with Container::removeItem in the same frame (no autosave can catch them).
//   2. Inventory (waits up to 180 s for the inventory to be opened; the game is paused there): reads the movie's
//      category tabs (their itemType) and shows each of them (ShowItemInventory; not the overview): a gear category's
//      list must hold its full capacity (items + empty tiles = 42, inventorylogic::PaddedLength) with the scroll
//      indicator shown, other categories no empty tiles. In the gear category with the fewest items: 3 wheel notches
//      down (mouse input; the list's scrollWheel if the game isn't the active window) scroll the view to the last row
//      with the selection left on the first item, the indicator's up arrow (scrollUp) scrolls one row back, its thumb
//      at the top (position 0) scrolls to the top. Then the fullest gear category: its list, and the layout
//      (fixes::inventorygrid): the indicator's bar column the gap right of the grid, the panel (m_ItemSelection,
//      m_CategoryList, the header backdrop) moved left by what the indicator adds, the indicator ending where the
//      game's grid ended; logged in movie units and as screen rectangles (client size, Stage scaleMode / align /
//      visibleRect, the indicator, grid, panel, header and Death's picture, i.e. the paper doll quad). Empty tiles:
//      scrolled to the last rows, empty tiles take no clicks and item tiles do; selecting the last (empty) slot ends
//      on the last item with its name in the panel; Accept on an empty tile (its renderer highlighted without the
//      list's events, then the component's showSelectedInventoryPopup) opens no item popup and changes nothing.
//      Then (items=1 only) copies of a listed item (the equipped one if listed: the list builder leaves out every item of the
//      category's base class, e.g. the armor categories' hidden base item, so copies of that one would never show)
//      until 2 item entries are past one screen (3 x 7): the items grew by the copies, the list is still padded, the
//      last item entry is the last copy (container index past the game's NumSlots), selecting it scrolls it onto the
//      last row (past slot 21) and brings up its item details rows (compare), the indicator follows, one wheel step
//      (the TileList's scrollWheel, what DS2Fix's wheel calls) scrolls one row; equips that copy through the item
//      popup's Equip action and the previous item again, removes the copies and checks the items and the list are
//      back. If the inventory closes during it, the copies are removed at once (an equipped copy is never taken out;
//      it would stay in the inventory and the log says so).
//   3. "InvTest: RESULT PASS|FAIL|SKIP gameplay: ...; UI PASS|FAIL|SKIP: ...". The UI part is SKIP (and doesn't
//      fail the result) when the inventory isn't opened in time.
//   4. After the result, for "watch=<s>" seconds (default 600; 0 off): whenever the inventory shows at another window
//      client size or Stage size, the layout and screen lines are logged again ("InvTest: UI: layout (WxH)"), so one
//      launch can check several resolutions (change it in the game's options or resize the window, open the
//      inventory again).
// Every run lists every item of every container (container[index] class, equipped / new / not saved) at the start
// (part 1) and at the end. Nothing is ever saved. Flag file content: "logonly" (only the container and item lists), "items=1" (the parts that add copies), "openkey=<hex VK>" (presses that
// key once after part 1 to open the menu, e.g. the session's inventory key), "watch=<s>". Needs a loaded save with an item in a
// gear category and room for 2 entries past one screen in the fullest one.
#include <string>

namespace invtest {
// After fixes::inventory and itemhelp. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace invtest
