#pragma once
// Whole view darkening for about a second while the camera moves inside an area's ambient light volume (the Weeping
// Crag ride, Z1_OS_06): the volume's stencil marking misses most of the screen for some camera positions. With the
// camera inside a volume, DS2Fix draws that volume's ambient without the stencil test. See envvolume.cpp and
// src/envvolumelogic.h.
namespace fixes::envvolume {
void InstallEarly();  // before the device exists (sets d3d9hook's draw filter)
// F2 Testing switch until the user has confirmed it (on by default; not saved).
bool Enabled();
void SetEnabled(bool on);
// Ambient draws drawn without the stencil test so far (checks).
unsigned Applied();
// The Tree of Death entrance: a zone of another type seen through a doorway (the interior from outside, or the
// outside from inside) no longer switches the whole view's lighting (ambient, sun shadow) as the camera turns.
void Install();
bool DoorEnabled();  // F2 Testing switch until the user has confirmed it (on by default; not saved)
void SetDoorEnabled(bool on);
unsigned DoorSkipped();  // zones behind a doorway left out so far (checks)
}  // namespace fixes::envvolume
