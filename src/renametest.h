#pragma once
// Probe for weapon renaming (fixes::rename). Inactive unless the flag file DS2Fix_renametest is in the game folder at
// launch (optional content `delay=<s>`, default 3): then it deletes the flag file and, once Death has been in gameplay
// that long, runs once and logs "RenameTest:" lines:
//   1. picks a possessed weapon (a maxed one if there is one; else the first, set to its level cap for the check and
//      put back afterwards); an existing name is cleared for the check and put back at the end;
//   2. opens the Character Menu (the Chronicle Menu key), the Inventory tab and the weapon's category, highlights the
//      weapon and presses Accept: the popup must show Change Name (id changename) and no greyed Upgrade, at most 5 rows;
//   3. clicks Change Name: the editor must open on that weapon; types "rename probe" with real key presses (the 'o'
//      is the Chronicle Menu key: the menu must stay open), Backspace, Enter: the item's UserCustomName, its getName,
//      the grid entry and the item header must all read "rename prob";
//   4. opens it again, types "x", Esc: the name is unchanged;
//   5. opens it again, clears it, types 40 'w': at most 32 characters and within the header's width; clears it and
//      Enter: the name is cleared and the weapon shows its own name again;
//   6. puts the weapon back (name, level) and closes the menus with Esc.
// "RenameTest: SHOT <name>" lines mark the moments to screenshot (popup, editor, typed, renamed, long, cleared).
// Nothing is saved (run it with the dev toolkit's save guard on); "RenameTest: RESULT PASS|FAIL|SKIP ..." at the end.
#include <string>

namespace renametest {
// After fixes::rename. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace renametest
