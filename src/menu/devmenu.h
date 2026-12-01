#pragma once
// The F2 menu's "Dev" tab: the dev toolkit (src/fixes/devtools.h). Development / testing only.

namespace menu::devmenu {
// Draws the tab's contents (inside the menu window's tab item). The menu stays open after an action (the game runs on
// behind it; the tab shows what runs and the toolkit's log lines).
void Draw();
}  // namespace menu::devmenu
