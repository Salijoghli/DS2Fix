#pragma once
// Aim pitch probe (fixes/camera.cpp "Aim higher", aimpitchlogic.h). Inactive unless the flag file DS2Fix_aimpitchtest
// is in the game folder at launch: then it deletes the flag file and, once Death has been in gameplay for 2 s (plus
// "delay=<s>"), aims with the current gear like a player (holds the aim key: AIMMODE on foot, the gun's aim key with a
// pickup gun), moves the mouse up for "secs=<s>" (default 3), holds still, fires once ("fire=0" skips it) with the fire input
// read from the input map while aiming (the gear button GAMEPLAY_POWERATTACK, middle mouse by default; the gun's fire
// in input context 6), moves the mouse down for longer, then lets go of the aim key. At the shot it logs the player's
// aim yaw / pitch (+0xA70 / +0xA74, what the gear / weapon fire code builds its direction from) against the view; if
// the aim camera stops (the aim ended) it says so and presses the aim key again, so no stale sample is used. "AimPitchTest:" lines every 0.25 s while it moves and
// at each stop: the aim camera's pitch (game units: 90 = level), the camera matrix's pitch, the game's aim ray (the
// reticle's direction, one frame behind the view), the limits (the desc's, the one used, the orbit's), the camera's
// height above Death's feet and distance from the focus point, and how often only the view turned.
// SHOT lines (screenshot now): aimpitch_start, aimpitch_top, aimpitch_fire1 / aimpitch_fire2 (0.15 / 0.5 s after the
// shot: the projectile, Deathgrip line or portal against the reticle), aimpitch_bottom.
// "off" = aim higher off for the session (the game's limits, to compare); "up=<deg>" = the up limit for the session.
// Gear: set it first, e.g. DS2Fix_devtest "gear=redemption" (or deathgrip, voidwalker) and "god=1".
// Ends with "AimPitchTest: RESULT PASS|FAIL|SKIP <summary>": PASS = the top pitch reached the limit used (within 1
// degree), the aim ray matched the view at rest and the player's aim at the shot matched the view (within 1.5
// degrees), the aim never ended, the bottom sample is live, and the camera never went under kFloor - 5 above Death's
// feet while only the view turned.
#include <string>

namespace aimpitchtest {
// After fixes::camera and keybinds. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace aimpitchtest
