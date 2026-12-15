#pragma once
// Probe for weapon renaming (fixes::rename). Inactive unless the flag file DS2Fix_renametest is in the game folder at
// launch (optional content `delay=<s>`, default 3): then it deletes the flag file and, that long after the first gameplay
// frame (menus and pauses in between don't restart the count) and 1 s of steady gameplay, runs once and logs
// "RenameTest:" lines:
//   1. picks a possessed weapon (a maxed one if there is one; else the first, set to its level cap for the check and
//      put back afterwards); an existing name is cleared for the check and put back at the end;
//   2. opens the Character Menu (the Chronicle Menu key), the Inventory tab and the weapon's category, highlights the
//      weapon and presses Accept: the popup must show Change Name (id changename) and no greyed Upgrade, at most 5 rows;
//   3. clicks Change Name: the editor must open on that weapon; types "rename probe" with real key presses (the 'o'
//      is the Chronicle Menu key: the menu must stay open), Backspace, Enter: the item's UserCustomName, its getName,
//      the grid entry and the item header must all read "rename prob";
//   3b. opens the popup again: named, it must show the greyed Upgrade and no Change Name (a weapon is named once);
//      picking it opens no editor. The probe then clears the name itself (rename::SetName) before each next step;
//   4. opens it again (empty), types "x", Esc: no name is written;
//   5. opens it again, types 40 'w' and Enter: as many as fit the header's measured room are kept (at most
//      32), the header shows them all and their textWidth is within the room;
//   6. opens it again, types "abc", deletes it and Enter: the name is cleared and the weapon shows its own name again (the grid
//      entry's text key translated);
//   7. puts the weapon back (name, level) and closes the menus with Esc.
// "RenameTest: SHOT <name>" lines mark the moments to screenshot (popup, editor, typed, renamed, long, cleared); each
// state is held 1.2 s after its line (the watcher grabs 0.7-1 s later).
// `feed=1` instead: the sacrifice-screen path (rename.cpp chooseLevelUpAndCommit): the weapon is set one level below its
// cap, unnamed, the popup's Upgrade opens its sacrifice screen ("SHOT feed-popup", "SHOT feed-screen"); the probe feeds
// it with real key presses (Space: item, Sacrifice, a confirmation's Yes, the level-up's two steps; "SHOT feed-levelup",
// "SHOT feed-choice") until the level-up maxes it, the screen closes (Esc if it stays open) and the name editor must open
// by itself on that weapon ("SHOT feed-editor"); Esc closes it without a name. Needs an item in the sacrifice list.
// `feed=2`: the rename checks first, then the same feed path in the same menu (the regression launch); no item to
// sacrifice there skips only the feed part.
// Nothing is saved (run it with the dev toolkit's save guard on); "RenameTest: RESULT PASS|FAIL|SKIP ..." at the end.
#include <string>

namespace renametest {
// After fixes::rename. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace renametest
