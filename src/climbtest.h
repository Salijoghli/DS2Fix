#pragma once
// Climbing at different frame rates (web sweep: vine walls lock movement, climbing fails above ~140 FPS; see
// docs/development.md, known bug #32-#33 and src/fixes/climb.cpp, which scales the climb state's per-frame stuck check with dt).
// Checks the fix in one run: inactive unless the flag file DS2Fix_climbtest is in the game folder at launch (it listens
// to the climb update through the fix's hook; nothing extra is hooked): it deletes the flag file and logs "ClimbTest:"
// lines:
//   1. waits (up to `wait` seconds of gameplay, default 900) until Death is climbing (the PlayerClimb move state's
//      update runs, patches.h kClimbUpdate) for 1 s, plus `delay` seconds (default 0);
//   2. for each gameplay frame cap in `fps` (default 60,240,0; 0 = uncapped) it holds Forward for `step` seconds
//      (default 2), then Back for `step` seconds, with the keyboard keys bound to them (input::Send), and measures
//      Death's climbing speed (path length per second while the climb update runs), the dt the climb update gets
//      (average / min / max), how many frames it snapped (+0x263: move above 0.5 units in one frame), how many
//      updates refused the move as stuck (+0x54) and the stuck counter's maximum (+0xF4), and how often the climb
//      state was left; then (unless `vanilla=0`) the last cap once more with the fix off;
//   3. "ClimbTest: RESULT PASS" when every cap with the fix climbs within 25% of the first cap's speed, FAIL ("climb
//      speed depends on the frame rate") otherwise, SKIP when Death isn't climbing in time, stops climbing, or no keys
//      are bound. The result line also says whether the run without the fix was slower ("the fix is what helps").
// Needs: Death hanging on a climbable wall (vines / handholds) with room to move up and down; keyboard as input.
// Flag file content (optional): "delay=<s> wait=<s> step=<s> fps=60,144,240,0 vanilla=0|1". Zero cost without it.
#include <string>

namespace climbtest {
void Install(const std::wstring& gameDir);
}  // namespace climbtest
