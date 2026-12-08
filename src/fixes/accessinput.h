#pragma once
// Accessibility input options (Mod Settings > Controls > Accessibility and the Controller tab; [Controls], [Controller]
// in DS2Fix.ini). All off by default. See accessinput.cpp; the decisions are in accessinputlogic.h (unit tested).
#include <cstdint>

namespace fixes::accessinput {
// Not checked in game yet: while false a feature's hook / per-frame work is not installed, its [Controls] values in
// DS2Fix.ini are ignored and its Mod Settings rows are greyed out. Set each to true once it has been checked in game.
// Controller remapping (the Controller tab, [Controller]) follows kRemapAvailable; its AutoRun target also needs
// kAutoRunAvailable.
constexpr bool kLockOnToggleAvailable = false;  // [Controls] LockOnToggle (controller)
constexpr bool kHoldToMashAvailable = false;    // [Controls] HoldToMash
constexpr bool kAimAssistAvailable = false;     // [Controls] AimAssist
constexpr bool kAutoRunAvailable = false;       // [Controls] AutoRunKey, the AutoRun target of a controller button
constexpr bool kCameraKeysAvailable = false;    // [Controls] CameraLeftKey / CameraRightKey / CameraKeySpeed
constexpr bool kRemapAvailable = false;         // [Controller]: the master switch, every button row, SwapSticks
inline bool LockOnToggleAvailable() { return kLockOnToggleAvailable; }
inline bool HoldToMashAvailable() { return kHoldToMashAvailable; }
inline bool AimAssistAvailable() { return kAimAssistAvailable; }
inline bool AutoRunAvailable() { return kAutoRunAvailable; }
inline bool CameraKeysAvailable() { return kCameraKeysAvailable; }
inline bool RemapAvailable() { return kRemapAvailable; }

void Install();  // after gamestate, gearscroll, keymove and enemyinfo
void Reload();   // re-read the settings (menu)
// [Controller] Remap is on (and remapping is available): the Controller tab's button rows can be changed (else greyed
// out, Setting::enabled). Any thread.
bool RemapOn();

// Aim assist, called by the aim camera's update (camera.cpp) before the game's step: eases the aim camera's yaw /
// pitch (`yawPitch` = TargetCameraState +0xA0 / +0xA4) toward the enemy under or next to the aim reticle. `prevOut` is
// the camera matrix the state built last (rows right, up, back, position); pitch stays within minPitch .. maxPitch.
// Game thread.
void AimAssist(float* yawPitch, const float* prevOut, float dt, float minPitch, float maxPitch);
}  // namespace fixes::accessinput
