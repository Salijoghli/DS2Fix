#pragma once
// Menu narration ([Narration], off by default): reads out the focused row of the Mod Settings page, the pause menu,
// the game's other list dialogs and the title menu, and the item highlighted in the inventory, with Windows
// text-to-speech (SAPI). See narration.cpp.
#include <string>

namespace fixes::narration {
// Not checked in game yet: while false nothing is installed, [Narration] in DS2Fix.ini is ignored (nothing is ever
// said, samples included) and the Mod Settings rows are greyed out. Set to true once it has been checked in game.
constexpr bool kAvailable = false;
inline bool Available() { return kAvailable; }

void Install();  // after menu::native (its movie kinds) and fixes::hud (draw listener)
void Reload();   // re-read [Narration] (menus); turning it off stops speech at once

bool Enabled();
// Speaks `text` (UTF-8, cleaned with narrationlogic::CleanText), cutting off whatever is being said. Any thread, never
// waits. Nothing while narration is off, unless `always` (the samples the Voice / Rate / Volume rows speak).
void Say(const std::string& text, bool always = false);

// The inventory (fixes/itemhelp.cpp): item list entries as they are built (the item and its name text) and the item
// highlighted; a new highlight reads the item's name. Game thread.
void NoteItemName(const void* item, const char* name);
void ItemHighlighted(const void* item);
}  // namespace fixes::narration
