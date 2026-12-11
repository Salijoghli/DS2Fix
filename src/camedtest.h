#pragma once
// Probe for the live camera editor (menu/cameditor.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_camedtest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s (plus "delay=<s>"), runs the check and logs "CamEdTest:" lines:
//   1. reads DS2Fix.ini (bytes) and the live values; then the hand-off from the Mod Settings page twice: Esc (pause
//      menu), its Mod Settings row, then the "Camera editor" row's action, first with the Esc presses (F2 Testing
//      switch off: the reference, the pause menu shows), then with direct closing (switch on): every frame from the
//      row to the open editor is logged (pause list draws, how many visible) and captured
//      (DS2Fix_camedtest_captures\burst_<tag>_NNN.bmp); direct closing must draw no visible pause list frame, send no
//      Esc, close the page and the list by their own Back and leave the same state as the Esc presses (window,
//      pause, input block, cursor). "frommenu=0": the editor opened from gameplay instead. The editor must be open
//      within 20 s, with the HUD hidden and the opened values = the live ones;
//   2. per value (FOV, distance, height, side offset, shake) moves it with the editor's own
//      coarse steps to its minimum, then its maximum (ends it is already at are skipped), waits for the camera to get
//      there and checks what the game uses: FOV = the rendered FOV (World::GetFOV readback against the camera's own
//      FOV scaled), distance = the on-foot max distance returned and the camera's distance to Death's focus point
//      (shorter at the minimum; longer at the maximum unless a wall stops it: noted, not failed), height / side = the
//      rendered camera position against the game's own, aim / shake = the factor their hooks read (they only show
//      while aiming / on a shake); a screenshot each (DS2Fix_camedtest_captures\NN_<value>_<end>.bmp, with the
//      panel), then the value goes back to the opened one;
//   3. the orbit preview (35 deg around Death, then 25 deg up) and the world freeze (pause count held, rendered FOV
//      still changes while frozen, whether the camera's distance update runs; released again);
//   4. DS2Fix.ini unchanged so far, then Cancel (as Esc): the editor closes, the live values are exactly the opened
//      ones, the rendered FOV and offsets are back, the HUD, freeze and input block are released, and DS2Fix.ini is
//      unchanged byte for byte;
//   5. direct closing from the F2 menu's row, over the pause menu and over the Mod Settings page (each cancelled
//      again);
//   6. (unless "appear=0") "Appearance..." the same four ways (Esc presses from the page as the reference, then direct
//      closing from the page, the F2 menu over the pause menu and over the page): no visible pause list frame on the
//      way, no Esc, the page / list closed by their own Back, the inventory with the catalog open by itself and the
//      same state as the Esc way's; then the inventory is closed with Esc and the state compared again.
//   "CamEdTest: RESULT PASS|FAIL|SKIP".
// Needs: Death standing on open ground (no wall right behind the camera, no rail camera), no enemies close by, and the
// game window in the foreground or a test session (Esc is sent with input::Send).
#include <string>

namespace camedtest {
// After camera, fov, hud and the menu. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace camedtest
