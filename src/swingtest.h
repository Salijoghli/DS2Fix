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
// Example (Kingdom of the Dead ceiling hook chain, Z2_OS_RN02a): see docs/test-recipes.md "Deathgrip swing points".
#include <string>

namespace swingtest {
// After fixes::gearscroll, fixes::cutsceneskip and fixes::framelimiter.
void Install(const std::wstring& gameDir);
}  // namespace swingtest
