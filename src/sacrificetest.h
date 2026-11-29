#pragma once
// Probe for the possessed weapon sacrifice carry-over ([Sacrifice]; one section of a combined test session).
// Inactive unless the flag file DS2Fix_sacrificetest is in the game folder at launch: then it deletes the flag file
// and, once Death has been in gameplay for 2 s, runs the check once, within a single game frame, and logs
// "SacrificeTest:" lines:
//   1. lists the inventory: the possessed weapons (with their special abilities) and every item with a special
//      ability, marking which can carry over (abilities written in a weapon's script, such as Midas Touch, can't);
//   2. picks the possessed weapon with the fewest special abilities and a carry-over ability it doesn't have yet,
//      logs the sacrifice panel note for that pair, then runs the same decision and copy a sacrifice runs, with the
//      roll forced to win (100 %);
//   3. checks the copy: the weapon has one more modifier, the ability is listed on it, the copy is attached to it and
//      has the source's attribute and combat effect counts, and the panel note now says the weapon already has it;
//   4. takes the copy off again (detach, remove, release) and checks the weapon is back to its modifiers.
// Nothing is sacrificed and nothing is saved: the weapon is changed and restored inside the same frame, so no save
// (autosave included) can see the copy, and the sacrificed weapon stays in the inventory.
// "SacrificeTest: RESULT PASS|FAIL|SKIP ..." at the end; SKIP says what is missing (no possessed weapon, no weapon
// with a carry-over ability, the possessed weapon already full). Needs: a save with a possessed weapon and a weapon
// with a data-driven special ability (Lich Spines, Bheithir's Talons, Demonflame Renders, Lifebane, Absolution,
// Sunder, Barbed Defilers, Static Blades, Demon Storm, Spear of Storms, Savagery) in the inventory.
#include <string>

namespace sacrificetest {
// After fixes::sacrifice. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace sacrificetest
