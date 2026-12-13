#pragma once
// Soul Splitter split / rejoin camera (fixes/camera.cpp). Measured 2026-12-13 (7 spots, 21 splits, camera read every
// frame): a split gives the body you now control (the new soul, spawned ~50 units beside Death) a new
// PlatformCameraState. It starts from the camera where it was, but its focus is the new body, so the distance changes
// by the spawn offset seen from the camera: with the camera on that side 160 -> 120 (clamped at the min), pitch
// -10.6 -> -14.4 deg, and it stays there (the state only clamps to min..max). A rejoin first runs a
// FocusObjectCameraState for ~0.4 s that snaps the camera behind Death, then a new PlatformCameraState for Death (its
// first one reads a desc with min 150, then 120).
// Why a write on the first frame alone did nothing (static RE 2026-12-13): the StateCamera (0x14028B934) runs its
// state through the CameraState base update 0x14014D238 with its own matrix (camera +0xA0). While the state's
// transition timer (+0x6C, counting down from +0x68, ~0.3 s) runs, the base update hands the state a copy of the
// camera matrix, lets the state's update build its pose from it, then moves the camera matrix toward that pose by
// min(1, dt * duration / timer^2) (0x14014D784: position lerp, rotation slerp) - about 5 % on the first frame - and the
// next frame starts from that blended matrix again. A one-frame write moved the camera 2.7 of the 50 units; the next
// frame the state started from the old place again and clamped the distance to the new body as before.
// Keep: on the first platform-camera frame of a new state whose focus body changed (a split or a rejoin, Soul
// Splitter active, within kMaxGap of the old state's last frame, the bodies at most kMaxJump apart), the camera
// position the update clamps and builds its view from is set to the old state's last one moved by the focus body's
// move (same distance, yaw and pitch as before; the view is built from the position toward the new look-at), and
// every following frame of that state while its transition blend runs (at most kHoldMax) gets the same target moved
// with the body since. The blend then glides the camera to the kept pose and the state carries on from there. The new
// state's min distance is held at most at the old state's min for kMinCarry (the rejoin's 150 desc would push a closer
// camera out). Freeze: the rejoin's focus object camera (it starts right after a platform-camera frame while Death is
// split, and looks at one of his split bodies; the split flag only clears when it ends: retest 2026-12-13d2) keeps the last platform-camera matrix for its 0.4 s instead of turning the view behind Death; the new state's keep
// then starts from the view before the rejoin. Pure; unit-tested in tests/test_splitcam.cpp.
#include <cmath>
#include <cstdint>
#include <cstring>

namespace splitcam {

inline constexpr double kMaxGap = 1.5;      // s between the old state's last frame and the new one's first
inline constexpr float kMaxJump = 400.0f;   // units the focus body may move (a level load moves far more)
inline constexpr double kMinCarry = 3.0;    // s the old min distance caps the new state's
inline constexpr double kHoldMax = 1.0;     // s the kept target is held while the new state's blend runs
inline constexpr double kRejoinWindow = 0.3;  // s from the focus object camera's start a rejoin may still be seen
inline constexpr double kFreezeMax = 1.0;   // s the focus object camera is held at most
inline constexpr double kNearWindow = 0.6;  // s from a rejoin keep the camera may not drop next to the focus
inline constexpr float kNearDist = 30.0f;   // units from the focus point that count as next to it

struct Keep {
    bool have = false;
    uintptr_t state = 0, body = 0;  // last platform-camera frame: its state and focus body
    float pos[3] = {};               // ... the body's position
    float cam[16] = {};              // ... the camera matrix (rows right, up, back, position)
    double t = -1;
    float minDist = NAN;             // the game's min distance of the last state (before DS2Fix's scale)
    uintptr_t carriedState = 0;
    float carriedMin = NAN;
    double carriedUntil = 0;
    uintptr_t holdState = 0;         // the kept state while its blend runs
    float holdCam[3] = {}, holdBody[3] = {};
    double holdUntil = 0;
    unsigned keeps = 0;  // count (log)

    struct Result {
        bool kept = false;   // first frame of a kept switch
        bool held = false;   // a later frame of its blend
        float move[3] = {};
        float distBefore = 0;  // camera to the old body (focus height cancels out of the move)
    };

    // One platform-camera frame at time t, in the update right before the distance clamp: prev = the camera matrix as
    // the last update left it, camPos = this frame's camera position so far (the clamp and the view build start from
    // it). splitter: Soul Splitter splits / is split (only asked when the state changed). blending: the state's
    // transition timer runs (the base update blends the camera toward this frame's pose).
    Result Step(double t, uintptr_t st, uintptr_t bd, const float* p, const float* prev, float* camPos, bool splitter,
                bool enabled, bool blending) {
        Result r;
        if (have && st != state && bd != body && enabled && splitter && t >= this->t && t - this->t <= kMaxGap) {
            float d[3] = {p[0] - pos[0], p[1] - pos[1], p[2] - pos[2]};
            float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (std::isfinite(len) && len <= kMaxJump) {
                for (int i = 0; i < 3; ++i) camPos[i] = cam[12 + i] + d[i], r.move[i] = d[i];
                float dx = cam[12] - pos[0], dy = cam[13] - pos[1], dz = cam[14] - pos[2];
                r.distBefore = std::sqrt(dx * dx + dy * dy + dz * dz);
                r.kept = true;
                ++keeps;
                carriedState = st;
                carriedMin = minDist;  // the old state's
                carriedUntil = t + kMinCarry;
                holdState = st;
                for (int i = 0; i < 3; ++i) holdCam[i] = camPos[i], holdBody[i] = p[i];
                holdUntil = t + kHoldMax;
            }
        } else if (holdState && st == holdState && bd == body && enabled && blending && t <= holdUntil) {
            for (int i = 0; i < 3; ++i) camPos[i] = holdCam[i] + (p[i] - holdBody[i]);
            r.held = true;
        } else {
            holdState = 0;
        }
        have = true;
        state = st, body = bd, this->t = t;
        for (int i = 0; i < 3; ++i) pos[i] = p[i];
        std::memcpy(cam, prev, sizeof cam);
        return r;
    }

