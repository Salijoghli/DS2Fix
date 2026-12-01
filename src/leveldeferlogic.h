#pragma once
// Decisions of the level-up hold (src/fixes/leveldefer.cpp), kept pure for the unit tests.

namespace leveldeferlogic {

// Seconds a level-up stays held after the last frame with a cutscene / NPC dialogue camera. The scene's own finish
// (CinematicModule onCinematicComplete -> quest objective -> XP) runs in the frame the camera is handed back, and the
// script goes on with spawns, quest updates and an autosave over the next half second (Z3_MQ1_Archon_VSM).
inline constexpr double kSettleSeconds = 1.5;

// Hold back a level-up that addExperience is about to make?
//   bypass          a level-up asked for on purpose (cheats Level up buttons, the held one being applied)
//   testHold        the in-game probe forces the hold
//   scriptedNow     cutscene or NPC dialogue camera this frame (camera::ScriptedCameraActive)
//   sinceScripted   seconds since the last frame that had one (< 0 = none seen yet)
inline bool ShouldHold(bool bypass, bool testHold, bool scriptedNow, double sinceScripted) {
    if (bypass) return false;
    if (testHold || scriptedNow) return true;
    return sinceScripted >= 0 && sinceScripted < kSettleSeconds;
}

// Apply a held level-up now? Only in plain gameplay (no menu, pause, loading; gamestate::InGameplay) once the hold
// itself is over.
inline bool ShouldApply(bool pending, bool inGameplay, bool hold) { return pending && inGameplay && !hold; }

}  // namespace leveldeferlogic
