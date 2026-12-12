#pragma once
// Still picture behind the pause menu (always on).
//
// The pause menu draws the whole frozen world every frame: the render thread runs the renderer's view render (vtable
// +0x98, 0x14076BD74: shadows, scene, lights, post chain) for a picture that doesn't change, and the driver and GPU
// work as in gameplay. With the switch on, once the pause menu has been open for a moment (pausestilllogic.h) the
// picture the view render leaves in its target is copied once; from then on the view render is skipped and the copy
// is put into that target instead, so the menu (drawn after it) appears over the same picture. Live rendering comes
// back as soon as anything else is in front (Options and the other sub-screens, F2, photo mode, the camera editor, a
// loading screen) or the device is reset / the back buffer changes size; a new copy is taken when the pause menu is
// alone again. The hook point is postfx's post chain detour (postfx.cpp calls BeforeView / AfterView).

struct IDirect3DDevice9;

namespace fixes::pausestill {
void Install();  // after framelimiter, gamestate and postfx

// postfx's view render detour, render thread. BeforeView: true = skip the game's view render (the copy was drawn).
// AfterView: after the view render and DS2Fix's own passes on its picture.
bool BeforeView(IDirect3DDevice9* dev);
void AfterView(IDirect3DDevice9* dev);

// On unless a test probe switches it off (stilltest compares against live frames, cputest stillab). Any thread.
bool Enabled();
void SetEnabled(bool on);

// For the CPU probe / checks: frames shown from the copy and copies taken since startup, and whether the copy is
// shown now.
struct Stats {
    unsigned long long shown = 0, captures = 0, failures = 0;
    bool showing = false;
};
Stats GetStats();
}  // namespace fixes::pausestill
