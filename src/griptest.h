#pragma once
// Deathgrip probe: what the game knows (and shows) near something Deathgrip can grab. Inactive unless the flag file
// DS2Fix_griptest is in the game folder at launch: then it deletes the flag file and, once Death has been in gameplay
// for 2 s (plus "delay=<s>"), logs "GripTest:" lines on every change of:
//   - the Deathgrip gear's target record (what the game's GhostHookConditional tests: type +0x4A0, valid +0x520),
//     with the record's bytes (+0x490..+0x528) and the class names of the objects it points to;
//   - the player's active context type (PlayerContextMan +0xD0: the interact prompt; 0 = none);
//   - the aim camera's reticle step: the aimed item's class, the reticle state (the game's Reticle_Init argument,
//     which changes the reticle's look over a target) and the game's reticle scale;
//   - the active gear (radial slot) and whether DS2Fix has Soul Splitter selected.
// Use: load a save next to the creatures (or any Deathgrip point to compare), walk up to one, aim at it with Deathgrip
// (right mouse), pull it; also stand next to a normal Deathgrip point. "timeout=<s>" (default 600). Ends with
// "GripTest: RESULT LOGGED <summary>" (target types seen with their classes).
// "pull=<n>": the probe itself middle-clicks (up to n times, 4 s apart) as soon as the record holds a target with
// Deathgrip or Soul Splitter selected, and logs whether Death zipped (a "GhostHook - ..." move state within 3 s), split
// (Soul Splitter used) or neither ("GripTest: pull N result DEATHGRIP|SPLIT|NOTHING", "SHOT pull_N").
#include <string>

namespace griptest {
// After fixes::gun and gearscroll. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace griptest
