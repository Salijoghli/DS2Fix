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
//      then Esc resumes: input free, rendered FOV and camera back where they were.
//   Effects on Death throughout: the effects in his / his weapons' effect sets are counted at entry; with Death hidden
//   every one of them is not drawn (each effect's not-drawn byte read back); after G off and after leaving, exactly the
//   ones the game itself had not drawn at entry are not drawn.
//   6. with "gear=deathgrip,voidwalker" (also redemption, interdiction): per gear, selects it in gameplay with the game's
//      own setter, waits 2 s, opens photo mode from the pause menu with the prompts hidden and logs
//      "PhotoTest: SHOT photo_<gear>_shown", hides Death (effects not drawn) "SHOT photo_<gear>_hidden", the F2 switch
//      off (effects drawn again, Death still hidden) "SHOT photo_<gear>_effects_only", on again (hidden), as a focus
//      loss and back (still hidden), leaves (effects as at entry) and resumes: "SHOT photo_<gear>_back". Each SHOT waits
//      3 s for the session's screenshot. The gear selected at the start is selected again at the end.
//   "PhotoTest: RESULT PASS|FAIL|SKIP".
// Needs: the game window in the foreground or a test session (Esc is sent with input::Send), no enemies close by; for 6, the gear owned
// (e.g. a DS2Fix_devtest with gear=all).
#include <string>

namespace phototest {
void Install(const std::wstring& gameDir);  // zero cost without the flag file
}  // namespace phototest
