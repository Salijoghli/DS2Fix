#pragma once
#include <cstdint>

namespace fixes::fov {
void Install();
void Reload();  // re-read settings (menu)
// True while World `world`'s active camera state is a cinematic one (AttachObjectCameraState: scripted cinematics,
// AnimCameraState: animated cutscene cameras). Game thread. False before Install() resolved the classes.
bool IsCinematicCamera(uintptr_t world);
}
