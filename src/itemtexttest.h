#pragma once
// Probe for the text of the item panels and the skill description (flag file DS2Fix_itemtexttest in the game folder at
// launch; deleted at start; "ItemTextTest:" lines in DS2Fix.log). Nothing is bought, equipped or saved.
//   1. Once Death has been in gameplay for 2 s (plus `delay`): opens the Character Menu: the keys bound to commands 0x10
//      and 0x11 in the game's input map, then O, each held over a few frames, until the character menu window is in
//      front (a key that opens the pause menu closes it again and the next is tried; none: 3 minutes to open it by hand) and clicks the Inventory tab.
//   2. Inventory: every gear category tab (weapons, armour, talismans); in each, every item entry is highlighted in turn
//      and its panel is read back from the movie: name, level, property rows (label and value), the More Info
//      description and DS2Fix's help field under the rows. Flags (itemhelplogic::TextIssue): empty name / row text,
//      html shown as text, characters the menu fonts lack (bullets, arrows, thin spaces, replacement character...),
//      values wider than their field, DS2Fix's field not in the row label's font, in black, not embedded, with hidden
//      lines, over a shown row or past the panel without the backing. A SHOT line for the first `shots` items of a tab
//      and for every item with DS2Fix help (up to 4 per tab), held `hold` seconds so the session screenshots it; for
//      the first item with help also with More Info open (the help must hide, the description must hold it).
//   3. Skills tab: every skill node is focused as the tree does it (node.focused = true); its name and description are
//      checked the same way; on the first node whose description is longer than its box: SHOT, scroll to the end through
//      DS2Fix's description scrolling (menuscroll Page Down path), the last line must be visible and the scroll bar at
//      the end (SHOT), then the scroll bar drag path to the top and to the end again.
//   4. "ItemTextTest: RESULT PASS|FAIL|SKIP <counts and failures>". Esc closes the menu afterwards.
// Not covered (manual check): the possessed weapon sacrifice panel (needs a possessed weapon and its feed screen;
// the carry-over note must sit beside the rows, wrapped, inside the panel; log "Sacrifice: panel note at ...").
//   With screens=<s>: then watches that long for other item screens (merchant / Vulgrim Buy and Sell, tome,
//   chronicle, item popups; opened by hand or by the shop probe, DS2Fix_shoptest), logs and SHOTs each one.
//   The run FAILs on any exception caught in DS2Fix's item panel code (itemhelp::PanelFaults), whatever part.
// Options in the flag file (one per line or ';'-separated): delay=<s> (0-600), shots=<n> per tab (default 2),
// hold=<s> per SHOT (default 1.5), skills=0 (skip part 3), screens=<s> (0-3600, default 0: no watch).
// tabs=<a,b> only these gear categories (e.g. tabs=SecondaryWeapon), default all.
#include <string>

namespace itemtexttest {
// After fixes::itemhelp and fixes::menuscroll. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace itemtexttest
