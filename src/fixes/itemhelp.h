#pragma once

namespace fixes::itemhelp {
// Item info panels: explains an item's special ability at the end of its description, and drops the comparison
// rows for properties only the compared (equipped) item has.
void Install();
// True while the inventory item grid is the active menu window (game thread).
bool InventoryOpen();
// True while the possessed weapon upgrade's sacrifice list is shown (More Info closed); the wheel may scroll it.
bool FeedListOpen();
// Changes on every menu window switch (game thread): a movie root found by probing drawn movies must be found again.
int WindowSerial();
}
