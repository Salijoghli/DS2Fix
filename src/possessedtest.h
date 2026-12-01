#pragma once
// Probe for the possessed weapon level count through drop and pickup (fixes::sacrifice, always on). Inactive unless
// the flag file DS2Fix_possessedtest is in the game folder at launch (optional content `delay=<s>`, default 2): then it
// deletes the flag file and, once Death has been in gameplay for that long, runs the check once, within a single game
// frame, and logs "PossessedTest:" lines:
//   1. lists every possessed weapon in the inventory with its level, cap (item level + 5), XP and levels gained;
//   2. on the first one whose level the pickup does not change (not a scaling item), runs the game's
//      EquippableItem::onPickup on it, as a drop and pickup does:
//      a. maxed (level = cap) through the unpatched original: the level must drop to cap - 5 (the vanilla exploit);
//      b. maxed through DS2Fix's fix: stays maxed;
//      c. 2 of 5 levels gained: keeps 2;
//      d. no levels gained: the game's own value (cap - 5);
//   3. puts the weapon's level and cap back as they were.
// onPickup also raises the item's onPickup / onItemPickup script events (4 times). Nothing is saved: the weapon is
// changed and restored inside the same frame. A real drop and pickup logs a "Possessed: ... picked up" line (the fix
// itself, always). "PossessedTest: RESULT PASS|FAIL|SKIP ..." at the end. Needs a possessed weapon in the inventory.
#include <string>

namespace possessedtest {
// After fixes::sacrifice. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace possessedtest
