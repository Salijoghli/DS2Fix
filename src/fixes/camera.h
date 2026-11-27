#pragma once

namespace fixes::camera {
void Install();
void Reload();            // re-read settings (menu)
bool AimChangeEnabled();  // [Camera] AimChange (the menu greys out the strength slider while off)
// True while the camera is a cinematic one (scripted cinematic, animated cutscene) or the NPC dialogue camera, as
// sampled from the game's own camera this frame or the last few; false when the camera hasn't been read lately.
// Any thread.
bool ScriptedCameraActive();
}
