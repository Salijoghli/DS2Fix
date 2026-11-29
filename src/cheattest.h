#pragma once
// In-game check of the cheats (one section of a combined test session). Inactive unless the flag file
// DS2Fix_cheattest is in the game folder at launch: then it deletes the flag file and, once Death is in gameplay, runs
// its parts in order and logs "CheatTest:" lines, each part ending with "CheatTest: <part> RESULT PASS|FAIL|SKIP ...".
// The cheats are switched on for the test only (fixes::cheats::test), never written to DS2Fix.ini.
//
//   horse   needs Despair summonable (outdoors, not in a fight). Summons Despair with the Mount key (skipped if already
//           riding), dashes once with the cheat off (control: the meter must lose a pip), waits for the meter to
//           refill, then dashes 5 times and holds the last dash for 3 s with the cheat on: every pip the game takes
//           must be kept and the meter must end where it started. The dash key is the one bound to GAMEPLAY_BLOCK
//           (evade); flag file "dashkey=0x.." overrides it (Windows VK code).
//
// Despair is dismissed again at the end. Flag file content: the part names to run (default: all), e.g. "horse".
#include <string>

namespace cheattest {
// After cheats, gearscroll and keybinds (it reads their state). Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace cheattest
