#pragma once
// Esc / Start after a scene (src/fixes/cutsceneskip.cpp): the press that skips a scene must not also open the pause
// menu once the scene is over. Pure, unit tested (tests/test_cutsceneskip.cpp) without a game.
//
// The game acts on the pause key's release (a lone release is enough: menus take one as Back). A press made
// while a scene runs (the game's own skip prompt, a dialogue, a video) reaches the game and does its job there; when
// its release only comes after the scene has ended, that release would open the pause menu in gameplay. So:
//   - a release whose press came during a scene, arriving after the scene ended, is kept from the game. The game then
//     still thinks the key is held: that is "owed" and settled later, at a moment a release does nothing (the next
//     scene or loading screen), or by the player's next press (the game gets that press and its release as usual);
//   - a press within kAfterEnd of a scene end, when the key was pressed in that scene within kRecent of its end (or
//     was still held), is taken as more of the same skip (mashing) and kept from the game with its release;
//   - anything else passes: a new press after the release opens the pause menu as usual.
// One Guard per key: Esc on the keyboard (events), Start on each controller (polled state).

namespace escguard {

constexpr double kRecent = 0.5;     // a press this long before a scene ended counts as part of skipping it
constexpr double kAfterEnd = 0.3;   // presses this soon after such an end are still the skip (mashing)
constexpr double kLostAfter = 0.5;  // the key physically up this long without a release event: the release was lost

struct Guard {
    bool down = false;          // the key is held (events / polls seen)
    bool pressInScene = false;  // the current or last press came while a scene ran
    bool swallowing = false;    // the current press is kept from the game (and its release)
    bool owed = false;          // the game saw the press but not the release: it thinks the key is still held
    double pressAt = -1e9, endAt = -1e9, upSince = -1;
    bool recentAtEnd = false;   // the last scene end came with the key held or pressed within kRecent before it
    bool sceneWas = false;

    // Scene state (cinematic / dialogue camera, video), every frame.
    void Scene(bool active, double now) {
        if (sceneWas && !active) {
            endAt = now;
            recentAtEnd = pressInScene && (down || now - pressAt <= kRecent);
        }
        sceneWas = active;
    }
    // A press (auto-repeat while held included). True = the game gets it.
    bool Press(double now, bool scene) {
        if (down) return !swallowing;  // auto-repeat
        down = true;
        upSince = -1;
        pressAt = now;
        pressInScene = scene;
        swallowing = !scene && recentAtEnd && now - endAt <= kAfterEnd;
        if (!swallowing) owed = false;  // the game gets this press, and later its release
        return !swallowing;
    }
    // A release. True = the game gets it.
    bool Release(double /*now*/, bool scene) {
        if (!down) return true;  // no press seen (blocked, lost): let it through
        down = false;
        upSince = -1;
        if (swallowing) {
            swallowing = false;
            return false;
        }
        if (pressInScene && !scene) {
            owed = true;
            return false;
        }
        return true;
    }
    // Polled state (a controller button): feeds Press / Release from its edges. True = report it held to the game.
    bool Poll(bool held, double now, bool scene) {
        if (held && !down) Press(now, scene);
        else if (!held && down) Release(now, scene);
        return GameSeesDown();
    }
    bool GameSeesDown() const { return (down && !swallowing) || owed; }
    // Physical state check (keyboard: a release can be lost to a focus change). Up for kLostAfter without a release
    // event: forget the press.
    void Physical(bool held, double now) {
        if (!down || held) {
            upSince = -1;
            return;
        }
        if (upSince < 0) upSince = now;
        else if (now - upSince >= kLostAfter) {
            down = swallowing = false;
            upSince = -1;
        }
    }
    // The game forgot its held keys (focus lost).
    void GameCleared() { owed = false; }
    // True once: give the game its owed release now (safe = a scene or loading screen is on; the key must be up).
    bool Settle(bool safe) {
        if (!owed || !safe || down) return false;
        owed = false;
        return true;
    }
};
}  // namespace escguard
