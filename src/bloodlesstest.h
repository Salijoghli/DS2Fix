#pragma once
// Probe for the Bloodless kill credit fix (src/fixes/bloodless.cpp). Inactive unless the flag file DS2Fix_bloodlesstest
// is in the game folder at launch: then it deletes the flag file and logs "BloodlessTest:" lines:
//   1. after `delay` seconds of gameplay (default 0) it widens the fix to every creature for the rest of the session:
//      any enemy killed by something other than Death (his summoned ghouls or crows, another enemy, a fall) is sent to
//      Death as his kill, exactly as the fix does for the Bloodless. Side effect while the probe runs: Death's on-kill
//      effects and kill-counting quest steps also see those kills;
//   2. logs every creature death the hook sees (victim class, attacker class, whether it was credited);
//   3. "BloodlessTest: RESULT PASS" after the first credited kill whose call returned normally, FAIL if the game's
//      onKilled call faulted, SKIP if no such kill came within `wait` seconds of gameplay (default 900).
// How to run it: on any save with Exhume (ghouls) or Murder (crows) in the skill tree, let the summons kill a few
// enemies (weaken them first). With a save right before a Bloodless, a summon kill of the Bloodless should also show
// "Bloodless: ... credited to Death for the Bloodless quest" and the quest counter go up.
// Flag file content (optional): "delay=<seconds> wait=<seconds>". Zero cost without the flag file.
#include <string>

namespace bloodlesstest {
// After the Bloodless fix. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace bloodlesstest
