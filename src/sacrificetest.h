#pragma once
// Probe for the possessed weapon sacrifice carry-over ([Sacrifice]; one section of a combined test session).
// Inactive unless the flag file DS2Fix_sacrificetest is in the game folder at launch: then it deletes the flag file
// and, once Death has been in gameplay for 2 s, runs the check once, within a single game frame, and logs
// "SacrificeTest:" lines:
//   1. lists the inventory: the possessed weapons (with their special abilities) and every item with a special
//      ability, with the reason when one can't carry over;
//   1b. checks the sacrifice list filter (the game's canFeed, through DS2Fix's hook): the special ability weapons are
//      offered (vanilla leaves every legendary out) and possessed weapons get the game's own answer (it offers them,
//      with its question); the sacrifice question text
//      (fixes::sacrifice::WarnFor) is DS2Fix's for a legendary and left to the game for possessed weapons;
//   2. picks the possessed weapon with the fewest special abilities, and up to two abilities it lacks: a data one
//      (Lich Lightning, ...) and a script one (Fate preferred, else Midas Touch, Execution, ...);
//   3. for each: logs the panel note, runs the decision and copy a sacrifice runs with the roll forced to win (100 %),
//      and checks the copy (one more modifier, ability listed, attached, abilities after the stats, same attribute /
//      combat effect counts, the note now says "already has", a second copy refused);
//   4. for the script ability also starts its source script for the weapon the way the equip watcher does (stand-in
//      attached to the weapon's owner, onEquip) and checks that the script's getOwner() is the player; with Fate it
//      checks the effect too: onEquip puts the Guillotine buff item in the inventory and onUnequip takes it out. Then
//      it stops the script (onUnequip, detach). Hit / kill effects (Midas Touch gilt, ...) need a real hit: equip the
//      possessed weapon with a carried-over script ability and hit an enemy; the log shows "script running for";
//   5. takes each copy off again and checks the weapon is back to its modifiers.
// Nothing is sacrificed and nothing is saved: the weapon (and with Fate the inventory) is changed and restored inside
// the same frame, so no save (autosave included) can see it, and the sacrificed weapons stay in the inventory.
// "SacrificeTest: RESULT PASS|FAIL|SKIP ..." at the end; SKIP says what is missing. Needs: a save with a possessed
// weapon, plus a weapon with a data ability (Lich Spines, Bheithir's Talons, Sunder, ...) and/or one with a script
// ability (Guillotine best, Goldbringer, Executioner's Hooks, Fists of Saron, ...) in the inventory.
#include <string>

namespace sacrificetest {
// After fixes::sacrifice. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace sacrificetest
