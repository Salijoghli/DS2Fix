#pragma once
// Deathgrip swing probe (player report: at 20-40 FPS, Deathgrip "swing points" make Death wall-run or swing backwards /
// sideways, never forward; docs/development.md "Deathgrip swing points at low frame rates"). Inactive unless the flag
// file DS2Fix_swingtest is in the game folder at launch: then it deletes the flag file and, after `delay` seconds of
// gameplay (default 3), runs `runs` tries (default 2) at each gameplay frame cap in `caps` (default 60,20,alt; "alt" =
// a cap that changes between `alt=<low>/<high>` (default 20/40) every `altframes` frames (default 3), the player's
// "jumps between 20 and 40"). Each try:
//   1. puts Death at `place=x,y,z` (setPosition) facing `face=x,y,z` (default the first of `nubs`); with `camera=1`
//      first turns the camera (mouse moves) to look along place -> face (plus `camoff=<deg>`), as a player would;
//   2. from `click` seconds on (default 0.3) presses the gear button (GameplayInput 0x1B, middle mouse by default; held
//      3 frames) whenever the game has a Deathgrip target in reach and Death is not zipping / grabbing (0.35 s apart),
//      (`mash=1`: whenever Death is not zipping / grabbing, target or not, as a player pressing it through the swing),
//      holding Forward with `forward=1` (`forward=both`: the first half of the tries without, the second half with);
//   3. logs every move state change ("SwingTest: ... state A -> B") with Death's position, the nearest of `nubs`
//      (x,y,z;x,y,z;...) and the Deathgrip target, and per frame while a GhostHook / BeamNub state runs: dt, position,
//      heading and distance to the target;
//   4. ends after `runtime` seconds (default 6) or when Death is 1500 units below `place`; logs the states seen, the
//      nubs grabbed ("Traversal BeamNub Grab Ceiling" entered next to them) and how many zips ended some other way.
// "SwingTest: RESULT PASS" when every cap grabbed as many nubs as the first cap, FAIL otherwise (with the numbers),
// SKIP when no try at the first cap grabbed a nub. Zero cost without the flag file.
// More options (2026-12-10):
//   hitch=<ms>[,..] + hitchat=zip|pregrab|grab|jump|wallrun[,..]: one long frame (Sleep on the game thread) per try at
//      that moment (mid-zip = 3rd zip frame, pregrab = zipping with the target within `pregrab=<units>` (220), grab =
//      first hook grab frame, jump = 3rd CeilingJump frame, wallrun = 5th wall run frame); try n uses hitch
//      n % count and moment n / count; `runs` defaults to hitches x moments; `hitchnth=<n>`: at the n-th time
//      the moment comes (3 = the third hook's zip / jump). The engine clamps dt to 0.1 s, so any
//      hitch is one 0.1 s step for the game.
//   jumpat=<s>: press Jump that long into each try (run at a wall with forward=1: a wall run where the wall allows one).
//   pad=1 (+ padgear=rt|lt|rb|lb|a|b|x|y, default rt, the game's gear button; padstick=<0..1>): a virtual
//      XInput pad in slot 0 instead of keyboard / mouse (input::SetFakePad). Plugged in at startup (InstallEarly)
//      because the game looks for pads only then; the camera is turned with its right stick.
// Before each try Death is held at `place` until he is out of any hook / traversal state (max 4 s): a try started in
// one carries the old state's target direction over. A new DS2Fix_swingtest dropped in the game folder after the
// RESULT line starts another round with its own options (other places: dev.py goto first).
// Example (Kingdom of the Dead ceiling hook chain, Z2_OS_RN02a): see docs/test-recipes.md "Deathgrip swing points".
#include <string>

namespace swingtest {
// After fixes::gearscroll, fixes::cutsceneskip and fixes::framelimiter.
void Install(const std::wstring& gameDir);
// In DllMain right after input::InstallEarly: with `pad=1` in the flag file, plugs the virtual pad in before the game
// looks for pads (it does so once at startup, 0x140744D25). Reads the file only.
void InstallEarly(const std::wstring& gameDir);
}  // namespace swingtest
