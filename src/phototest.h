#pragma once
// Probe for photo mode (menu/photomode.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_phototest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s (plus "delay=<s>"), runs the check and logs "PhotoTest:" lines:
//   1. notes the FOV, rendered FOV, HUD and camera; holds Esc (pause menu), checks the pause menu offered "Photo mode",
//      and chooses that row (menu::native::TestChoosePhotoRow, as a click): the game resumes and photo mode opens;
//   2. photo mode up: world frozen, shader time held, HUD hidden, input blocked, the rendered view is the free camera;
//      two back-buffer reads 0.5 s apart with the camera still are the same picture (rain, water, grain all still);
//      as if the window lost focus: photo mode stays, frozen, no input read; focus back: input read again;
//   3. moves and turns the camera, FOV +0.3, sepia, strong vignette, Death hidden: the rendered camera is the moved
//      one, the rendered FOV changed, the filter pass draws and none of Death's / his weapons' / a held gun's mesh
//      parts is in a scene (render object scene pointers read back); G off (with teal and orange, brightness /
//      contrast / saturation up, medium grain: drawn) puts every part back into its own scene, G on takes them out;
//   4. a screenshot: a PNG in Pictures\DS2Fix photos (signature checked, then deleted);
//   5. exits as Esc: the pause menu is back, no freeze, shader time running, HUD as before, FOV as before, no filter pass, Death's parts
//      back in their scenes, free camera off;
//      then Esc resumes: input free, rendered FOV and camera back where they were. "PhotoTest: RESULT PASS|FAIL|SKIP".
// Needs: the game window in the foreground (Esc is sent with SendInput), no enemies close by.
#include <string>

namespace phototest {
void Install(const std::wstring& gameDir);  // zero cost without the flag file
}  // namespace phototest
