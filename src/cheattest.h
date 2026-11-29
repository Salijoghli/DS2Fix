#pragma once
// In-game check of the cheats (one section of a combined test session). Inactive unless the flag file
// DS2Fix_cheattest is in the game folder at launch: then it deletes the flag file and, once Death is in gameplay, runs
// its parts in order and logs "CheatTest:" lines, each part ending with "CheatTest: <part> RESULT PASS|FAIL|SKIP ...".
// The cheats are switched on for the test only (fixes::cheats::test), never written to DS2Fix.ini.
//
//   turnin  needs a loaded save, best one where Ostegoth's Lost Relics and Blackroot's Stonebites quests are started
//           (otherwise SKIP). Runs first, without input, and gives nothing: reads what the two collect buttons would
//           do (quest "find" objectives: status, Quantity = pieces found, RequiredQuantity; pieces held) and checks
//           the plan: found >= held, RequiredQuantity = the button's total, give = total - max(found, held) (0 once
//           an objective is complete). Logs one result per quest: turnin-relics, turnin-stonebites.
//   horse   needs Despair summonable (outdoors, not in a fight). Summons Despair with the Mount key (skipped if already
//           riding; pressed again every 5 s while he hasn't come, up to 6 tries in 30 s, so a summon cooldown after
//           an earlier test dismissed him or a refused press doesn't skip the part), dashes once with the cheat off (control: the meter must lose a pip), waits for the meter to
//           refill, then dashes 5 times and holds the last dash for 3 s with the cheat on: every pip the game takes
//           must be kept and the meter must end where it started. The dash key is found in the control dash: the riding
//           context's binding of GAMEPLAY_BLOCK (evade), then of GAMEPLAY_FOCUS, then Block's on-foot key, the first
//           one that makes Despair dash; flag file "dashkey=0x.." sets it (Windows VK code).
//   gun     needs the same (it fires Redemption from Despair, where the game makes it the active gear; middle click
//           fires it, as in horsetest) and some ammo left. One shot with the cheat off (control: the ammo must go
//           down), then 5 shots 0.7 s apart with it on: every shot must be kept full (ammo never below where it
//           started) and any overheat the shots add must be kept at none.
//
// Despair is dismissed again at the end. Flag file content: the part names to run (default: all), e.g. "turnin horse gun".
#include <string>

namespace cheattest {
// After cheats, gearscroll and keybinds (it reads their state). Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace cheattest
