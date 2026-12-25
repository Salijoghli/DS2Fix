#pragma once
// Whole view darkening for about a second while the camera moves inside an area's ambient light volume (the Weeping
// Crag ride, Z1_OS_06): the volume's stencil marking misses most of the screen for some camera positions. With the
// camera inside a volume, DS2Fix lets that volume's stencil test pass everywhere. See envvolume.cpp and
// src/envvolumelogic.h.
namespace fixes::envvolume {
void InstallEarly();  // before the device exists (sets d3d9hook's draw filter)
// F2 Testing switch until confirmed (on by default; not saved).
bool Enabled();
void SetEnabled(bool on);
// Ambient draws changed so far (checks).
unsigned Applied();
// An ambient volume whose cube maps are missing (a 2D stand-in on stages 3 / 4) draws black over the volumes drawn
// before it; their order changes with the camera's yaw (a cave wall at Z2_OS_08_06 going black past one angle). Both
// of its draws are left out. F2 Testing switch until confirmed (on by default; not saved).
bool CubelessEnabled();
void SetCubelessEnabled(bool on);
unsigned CubelessSkipped();  // draws left out so far (checks)
// The game draws an ambient volume round the camera (its box reaching the near plane) as a screen quad that leaves
// everything right of x = 2500 pixels dark (Forge Lands, #8); DS2Fix makes it take the box path instead (Install()).
// Always on (confirmed in play 2026-12-20); dev sw=volbox=0 for comparisons.
bool BoxEnabled();
void SetBoxEnabled(bool on);
unsigned BoxForced();  // volumes sent down the box path so far (checks)
// The Tree of Death entrance: a zone of another type seen through a doorway (the interior from outside, or the
// outside from inside) no longer switches the whole view's lighting (ambient, sun shadow) as the camera turns.
void Install();
bool DoorEnabled();  // F2 Testing switch until confirmed (off by default; not saved)
void SetDoorEnabled(bool on);
unsigned long long LastShader();  // local test tools
unsigned DoorSkipped();  // zones behind a doorway left out so far (checks)
// The ambient volumes drawn since the last call with the camera inside (centre, c115), with the fix on or off, and
// how many of their draws the fix changed. Render thread (the darkening detector, at Present).
constexpr int kMaxFrameBoxes = 6;
struct Box {
    float centre[3], size[3];
};
int TakeFrameBoxes(Box* out, int max, unsigned& engaged);
// Diagnostic (dev envlog=<n>): log the set of ambient volumes drawn whenever it changes between frames, n lines at most.
void SetLogVolumes(int lines);
}  // namespace fixes::envvolume
