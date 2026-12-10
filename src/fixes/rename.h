#pragma once
// Rename a fully upgraded possessed weapon (the console's "Change Name", switched off in the PC build). The item popup
// of a possessed weapon at its level cap shows "Change Name" in place of the greyed Upgrade row; the name is typed in
// place over the item header (Enter accepts, Esc cancels, an empty name gives the weapon its own name back) and
// written into the item's own UserCustomName, which the game saves per item and shows on every screen. With a pad and
// Steam's on-screen keyboard available (Big Picture / Steam Deck), that keyboard opens instead. See rename.cpp.
#include <string>

namespace fixes::rename {
void Install();  // after itemhelp, sacrifice and appearancemenu

// F2 Dev > Testing (session only, on by default until the feature is confirmed): the Change Name row and the editor.
bool Enabled();
void SetEnabled(bool on);
// F2 Dev > Testing (on until confirmed): a named weapon at its cap loses the greyed Upgrade row (off: it stays).
bool HideUpgrade();
void SetHideUpgrade(bool on);

// ---- For the in-game check (renametest.cpp). Game thread. ----
bool Ready();                                 // every game function was found
bool Editing();                               // the name editor (or Steam's keyboard) is open
void* EditedItem();                           // the weapon being named (nullptr: none)
std::string EditText();                       // what is typed so far (UTF-8)
void* FindItem(const char* container, int index);  // the item the movie means by (container, containerIndex)
bool ItemPlace(void* item, std::string& container, int& index);  // the reverse
std::string CustomName(void* item);           // its UserCustomName ("" none)
std::string DisplayName(void* item);          // the game's name for it (getName, translated)
bool SetName(void* item, const std::string& utf8);  // checked write, as the editor does ("" clears); false: refused
// The item popup's rows now (ids, comma-separated; "" if it isn't readable) and a click on the row with this id the
// way the popup list's own click goes (the component hides the popup and the movie handles the click).
std::string PopupRowIds();
bool ClickPopupRow(const char* id);
std::string GridEntryName(int index);
std::string Translate(const std::string& text);  // a "$..." localization key in the game's language, else as is  // the inventory grid entry's name (what its tile and the header show)
// The header field's measured limit for the name (text width units; 0: not measured, only the character / byte
// caps apply) and its textWidth now.
double HeaderLimit();
double HeaderTextWidth();
int Accepted();   // names written by the editor this session (cleared names count)
int RowsShown();  // popups that got the Change Name row
}  // namespace fixes::rename
