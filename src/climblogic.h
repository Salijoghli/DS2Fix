#pragma once
// Climbing / moving at high frame rates (docs/development.md, known bug #32, #33; fixes/climb.cpp applies it): the game's
// "stuck against something" checks compare the distance Death moved in ONE frame with a fixed squared distance. This is
// the frame-rate independent version of that threshold and a model of the counters the checks drive, free of game
// types so tests/test_climb.cpp can prove that 60 FPS and below behave exactly as in the game.
//
// The two checks (addresses in climb.cpp / patches.h):
//   climb (PlayerClimb):  move^2 < 1.5 -> ++stuck (max 20), else --stuck (not below 0); stuck > 10 locks the direction
//   move  (PlayerMove, PlayerFall, ledge grab, portal exit, ...): move^2 < 0.1 -> ++stuck, else stuck = 0;
//                         stuck > 10 sets the current state's "blocked" byte
// Both only run while the stick is pushed. DS2Fix scales the threshold with the frame's dt: threshold * Scale(dt).
#include <algorithm>
#include <cmath>

namespace climblogic {
constexpr float kRefFps = 60.f;         // the frame rate the game's thresholds were tuned for
constexpr float kClimbStuckSq = 1.5f;   // PlayerClimb's threshold (squared units per frame)
constexpr float kMoveStuckSq = 0.1f;    // the generic move states' threshold
constexpr int kLockAbove = 10;          // both checks lock / block when the counter is above this
constexpr int kClimbStuckMax = 20;      // the climb counter's cap

// Factor for a squared per-frame distance so it means the same speed at any frame rate: exactly 1 for frames of 1/60 s
// and longer (the game's own value, unchanged at 60 FPS and below), (dt * 60)^2 for shorter frames. Never above 1, so
// the fixed check is never stricter than the game's. dt <= 0 or NaN (no time passed): 0, nothing can look stuck.
inline float Scale(float dt) {
    if (!(dt > 0.f)) return 0.f;
    float k = std::min(1.f, dt * kRefFps);
    return k * k;
}
inline float ClimbStuckSq(float dt, bool fix) { return fix ? kClimbStuckSq * Scale(dt) : kClimbStuckSq; }
inline float MoveStuckSq(float dt, bool fix) { return fix ? kMoveStuckSq * Scale(dt) : kMoveStuckSq; }

// One frame of the climb check: the counter after a move of `moveSq` (squared units) against `thresholdSq`.
inline int ClimbStep(int stuck, float moveSq, float thresholdSq) {
    if (thresholdSq > moveSq) return std::min(stuck + 1, kClimbStuckMax);
    return std::max(stuck - 1, 0);
}
// One frame of the move check.
inline int MoveStep(int stuck, float moveSq, float thresholdSq) { return thresholdSq > moveSq ? stuck + 1 : 0; }

// A steady move at `speed` units/s for `seconds` at `fps` frames per second (dt = 1/fps each frame): the first frame
// (1-based) on which the check locks / blocks, 0 = never. climb = the climb check, else the move check.
struct Run {
    int lockFrame = 0;
    int maxStuck = 0;
};
inline Run Simulate(bool climb, float speed, float fps, float seconds, bool fix) {
    Run r;
    float dt = 1.f / fps;
    float move = speed * dt;
    float moveSq = move * move;
    int frames = static_cast<int>(std::lround(seconds * fps));
    int stuck = 0;
    for (int i = 1; i <= frames; ++i) {
        float th = climb ? ClimbStuckSq(dt, fix) : MoveStuckSq(dt, fix);
        stuck = climb ? ClimbStep(stuck, moveSq, th) : MoveStep(stuck, moveSq, th);
        r.maxStuck = std::max(r.maxStuck, stuck);
        if (stuck > kLockAbove && !r.lockFrame) r.lockFrame = i;
    }
    return r;
}
}  // namespace climblogic
