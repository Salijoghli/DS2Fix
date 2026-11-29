#pragma once

#include <cstdint>

namespace fixes::camera {
void Install();
void Reload();            // re-read settings (menu)
bool AimChangeEnabled();  // [Camera] AimChange (the menu greys out the strength slider while off)

// Aerial attack camera check only (jumptest.cpp). Heights are along the camera's up axis, in game units, sampled
// once per platform camera update while recording (game thread).
struct AerialStats {
    unsigned frames = 0;        // platform camera updates seen
    unsigned attackFrames = 0;  // ... with the focus character in an AirAttack move state
    unsigned holdFrames = 0;    // ... with the height hold active (AerialFollow off)
    unsigned heldSteps = 0;     // height steps actually replaced by the hold
    float holdLook0 = 0, holdLookMax = 0;    // look-at height on the first held frame (take-off) and its maximum
    float holdFocus0 = 0, holdFocusMax = 0;  // focus height on the first held frame and its maximum while held
    float focus0 = 0, focusMin = 0, focusMax = 0, focusEnd = 0;  // focus point (Death + FocusActorHeightOffset)
    float look0 = 0, lookMin = 0, lookMax = 0, lookEnd = 0;      // camera look-at point
    float cam0 = 0, camMin = 0, camMax = 0, camEnd = 0;          // rendered camera position (NaN: not seen)
    // The focus character's move states seen while recording, in order of first appearance (a move state desc is
    // one entry; its name: the desc's Name fields the game can turn into text, with offsets, else its class name).
    struct Move {
        uintptr_t desc = 0;
        uint16_t flags = 0;    // CharMoveStateDesc flags (0x1 InAir, 0x800 AirAttack); 0 if not a CharacterMoveState
        unsigned frames = 0;
        char name[128] = {};
    };
    static constexpr int kMaxMoves = 24;
    Move moves[kMaxMoves];
    int moveCount = 0;
    unsigned movesDropped = 0;  // frames in move states past the first kMaxMoves
};
// Overrides [Camera] AerialFollow until the next Reload() (which reads the ini again).
void SetAerialFollowForTest(bool follow);
void AerialRecord(bool on);  // on: clear the stats and start recording; off: stop
AerialStats AerialResult();
// True while the camera is a cinematic one (scripted cinematic, animated cutscene) or the NPC dialogue camera, as
// sampled from the game's own camera this frame or the last few; false when the camera hasn't been read lately.
// Any thread.
bool ScriptedCameraActive();
// Graphics self-test only (gfxtest.cpp): turn the rendered view in place by yaw (around world Z, + = left) and pitch
// (+ = up), in degrees, on top of whatever the camera does. Only the copy of the camera matrix that rendering reads
// is changed, never the camera state, so it can't accumulate and nothing in the game moves. Any thread.
void SetTestView(bool on, float yawDeg = 0.0f, float pitchDeg = 0.0f);
// Rendered-view matrices seen with the test view applied (counts up; the test checks the turn actually happened).
unsigned TestViewApplied();
// The game's own rendered view direction (before any test turn), in degrees: yaw around world Z (atan2 of the
// forward vector), pitch above the horizon (negative = looking down). False until a gameplay frame was seen.
bool GameView(float& yawDeg, float& pitchDeg);
}
