#pragma once
// Camera pause freeze (fixes/camera.cpp): while the game is paused (pause menu, menus over gameplay, photo mode's
// freeze, Alt+Tab with the game paused) its camera states don't run, so the game's camera matrix stays the same bit for
// bit. DS2Fix's camera changes on the rendered matrix (aim side offset, jump hold and landing, height / side offset)
// decide from time and from "the camera state ran recently" tests, which would read the pause as the end of aiming
// or of a hold and move the view behind the menu, then again on resume. Instead, a frame whose game matrix equals the
// last one gets the last rendered matrix back as it was (nothing recomputed), and the time the view stood frozen is
// left out of the camera clock (Now), so eases, holds and landings carry on after the pause exactly where they were.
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

    // The camera clock: real time minus the time the view stood frozen.
    double Now(double real) const { return real - paused; }

    // One rendered gameplay frame at real time `real` with the game's matrix `m`. `allowed`: freezing makes sense now
    // (gameplay camera, no camera editor, no cinematic). True = frozen: the caller copies `out` into its matrix and
    // skips its corrections. On the first live frame after a freeze, `resumed` is set.
    bool Step(double real, const float* m, bool allowed, bool& resumed) {
        resumed = false;
        bool same = allowed && have && std::memcmp(m, game, sizeof game) == 0;
        if (same) {
            if (last >= 0 && real > last) paused += real - last;
            frozen = true;
        } else if (frozen) {
            if (last >= 0 && real > last) paused += real - last;  // up to this frame the view stood still
            frozen = false;
            resumed = true;
            ++resumes;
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
