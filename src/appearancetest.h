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
// screenshots). Flag file content (optional, one per line or separated by ';'): "slot=<Shoulders|Chest|Gloves|Boots>",
// "look=<label>" (e.g. look=Slayer A01), "weapon=<Primary|Secondary>", "weaponlook=<label>" (e.g.
// weaponlook=Lifebane), "delay=<seconds>" (0-600, default 0: extra wait before starting, to sequence it in a shared
// session).
#include <string>

namespace appearancetest {
// After fixes::appearance. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace appearancetest
