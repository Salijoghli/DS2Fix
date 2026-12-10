#pragma once
// Title timing probe. Inactive unless the flag file DS2Fix_titletest is in the game folder at launch: then it deletes
// the flag file (read in DllMain, before anything title-related starts) and plays the way from launch to gameplay like a
// player, timing each step (fixes/title's timeline). Every wait counts from when the screen showed:
//   press-any-key screen -> "wait=<s>" (default 6: a player looking at the screen) -> Space -> save list ->
//   "list=<s>" (default 1.5) -> Space (the highlighted first slot) -> autosave notification -> 1 s -> Space (Accept:
//   the load is asked for) -> main menu -> "menu=<s>" (default 1.5) -> Space (Continue) -> gameplay.
// Space only: Enter does nothing in these menus. A step that doesn't react gets Space again (three times, 3 s apart).
// Then "TitleTest: RESULT PASS|FAIL" with launch -> press-any-key, key -> save list, load asked -> main menu (the title
// load), main menu -> gameplay, key -> gameplay without the probe's own waits, and the LoadTimes lines of the title
// loads. FAIL = a step didn't come in time.
// "skip=1" (this run only, DS2Fix.ini untouched): Start in your last save; the probe presses nothing and times launch
// -> gameplay; PASS only when skip title itself got into the game (Shift / Esc must not be held). "settle=<s>" (with
// skip=1): how long after DS2Fix's startup is over skip title picks the save (default 1; compare 0, 1, 2).
// Keys go through input::Send: the game window must be in front, or a test session (also in the background). Loads the save in the first slot of the save list (the
// highlighted one) and Continues it, which autosaves: use a test save. Zero cost without the flag file.
#include <string>

namespace titletest {
// DllMain, before the hooks: reads (and deletes) the flag file and sets the run's options, so they are in place before
// anything title-related starts.
void InstallEarly(const std::wstring& gameDir);
// InitHooks: starts the probe's thread if the flag file was there.
void Install();
}  // namespace titletest
