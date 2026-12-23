#pragma once

// Climbing at high frame rates (docs/development.md, known bug #32 vine walls lock movement, #33 climbing fails above ~140 FPS):
// the climb state's "stuck against something" check counts frames in which Death moved less than a fixed distance,
// so at high frame rates (small moves per frame) a normal climb looks stuck and that direction gets blocked. DS2Fix
// scales the check's distance with the frame time (vanilla at 60 FPS and below). The same check in the generic move
// states (walking, ledges, ...) gets the same scaling. Always on. See climb.cpp.
namespace fixes::climb {
void Install();

// ---- For the climb probe. Game thread.
// Called after every climb update (PlayerClimb, vtable slot 0x90) with the state, its dt and whether the state
// marked the move as blocked this frame (+0x54). Null = none.
void SetUpdateListener(void (*fn)(void* state, float dt, bool blocked));
// Called at every generic move stuck check (kMoveStuckCheck: walking, falling, ledges, ...) with the move state (its
// stuck counter +0xF4 and blocked byte +0x54 as of the previous check) and its dt. Null = none.
void SetMoveListener(void (*fn)(void* state, float dt));
// Test only: false = the vanilla per-frame distances (to compare in one run). Default true. Sets both checks.
void SetTestEnabled(bool on);
bool TestEnabled();
// F2 Dev > Testing: each check on its own (true = scaled with dt, the fix; false = the game's per-frame distance).
// Not saved; dropped once the fix is confirmed in game. Any thread.
bool ClimbFix();
void SetClimbFix(bool on);
// Test only: what the climb check compared since the last call with reset (squared units per frame).
struct CheckStats { unsigned checks = 0, under = 0; float minSq = 0, maxSq = 0, limitSq = 0; };
CheckStats TestStats(bool reset);
void SetTestSimFps(float fps);  // dev climbsim=<fps>: the stuck checks as at that frame rate, 0 = off
bool MoveFix();
void SetMoveFix(bool on);
}  // namespace fixes::climb
