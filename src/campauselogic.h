#pragma once
// Camera pause freeze (fixes/camera.cpp): while the game is paused (pause menu, menus over gameplay, photo mode's
// freeze, Alt+Tab with the game paused) its camera states don't run, so the game's camera matrix stays the same bit for
// bit. DS2Fix's camera changes on the rendered matrix (aim side offset, jump hold and landing, height / side offset)
// decide from time and from "the camera state ran recently" tests, which would read the pause as the end of aiming
// or of a hold and move the view behind the menu, then again on resume. Instead, a frame while the game is paused (its
// own pause count, fixes::framelimiter::Paused) whose game matrix equals the last one gets the last rendered matrix
// back as it was (nothing recomputed), and the time the view stood frozen is left out of the camera clock (Now), so
// eases, holds and landings carry on after the pause exactly where they were.
// The pause flag is required: in gameplay the game's matrix is bit-identical too whenever nothing moves (standing
// still, aiming without turning: the aim camera starts at DS2Fix's values, so it has nothing to blend). Freezing those
// frames (7cfa991) stopped the aim side offset from easing in (2026-12-03, reported in play: the aim side
// offset no longer eased in): every still frame returned the view from before the aim and reset the ease timer on the next live frame.
// Worse, the game reads its camera matrix more than once per frame (render view, picking, ...): every repeated read of
// a frame matched the first and counted as paused, so the camera clock stood still all through gameplay (ride lengths
// logged as "-0.0 s"; every jump after a lift ride left to the game's camera as "a jump on a moving lift"; a landing's
// release never timed out). With the pause flag, repeated reads in gameplay are live (the same corrections again).
// Pure; unit-tested in tests/test_campause.cpp.
#include <cstring>

namespace campause {

struct Freeze {
    float game[16] = {};  // the game's matrix of the last frame
    float out[16] = {};   // what was rendered for it (before the editor orbit / photo camera)
    bool have = false;
    bool frozen = false;   // the last frame was a frozen one
    double paused = 0;     // seconds left out of the clock
    double last = -1;      // real time of the last frame
    unsigned resumes = 0;  // frozen -> live transitions (log / tests)
    double heldFor = 0;    // seconds the view stood frozen in the freeze that ended at the last `resumed` (log)
    double pausedAtFreeze = 0;  // `paused` when the current freeze began

    // The camera clock: real time minus the time the view stood frozen.
    double Now(double real) const { return real - paused; }

    // One rendered gameplay frame at real time `real` with the game's matrix `m`. `allowed`: freezing makes sense now
    // (gameplay camera, no camera editor, no cinematic). `gamePaused`: the game's own pause count is up (pause menu,
    // menus, photo mode / camera editor freeze); a still camera in gameplay is never frozen. True = frozen: the caller
    // copies `out` into its matrix and skips its corrections. On the first live frame after a freeze, `resumed` is set.
    bool Step(double real, const float* m, bool allowed, bool gamePaused, bool& resumed) {
        resumed = false;
        bool same = allowed && gamePaused && have && std::memcmp(m, game, sizeof game) == 0;
        if (same) {
            if (!frozen) pausedAtFreeze = paused;
            if (last >= 0 && real > last) paused += real - last;
            frozen = true;
        } else if (frozen) {
            if (last >= 0 && real > last) paused += real - last;  // up to this frame the view stood still
            frozen = false;
            resumed = true;
            ++resumes;
            heldFor = paused - pausedAtFreeze;
        }
        last = real;
        if (!same) {
            std::memcpy(game, m, sizeof game);
            have = allowed;
        }
        return same;
    }

    // After the live frame's corrections: what was rendered (returned again while frozen).
    void Rendered(const float* m) { std::memcpy(out, m, sizeof out); }
};

}  // namespace campause
