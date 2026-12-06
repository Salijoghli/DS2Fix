#pragma once
// The native "Mod Settings" page: the game's own Options screen (movie ui_inventory/CharacterMenu_Options) filled with
// DS2Fix's settings instead of the game's (see docs/development.md, The game's menus behind the Mod Settings page).

namespace menu::modpage {
void Install();
// The next Options screen the game opens becomes the Mod Settings page. `from` is logged ("pause menu", "title
// menu"). The caller then makes the game open its Options screen (the pause menu's Options row, the title menu's
// "options" action).
void Request(const char* from);
// Test mode (pause menu test flag "modsettings", src/menu/native.cpp): the page tours its tabs and gets a row ready
// for the test script to toggle (tools/modmenutest.ps1).
void SetTest(bool on);
// The Mod Settings page is up (built, not closed yet). Any thread (the camera editor watches it close).
bool Shown();
// The page is up on a tab that scrolls: the mouse wheel scrolls its rows (game thread). fixes/menuscroll then turns
// the wheel into no arrow presses.
bool OwnsWheel();
}  // namespace menu::modpage
