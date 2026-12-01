#pragma once
#include <cstdint>

namespace fixes::fov {
void Install();
void Reload();  // re-read settings (menu)
// The scale in use right now ([FOV] Scale, or the camera editor's preview). Any thread.
float Scale();
// Camera editor: use `scale` (clamped to 0.5..2.5) from the next frame on without writing DS2Fix.ini. The next Reload()
// reads the ini again. Any thread.
void SetScaleLive(float scale);
// True while World `world`'s active camera state is a cinematic one (AttachObjectCameraState: scripted cinematics,
// AnimCameraState: animated cutscene cameras). Game thread. False before Install() resolved the classes.
bool IsCinematicCamera(uintptr_t world);
// The vertical FOV (degrees) the game got from World::GetFOV last time while a camera existed: DS2Fix's scale applied,
// or the camera's own value in cutscenes. What the frame's projection is built from. 0 before the first call. Any thread.
float RenderedFov();
// Photo mode: the near plane is at most `limit` (game units) from the next frame on; 0 = the game's own. Any thread.
void SetNearLimit(float limit);
float RenderedNear();  // the near plane the game got last time (0 before the first call)
bool NearHooked();
// For the graphics self-test.
struct State {
    bool hooked;
    float scale;        // as applied
    float cameraDeg;    // the game camera's own FOV (last call)
    float renderedDeg;  // what the game got back (last call)
    bool cinematic;     // last call was a cinematic camera (only looked up while scaling)
    uint32_t calls;     // calls with a camera
};
State GetState();
}
