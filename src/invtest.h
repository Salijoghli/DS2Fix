#pragma once
// Probe for the inventory size check ([Inventory] SlotsPerCategory; one section of a combined test session).
// Inactive unless the flag file DS2Fix_invtest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s, runs once on the game thread and logs "InvTest:" lines:
//   1. every container of Death's inventory: name, the game's NumSlots, item count and the slots DS2Fix allows
//      (the seven gear categories have NumSlots 21, the rest 1000);
//   2. unless the flag file says "logonly": in the gear category with the most items it adds temporary copies of
//      that category's first item (same class, fresh instance) through the game's own Inventory::addItem until the
//      count is 2 past the game's NumSlots, checks each one went in, then takes exactly those items out again with
//      Container::removeItem (what merchants use) and checks the count is back where it was. Adding and removing
//      happen in the same frame, so no autosave can catch the extra items. Nothing is saved.
//   3. "InvTest: RESULT PASS|FAIL|SKIP ...". PASS needs both hooks in, every add past NumSlots accepted (the game
//      alone refuses them) and the count restored. SKIP when the setting is 21 (nothing to test) or no gear category
//      has an item to copy.
// Needs: a loaded save with at least one item in a gear category, Death in gameplay. No input is sent.
#include <string>

namespace invtest {
// After fixes::inventory. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace invtest
