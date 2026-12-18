#pragma once

#include <cstdint>

namespace fixes::camera {
void Install();
void Reload();            // re-read settings (menu)

// The values the hooks use right now, in the ini's units (shake in percent). Any thread.
struct Live {
    float distance = 1.0f, height = 0.0f, side = 0.0f, shake = 100.0f;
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
// Aim higher (camera.cpp "Aim pitch"): the aim camera may look up to `upDeg` above level (clamped to
// aimpitch::kMinUp..kMaxUp; never below the game's own limit); above the camera's orbit limit only the view turns.
// Always on; the setter is for the aim pitch probe only (not saved). Any thread.
bool AimHighEnabled();
float AimHighDegrees();
void SetAimHigh(bool on, float upDeg);
// The aim camera update as DS2Fix last left it (game thread; for probes). Pitches in the game's units (90 = level,
// more = up) except the aim ray's, which is the game's aim pitch above the horizon in degrees, computed in that update
// from the reticle through the PREVIOUS frame's camera (so it trails the view by one frame while it turns).
struct AimPitchSample {
    unsigned updates = 0;        // aim camera updates seen
    unsigned kept = 0;           // ... in which the camera position was kept on the orbit (only the view turned)
    bool on = false;             // aim higher was on
    float gameMax = 0, gameMin = 0;  // the desc's MaxTiltAngle / MinTiltAngle
    float max = 0;               // the up limit used
    float orbitMax = 0;          // the camera's orbit limit (above it only the view turns)
    float pitch = 0;             // the state's pitch (+0xA4) after the update
    float viewPitch = 0;         // the pitch of the camera matrix it wrote
    float viewYaw = 0;           // its heading: atan2 of the forward vector (-back), degrees
    float rayYaw = 0, rayPitch = 0;  // the aim ray (state +0xB0 / +0xB4; the player's +0xA70 / +0xA74)
    float focusAbove = 0;        // focus point height above Death's feet
    float cam[3] = {}, focus[3] = {}, moved[3] = {};  // camera position (after the orbit kept), focus, the move
};
AimPitchSample AimPitch();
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
// The same camera's right row and forward (-back) axis, as rendered (the sound captions' left / right). False until
// one was seen. Any thread.
bool RenderedAxes(float* right, float* forward);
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
    float shake = 0;                    // what the shake hook uses (0..1)
    bool orbit = false;
};
void SetProbe(bool on);  // on: clears the probe and starts filling it
EditorProbe Probe();

// Jump camera hold (see camera.cpp): off by default until it is finished; F2 Dev > Testing switch and the jump camera
// probe (not saved). Any thread.
bool JumpHoldEnabled();
// Horse probe only: riding Despair the aim camera is the game's own (no DS2Fix distance / side / height / aim higher).
bool HorseGameAimOn();
void SetHorseGameAim(bool on);
// The on-foot camera rides along with a moving lift and a jump on a moving lift gets no jump camera hold (always on;
// the dev toolkit's sw=liftride / sw=liftjump turn them off for comparisons). F2 Dev > Testing switch (session only,
// on by default): rail cameras (elevator rides) get no height / side offset. Any thread.
bool LiftRide();
void SetLiftRide(bool on);
bool LiftJumpGame();
void SetLiftJumpGame(bool on);
bool RailNoOffset();
void SetRailNoOffset(bool on);
// F2 Dev > Testing switch "Soul Splitter: keep the camera" (session only, off by default; dev sw=splitcam): a split /
// rejoin's new camera state keeps the old distance and view (splitcamlogic.h). Any thread.
bool SplitKeep();
void SetSplitKeep(bool on);
// F2 Dev > Testing switch "Construct: the game's aim camera" (#7; session only, on by default; dev sw=constructaim):
// riding a construct, the arm's aim state is left to the game. Off: DS2Fix's on-foot aim camera, as before. Any thread.
bool ConstructGameAim();
void SetConstructGameAim(bool on);
// Test only (dev toolkit camoff): the height / side offset applied to the view now, and whether the active camera state
// is a rail camera (TrackCameraState). Read from another thread: a snapshot, good enough for a log line.
void TestOffsetNow(float& height, float& side, bool& rail);
void SetJumpHold(bool on);
// Test only (jumpcamtest): called for every gameplay platform camera matrix (render thread) with the game's matrix
// and the one after the jump hold (before the height / side offset), whether the hold acts and whether the landing
// release is running. nullptr = off.
using TraceFn = void (*)(const float* game, const float* held, bool holding, bool releasing);
void SetTrace(TraceFn fn);

// Jump camera check only (jumptest.cpp). Heights in game units, pitch in degrees (above the horizon).
struct AerialStats {
    unsigned frames = 0;        // platform camera updates seen (game thread)
    unsigned attackFrames = 0;  // ... with the focus character in an AirAttack move state
    unsigned slamFrames = 0;    // ... in a slam move state (jumpcamlogic.h IsSlamName)
    unsigned holdFrames = 0;    // ... with the hold deciding "held"
    unsigned holds = 0;         // holds started while recording (a hold running at the start counts as one)
    unsigned holdsBase = 0;     // the decision's hold count before recording started
    bool holding = false;       // the hold decides "held" right now
    float focus0 = 0, focusMax = 0, focusEnd = 0;  // focus height (Death + focus height offset): first, max, last
    float holdFocus0 = 0, holdFocusMax = 0;        // focus height at the first hold's take-off, and its max while held
    // Rendered gameplay matrices while the camera was held (not during the release ease), relative to the held values
    // (the camera when the hold started): the game's own camera, and what rendering got. Max absolute change.
    unsigned heldMatrices = 0;
    unsigned framedMatrices = 0;  // ... of them turned toward Death to keep him in the picture (KeepInFrame)
    float maxFrameTurn = 0;       // the largest such turn (degrees)
    float gameDz = 0, gameDpitch = 0;  // the game's camera (what the hold undoes)
    float outDz = 0, outDpitch = 0;    // the rendered camera (should stay ~0)
    float outDxy = 0;                  // the rendered camera's horizontal move (it should follow Death)
    // The last rendered gameplay matrix: correction still applied (0 once the release ease is over).
    float endDz = 0, endDpitch = 0;
    bool easing = false;               // the release (catch-up / ease) is running
    // The 0.5 s after a held landing: max change of the rendered camera against the last held one (the catch-up), and
    // of the game's own camera against its own at landing; the 1.5 s after it: the largest one-frame change of the
    // rendered camera (the catch-up must not step).
    unsigned landings = 0;
    float landDz = 0, landDpitch = 0, landGameDz = 0, landGameDpitch = 0;
    float landStepDz = 0, landStepDpitch = 0;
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
