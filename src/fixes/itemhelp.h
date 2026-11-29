#pragma once

namespace fixes::itemhelp {
// Item info panels: explains an item's special ability at the end of its description, and drops the comparison
// rows for properties only the compared (equipped) item has.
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
}
