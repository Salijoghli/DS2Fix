#pragma once
// Probe for the GnoMAD fix (src/fixes/gnomad.cpp, known bug #53). Inactive unless the flag file DS2Fix_gnomadtest is in
// the game folder at launch: then it deletes the flag file and logs "GnomadTest:" lines:
//   1. after `delay` seconds of gameplay (default 5) it reads what the fix reads: the two objectives of
//      quest_sq15_gnomads_statues, the Gnomad scythe in the inventory, the gifts in the Serpent Tome and the scythes
//      waiting in them (checks the GiftComponent / Gift layout on any save: the gift count must be readable);
//   2. if the reward looks lost, it waits 20 s more of gameplay (the fix acts after 10 s) and reads again.
//   "GnomadTest: RESULT PASS|FAIL|SKIP ...": PASS when the layout reads and the reward is somewhere (held, waiting in
//   a gift, or the quest done) or the fix gave it (held and mailbox objective completed afterwards); FAIL when the
//   gifts can't be read or the reward is still lost; SKIP when the statues aren't all found (the gift layout is still
//   checked and logged).
// Works on any save; a save with the empty GnoMAD letter is the real test. Flag file content (optional):
// "delay=<seconds>". Zero cost without the flag file.
#include <string>

namespace gnomadtest {
void Install(const std::wstring& gameDir);  // after the GnoMAD fix
}  // namespace gnomadtest
