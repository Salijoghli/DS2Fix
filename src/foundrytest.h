#pragma once
// Probe for the Foundry's third heartstone retry (src/fixes/foundry.cpp). Inactive unless the flag file
// DS2Fix_foundrytest is in the game folder at launch: then it deletes the flag file and logs "FoundryTest:" lines:
//   1. waits (up to `wait` seconds of gameplay, default 600) until the third heartstone (Youngin_Rm12_HeartStone) and
//      Karn (Youngin) are loaded, then `delay` more seconds (default 5);
//   2. unless it already lies on Rm12's floor, puts the stone there with the game's setPosition (next to
//      Youngin_Rm12_HeartStone_Move, where Karn walks to pick it up) and shortens the fix's wait to 5 s;
//   3. expects the fix to ask Karn again (the stuck state needs the flags of the recipe in docs/test-recipes.md:
//      Z1_LD_Rm12_HeartstoneOnGround and Z1_LD_Rm12_ENC_Complete True, HasHeartStoneRm12 and Z1_LD_BossConstructed
//      False) within 30 s, and Karn to pick it up (HasHeartStoneRm12 True, Karn in an HS_ move state) within the fix's
//      90 s. "FoundryTest: RESULT PASS|FAIL|SKIP ...", "FoundryTest: SHOT foundry_karn_pickup" when he has it.
// Needs a save in the Foundry with Karn following Death (any room: the recipe takes Death to Rm12) and the save guard
// on (the recipe's DS2Fix_devtest writes flags). "karn=1" also puts Karn by his Rm12 wait spot with setPosition (a goto
// moves only Death). Flag file content (optional): "delay=<seconds> wait=<seconds> karn=1".
// Zero cost without the flag file.
#include <string>

namespace foundrytest {
// After the Foundry fix. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace foundrytest
