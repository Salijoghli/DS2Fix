#pragma once

namespace fixes::camera {
void Install();
void Reload();            // re-read settings (menu)
bool AimChangeEnabled();  // [Camera] AimChange (the menu greys out the strength slider while off)
// True while the camera is a cinematic one (scripted cinematic, animated cutscene) or the NPC dialogue camera, as
// sampled from the game's own camera this frame or the last few; false when the camera hasn't been read lately.
// Any thread.
bool ScriptedCameraActive();
// Graphics self-test only (gfxtest.cpp): turn the rendered view in place by yaw (around world Z, + = left) and pitch
// (+ = up), in degrees, on top of whatever the camera does. Only the copy of the camera matrix that rendering reads
// is changed, never the camera state, so it can't accumulate and nothing in the game moves. Any thread.
void SetTestView(bool on, float yawDeg = 0.0f, float pitchDeg = 0.0f);
// Rendered-view matrices seen with the test view applied (counts up; the test checks the turn actually happened).
unsigned TestViewApplied();
// The game's own rendered view direction (before any test turn), in degrees: yaw around world Z (atan2 of the
// forward vector), pitch above the horizon (negative = looking down). False until a gameplay frame was seen.
bool GameView(float& yawDeg, float& pitchDeg);
}
