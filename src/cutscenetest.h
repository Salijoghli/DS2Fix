#pragma once
// Probe for the in-game scene skip ([CutsceneSkip]; one section of a combined test session). Inactive unless the flag
// file DS2Fix_cutscenetest is in the game folder at launch: then it deletes the flag file, waits for in-engine scenes
// the game gives no skip for (any main DSCinematic without the Skippable flag, e.g. a camera pan to a door) and skips
// them itself, logging "CutsceneTest:" lines:
//   scene 1: presses the skip key ([CutsceneSkip] Key) 1.2 s into the scene, as a player would;
//   scene 2: presses Enter twice (2.4 s and 3.0 s in): the game's own skip prompt ("Skip" after the first press,
//            confirmed by the second), which DS2Fix switches on for these scenes;
//   scene 3: presses Esc 1.2 s in (skips at once), then Esc again right after the skip (inside the post-skip guard);
//   scene 4: the internal skip request, no key;
//   scene 5: Enter 2.4 s in (the game's prompt), then Esc 0.6 s later, passed to the game (cutsceneskip::SetEscToGame,
//            as Esc is in the game's own cutscenes): it confirms the prompt and is held 0.3 s, so it is let go after
//            the scene ended; the release must be kept from the game (cutsceneskip::EndGuardKept counts up) and the
//            pause menu must not open (F2 Dev > Testing "Esc / Start after a scene" off reproduces the v0.6.0 bug);
// and for each: the fast-forward ran to the scene's end (timed script events fired on the way), the instance stopped,
// the level script's CinematicModule was told a normal finish (onCinematicComplete, not onSkipped) and the camera went
// back to gameplay, and the pause menu did not open in the 1.5 s after the skip (the skipping press must never reach
// the game), and once the scene's natural end has passed (+1 s, the control-back watch) Death is not in a scripted
// walk / cinematic idle (the scripted move states ended and control given back are logged per scene). The Z4_LD_08
// boss intro (Intro_Cine, the v0.6.0 stuck walk) is reached with a DS2Fix_devtest recipe (docs/development.md, "How
// the in-game scene skip works"). A scene too short for its press (it ends first) is noted and the next one is used.
// After the last scene: "CutsceneTest: RESULT PASS|FAIL ...".
// Needs: a scene to be triggered while the probe runs (it waits as long as it takes; the user's save is in a Kingdom
// of the Dead dungeon, Z2_MD2, whose rooms have many: e.g. the chain elevator in room 3, Z2_MD2_Rm03_Elevator_Lift_Cine
// 11 s, or the room 2 wall, the room 5 bridge, the room 7 general reveal), [CutsceneSkip] Enabled = 1 and the game
// window in the foreground. Flag file content "scenes=<n>" sets the number of scenes (1-5, default 3), "first=<n>" the
// mode of the first one (1-5, default 1; "first=5" runs only the Esc-confirms-the-prompt scene).
#include <string>

namespace cutscenetest {
// After cutsceneskip. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace cutscenetest
