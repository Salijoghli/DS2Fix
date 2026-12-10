#pragma once
// Probe for the chest loot bands (src/fixes/chestbands.cpp). Inactive unless the flag file DS2Fix_chestbandstest is in
// the game folder at launch: then it deletes the flag file and logs "ChestBandsTest:" lines. Needs no place and no
// key: after `delay` seconds of gameplay (default 3) it reads the three loaded chest tables from memory and checks
//   1. switch on: each table was changed; at every level 21-30 it rolls exactly what it rolls at 20 (same entries,
//      rarities, weights), levels 0-16 roll what they rolled before the change, and 20 rolls what it did before;
//   2. switch off (F2 Testing): every level rolls the shipped bands again (21-30 not as 20: the bug is back);
//   3. switch on again: as in 1.
// "ChestBandsTest: RESULT PASS|FAIL|SKIP ...". Changes nothing that lasts; zero cost without the flag file.
// Flag file content (optional): "delay=<seconds>".
#include <string>

namespace chestbandstest {
void Install(const std::wstring& gameDir);  // after the chest bands fix
}  // namespace chestbandstest
