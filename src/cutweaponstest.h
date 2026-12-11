#pragma once
// Cut weapons check (flag file DS2Fix_cutweaponstest; fixes/cutweapons.cpp). Game thread, in gameplay, after delay=<s>
// (default 5). Rolls the loaded loot tables the way a chest's dropLoot does (no chest, nothing spawned in the world):
//   1. off: with the option off no cut weapon comes out (forced mode, any roll);
//   2. share: with it on (not forced, every roll looked at) each cut weapon takes about 1 / (models + 1) of its band
//      when rolling Weapon_<kind> at its band's level (rolls=<n> per kind, default 150);
//   3. chests only: rolling Weapon_Axe directly (not a chest) is never looked at;
//   4. chests: Loot_ChestLarge at 20 and 27 in forced mode until each of the five came out (at most 400 rolls each);
//      the first of each goes to the inventory (name, class, rarity logged). Also 200 plain chest rolls (counts only).
// Then the game's texts for the legendary gift letters are logged (GiftComponent: who the letters come from).
// equip=1 (default): after equipat=<s> seconds of gameplay (default 8; a menu probe such as itemtexttest with
// tabs=SecondaryWeapon can show the panels in between), each cut weapon is equipped in turn (equipExclusive), the
// secondary attack (right mouse; key=<vk> for another) is tapped twice and SHOT cut_<n>_idle / cut_<n>_swing1 / _swing2 lines are logged.
// fight=<n>: then n more taps per weapon (an enemy near: boss=<name>/skip in DS2Fix_devtest), FAIL if no hit lands.
// RESULT PASS / FAIL with the failed checks. Never saves (use god=1 in DS2Fix_devtest for the save guard).
#include <string>

namespace cutweaponstest {
void Install(const std::wstring& gameDir);
}