    // The game's min distance getter for state st at time t: what to use instead of gameMin. The getter may run before
    // the follow step on a new state's first frame: then (a switch the next Step may keep) the old min caps it too.
    // splitter() is only called for such a frame.
    template <class F>
    float Min(uintptr_t st, double t, float gameMin, bool enabled, F splitter) {
        float out = gameMin;
        const bool capped = std::isfinite(carriedMin) && carriedMin < gameMin;
        if (enabled && st == carriedState && t <= carriedUntil && capped) out = carriedMin;
        if (have && st != state && enabled && t >= this->t && t - this->t <= kMaxGap && std::isfinite(minDist) &&
            minDist < gameMin && splitter())
            out = minDist;
        if (have && st == state) minDist = out;  // the current state's min, for the next switch
        return out;
    }
};

// The rejoin's focus object camera held at the last platform-camera matrix (see above).
enum Kind { kOther = 0, kPlatform = 1, kFocusObject = 2 };
struct Freeze {
    float saved[16] = {};
    double savedT = -1;
    uintptr_t focusState = 0;  // the focus object state seen last, its start, and whether it is held
    double focusStart = 0;
    bool frozen = false;
    unsigned freezes = 0;  // count (log)

    // One gameplay camera update at time t, after its state's update: m = the camera matrix it left (written when
    // held). rejoin: the focus object camera looks at one of Death's split bodies while Death is split (the caller
    // checks; asked for its first frames). Returns true when m was set to the held matrix.
    bool Frame(double t, uintptr_t st, int kind, bool rejoin, float* m, bool enabled) {
        if (kind == kPlatform) {
            std::memcpy(saved, m, sizeof saved);
            savedT = t;
            focusState = 0, frozen = false;
            return false;
        }
        if (kind != kFocusObject || !enabled) {
            focusState = 0, frozen = false;
            return false;
        }
        if (st != focusState) focusState = st, focusStart = t, frozen = false;
        if (!frozen && rejoin && t - focusStart <= kRejoinWindow && savedT >= 0 && focusStart >= savedT &&
            focusStart - savedT <= 0.2) {
            frozen = true;
            ++freezes;
        }
        if (!frozen || t - focusStart > kFreezeMax) return false;
        std::memcpy(m, saved, sizeof saved);
        return true;
    }
};

// After a rejoin keep, the new platform state's camera sometimes drops to 1-5 units from Death's focus point for
// ~0.2 s and then jumps back to the kept distance (retest 2026-12-13e: 3 of 21 rejoins, crag / tree / rune door; the
// game's own rejoin does it too, at the tree and cave every time). For the first kNearWindow s of the kept state a
// frame that close keeps the last frame that wasn't, moved with the focus point. Retest 2026-12-13e run_F: the drop can
// start on the state's very first frame (crag, rune door: 0.22-0.24 s at 3-7 units, then the kept view at once), so
// the kept pose (the view before the rejoin moved with the body) is the first good frame, its focus point taken from
// the state's first frame.
struct Near {
    uintptr_t state = 0;  // the rejoin-kept state and its start
    double start = 0;
    bool have = false, haveFocus = false;
    float good[16] = {}, goodFocus[3] = {};
    unsigned guards = 0;  // frames held (log)

    // kept: the kept pose (camera matrix), or null.
    void Kept(uintptr_t st, double t, const float* kept) {
        state = st, start = t, have = kept != nullptr, haveFocus = false;
        if (kept) std::memcpy(good, kept, sizeof good);
    }

    // One platform-camera frame after its update: m = the camera matrix it left, focus = the state's focus point.
    // Returns true when m was set to the last good frame.
    bool Frame(double t, uintptr_t st, const float* focus, float* m, bool enabled) {
        if (!enabled || !state || st != state || t - start > kNearWindow || t < start) {
            if (st != state || t - start > kNearWindow) state = 0;
            return false;
        }
        if (have && !haveFocus) {
            for (int i = 0; i < 3; ++i) goodFocus[i] = focus[i];
            haveFocus = true;
        }
        float dx = m[12] - focus[0], dy = m[13] - focus[1], dz = m[14] - focus[2];
        float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (std::isfinite(d) && d >= kNearDist) {
            std::memcpy(good, m, sizeof good);
            for (int i = 0; i < 3; ++i) goodFocus[i] = focus[i];
            have = haveFocus = true;
            return false;
        }
        if (!have) return false;
        std::memcpy(m, good, sizeof good);
        for (int i = 0; i < 3; ++i) m[12 + i] += focus[i] - goodFocus[i];
        ++guards;
        return true;
    }
};

}  // namespace splitcam
