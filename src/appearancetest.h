#pragma once
// Probe for the armor and weapon appearance override (src/fixes/appearance.cpp; one section of a combined test
// session). Inactive unless the flag file DS2Fix_appearancetest is in the game folder at launch: then it deletes the
// flag file and, once Death has been in gameplay for 2 s (plus `delay`), runs two rounds itself, one armor slot
// (`slot`, default Chest; the next armor slot with an equipped piece if that one is empty) and one weapon slot
// (`weapon`, default Primary, else Secondary), and logs "AppearanceTest:" lines. Each round:
//   1. logs the equipped item: its name, own look, visual, load / merge state, modifiers, and the player's attributes;
//   2. "AppearanceTest: SHOT <slot>_before" (e.g. chest_before, primary_weapon_before) and waits 3 s (the session
//      script takes a screenshot of Death);
//   3. sets the override in memory only (config::SetOverride; DS2Fix.ini is never written): `look` / `weaponlook` if
//      given and it fits, else the first look in appearancelist.h that fits the slot (for a weapon: the same weapon
//      class) and differs from the item's own; waits (up to 30 s) until the item shows it (DS2Fix re-loaded the
//      visual, the game created it from the override's Visual name and merged / attached it to Death);
//   4. "SHOT <slot>_after", waits 3 s;
//   5. checks: the same item is still equipped in the slot (same object, description and modifiers), its visual is a
//      new object created from the override's Visual name, the override's asset is loaded, it is on Death again
//      (merged, or attached for a weapon; for a weapon also that its StowInfo root nodes hang under Death's hand / back
//      helper for its show state, i.e. it is visible where it should be), and Death's attributes ([player+0x3D0]+0x14, ids 1..127) are unchanged (ids
//      that also changed between two snapshots before the override, e.g. regenerating values, are ignored);
//   6. drops the override (the ini's own value applies again), waits until the item shows that look again,
//      "SHOT <slot>_restored", 3 s.
// Then "AppearanceTest: RESULT PASS|FAIL|SKIP ...". A round with nothing to test (no item, its look not in DS2Fix's
// list) is skipped and named in the result; SKIP when both are. The save is never written (only the visual changes, in
// memory). Needs: Death in gameplay, standing still, the camera on him (tools/appearancetest.ps1 takes the
// screenshots).
//
// Then the catalog phase (unless catalog=0), 2 s after that RESULT: AnyLook is set on in memory and "Appearance..." is
// pressed (appearancemenu::OpenCatalog: Esc taps if a menu is open, then the Character Menu key); it waits (up to 90 s)
// until the inventory grid shows the catalog (if the character menu opens on another page, the session script clicks
// the Inventory tab; "waiting for the inventory page" every 10 s). For each slot (Shoulders, Chest, Gloves, Boots,
// Primary weapon, Secondary weapon; Death has no head armor) it switches the category as a tab click does and checks the
// grid: catalog tiles, "Default look" first and "Show my items" last, as many looks as the slot has (weapons: of the
// equipped weapon's class), every look tile with an icon name, one tile with the shown-look mark, and after 2 s that
// the visible tiles' icons loaded; "SHOT catalog_<slot>". With a loaded piece equipped it picks (highlight + Accept,
// the player's path) the first look of an item the player doesn't hold, waits until Death shows it (re-loaded, merged
// / attached), checks it went through the catalog, is saved in DS2Fix.ini, the same item and stats stay and the mark
// moved; "SHOT catalog_<slot>_look"; then picks "Default look", checks the own look shows and Default is saved, and
// writes the slot's original ini value back (waits until the old look shows). Then AnyLook off (memory): the Body
// Armor grid must list held looks only; then "Show my items" must give the items back ("SHOT catalog_items"). Lines
// "AppearanceTest: catalog check ok|FAILED: ...", then "AppearanceTest: CATALOG RESULT PASS|FAIL|SKIP <n> slot grid(s)
// checked, <m> look(s) applied and reverted[: failures] [(skipped applies)]". The inventory is left open on the items.
// The catalog phase writes DS2Fix.ini through the settings (as the player's picks do) and puts every slot's value back.
//
// Flag file content (optional, one per line or separated by ';'): "slot=<Shoulders|Chest|Gloves|Boots>",
// "look=<label>" (e.g. look=Slayer A01), "weapon=<Primary|Secondary>", "weaponlook=<label>" (e.g.
// weaponlook=Lifebane), "catalog=0" (skip the catalog phase), "delay=<seconds>" (0-600, default 0: extra wait before
// starting, to sequence it in a shared session).
#include <string>

namespace appearancetest {
// After fixes::appearance. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace appearancetest
