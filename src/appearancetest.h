#pragma once
// Probe for the armor appearance override (src/fixes/appearance.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_appearancetest is in the game folder at launch: then it deletes the flag file
// and, once Death has been in gameplay for 2 s (plus `delay`), runs the check itself and logs "AppearanceTest:" lines:
//   1. picks the slot (`slot`, default Chest; the next slot with an equipped piece if that one is empty) and logs the
//      equipped piece: its name, own look, visual, load / merge state, modifiers, and the player's attributes;
//   2. "AppearanceTest: SHOT before" and waits 3 s (the session script takes a screenshot of Death);
//   3. sets the override in memory only (config::SetOverride; DS2Fix.ini is never written): `look` if given, else the
//      first look in appearancelist.h with a piece for the slot that differs from the piece's own; waits (up to 30 s)
//      until the piece shows it (DS2Fix re-loaded the visual, the game created it from the override's Visual name and
//      merged it into Death);
//   4. "AppearanceTest: SHOT after", waits 3 s;
//   5. checks: the same piece is still equipped in the slot (same object, description and modifiers), its visual is a
//      new object created from the override's Visual name, the override's asset is loaded, it is merged into Death
//      again, and Death's attributes ([player+0x3D0]+0x14, ids 1..127) are unchanged (ids that also changed between two
//      snapshots before the override, e.g. regenerating values, are ignored);
//   6. drops the override (the ini's own value applies again), waits until the piece shows that look again,
//      "AppearanceTest: SHOT restored", 3 s, and logs "AppearanceTest: RESULT PASS|FAIL|SKIP ...".
// SKIP: no armor equipped, no player, or appearance not installed. The save is never written (only the visual changes,
// in memory). Needs: Death in gameplay, standing still, the camera on him (tools/appearancetest.ps1 takes the
// screenshots). Flag file content (optional, one per line or separated by ';'): "slot=<Shoulders|Chest|Gloves|Boots>",
// "look=<label>" (e.g. look=Slayer A01), "delay=<seconds>" (0-600, default 0: extra wait before starting, to sequence
// it in a shared session).
#include <string>

namespace appearancetest {
// After fixes::appearance. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace appearancetest
