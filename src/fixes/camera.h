#pragma once

#include <cstdint>

namespace fixes::camera {
void Install();
void Reload();            // re-read settings (menu)
bool AimChangeEnabled();  // [Camera] AimChange (the menu greys out the strength slider while off)

// The values the hooks use right now, in the ini's units (aim strength and shake in percent). Any thread.
struct Live {
    float distance = 1.0f, height = 0.0f, side = 0.0f, aimStrength = 100.0f, shake = 100.0f;
};
Live GetLive();
// Camera editor (menu/cameditor.cpp): the hooks use these from the next frame on (clamped to the ini's ranges);
// DS2Fix.ini is not written. The next Reload() reads the ini again. Any thread.
void SetLive(const Live& v);
// The gameplay camera (not a cinematic, dialogue or main menu camera) was the rendered camera last frame. Any thread.
bool GameplayCameraActive();
// The gameplay camera's state is the focus (lock-on) camera: FocusCameraState or ForcedFocusCameraState, as of the
// last rendered frame. Any thread.
bool FocusCameraActive();
// The aim camera (TargetCameraState: aiming Redemption, holding a pickup gun, ...) as its blend step left it: side
// and up offset, distance (zoom) and FOV the state eases toward the desc values, and how many blend steps ran (0 = none
// yet), and its own yaw / pitch (+0xA0 / +0xA4: mouse look and the gun's recoil kick add to these; as the previous
// frame left them). For probes; any thread.
struct AimSample {
    unsigned steps = 0;
    float side = 0, up = 0, zoom = 0, fov = 0;
    float yaw = 0, pitch = 0;
};
AimSample Aim();
// Camera editor: turn the rendered view around Death (the platform camera's focus point) by yaw (around world Z) and
// pitch (+ = the camera rises and looks down more), in degrees. Only the copy rendering reads, like the height / side
// offset; never in cinematics, dialogue or rail cameras. Any thread.
void SetOrbit(bool on, float yawDeg = 0.0f, float pitchDeg = 0.0f);
// Photo mode: the rendered gameplay view is replaced by this camera (position in game units, yaw around world Z,
// pitch above the horizon, roll around the view direction, in degrees). Render copy only, like the orbit; never in
// cinematics or dialogue. Any thread.
struct FreeCam {
    float pos[3] = {};
    float yaw = 0, pitch = 0, roll = 0;
};
void SetFreeCam(bool on, const FreeCam& c = {});
unsigned FreeCamApplied();  // rendered gameplay frames the free camera replaced (counts up)
// The rendered gameplay camera (after offsets and orbit, before the free camera) as of the last frame without the
// free camera: position, view yaw / pitch in degrees. False until one was seen. Any thread.
bool RenderedCamera(float* pos, float& yawDeg, float& pitchDeg);
// The platform camera's focus point (Death + focus height), false until seen. Any thread.
bool FocusPoint(float* p);
// Camera editor / its check: what the gameplay camera matrix hook saw last frame while probing.
struct EditorProbe {
    unsigned frames = 0;                // gameplay camera matrices seen since SetProbe(true)
    float gamePos[3] = {}, outPos[3] = {};  // the game's camera position, and the one rendering got
    float right[3] = {}, back[3] = {};  // the game's camera axes (rows right, back)
    float outBack[3] = {};              // the rendered view's back axis (orbit)
    float focus[3] = {};                // platform camera focus point (Death + focus height)
    bool focusValid = false;
    float maxGame = 0, maxApplied = 0;  // on-foot max distance: the game's, and what DS2Fix returned
    unsigned platformUpdates = 0;       // platform camera distance updates since startup (stop while the world is frozen?)
    float curHeight = 0, curSide = 0;   // the height / side offset applied (eased toward the setting)
    float aimFactor = 0, shake = 0;     // what the aim camera / shake hooks use (0..1)
    bool orbit = false;
};
void SetProbe(bool on);  // on: clears the probe and starts filling it
EditorProbe Probe();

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
    int current = -1;           // moves[] entry of the latest recorded frame (-1: none yet, or past kMaxMoves)
};
// Overrides [Camera] AerialFollow until the next Reload() (which reads the ini again).
void SetAerialFollowForTest(bool follow);
void AerialRecord(bool on);  // on: clear the stats and start recording; off: stop
AerialStats AerialResult();

// Moving platform ride (lifttest.cpp; any thread). riding: the on-foot camera is being carried with Death's moving
// ground object right now; rides: rides started since launch; carried: height carried in the current / last ride.
struct RideState {
    bool riding = false;
    unsigned rides = 0;
    float carried = 0;
};
RideState Ride();
// The game's own gameplay camera height (before DS2Fix's height offset) and the platform camera's focus height
// (Death + focus height offset), in game units; false until both were seen.
bool CameraAndFocusHeight(float& camZ, float& focusZ);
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
