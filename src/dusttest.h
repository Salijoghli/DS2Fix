#pragma once
// Probe: Dust (Death's crow) while Death rides Despair (docs/TODO.md "Dust gets stuck when Death rides off"). Inactive
// unless the flag file DS2Fix_dusttest is in the game folder at launch: then it deletes the flag file and, once Death is
// in gameplay (after the DS2Fix_devtest commands, e.g. a goto), logs "DustTest:" lines:
//   1. summons Despair with the Mount key (skipped if already riding; "RESULT SKIP" if he doesn't come);
//   2. per round: stays still until Dust perches on Death (the game's idle landing after ~30 s still: dust/dust
//      isOwnerIdling, DustWanderBehavior.checkPlayerIdle); Dust is found in the world's attachment map (script class
//      dust/...), what he hangs on is logged;
//   3. moves forward for `move=` seconds (round 1 the W key with DS2Fix's keyboard smoothing, round 2 W without it,
//      round 3 the virtual pad's left stick if DS2Fix_padtest plugged it in at launch, else W again), then stands
//      `after=` seconds; Death's and Dust's positions, their distance and whether Dust still hangs on Death are logged
//      every frame for the first 1.5 s, then every 0.1 s; "SHOT dust_<round>_<n>" lines for screenshots;
//   4. per round a summary: when Dust let go of Death, how long he stayed in place while Death moved ("stuck"), the
//      largest distance, whether he was back within 400 units at the end.
// "RESULT PASS" when Dust followed in every round (let go within 1 s and was never stuck over 1.5 s), "FAIL" with the
// rounds that weren't, "SKIP" if Dust never landed. Flag file options: delay=<s>, rounds=<1-4> (3), idle=<s> max wait
// for a landing (90), move=<s> (5), after=<s> (8).
// call=1: instead, presses the Dust call (GAMEPLAY_WATCHER) on foot and on Despair with the Dust fix on and off, then
// once he perched on Despair (up to idle=), logging Dust's state, behavior and distance every 0.5 s.
// Zero cost without the flag file.
#include <string>

namespace dusttest {
void Install(const std::wstring& gameDir);
}  // namespace dusttest
