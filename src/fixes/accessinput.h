#pragma once
// Accessibility input options (Mod Settings > Controls > Accessibility and the Controller tab; [Controls], [Controller]
// in DS2Fix.ini). All off by default. See accessinput.cpp; the decisions are in accessinputlogic.h (unit tested).
#include <cstdint>

namespace fixes::accessinput {
void Install();  // after gamestate, gearscroll, keymove and enemyinfo
void Reload();   // re-read the settings (menu)
// [Controller] Remap is on: the Controller tab's button rows can be changed (else greyed out, Setting::enabled). Any
// thread.
bool RemapOn();

// Aim assist, called by the aim camera's update (camera.cpp) before the game's step: eases the aim camera's yaw /
// pitch (`yawPitch` = TargetCameraState +0xA0 / +0xA4) toward the enemy under or next to the aim reticle. `prevOut` is
// the camera matrix the state built last (rows right, up, back, position); pitch stays within minPitch .. maxPitch.
// Game thread.
void AimAssist(float* yawPitch, const float* prevOut, float dt, float minPitch, float maxPitch);
}  // namespace fixes::accessinput
