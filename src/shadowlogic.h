#pragma once
// Sun cascade near plane probe (fixes/shadows.cpp, graphics self-test): pure logic, unit-tested.
//
// The game fits each sun cascade's depth range to the view slice's eight corners only (near = the nearest corner
// minus 18 units, clamped at 0), so a caster on the sun side of the slice's nearest corner (a cliff or canyon wall
// above the part of the view it shades) lies in front of the near plane and is clipped out of the shadow map: its
// shadow would go, depending on where the camera looks. The graphics self-test pulls the near plane back toward the
// shadow camera (20000 units sunward of the slice's centre, inside the game's own caster culling box) for a
// comparison frame. Measured at the reported spot (2026-12-10): no difference, so the game keeps its near plane.
namespace shadowlogic {

// The near plane to use, distance from the shadow camera along the light: the game's value pulled back by `pull`
// units, never behind the shadow camera (0). pull <= 0 or a bad value keeps the game's near plane.
inline float PulledNear(float gameNear, float pull) {
    if (!(gameNear > 0.0f) || !(pull > 0.0f)) return gameNear;  // also NaN
    return gameNear > pull ? gameNear - pull : 0.0f;
}

}  // namespace shadowlogic
