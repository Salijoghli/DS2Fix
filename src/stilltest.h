#pragma once
// Probe for the still picture behind the pause menu (fixes/pausestill.cpp). Inactive unless the flag file
// DS2Fix_stilltest is in the game folder at launch: then it deletes it, waits for gameplay plus `delay=<s>` (default 5)
// and:
//   1. opens the pause menu with Esc (held across frames, like a key press) and waits 2.5 s: one copy taken, the copy
//      shown since (frames counted), SHOT still_on; the frame as presented (menu included) read back into a 64x36 grid
//      of luminance; GPU % (nvml) over 2 s;
//   2. switches the still off: live frames again within 0.5 s, SHOT still_off, the same read-back and GPU %; the two
//      pictures must match (mean difference under 2 of 255, no cell over 24; the top left corner left out, where
//      performance overlays print their changing numbers): the copy is the world as drawn, the menu
//      and its darkening are the same over it;
//   3. on again: a new copy, shown;
//   4. `res=<w>x<h>` (optional): changes the resolution the way the options slider does while the menu stays open:
//      live frames, a new copy at the new size (back buffer size), shown; then back to the first size and the same;
//   5. Esc closes the menu: live frames at once, nothing shown from the copy.
// Logs "StillTest:" lines, "StillTest: RESULT PASS|FAIL|SKIP". Leaves the switch on. Needs a save in gameplay and the
// game window in front, or a test session (the game may be in the background).
#include <string>

namespace stilltest {
void Install(const std::wstring& gameDir);  // after fixes::pausestill
}  // namespace stilltest
