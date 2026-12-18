// Camera options: distance, height / side offset, auto-centering, no aim camera zoom, camera shake.
//
// The gameplay camera is a StateCamera (World +0x1D8) driven by its current CameraState (camera +0x180). Each frame
// StateCamera::Update (0x14028B934) lets the state write the camera matrix at camera +0xA0, copies it to +0xE0 and
// applies the shake (CameraShakeManager) on +0xE0. Everything else reads the camera through World::GetCameraMatrix.
// The states read their tuning from data objects (CameraStateDesc subclasses in scripts.obsp, e.g.
// base/defaultcamerastate: MinFocusActorDistance 120, MaxFocusActorDistance 200; base/targetcamerastate: Zoom 80,
// LeftRightOffset 38, FieldOfView 40).
//
// Distance  PlatformCameraState (on foot, combat, climbing; GhostHook shares it) keeps the camera between a min and a
//           max distance from the focus point. Its two getters (desc Min/MaxFocusActorDistance, or the area's script
//           override) are scaled; the clamp and everything after it (collision avoidance, obstruction handling) run
//           unchanged on the result, exactly as if the data asked for a longer / shorter camera. WallClimbCameraState
//           has its own copy of the clamp, scaled the same way (mid hooks on the two loaded values).
// Height /  Applied to the matrix World::GetCameraMatrix returns (render view, picking, ...): the camera is moved up
// side      (world Z) and sideways (along its right vector, flattened). The camera states never read that copy, so
//           the offset can't accumulate. Only while the active camera is the one our gameplay hooks have seen (so not
//           the main menu camera) and its state is neither cinematic (fov::IsCinematicCamera) nor the NPC dialogue
//           camera. Eased in with a frame-rate independent factor; dropped at once when a cinematic starts.
//           Rail cameras get no offset either: TrackCameraState (the level scripts' CameraTrackModule, e.g. the
//           chain elevator in Z2_MD2 room 3: a designer camera path plus a look-at path, picked by how far
//           Death is along a character path) frames its shot from a placed camera, so moving the camera up / sideways
//           without re-aiming only pushed the view up above the ride. There the offset eases out (and back in after),
//           as the track state itself blends from and to the free camera. Matched by class name with the game's
//           own isA (kClassIsAName), so subclasses count too.
//           Each switch into or out of a camera state other than the free gameplay ones (platform, wall climb,
//           Deathgrip, aim) is logged with the state's class name ("Camera: camera state ..."), for in-game checks.
// Auto-     The game's own "Camera Autocenter" option (Options +0x39) is read in two places, both in
// centering PlatformCameraState: the follow step (off = the camera moves with Death instead of being dragged behind
//           and swinging round) and the auto-rotate step (off = no yaw / tilt recentering after AutoCenterDelay
//           without camera input, and none forced by scripts). It does not depend on mouse vs pad. It does not cover
//           WallClimbCameraState, which recenters on its own timer. DS2Fix extends the game's option instead of
//           adding its own (one switch, where the game already has it): while the option is off, the
//           wall-climb camera's "recenter now" flag is cleared before it is checked. The Options pointer is taken
//           from the two PlatformCamera checks (rbx / r13 there), which run every frame on foot.
//           With the option off the follow step moves the camera only along its flattened right vector (Death's
//           sideways motion); height changes reach the camera only through the min / max distance clamp, and no
//           tilt recentering corrects the pitch afterwards. Riding a lift therefore leaves the camera steeply above
//           or below Death (seen in the Z2_MD3 room 10 shaft, where an influence region also pins the distance to
//           300 / 300): that is the game with its own option off, not a DS2Fix setting. The option's state and the
//           game's distance (desc or area override) are logged when they change, for such reports.
// Moving    Fix for that drift (always on, independent of the option and of every camera setting): while Death
// platforms stands on a game object that moves up or down (a lift), the on-foot camera rides along. Every contact of
//           Death's character physics passes the contact loop (kCamGroundContact); one with a nearly vertical normal
//           whose object is an actor is his ground object that frame (static level
//           geometry has no object, so stairs and slopes never count; in the air there is none). The game's own record
//           (component +0xA0) only takes actors of type 0x40 and never saw the Z2_MD3 room 10 lift (2026-12-12).
//           Each platform camera frame of a ride (in the follow hook, before the follow step and the distance clamp)
//           the camera height is set back to Death's height plus its offset from before the lift moved, and in the
//           aerial hook the look-at likewise (liftlogic::Hold; at most the lift's step plus 400 units/s, so drift from
//           before the ride was confirmed is taken in smoothly). Adding the platform's step instead overshot by
//           230..310 units, as the game's follow and clamp move the camera too. The object's height comes from its
//           position getter (vtbl[0x70]). A ride starts after 0.25 s of one-way motion (at least 10 units, 30 units/s),
//           so physics props jiggling under Death (breakable benches, barrels, chairs:
//           2026-12-04) never count, and ends when Death steps off or jumps (no ground object
//           for 3 frames), stands on another object, or the platform stood still for 0.5 s; both are logged
//           ("Camera: moving platform ride ..."). Rail cameras and cinematics don't run the platform camera, so
//           nothing is carried there. The height / side offset and FOV apply on top as always. The decision is
//           liftlogic::Ride (unit tested).
//           A jump that takes off during a ride (or within 0.5 s of one) gets no jump camera hold: the hold keeps the
//           camera at its take-off height in the world while the lift keeps moving Death, so on a lift going down a
//           jump left the camera high above him (2026-12-02; liftlogic::LiftJump). Logged "Camera: jump on a moving
//           lift ...".
//           Ride and lift jump are always on (confirmed by the lifttest session 2026-12-12; dev `sw=liftride=0` /
//           `sw=liftjump=0` turn them off for comparisons). F2 Dev > Testing: "Rail cameras: no height/side offset".
// Aim       TargetCameraState (aiming Redemption, Deathgrip, a pickup gun, ...) eases its side / up offset, distance
//           and FOV toward its desc values in one function. Around that call the desc values are replaced by the
//           on-foot camera's (last seen platform distance and FOV, no side / up offset) and restored right after; the
//           focus height is replaced the same way where it is read. So aiming never zooms in (always on). Instead,
//           while that blend step ran in the last kAimSeenS, the side offset (see Height / side) gets kAimSide more,
//           eased in and out like the offset itself, so the reticle sits beside Death instead of on his head.
// Aim on    Riding Despair (2026-12-05, like aiming on foot, which no longer changes the camera): no zoom and no FOV
// the horse change either. The aim camera's distance and FOV are the riding
//           camera's as rendered just before the aim (its distance from the aim's focus point, worked out once per
//           aim; horseaimlogic.h, unit tested). The game's side /
//           up offset (ruintargetcamerastate: side 60, up 0) stays: the aim ray runs parallel to the view as far
//           beside Death as that offset, at any distance, so it clears him and the horse. The focus height and the
//           pitch limits are the game's, no aim side offset, no aim higher. Logged once per ride ("Camera: riding
//           Despair: aiming keeps the riding view ..."). The horse probe can switch to the game's own aim camera
//           (as from 2026-12-02 to -05) to compare.
//           Before (fix, 2026-12-02; reported in play: aiming Redemption from the horse, the pistol sometimes
//           doesn't shoot): the horse aims with the same TargetCameraState, so the on-foot changes above applied there too:
//           the camera pulled back to the platform camera's distance, its side / up offset 0 (the horse's aim camera
//           sits 38 to the right: over the shoulder), the focus height of the on-foot desc and the aim-higher orbit
//           clamp. The game's aim ray comes from that camera through the reticle; centred right behind Death it runs
//           through him and on into Despair's head and neck in front of him (the player is ignored by the aim trace,
//           his mount most likely not), so the aim point sat on the horse and the shot went nowhere, more often the
//           lower the view. While gearscroll::Riding() (the gear owner's mounted flag) the aim camera is left to the
//           game: no distance / side / height / FOV replacement, no aim side offset, no aim higher.
// Aim       Aim higher (always on, 80 degrees; aimpitchlogic.h; the aim pitch probe can switch it): the aim camera
// pitch    keeps its pitch within its desc's MinTiltAngle .. MaxTiltAngle (on foot 35 degrees down / 35 up). Around the
//           state's update (kCamAimUpdate) MaxTiltAngle is raised to the setting and put back right after, so both
//           places that clamp (mouse / stick look, recoil) let the view go higher. After the update, while the view is
//           above the orbit limit (the game's MaxTiltAngle, or lower where the orbit would take the camera within
//           aimpitch::kFloor of Death's feet), the matrix's position is moved back to the orbit at that limit (and the
//           look-at with it): the camera stays put and only the view turns up, never into the ground or into Death.
//           The game's aim ray comes from this matrix (next update), so shots go where the reticle is.
//           Above that, once Death would sink into the bottom part of the view, the camera slides horizontally toward
//           him at the same height (aimpitch::KeepInFrame), just enough to keep him in the lower part of the view,
//           down to 50 units from his focus point; only at the very top of the range does he leave the frame
//           (2026-12-04, reported in play: aiming the demon gun steeply up left only his head at the bottom edge).
// Shake     Every camera shake is added through one function; its horizontal / vertical power are scaled (0 = the
//           shake is not added at all), and so is the radial screen blur that comes with many shakes (hits, landings,
//           slams; patches::kShakeBlurArg). Shakes started during cinematics are left alone, except at 0 %: then no
//           shake blur plays anywhere, cutscenes included (accessibility: no blur for players with motion sickness).
//           The game has no other motion blur: the D3D9 renderer sets up MotionBlur / CameraBlur materials but never
//           draws them (postfx.cpp).
// Jump      Jump camera hold (always on; the jump camera probe can switch it off): when Death leaves
// camera    the ground by a jump or an attack (Space jump, jump attack, air combo, launcher), the rendered camera keeps
//           its take-off height and pitch until he lands; it still follows him horizontally and turns with the mouse
//           (yaw). The game moves the view up and down with Death in several places (the look-at height step with its
//           spring / air rule, kCamAerialUpdate in patches.h; the distance clamp around the look-at, 0x14017B880, that
//           drags the camera position after him; the orientation toward the look-at), so the hold is applied where all
//           of them have already acted: on the rendered gameplay matrix (GetCameraMatrix, render copy only, like the
//           height offset), its height set to the take-off one and its view turned around its flattened right axis
//           back to the take-off pitch. The decision (jumpcamlogic.h) runs in the platform camera update (Death's move
//           state flags InAir / AirAttack and name, the state's grounded flag +0x1D4, his focus height): only an air
//           move state is a take-off (InAir / AirAttack, or a launch attack by name: a combo's jump finisher
//           "Jump - FlipKick", "... Launch", uppercuts, "SP Air" specials), never the grounded flag alone or a roll,
//           so rolls and stairs keep the game's camera; a take-off that rises is held, one that drops first (walked
//           off a ledge) is left to the game, so falls look as always. The height correction stays within 120 units of
//           the game's camera, and the held view turns toward Death whenever he would sit more than 60% of the half
//           view height off where the game's own camera frames him (KeepInFrame). The hold follows Death down only 10 units past the take-off height (not
//           at all during a slam or launch: held still all the way down), up to ground he touches mid-attack above
//           the take-off height, ends on landing (also in a ground move state such as "Land" / "Idle - Move" while the
//           grounded flag still reads clear on stairs), on a ledge or wall grab or when the
//           platform camera stops running (wall climb, cinematics). After landing the view catches up with the
//           game's camera within about a second (a critically damped ease; the game's own settle toward the held
//           view is taken out instead of shown, the pitch turns at most 45 deg/s; jumpcamlogic.h Release). A move state with its
//           own camera desc (the slam's "combatplatformcamerastate") may swap the camera state mid-air; the decision
//           carries on across a swap and starts over only after a gap (level load).
// Pause    While the game is paused (its pause count, framelimiter::Paused) its camera states don't run and its camera
//           matrix stays the same bit for bit: such a frame gets the last rendered matrix back as it was (aim side
//           offset, jump hold, landing, height / side offset not recomputed, so the pause doesn't read as the end of
//           aiming or of a hold), and the paused time is left out of the camera clock (CamSeconds) the hold, landing
//           and lift ride run on (campauselogic.h). Only while the game is really paused: a still camera in gameplay
//           (standing, aiming without turning) is bit-identical too, and freezing it kept the aim side offset from
//           easing in (2026-12-03). Each aim logs its side offset ease ("Camera: aim side offset easing in / out").
//           The game reads its camera matrix several times a frame; without the pause flag every repeated read
//           counted as paused and the camera clock stood still all through play (report 2026-12-03 23:37: every jump
//           after a lift ride left to the game, landing releases that never timed out). Logged: "Camera: view held
//           behind the pause for ..." per resume, "landing release over after X s (Y s real time)".
// Editor   The live camera editor (menu/cameditor.cpp) sets the values without the ini (SetLive, fov::SetScaleLive),
//          turns the rendered view around Death in GetCameraMatrix (SetOrbit: around the platform camera's focus point,
//          state +0x140, after the height / side offset; render copy only, so the camera itself never moves) and reads
//          back what the matrix hook applied (Probe).
//
// All hooks are installed always and pass through at the defaults, so the menu can change everything live.

#include "fixes/camera.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "aimpitchlogic.h"
#include "horseaimlogic.h"
#include "config.h"
#include "fixes/accessinput.h"
#include "fixes/cheats.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gearscroll.h"
#include "fixes/itemhelp.h"
#include "gearlist.h"
#include "campauselogic.h"
#include "jumpcamlogic.h"
#include "liftlogic.h"
#include "splitcamlogic.h"
#include "fixes/splitstore.h"
#include "log.h"
#include "scriptvm.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::camera {
namespace {
constexpr const wchar_t* kSection = L"Camera";
constexpr float kOffsetRate = 6.0f;  // 1/s, easing of the height / side offset
constexpr float kAimSide = 20.0f;     // side offset added while aiming ([Camera] Side units: + = camera to the right)
constexpr double kAimSeenS = 0.1;     // aiming = the aim camera's blend step ran this recently
// Ranges (the ini and the menus use the same ones; shake in percent there).
constexpr float kMinDistance = 0.6f, kMaxDistance = 2.0f, kMinHeight = -40.0f, kMaxHeight = 80.0f, kMaxSide = 60.0f;

// Settings (written by the menu thread, read by game hooks).
std::atomic<float> g_distance{1.0f}, g_height{0.0f}, g_side{0.0f}, g_shake{1.0f};

SafetyHookInline g_maxHook, g_minHook, g_aimHook, g_matrixHook;
SafetyHookMid g_groundHook;  // camera.groundContact
SafetyHookMid g_wallMaxHook, g_wallMinHook, g_aimHeightHook, g_shakeHook, g_npcHook, g_followHook, g_rotateHook,
    g_wallCenterHook, g_aerialUpdateHook, g_stateCamUpdatedHook;

// What the hooks have seen (game thread).
std::atomic<uintptr_t> g_world{0};        // World, from GetCameraMatrix
std::atomic<uintptr_t> g_gameplayCam{0};  // camera object of the last gameplay camera state seen
std::atomic<uintptr_t> g_npcState{0};     // the NPC dialogue camera state
float g_platMaxGame = 200.0f;             // on-foot max distance (game value) and camera FOV, for the aim blend
float g_platFov = 45.0f;
// Soul Splitter split / rejoin: the new camera state keeps the old one's distance and pose (splitcamlogic.h). Game
// thread (the platform camera update before its clamp, and the min distance getter). F2 Dev > Testing switch, off.
splitcam::Keep g_splitKeep;
splitcam::Freeze g_splitFreeze;
splitcam::Near g_splitNear;
constexpr int kSplitterSlots[4] = {0x78, 0x18, 0x20, 0x28};  // DeathSplitter: Death, stone body, the two souls
std::atomic<bool> g_splitKeepOn{true};  // on: retest 2026-12-13e passed (split and rejoin keep the view)
int g_splitsSeen = -1;  // splitstore::Splits() at the last platform camera frame
double CamSeconds();
// A split since the last platform camera frame, or Death is split now (a rejoin): asked on a camera state switch.
bool SplitterSwitch() { return splitstore::Splits() != g_splitsSeen || gearscroll::SplitNow(); }
float g_platHeight = NAN;                 // on-foot focus height (PlatformCameraStateDesc FocusActorHeightOffset)
uintptr_t g_lastAimState = 0;
std::atomic<double> g_aimSeenT{-1.0};  // timing::Seconds of the last aim camera blend step

// Offset easing (GetCameraMatrix).
timing::DeltaTimer g_offsetTimer;
// Pause freeze (campauselogic.h): the render hook's state, and the time the view stood frozen, which the camera clock
// leaves out (any thread).
campause::Freeze g_freeze;
std::atomic<double> g_pausedTotal{0.0};
std::atomic<bool> g_logFreeze{false};
// The camera clock: seconds without the time the game stood paused. The jump hold, landing and lift ride run on it, so
// a pause never ends a hold, a landing or a ride by itself.
double CamSeconds() { return timing::Seconds() - g_pausedTotal.load(std::memory_order_relaxed); }
float g_curHeight = 0.0f, g_curSide = 0.0f;
// Aim side offset log (ApplyOffset; two lines per aim: easing in, easing out with what the ease reached).
bool g_aimWas = false;
double g_aimStartT = 0, g_aimReachedT = -1;
float g_aimMaxSide = 0.0f;
unsigned g_aimFrames = 0;

// Camera state classes (GetCameraMatrix thread). The class object's vtbl[2] returns its Name (first 8 bytes = hash).
using ClassIsAName_t = bool(__fastcall*)(void* cls, const uint64_t* nameHash);
ClassIsAName_t g_isAName = nullptr;
constexpr uint64_t kTrackStateHash = gearlist::NameHash("TrackCameraState");
// Exact class names, for the log. The first four are the free gameplay camera (not logged).
constexpr const char* kStateNames[] = {
    "PlatformCameraState", "WallClimbCameraState", "GhostHookCameraState", "TargetCameraState",
    "TrackCameraState", "AttachObjectCameraState", "AnimCameraState", "NPCCutsceneCameraState", "ExitMovieCameraState",
    "FixedCameraState", "ForceLookAtCameraState", "FocusObjectCameraState", "LookAtInterestCameraState",
    "LookAtCameraState", "FocusCameraState", "ForcedFocusCameraState", "AutoLookCameraState", "DefaultCameraState",
    "VerticalCornerCameraState", "RuinCameraState", "GliderCameraState", "BirdCameraState", "MountCameraState",
    "DeathCameraState", "SoulBridgeCameraState", "StragaCameraState", "CrossbladeCameraState", "PortalCameraState",
    "BoneHandsCameraState", "GrabCameraState", "PSCameraState", "MainMenuCameraState", "DSCinematicCameraState"};
constexpr int kFreeStates = 4;
uintptr_t g_stateVt = 0;    // vtable of the active state last classified
bool g_stateRail = false;   // ... it is a rail camera (no offset)
int g_stateName = -2;       // ... index in kStateNames, -1 = not in the list, -2 = none yet
std::atomic<bool> g_focusState{false};  // the gameplay camera's state is the focus (lock-on) camera

// "Applied" log lines, once per setting change.
std::atomic<bool> g_logDist{false}, g_logWallDist{false}, g_logOffset{false}, g_logAim{false}, g_logShake{false},
    g_logWallCenter{false}, g_logAerial{false};

// The game's Options object (CameraAutoCenter at +0x39), seen in the on-foot auto-centering checks.
std::atomic<uintptr_t> g_options{0};

// ---- Camera editor (menu/cameditor.cpp): orbit preview and readback
std::atomic<bool> g_orbitOn{false};
std::atomic<float> g_orbitYaw{0.0f}, g_orbitPitch{0.0f};
std::atomic<float> g_focus[3] = {NAN, NAN, NAN};  // platform camera focus point (state +0x140), last update
std::atomic<float> g_maxApplied{NAN};              // on-foot max distance DS2Fix returned last
std::atomic<unsigned> g_platformUpdates{0};
std::atomic<bool> g_gameplayActive{false};  // the last camera matrix was the gameplay camera's
std::atomic<bool> g_probeOn{false};
std::mutex g_probeMutex;
EditorProbe g_probe;

template <class T>
T Read(uintptr_t p) {
    return *reinterpret_cast<const T*>(p);
}

// A gameplay camera state (platform, wall climb, aim) ran: remember its camera (state +0x38 points back to it).
void NoteGameplayState(uintptr_t state) {
    if (!state) return;
    if (uintptr_t cam = Read<uintptr_t>(state + 0x38)) g_gameplayCam.store(cam, std::memory_order_relaxed);
    if (g_npcState.load(std::memory_order_relaxed) == state) g_npcState.store(0, std::memory_order_relaxed);
}

uintptr_t ActiveState(uintptr_t world) {
    uintptr_t cam = world ? Read<uintptr_t>(world + 0x1D8) : 0;
    return cam ? Read<uintptr_t>(cam + 0x180) : 0;
}

// Cinematic or NPC dialogue camera active.
bool ScriptedCamera(uintptr_t world) {
    if (!world) return false;
    uintptr_t npc = g_npcState.load(std::memory_order_relaxed);
    if (npc && ActiveState(world) == npc) return true;
    return fov::IsCinematicCamera(world);
}

// ---- Distance
float __fastcall MaxDistDetour(uintptr_t state) {
    float f = g_maxHook.call<float>(state);
    NoteGameplayState(state);
    if (uintptr_t desc = Read<uintptr_t>(state + 0x40)) g_platHeight = Read<float>(desc + 0x74);
    if (uintptr_t cam = Read<uintptr_t>(state + 0x38)) g_platFov = Read<float>(cam + 0x6C);
    g_platMaxGame = f;
    const float* focus = reinterpret_cast<const float*>(state + 0x140);  // this frame's or last frame's focus point
    for (int i = 0; i < 3; ++i) g_focus[i].store(focus[i], std::memory_order_relaxed);
    g_platformUpdates.fetch_add(1, std::memory_order_relaxed);
    float k = g_distance.load(std::memory_order_relaxed);
    g_maxApplied.store(f * k, std::memory_order_relaxed);
    if (k == 1.0f) return f;
    if (!g_logDist.exchange(true)) logger::Info("Camera: distance x{:.2f} applied (game {:.0f} -> {:.0f})", k, f, f * k);
    return f * k;
}

// Game min / max distance of the on-foot camera, logged when it changes (at most once a second): level scripts set
// an area override (camera influence trigger regions: MinDistance / MaxDistance, e.g. 300 / 300 in the Z2_MD3 room 10
// elevator shaft) instead of the desc values, which is worth knowing when a camera report comes in.
float g_loggedMin = NAN, g_loggedMax = NAN;
ULONGLONG g_distLogMs = 0;

void NoteGameDistance(uintptr_t state, float minGame, float maxGame) {
    if (std::fabs(minGame - g_loggedMin) < 0.5f && std::fabs(maxGame - g_loggedMax) < 0.5f) return;
    ULONGLONG now = GetTickCount64();
    if (g_distLogMs && now - g_distLogMs < 1000) return;
    g_distLogMs = now;
    g_loggedMin = minGame;
    g_loggedMax = maxGame;
    uintptr_t desc = Read<uintptr_t>(state + 0x40);
    float dMax = desc ? Read<float>(desc + 0x44) : NAN, dMin = desc ? Read<float>(desc + 0x48) : NAN;
    bool area = desc && (std::fabs(dMax - maxGame) > 0.5f || std::fabs(dMin - minGame) > 0.5f);
    logger::Info("Camera: on-foot camera distance (game) {:.0f}..{:.0f}{}", minGame, maxGame,
                 area ? std::format(" (area override from the level script; desc {:.0f}..{:.0f})", dMin, dMax)
                      : std::string(" (desc)"));
}

float __fastcall MinDistDetour(uintptr_t state) {
    float f = g_minHook.call<float>(state);
    NoteGameDistance(state, f, g_platMaxGame);
    f = g_splitKeep.Min(state, CamSeconds(), f, g_splitKeepOn.load(std::memory_order_relaxed), SplitterSwitch);
    return f * g_distance.load(std::memory_order_relaxed);
}

void OnWallClimbMax(safetyhook::Context& ctx) {
    NoteGameplayState(ctx.rbx);
    float k = g_distance.load(std::memory_order_relaxed);
    if (k == 1.0f) return;
    float f = ctx.xmm7.f32[0];
    if (!g_logWallDist.exchange(true))
        logger::Info("Camera: wall-climb distance x{:.2f} applied (game {:.0f} -> {:.0f})", k, f, f * k);
    ctx.xmm7.f32[0] = f * k;
}

void OnWallClimbMin(safetyhook::Context& ctx) { ctx.xmm8.f32[0] *= g_distance.load(std::memory_order_relaxed); }

// ---- Aim camera
std::atomic<unsigned> g_aimSteps{0};
std::atomic<float> g_aimSide{0}, g_aimUp{0}, g_aimZoom{0}, g_aimFov{0}, g_aimYaw{0}, g_aimPitch{0};

void NoteAim(uintptr_t state) {  // after the blend step: what the state uses now (for probes)
    if (!state) return;
    g_aimSide.store(Read<float>(state + 0xC0), std::memory_order_relaxed);
    g_aimUp.store(Read<float>(state + 0xC4), std::memory_order_relaxed);
    g_aimZoom.store(Read<float>(state + 0xC8), std::memory_order_relaxed);
    g_aimFov.store(Read<float>(state + 0xCC), std::memory_order_relaxed);
    g_aimYaw.store(Read<float>(state + 0xA0), std::memory_order_relaxed);
    g_aimPitch.store(Read<float>(state + 0xA4), std::memory_order_relaxed);
    g_aimSteps.fetch_add(1, std::memory_order_relaxed);
}

// Riding Despair (see "Aim on the horse"): the normal view with the game's over-the-shoulder offset, or (horse probe
// only, to compare) the game's own aim camera.
std::atomic<bool> g_horseGameAim{false};
std::atomic<bool> g_constructGameAim{true};  // F2 Testing "Construct: the game's aim camera" (#7)
std::atomic<bool> g_horseAimLogged{false};
// The riding camera as last rendered before an aim (MatrixDetour, while riding and not aiming): position, own FOV.
std::atomic<float> g_rideCam[3] = {NAN, NAN, NAN};
std::atomic<float> g_rideFov{NAN};
// The horse aim state's distance / FOV, set once per aim (AimBlendDetour, game thread).
uintptr_t g_horseAimState = 0;
int g_horseAimTries = 0;
float g_horseZoom = NAN, g_horseFov = NAN;

bool HorseGameAim() {
    if (!g_horseGameAim.load(std::memory_order_relaxed) || !gearscroll::Riding()) {
        if (!gearscroll::Riding()) g_horseAimLogged.store(false, std::memory_order_relaxed);
        return false;
    }
    return true;
}

// Riding Despair, the normal view (horseaimlogic.h): the blend's distance and FOV are the riding camera's as it was
// just before the aim (worked out once per aim), the game's side / up offset stays (the aim ray clears Death and the
// horse); no aim side offset, focus height and aim higher are the game's.
void HorseAim(uintptr_t state, float dt) {
    uintptr_t desc = state ? Read<uintptr_t>(state + 0x40) : 0;
    if (!desc) {
        g_aimHook.call<void>(state, dt);
        NoteAim(state);
        return;
    }
    auto* d = reinterpret_cast<float*>(desc);
    auto* st = reinterpret_cast<float*>(state);
    const horseaim::View game{d[0x38 / 4], d[0x3C / 4], d[0x40 / 4], d[0x64 / 4]};
    const bool fresh = state != g_horseAimState;
    if (fresh) {
        g_horseAimState = state;
        g_horseAimTries = 0;
        g_horseZoom = g_horseFov = NAN;
    }
    // Once per aim, the riding camera's distance from the aim's focus point (Death + focus height); the focus point
    // may not be set on the state's first frame, so a few tries.
    if (std::isnan(g_horseZoom) && g_horseAimTries < 5) {
        ++g_horseAimTries;
        const float* f = st + 0x80 / 4;
        const float c[3] = {g_rideCam[0].load(std::memory_order_relaxed), g_rideCam[1].load(std::memory_order_relaxed),
                            g_rideCam[2].load(std::memory_order_relaxed)};
        const float dist = std::sqrt((c[0] - f[0]) * (c[0] - f[0]) + (c[1] - f[1]) * (c[1] - f[1]) +
                                     (c[2] - f[2]) * (c[2] - f[2]));
        g_horseZoom = horseaim::DistanceFor(dist, game.side, game.up);
        g_horseFov = g_rideFov.load(std::memory_order_relaxed);
        if (std::isnan(g_horseZoom) && g_horseAimTries == 5)
            logger::Info("Camera: riding Despair: no riding camera distance for the aim (camera {:.0f} from the aim's "
                         "focus point); the on-foot distance is used",
                         dist);
    }
    const float nZoom = g_platMaxGame * g_distance.load(std::memory_order_relaxed);
    const horseaim::View v = horseaim::Targets(game, g_horseZoom, g_horseFov, nZoom);
    if (fresh) {  // the game starts a new aim state at its desc values: start at ours (offsets as the game's)
        st[0xC0 / 4] = v.side;
        st[0xC4 / 4] = v.up;
        st[0xC8 / 4] = v.zoom;
    }
    if (!std::isnan(g_horseZoom) && !g_horseAimLogged.exchange(true))
        logger::Info("Camera: riding Despair: aiming keeps the riding view (game distance {:.0f} -> {:.0f}, FOV {:.1f} "
                     "-> {:.1f}); the game's over-the-shoulder offset (side {:.0f}, up {:.0f}) stays so shots clear "
                     "Death and Despair; no aim higher",
                     game.zoom, v.zoom, game.fov, v.fov, game.side, game.up);
    d[0x38 / 4] = v.zoom;
    d[0x64 / 4] = v.fov;
    g_aimHook.call<void>(state, dt);
    NoteAim(state);
    d[0x38 / 4] = game.zoom;
    d[0x64 / 4] = game.fov;
}

void __fastcall AimBlendDetour(uintptr_t state, float dt) {
    NoteGameplayState(state);
    if (HorseGameAim()) {
        if (!g_horseAimLogged.exchange(true)) {
            uintptr_t desc = state ? Read<uintptr_t>(state + 0x40) : 0;
            auto* d = reinterpret_cast<const float*>(desc);
            logger::Info("Camera: riding Despair: the aim camera is the game's own (distance {:.0f}, side {:.0f}, up "
                         "{:.0f}, FOV {:.1f}; no aim higher)",
                         d ? d[0x38 / 4] : NAN, d ? d[0x3C / 4] : NAN, d ? d[0x40 / 4] : NAN, d ? d[0x64 / 4] : NAN);
        }
        g_lastAimState = 0;  // off the horse the next aim starts at DS2Fix's values again
        g_aimHook.call<void>(state, dt);
        NoteAim(state);
        return;
    }
    if (gearscroll::Riding()) {
        g_lastAimState = 0;  // off the horse the next aim starts at the on-foot values again
        HorseAim(state, dt);
        return;
    }
    g_horseAimState = 0;  // the next aim on the horse is worked out again
    // Riding a construct (its arm's chain, issue #7): the game's own aim camera, far to the side and wide, so the aim point
    // clears the construct's body (behind it, as on foot, the body covered it). The player is the construct then.
    static uintptr_t s_state = 0;
    static bool s_construct = false;  // the F2 Testing switch (g_constructGameAim) is read every frame below
    if (state != s_state) {
        s_state = state;
        void* p = fixes::cheats::dev::Player();  // the game's getPlayer (game thread)
        s_construct = p && scriptvm::Ready() && scriptvm::ClassName(p).find("construct") != std::string::npos;
        if (s_construct) logger::Info("Camera: riding a construct: its aim camera is the game's own");
    }
    if (s_construct && g_constructGameAim.load(std::memory_order_relaxed)) {
        g_lastAimState = 0;
        g_aimHook.call<void>(state, dt);
        NoteAim(state);
        return;
    }
    g_aimSeenT.store(timing::Seconds(), std::memory_order_relaxed);
    uintptr_t desc = state ? Read<uintptr_t>(state + 0x40) : 0;
    if (!desc) {
        g_aimHook.call<void>(state, dt);
        NoteAim(state);
        return;
    }
    auto* d = reinterpret_cast<float*>(desc);
    auto* st = reinterpret_cast<float*>(state);
    const float zoom = d[0x38 / 4], lr = d[0x3C / 4], ud = d[0x40 / 4], fov = d[0x64 / 4];
    const float nZoom = g_platMaxGame * g_distance.load(std::memory_order_relaxed);  // where the on-foot camera sits
    const float nFov = g_platFov;
    const float mZoom = nZoom, mLr = 0.0f, mUd = 0.0f, mFov = nFov;

    // A new aim state starts at the desc values (constructor); start it at ours instead of easing over from there.
    bool fresh = state != g_lastAimState || (st[0xC8 / 4] == zoom && st[0xC0 / 4] == lr && zoom != mZoom);
    g_lastAimState = state;
    if (fresh) {
        st[0xC0 / 4] = mLr;
        st[0xC4 / 4] = mUd;
        st[0xC8 / 4] = mZoom;
    }
    if (!g_logAim.exchange(true))
        logger::Info("Camera: aim camera kept at the normal view (game distance {:.0f} -> {:.0f}, side {:.0f} -> "
                     "{:.0f}, FOV {:.1f} -> {:.1f})",
                     zoom, mZoom, lr, mLr, fov, mFov);

    d[0x38 / 4] = mZoom;
    d[0x3C / 4] = mLr;
    d[0x40 / 4] = mUd;
    d[0x64 / 4] = mFov;
    g_aimHook.call<void>(state, dt);
    NoteAim(state);
    d[0x38 / 4] = zoom;
    d[0x3C / 4] = lr;
    d[0x40 / 4] = ud;
    d[0x64 / 4] = fov;
}

void OnAimHeight(safetyhook::Context& ctx) {
    if (std::isnan(g_platHeight) || gearscroll::Riding()) return;  // on the horse the game's focus height
    ctx.xmm0.f32[0] = g_platHeight;
}

// ---- Aim higher (aimpitchlogic.h): the up limit raised around the update, the orbit kept after it.
std::atomic<bool> g_aimHigh{true};
std::atomic<float> g_aimUpDeg{aimpitch::kDefaultUp};
std::atomic<bool> g_logAimHigh{false};
SafetyHookInline g_aimUpdateHook;
std::mutex g_aimPitchMx;
AimPitchSample g_aimPitchSample;

void __fastcall AimUpdateDetour(uintptr_t state, float* out, float dt, uintptr_t a4) {
    uintptr_t desc = state ? Read<uintptr_t>(state + 0x40) : 0;
    const bool on = g_aimHigh.load(std::memory_order_relaxed) && !gearscroll::Riding();
    if (!desc || !out) {
        g_aimUpdateHook.call<void>(state, out, dt, a4);
        return;
    }
    auto* d = reinterpret_cast<float*>(desc);
    auto* st = reinterpret_cast<float*>(state);
    const float gameMax = d[0x4C / 4], gameMin = d[0x50 / 4];
    const float max = on ? aimpitch::RaisedMax(gameMax, g_aimUpDeg.load(std::memory_order_relaxed)) : gameMax;
    // The look step and the recoil clamp both read the desc within this call; it's put back right after.
    float before[16];
    std::memcpy(before, out, sizeof before);
    accessinput::AimAssist(st + 0xA0 / 4, out, dt, gameMin, max);  // [Controls] AimAssist (off by default)
    d[0x4C / 4] = max;
    g_aimUpdateHook.call<void>(state, out, dt, a4);
    d[0x4C / 4] = gameMax;
    // No new matrix (no player; or exactly the last one, which needed no correction): never correct one twice.
    const bool fresh = std::memcmp(before, out, sizeof before) != 0;

    // Focus height above Death's feet: what the focus point added (DS2Fix's on-foot height, else the desc's).
    const float above = std::isnan(g_platHeight) ? d[0x44 / 4] : g_platHeight;
    const float* focus = st + 0x80 / 4;
    aimpitch::Offset off = aimpitch::OffsetOf(out, focus);
    float orbitMax = std::min(gameMax, aimpitch::OrbitLimit(off.up, off.dist, above));
    float delta[3] = {};
    bool kept = on && fresh && aimpitch::KeepOrbit(out, focus, orbitMax, delta);
    // Death kept in the lower part of the view: the camera comes in toward him (same height) as the view turns up.
    const float camFov = st[0xCC / 4];
    const float vFov = camFov > 10.0f && camFov < 120.0f ? camFov : g_platFov;
    float inDelta[3] = {};
    bool cameIn = kept && aimpitch::KeepInFrame(out, focus, vFov, inDelta);
    if (cameIn)
        for (int i = 0; i < 3; ++i) delta[i] += inDelta[i];
    if (kept)
        for (int i = 0; i < 3; ++i) st[0x90 / 4 + i] += delta[i];  // the look-at moves with the position
    if (on && !g_logAimHigh.exchange(true))
        logger::Info("Camera: aim higher: pitch limit {:.0f} -> {:.0f} (game units, 90 = level; down limit {:.0f} kept), "
                     "camera orbit up to {:.1f}, above that the view turns and the camera comes in toward Death (down "
                     "to {:.0f} units) to keep him in the lower part of the view",
                     gameMax, max, gameMin, orbitMax, aimpitch::kFrameMinDist);
    {
        // Each steep aim (capped): when the camera starts to come in, and when it is as close as it gets.
        static bool s_inLogged = false, s_minLogged = false;
        static int s_logs = 0;
        if (cameIn && s_logs < 40) {
            const float h = std::hypot(out[12] - focus[0], out[13] - focus[1]);
            const float up = aimpitch::PitchOf(out) - aimpitch::kLevel;
            if (!s_inLogged) {
                s_inLogged = true;
                ++s_logs;
                logger::Info("Camera: aiming steeply up ({:.0f} degrees): the camera comes in toward Death to keep "
                             "him in view ({:.0f} units behind him, FOV {:.0f})",
                             up, h, vFov);
            }
            if (!s_minLogged && h <= aimpitch::kFrameMinDist + 0.5f) {
                s_minLogged = true;
                ++s_logs;
                logger::Info("Camera: aiming steeply up ({:.0f} degrees): the camera is as close as it gets ({:.0f} "
                             "units); higher, Death sinks out of the view",
                             up, h);
            }
        } else if (!kept && fresh) {
            s_inLogged = s_minLogged = false;
        }
    }

    std::lock_guard lock(g_aimPitchMx);
    AimPitchSample& s = g_aimPitchSample;
    ++s.updates;
    if (kept) ++s.kept;
    s.on = on;
    s.gameMax = gameMax;
    s.gameMin = gameMin;
    s.max = max;
    s.orbitMax = orbitMax;
    s.pitch = st[0xA4 / 4];
    s.viewPitch = aimpitch::PitchOf(out);
    s.viewYaw = std::atan2(-out[9], -out[8]) * 57.29578f;
    s.rayYaw = st[0xB0 / 4];
    s.rayPitch = st[0xB4 / 4];
    s.focusAbove = above;
    for (int i = 0; i < 3; ++i) {
        s.cam[i] = out[12 + i];
        s.focus[i] = focus[i];
        s.moved[i] = delta[i];
    }
}

// ---- Shake
std::atomic<bool> g_logShakeBlur{false};

std::atomic<int> g_blurShakeLogs{0};

void OnShakeAdd(safetyhook::Context& ctx) {
    float& blur = *reinterpret_cast<float*>(ctx.rsp + patches::kShakeBlurArg);
    float k = g_shake.load(std::memory_order_relaxed);
    float gameBlur = blur;
    bool scripted = k != 1.0f && ScriptedCamera(g_world.load(std::memory_order_relaxed));
    if (gameBlur > 0.0f && g_blurShakeLogs.fetch_add(1, std::memory_order_relaxed) < 40) {
        float out = k <= 0.0f ? 0.0f : scripted ? gameBlur : gameBlur * k;
        logger::Info("Camera: shake with blur (shake {:.0f}%{}, power {:.2f} / {:.2f}): blur {:.2f} -> {:.2f}", k * 100.0f,
                     scripted ? ", cinematic" : "", ctx.xmm2.f32[0], ctx.xmm3.f32[0], gameBlur, out);
    }
    if (k <= 0.0f && blur != 0.0f) {  // 0 %: no shake blur anywhere (cutscenes too)
        if (!g_logShakeBlur.exchange(true)) logger::Info("Camera: shake blur removed (shake 0%, game blur {:.2f})", blur);
        blur = 0.0f;
    }
    if (k == 1.0f) return;
    if (scripted) return;
    float h = ctx.xmm2.f32[0], v = ctx.xmm3.f32[0];
    if (!g_logShake.exchange(true))
        logger::Info("Camera: shake x{:.2f} applied (game power {:.2f} / {:.2f} -> {:.2f} / {:.2f}, blur {:.2f} -> {:.2f})",
                     k, h, v, h * k, v * k, blur, blur * k);
    ctx.xmm2.f32[0] = h * k;
    ctx.xmm3.f32[0] = v * k;
    blur *= k;
}

// ---- NPC dialogue camera
void OnNpcUpdate(safetyhook::Context& ctx) { g_npcState.store(ctx.rcx, std::memory_order_relaxed); }

// ---- Scripted camera state for other features (gamestate): sampled once per frame from the live World.
std::atomic<bool> g_scripted{false};
std::atomic<uint64_t> g_scriptedFrame{0};  // framelimiter frame it was sampled in (0 = never)

void SampleScripted(uintptr_t world) {
    uint64_t frame = framelimiter::Frame();
    uint64_t seen = g_scriptedFrame.load(std::memory_order_relaxed);
    if (seen == frame || !g_scriptedFrame.compare_exchange_strong(seen, frame)) return;
    g_scripted.store(ScriptedCamera(world), std::memory_order_relaxed);
}

// ---- Test view (gfxtest): a turn of the rendered view in place
std::atomic<bool> g_testView{false};
std::atomic<float> g_testYaw{0.0f}, g_testPitch{0.0f};
std::atomic<unsigned> g_testViewApplied{0};
std::atomic<float> g_viewYaw{0.0f}, g_viewPitch{0.0f};  // GameView
std::atomic<bool> g_viewSeen{false};
std::atomic<float> g_lastCamZ{NAN};  // rendered gameplay camera height (GetCameraMatrix), for the lift check

// Rows right, up, back: forward = -back.
void NoteView(const float* m) {
    float fx = -m[8], fy = -m[9], fz = -m[10];
    g_viewYaw.store(std::atan2(fy, fx) * 57.29578f, std::memory_order_relaxed);
    g_viewPitch.store(std::asin(std::clamp(fz, -1.0f, 1.0f)) * 57.29578f, std::memory_order_relaxed);
    g_viewSeen.store(true, std::memory_order_relaxed);
}

// Rows right, up, back (Z up). Pitch around the camera's own right vector first, then yaw around world Z; the
// position row stays, so the camera turns where it stands.
void TurnView(float* m) {
    float p = g_testPitch.load(std::memory_order_relaxed) * 0.017453293f;
    float y = g_testYaw.load(std::memory_order_relaxed) * 0.017453293f;
    float cp = std::cos(p), sp = std::sin(p), cy = std::cos(y), sy = std::sin(y);
    float u[3], b[3];
    for (int i = 0; i < 3; ++i) {
        u[i] = m[4 + i] * cp + m[8 + i] * sp;  // the view direction (-back) tilts toward up
        b[i] = m[8 + i] * cp - m[4 + i] * sp;
    }
    for (int i = 0; i < 3; ++i) {
        m[4 + i] = u[i];
        m[8 + i] = b[i];
    }
    for (int row = 0; row < 3; ++row) {
        float x = m[row * 4], yy = m[row * 4 + 1];
        m[row * 4] = x * cy - yy * sy;
        m[row * 4 + 1] = x * sy + yy * cy;
    }
    g_testViewApplied.fetch_add(1, std::memory_order_relaxed);
}

// ---- Camera state class (rail camera check, log)
using GetClassFn = void*(__fastcall*)(void*);
using GetNameFn = const uint64_t*(__fastcall*)(void*);

void* ClassOf(uintptr_t state) {
    auto* obj = reinterpret_cast<void*>(state);
    return reinterpret_cast<GetClassFn>((*reinterpret_cast<void***>(obj))[1])(obj);
}

// Classifies the active state once per state class (by vtable): rail camera or not, and logs the switch.
bool RailCamera(uintptr_t world) {
    uintptr_t state = ActiveState(world);
    if (!state) return false;
    uintptr_t vt = Read<uintptr_t>(state);
    if (vt == g_stateVt) return g_stateRail;
    g_stateVt = vt;
    void* cls = ClassOf(state);
    g_stateRail = cls && g_isAName && g_isAName(cls, &kTrackStateHash);
    int name = -1;
    uint64_t hash = 0;
    if (cls) {
        if (const uint64_t* n = reinterpret_cast<GetNameFn>((*reinterpret_cast<void***>(cls))[2])(cls)) hash = *n;
        for (int i = 0; i < static_cast<int>(std::size(kStateNames)); ++i)
            if (gearlist::NameHash(kStateNames[i]) == hash) name = i;
    }
    bool wasFree = g_stateName >= 0 && g_stateName < kFreeStates;
    bool isFree = name >= 0 && name < kFreeStates;
    if (g_stateName != -2 && !(wasFree && isFree) && name != g_stateName) {
        if (isFree)
            logger::Info("Camera: camera state {} (free camera again)", kStateNames[name]);
        else if (name >= 0)
            logger::Info("Camera: camera state {}{}", kStateNames[name],
                         g_stateRail ? " (rail camera: height/side offset eased out)" : "");
        else
            logger::Info("Camera: camera state class {:#018x}{}", hash,
                         g_stateRail ? " (rail camera: height/side offset eased out)" : "");
    }
    g_stateName = name;
    g_focusState.store(name >= 0 && (std::string_view(kStateNames[name]) == "FocusCameraState" ||
                                     std::string_view(kStateNames[name]) == "ForcedFocusCameraState"),
                       std::memory_order_relaxed);
    return g_stateRail;
}

// ---- Height / side offset
// `cam` is the active camera (world +0x1D8), `rail` its state is a rail camera.
void ApplyOffset(uintptr_t world, uintptr_t cam, float* m, bool rail) {
    float h = g_height.load(std::memory_order_relaxed), sd = g_side.load(std::memory_order_relaxed);
    bool aiming = timing::Seconds() - g_aimSeenT.load(std::memory_order_relaxed) < kAimSeenS;
    if (aiming) sd += kAimSide;
    if (aiming != g_aimWas) {
        g_aimWas = aiming;
        double now = timing::Seconds();
        if (aiming) {
            g_aimStartT = now;
            g_aimReachedT = -1;
            g_aimMaxSide = g_curSide;
            g_aimFrames = 0;
            logger::Info("Camera: aim side offset easing in (side {:+.0f} -> {:+.0f})", g_curSide, sd);
        } else {
            logger::Info("Camera: aim side offset easing out after {:.1f} s of aim (side {:+.0f} -> {:+.0f}; {} "
                         "frames eased, {})",
                         now - g_aimStartT, g_curSide, sd, g_aimFrames,
                         g_aimReachedT >= 0 ? std::format("reached {:+.0f} after {:.2f} s", g_aimMaxSide,
                                                          g_aimReachedT - g_aimStartT)
                                            : std::format("never reached the aim side, got to {:+.0f}", g_aimMaxSide));
        }
    }
    if (h == 0.0f && sd == 0.0f && g_curHeight == 0.0f && g_curSide == 0.0f) {
        g_offsetTimer.Reset();
        return;
    }
    bool gameplay = cam && cam == g_gameplayCam.load(std::memory_order_relaxed) && !ScriptedCamera(world);
    float dt = g_offsetTimer.Step();
    if (!gameplay) {
        g_curHeight = g_curSide = 0.0f;  // cuts are instant: no offset from the first cinematic frame
        return;
    }
    if (rail) h = sd = 0.0f;  // eased out: the track state blends over from the free camera too
    float a = timing::SmoothFactor(kOffsetRate, dt);
    g_curHeight += (h - g_curHeight) * a;
    g_curSide += (sd - g_curSide) * a;
    if (std::fabs(g_curHeight - h) < 0.01f) g_curHeight = h;
    if (std::fabs(g_curSide - sd) < 0.01f) g_curSide = sd;
    if (aiming) {
        ++g_aimFrames;
        g_aimMaxSide = std::max(g_aimMaxSide, g_curSide);
        if (g_aimReachedT < 0 && g_curSide == sd) g_aimReachedT = timing::Seconds();
    }
    if (!m || (g_curHeight == 0.0f && g_curSide == 0.0f)) return;

    // Rows: right, up, back, position (Z up). Side moves along the right vector projected on the ground.
    float rx = m[0], ry = m[1];
    float len = std::sqrt(rx * rx + ry * ry);
    if (len > 1e-4f) {
        m[12] += rx / len * g_curSide;
        m[13] += ry / len * g_curSide;
    }
    m[14] += g_curHeight;
    if ((h != 0.0f || sd != 0.0f) && !g_logOffset.exchange(true))
        logger::Info("Camera: offset applied (height {:+.0f}, side {:+.0f}{})", h, sd, aiming ? ", aiming" : "");
}

// ---- Camera editor orbit: the rendered view turned around Death (the focus point), render copy only
// v rotated by `angle` (radians) around the unit axis k (Rodrigues).
void Rotate(float* v, const float* k, float angle) {
    float c = std::cos(angle), s = std::sin(angle);
    float kv = k[0] * v[0] + k[1] * v[1] + k[2] * v[2];
    float x[3] = {k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0]};
    for (int i = 0; i < 3; ++i) v[i] = v[i] * c + x[i] * s + k[i] * kv * (1.0f - c);
}

// Pivot: the platform camera's focus point when it is a plausible distance in front of the camera, else the point the
// on-foot distance away along the view.
void OrbitPivot(const float* m, float* p) {
    float f[3] = {g_focus[0].load(std::memory_order_relaxed), g_focus[1].load(std::memory_order_relaxed),
                  g_focus[2].load(std::memory_order_relaxed)};
    float d[3] = {f[0] - m[12], f[1] - m[13], f[2] - m[14]};
    float dist = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (std::isfinite(dist) && dist > 10.0f && dist < 3000.0f) {
        for (int i = 0; i < 3; ++i) p[i] = f[i];
        return;
    }
    float r = g_platMaxGame * g_distance.load(std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i) p[i] = m[12 + i] - m[8 + i] * r;
}

// Rows right, up, back, position (Z up). Pitch around the camera's flattened right vector (+ = the camera rises above
// Death and looks down more), then yaw around world Z, both around the pivot.
void ApplyOrbit(float* m) {
    float yaw = g_orbitYaw.load(std::memory_order_relaxed) * 0.017453293f;
    float pitch = g_orbitPitch.load(std::memory_order_relaxed) * 0.017453293f;
    if (yaw == 0.0f && pitch == 0.0f) return;
    float p[3];
    OrbitPivot(m, p);
    float o[3] = {m[12] - p[0], m[13] - p[1], m[14] - p[2]};
    float len = std::sqrt(m[0] * m[0] + m[1] * m[1]);
    if (len > 1e-4f) {
        // A rotation by +a around right turns back toward -up (right x back = -up): the camera sinks. So -pitch.
        float k[3] = {m[0] / len, m[1] / len, 0.0f};
        for (float* v : {m, m + 4, m + 8, o}) Rotate(v, k, -pitch);
    }
    const float z[3] = {0.0f, 0.0f, 1.0f};
    for (float* v : {m, m + 4, m + 8, o}) Rotate(v, z, yaw);
    for (int i = 0; i < 3; ++i) m[12 + i] = p[i] + o[i];
}

void NoteProbe(const float* game, const float* m) {
    std::lock_guard lock(g_probeMutex);
    EditorProbe& p = g_probe;
    ++p.frames;
    for (int i = 0; i < 3; ++i) {
        p.gamePos[i] = game[12 + i];
        p.right[i] = game[i];
        p.back[i] = game[8 + i];
        p.outPos[i] = m[12 + i];
        p.outBack[i] = m[8 + i];
        p.focus[i] = g_focus[i].load(std::memory_order_relaxed);
    }
    p.focusValid = std::isfinite(p.focus[0]);
    p.maxGame = g_platMaxGame;
    p.maxApplied = g_maxApplied.load(std::memory_order_relaxed);
    p.platformUpdates = g_platformUpdates.load(std::memory_order_relaxed);
    p.curHeight = g_curHeight;
    p.curSide = g_curSide;
    p.shake = g_shake.load(std::memory_order_relaxed);
    p.orbit = g_orbitOn.load(std::memory_order_relaxed);
}

// ---- Photo mode free camera: the rendered gameplay view replaced by DS2Fix's own (render copy only)
std::mutex g_freeMx;
std::atomic<bool> g_freeOn{false};
FreeCam g_free;                            // under g_freeMx
std::atomic<unsigned> g_freeApplied{0};
std::atomic<float> g_rendered[6] = {NAN, NAN, NAN, 0.0f, 0.0f, 0.0f};  // position, yaw, pitch (deg) as rendered

std::atomic<float> g_renderedAxes[6] = {NAN, NAN, NAN, NAN, NAN, NAN};  // right row, forward (-back) as rendered

void NoteRendered(const float* m) {
    for (int i = 0; i < 3; ++i) g_rendered[i].store(m[12 + i], std::memory_order_relaxed);
    for (int i = 0; i < 3; ++i) {
        g_renderedAxes[i].store(m[i], std::memory_order_relaxed);
        g_renderedAxes[3 + i].store(-m[8 + i], std::memory_order_relaxed);
    }
    float fx = -m[8], fy = -m[9], fz = -m[10];
    g_rendered[3].store(std::atan2(fy, fx) * 57.29578f, std::memory_order_relaxed);
    g_rendered[4].store(std::asin(std::clamp(fz, -1.0f, 1.0f)) * 57.29578f, std::memory_order_relaxed);
}

// Rows right, up, back, position (Z up). The handedness of the game's own matrix is kept.
void ApplyFree(float* m) {
    FreeCam c;
    {
        std::lock_guard lock(g_freeMx);
        c = g_free;
    }
    const float* r0 = m;
    const float* u0 = m + 4;
    const float* b0 = m + 8;
    float hand = (r0[1] * u0[2] - r0[2] * u0[1]) * b0[0] + (r0[2] * u0[0] - r0[0] * u0[2]) * b0[1] +
                 (r0[0] * u0[1] - r0[1] * u0[0]) * b0[2];
    float y = c.yaw * 0.017453293f, p = std::clamp(c.pitch, -89.0f, 89.0f) * 0.017453293f, rl = c.roll * 0.017453293f;
    float f[3] = {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)};
    float len = std::sqrt(f[0] * f[0] + f[1] * f[1]);
    float r[3] = {f[1] / len, -f[0] / len, 0.0f};  // forward x world up
    float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    float cr = std::cos(rl), sr = std::sin(rl);
    for (int i = 0; i < 3; ++i) {
        float ri = r[i] * cr + u[i] * sr, ui = u[i] * cr - r[i] * sr;
        m[i] = hand < 0 ? -ri : ri;
        m[4 + i] = ui;
        m[8 + i] = -f[i];
        m[12 + i] = c.pos[i];
    }
    g_freeApplied.fetch_add(1, std::memory_order_relaxed);
}

// ---- Elevator / lift switches (lift: always on, dev sw for comparisons; rail: F2 Dev > Testing; see "Moving platforms")
std::atomic<bool> g_liftRide{true};      // the on-foot camera held with a moving lift (always on; dev sw for comparisons)
std::atomic<bool> g_liftJump{true};      // no jump hold on a moving lift (always on; dev sw for comparisons)
std::atomic<bool> g_railNoOffset{true};  // "Rail cameras: no height/side offset"
std::atomic<double> g_lastRideAt{-1e9};  // CamSeconds of the last frame a lift ride was active

// ---- Jump camera hold: shared state (decision: OnAerialUpdate, game thread; render: ApplyJumpHold, matrix hook)
constexpr double kHoldEase = 0.35;            // s, release ease after landing
std::atomic<bool> g_jumpHold{false};          // F2 Dev Testing switch (not saved); off = the game's jump camera (unfinished)
std::atomic<bool> g_jhActive{false};          // the decision says "held"
std::atomic<unsigned> g_jhId{0};              // counts up with every take-off (a new hold: new held values)
std::atomic<float> g_jhDrop{0.0f};            // how far the held camera goes down with Death (<= 0)
std::atomic<uint64_t> g_jhFrame{0};           // framelimiter frame of the last decision (platform camera ran)

// Jump camera check (jumptest.cpp): both threads write g_stats under g_statsMx while recording.
std::atomic<bool> g_recording{false};
std::mutex g_statsMx;
AerialStats g_stats;

// Matrix hook only.
unsigned g_jhApplied = 0;                     // hold id whose held values are set
bool g_jhDecided = false;                     // the decision said "held" last time (take-off = its rising edge)
unsigned g_jhDecidedId = 0;                   // ... for this hold id
bool g_jhLiftSkip = false;                    // the current hold is a jump on a moving lift: left to the game
bool g_jhRendering = false;                   // the last gameplay matrix was held
float g_heldZ = 0, g_heldPitch = 0, g_heldX = 0, g_heldY = 0;  // the camera when the hold started
float g_lastDz = 0, g_lastDp = 0;             // correction applied to the last held matrix
float g_relDz = 0, g_relDp = 0;               // correction at landing (the plain ease, Dev switch off)
jumpcam::Release g_release;                   // the release after landing (catch-up)
double g_easeAt = -1;                         // release start (landing, s), -1 = none
float g_lastGameZ = 0, g_lastGamePitch = 0;   // the game's camera on the last held matrix
// The 0.5 s after a landing (jumptest): the rendered and the game's camera at landing.
double g_landAt = -1, g_landAtReal = -1;  // landing time: camera clock, real time (log)
float g_landZ = 0, g_landPitch = 0, g_landGameZ = 0, g_landGamePitch = 0;
float g_prevZ = 0, g_prevPitch = 0, g_prevX = 0, g_prevY = 0;  // last rendered platform camera (after the hold) ...
uint64_t g_prevFrame = 0;                                        // ... in this framelimiter frame (0 = none)

float PitchOf(const float* m) { return std::asin(std::clamp(-m[10], -1.0f, 1.0f)) * 57.29578f; }  // forward = -back

// Turns the view rows (right, up, back) in place so the view's pitch changes by `deg` (+ = looks up), around the
// horizontal axis forward x world up; works for either handedness of the game's matrix. The position row stays.
void Pitch(float* m, float deg) {
    float fx = -m[8], fy = -m[9];
    float len = std::sqrt(fx * fx + fy * fy);
    if (len < 1e-4f || deg == 0.0f) return;
    const float k[3] = {fy / len, -fx / len, 0.0f};  // (forward x Z): turning forward around it by + tilts it up
    for (float* v : {m, m + 4, m + 8}) Rotate(v, k, deg * 0.017453293f);
}

void HoldStats(const float* game, const float* m, bool held, float frameTurn) {
    if (!g_recording.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(g_statsMx);
    AerialStats& s = g_stats;
    s.endDz = m[14] - game[14];
    s.endDpitch = PitchOf(m) - PitchOf(game);
    s.easing = g_easeAt >= 0;
    static float lastZ = 0, lastP = 0;
    static bool haveLast = false;
    if (!held) {
        double since = g_landAt >= 0 ? CamSeconds() - g_landAt : -1;
        auto mx = [](float& v, float d) { v = std::max(v, std::fabs(d)); };
        if (since >= 0 && since <= 0.5) {
            mx(s.landDz, m[14] - g_landZ);
            mx(s.landDpitch, PitchOf(m) - g_landPitch);
            mx(s.landGameDz, game[14] - g_landGameZ);
            mx(s.landGameDpitch, PitchOf(game) - g_landGamePitch);
        }
        if (since >= 0 && since <= 1.5) {
            if (!haveLast) lastZ = g_landZ, lastP = g_landPitch;
            mx(s.landStepDz, m[14] - lastZ);
            mx(s.landStepDpitch, PitchOf(m) - lastP);
        }
        lastZ = m[14];
        lastP = PitchOf(m);
        haveLast = since >= 0;
        return;
    }
    haveLast = false;
    ++s.heldMatrices;
    auto mx = [](float& v, float d) { v = std::max(v, std::fabs(d)); };
    mx(s.gameDz, game[14] - g_heldZ);
    mx(s.gameDpitch, PitchOf(game) - g_heldPitch);
    mx(s.outDz, m[14] - g_heldZ);
    if (frameTurn != 0.0f) {  // turned toward Death on purpose: not a pitch change the hold let through
        ++s.framedMatrices;
        mx(s.maxFrameTurn, frameTurn);
    } else {
        mx(s.outDpitch, PitchOf(m) - g_heldPitch);
    }
    mx(s.outDxy, std::hypot(m[12] - g_heldX, m[13] - g_heldY));
}

// The rendered gameplay matrix (platform camera, not a rail, cinematic or dialogue camera), before the height / side
// offset: while held, its height is the take-off one (lowered by the drop) and its pitch the take-off one; after the
// hold the correction eases out. Without a decision for 3 frames (another camera state) the hold ends. Called once or
// more per frame with the game's fresh matrix each time, so nothing accumulates.
void ApplyJumpHold(float* m) {
    float game[16];
    std::memcpy(game, m, sizeof game);
    bool fresh = framelimiter::Frame() - g_jhFrame.load(std::memory_order_relaxed) <= 3;
    bool held = fresh && g_jhActive.load(std::memory_order_relaxed) && g_jumpHold.load(std::memory_order_relaxed);
    float pitch = PitchOf(m);
    double now = CamSeconds();
    // A take-off on (or right off) a moving lift: left to the game's camera (liftlogic::LiftJump), the whole jump.
    {
        unsigned id = g_jhId.load(std::memory_order_relaxed);
        if (held && (!g_jhDecided || id != g_jhDecidedId)) {  // a take-off
            g_jhLiftSkip = g_liftJump.load(std::memory_order_relaxed) &&
                           liftlogic::LiftJump(now, g_lastRideAt.load(std::memory_order_relaxed));
            static int logs = 0;
            if (g_jhLiftSkip && logs++ < 20)
                logger::Write(std::format("Camera: jump on a moving lift: the jump camera hold is left out (the lift "
                                          "moves Death under a held camera; last ride frame {:.2f} s ago)",
                                          now - g_lastRideAt.load(std::memory_order_relaxed)));
        }
        g_jhDecided = held;
        g_jhDecidedId = id;
        if (!held) g_jhLiftSkip = false;
        if (g_jhLiftSkip) held = false;
    }
    uint64_t frame = framelimiter::Frame();
    bool prev = g_prevFrame && frame - g_prevFrame <= 2;  // the platform camera rendered just before
    if (!prev) {  // back from another camera (cinematic, rail, menu): nothing carried over
        g_jhRendering = false;
        g_easeAt = -1;
        g_release.active = false;
    }
    float dz = 0, dp = 0, frameTurn = 0;
    if (held) {
        unsigned id = g_jhId.load(std::memory_order_relaxed);
        if (id != g_jhApplied || !g_jhRendering) {  // take-off: hold the camera as it was rendered last
            g_jhApplied = id;
            g_landAt = -1;
            g_heldZ = prev ? g_prevZ : m[14];
            g_heldPitch = prev ? g_prevPitch : pitch;
            g_heldX = prev ? g_prevX : m[12];
            g_heldY = prev ? g_prevY : m[13];
            g_easeAt = -1;
            if (!g_logAerial.exchange(true))
                logger::Info("Camera: jump camera hold applied (camera kept at height {:.0f}, pitch {:.1f})", g_heldZ,
                             g_heldPitch);
        }
        dz = jumpcam::ClampHold(g_heldZ + g_jhDrop.load(std::memory_order_relaxed) - m[14]);
        dp = g_heldPitch - pitch;
        // Death stays in the picture: turned toward him when he'd leave the game's framing by too much.
        float f[3] = {g_focus[0].load(std::memory_order_relaxed), g_focus[1].load(std::memory_order_relaxed),
                      g_focus[2].load(std::memory_order_relaxed)};
        if (!std::isnan(f[0]) && !std::isnan(f[2])) {
            float hd = std::max(1.0f, std::hypot(f[0] - m[12], f[1] - m[13]));
            float elevGame = std::atan2(f[2] - m[14], hd) * 57.29578f;
            float elevHeld = std::atan2(f[2] - (m[14] + dz), hd) * 57.29578f;
            frameTurn = jumpcam::KeepInFrame(pitch, elevGame, elevHeld, g_platFov, dp);
        }
        g_lastDz = dz;
        g_lastDp = dp;
        g_lastGameZ = m[14];
        g_lastGamePitch = pitch;
        g_jhRendering = true;
    } else {
        if (g_jhRendering) {  // landed (or the hold was switched off / the camera state changed): release
            g_jhRendering = false;
            g_relDz = g_lastDz;
            g_relDp = g_lastDp;
            g_easeAt = now;
            g_release.Begin(now, g_prevZ, g_prevPitch, m[14], pitch);

            g_landAt = now;
            g_landAtReal = timing::Seconds();
            g_landZ = g_prevZ;
            g_landPitch = g_prevPitch;
            g_landGameZ = g_lastGameZ;
            g_landGamePitch = g_lastGamePitch;
            if (g_recording.load(std::memory_order_relaxed)) {
                std::lock_guard lock(g_statsMx);
                ++g_stats.landings;
            }
        }
        if (g_easeAt >= 0) {
            if (g_release.active) {  // catches up with the game's camera (about a second)
                if (g_release.Step(now, m[14], pitch)) {
                    dz = g_release.dz;
                    dp = g_release.dp;
                } else {
                    g_easeAt = -1;
                    // The two clocks should agree outside pauses: a camera clock far behind the real one means a
                    // landing that stood still too long (report 2026-12-03, the clock stood still in gameplay).
                    static int logs = 0;
                    if (logs++ < 20)
                        logger::Info("Camera: landing release over after {:.2f} s ({:.2f} s real time; caught up "
                                     "{:+.1f} units, {:+.1f} deg)",
                                     now - g_landAt, timing::Seconds() - g_landAtReal, g_release.dzLand,
                                     g_release.dpLand);
                }
            } else {  // Dev switch off: the plain ease from the correction at landing
                float w = jumpcam::EaseOutWeight(static_cast<float>((now - g_easeAt) / kHoldEase));
                if (w <= 0.0f) g_easeAt = -1;
                dz = g_relDz * w;
                dp = g_relDp * w;
            }
        }
    }
    m[14] += dz;
    Pitch(m, dp);
    g_prevZ = m[14];
    g_prevPitch = PitchOf(m);
    g_prevX = m[12];
    g_prevY = m[13];
    g_prevFrame = frame;
    HoldStats(game, m, held, frameTurn);
}

std::atomic<TraceFn> g_trace{nullptr};  // test only (jumpcamtest): every gameplay matrix before / after the jump hold

float* __fastcall MatrixDetour(uintptr_t world, float* out) {
    float* m = g_matrixHook.call<float*>(world, out);
    g_world.store(world, std::memory_order_relaxed);
    if (world) SampleScripted(world);
    bool rail = false, gameplayCam = false;
    uintptr_t cam = world ? Read<uintptr_t>(world + 0x1D8) : 0;
    if (m && world) {
        if (cam && cam == g_gameplayCam.load(std::memory_order_relaxed)) {
            gameplayCam = true;
            NoteView(m);
            g_lastCamZ.store(m[14], std::memory_order_relaxed);  // the game's own camera height (lift check)
            rail = RailCamera(world);  // every frame, so the state log works at any offset
        }
        g_gameplayActive.store(gameplayCam, std::memory_order_relaxed);
        // Riding Despair and not aiming: the riding camera, for the horse aim's distance and FOV ("Aim on the horse").
        // (The aim state's camera is the gameplay one; another camera object is never the aim.)
        const bool aimCam = gameplayCam && g_stateName >= 0 &&
                            std::string_view(kStateNames[g_stateName]) == "TargetCameraState";
        if (cam && !aimCam && gearscroll::Riding() && !ScriptedCamera(world)) {
            for (int i = 0; i < 3; ++i) g_rideCam[i].store(m[12 + i], std::memory_order_relaxed);
            g_rideFov.store(fov::GetState().cameraDeg, std::memory_order_relaxed);
        }
    }
    const bool editor = g_orbitOn.load(std::memory_order_relaxed) || g_probeOn.load(std::memory_order_relaxed);
    const bool free = g_freeOn.load(std::memory_order_relaxed);
    // Paused (the game's pause count up and its camera matrix the same bit for bit): the last rendered view as it was,
    // nothing recomputed; the time doesn't count for our eases (campauselogic.h). A still camera in gameplay (standing,
    // aiming without turning) is live. Not with the camera editor open (its values change while the game is frozen)
    // or the test view turned.
    if (m && gameplayCam) {
        bool resumed = false;
        // A height / side / distance setting changed meanwhile (F2 menu): live, so the change shows.
        static float s_set[3] = {NAN, NAN, NAN};
        const float set[3] = {g_height.load(std::memory_order_relaxed), g_side.load(std::memory_order_relaxed),
                              g_distance.load(std::memory_order_relaxed)};
        bool settingsSame = std::memcmp(set, s_set, sizeof set) == 0;
        std::memcpy(s_set, set, sizeof set);
        bool allowed = !editor && settingsSame && !ScriptedCamera(world) && !g_testView.load(std::memory_order_relaxed);
        bool frozen = g_freeze.Step(timing::Seconds(), m, allowed, framelimiter::Paused(), resumed);
        g_pausedTotal.store(g_freeze.paused, std::memory_order_relaxed);
        if (frozen) {
            std::memcpy(m, g_freeze.out, sizeof g_freeze.out);
            g_prevFrame = framelimiter::Frame();  // the jump hold sees the platform camera as rendered just before
            if (!g_logFreeze.exchange(true))
                logger::Info("Camera: game paused: the view is kept exactly as rendered (aim view, jump hold, offset)");
            if (free) ApplyFree(m);
            else NoteRendered(m);
            return m;
        }
        if (resumed) {
            g_offsetTimer.Reset();  // the offset ease goes on from where it stood, no catch-up step
            static int logs = 0;
            if (logs++ < 30)
                logger::Info("Camera: view held behind the pause for {:.1f} s; camera clock {:.1f} s behind real time "
                             "(the paused time in all)",
                             g_freeze.heldFor, g_freeze.paused);
        }
    }
    if (m && g_testView.load(std::memory_order_relaxed)) TurnView(m);
    float game[16];
    if (m && editor) std::memcpy(game, m, sizeof game);
    const bool holdCam = m && gameplayCam && !rail && !ScriptedCamera(world);
    float pre[16];
    TraceFn trace = g_trace.load(std::memory_order_relaxed);
    if (holdCam && trace) std::memcpy(pre, m, sizeof pre);
    if (holdCam) ApplyJumpHold(m);
    if (holdCam && trace) trace(pre, m, g_jhRendering, g_easeAt >= 0);
    ApplyOffset(world, cam, m, rail && g_railNoOffset.load(std::memory_order_relaxed));
    if (m && gameplayCam) g_freeze.Rendered(m);
    if (!m || !gameplayCam || ScriptedCamera(world)) return m;
    if (g_orbitOn.load(std::memory_order_relaxed) && !rail) ApplyOrbit(m);
    if (free) ApplyFree(m);
    else NoteRendered(m);
    if (g_probeOn.load(std::memory_order_relaxed)) NoteProbe(game, m);
    return m;
}

// ---- Auto-centering
int g_autoCenterLogged = -1;  // game thread: the game's Camera Autocenter option as last logged

// ---- Moving platform ride (game thread; see the header; the decision is liftlogic::Ride)
std::atomic<uintptr_t> g_rideChr{0};      // the platform camera's focus character (Death), from the follow hook
std::atomic<uintptr_t> g_groundObj{0};    // ... its ground object as last recorded by the contact handler
std::atomic<uint64_t> g_groundFrame{0};   // framelimiter frame of that record
liftlogic::Ride g_ride;
bool g_riding = false;                    // a ride is logged as started (the decision's Riding() as last acted on)
double g_rideStart = 0;
float g_rideTotal = 0;                    // height the camera was carried this ride
unsigned g_rideFrames = 0;
float g_rideDz = 0;                       // this frame's lift step, for the look-at (OnAerialUpdate)
float g_rideLookTarget = 0;               // ... the look-at height to hold (Death + the pre-ride offset)
double g_rideDt = 0;                      // ... and the frame time
liftlogic::Hold g_hold;                   // camera / look-at offsets above Death before the ride
double g_holdPrevT = 0;
uintptr_t g_rideDzState = 0;
uint64_t g_rideDzFrame = 0;
std::atomic<bool> g_ridingPub{false};
std::atomic<unsigned> g_rides{0};
std::atomic<float> g_rideTotalPub{0.0f};

constexpr uint64_t kActorHash = gearlist::NameHash("Actor");
liftlogic::GroundPick g_groundPick;          // physics thread (the contact loop)

// The game object of a contact (body[+0x58][+0x18], see patches::kCamGroundContact), 0 for level geometry. SEH: raw
// physics pointers.
uintptr_t ContactObject(uintptr_t contact, const float** normal, uint16_t* kind) {
    __try {
        *normal = reinterpret_cast<const float*>(contact + 0x10);
        uintptr_t cd = Read<uintptr_t>(contact + 0x30);
        if (!cd) return 0;
        uintptr_t entity = cd + static_cast<intptr_t>(Read<int8_t>(cd + 0x20));
        if (entity == cd) return 0;
        uintptr_t body = Read<uintptr_t>(entity + 0x18);
        if (!body) return 0;
        *kind = Read<uint16_t>(body + 0x50);
        uintptr_t holder = Read<uintptr_t>(body + 0x58);
        return holder ? Read<uintptr_t>(holder + 0x18) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool GroundNormalSafe(const float* normal, float* nz) {
    __try {
        *nz = normal[2];
        return liftlogic::GroundNormal(normal);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsActor(uintptr_t obj) {
    __try {
        void* cls = ClassOf(obj);
        return cls && g_isAName && g_isAName(cls, &kActorHash);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void ObjectClassName(uintptr_t obj, char* out, size_t size);

// Each contact of a character's physics, before the game's filter and handler: an actor under Death's feet is his
// ground object this frame (liftlogic::GroundPick picks one when there are several).
void OnGroundContact(safetyhook::Context& ctx) {  // r14 = physics component, rbx = contact entry
    uintptr_t chr = g_rideChr.load(std::memory_order_relaxed);
    if (!chr || !ctx.r14 || !ctx.rbx || Read<uintptr_t>(ctx.r14 + 0x130) != chr) return;
    uintptr_t contact = Read<uintptr_t>(ctx.rbx);
    if (!contact) return;
    const float* normal = nullptr;
    uint16_t kind = 0xFFFF;
    uintptr_t obj = ContactObject(contact, &normal, &kind);
    float nz = 0;
    if (!normal || !GroundNormalSafe(normal, &nz)) return;
    bool actor = obj && IsActor(obj);
    // Diagnostic: each new kind of ground once (object class, or the body kind of objectless ground), at most 24.
    {
        static uintptr_t seen[24];
        static unsigned nSeen = 0;
        uintptr_t key = (obj ? obj : 0x10000u + kind) ^ (nz < 0 ? 1u : 0u);
        bool known = false;
        for (unsigned i = 0; i < nSeen; ++i) known |= seen[i] == key;
        if (!known && nSeen < 24) {
            seen[nSeen++] = key;
            char name[96] = "-";
            if (obj) ObjectClassName(obj, name, sizeof name);
            logger::Info("Camera: Death stands on {} (body kind {:#x}, normal z {:+.2f}{})",
                         obj ? name : "ground without an object", kind, nz,
                         obj ? (actor ? ", actor" : ", not an actor: not used") : "");
        }
    }
    if (!actor) return;
    g_groundPick.Offer(obj, framelimiter::Frame());
    g_groundObj.store(g_groundPick.Pick(), std::memory_order_relaxed);
    g_groundFrame.store(g_groundPick.Frame(), std::memory_order_relaxed);
}

// The object's world position (its vtbl[0x70] position getter, as the camera states call it on actors). SEH: the
// pointer comes from a contact a frame or two ago.
bool ObjectZ(uintptr_t obj, float* z) {
    __try {
        using PosFn = const float*(__fastcall*)(void*, float*);
        float tmp[4];
        const float* p = reinterpret_cast<PosFn>((*reinterpret_cast<void***>(obj))[0x70 / 8])(
            reinterpret_cast<void*>(obj), tmp);
        if (!p || !std::isfinite(p[2])) return false;
        *z = p[2];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void ObjectClassName(uintptr_t obj, char* out, size_t size) {
    out[0] = 0;
    __try {
        void* cls = ClassOf(obj);
        const uint64_t* n = cls ? reinterpret_cast<GetNameFn>((*reinterpret_cast<void***>(cls))[2])(cls) : nullptr;
        const char* s = n ? itemhelp::NameString(n) : nullptr;
        std::snprintf(out, size, "%s", s && *s ? s : "?");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        std::snprintf(out, size, "?");
    }
}

void EndRide(const char* why) {
    if (!g_riding) return;
    g_riding = false;
    g_ridingPub.store(false, std::memory_order_relaxed);
    logger::Info("Camera: moving platform ride ended ({}) after {:.1f} s: camera carried {:+.0f} units over {} frames",
                 why, CamSeconds() - g_rideStart, g_rideTotal, g_rideFrames);
}

// Each platform camera frame, before the follow step and the distance clamp: while Death's ground object moves up or
// down, the camera height is held at Death's height plus its offset from before the ride (liftlogic::Hold), so the
// clamp and everything after it see the camera where it was relative to Death; the look-at likewise in OnAerialUpdate.
void RideStep(uintptr_t state, uintptr_t chr, float* m) {
    g_rideChr.store(chr, std::memory_order_relaxed);
    if (!g_liftRide.load(std::memory_order_relaxed)) {  // dev sw=liftride=0 (comparisons): the game's camera
        if (g_ride.Riding()) g_ride.Stop();
        EndRide("switched off");
        return;
    }
    uint64_t frame = framelimiter::Frame();
    uintptr_t obj = g_groundObj.load(std::memory_order_relaxed);
    bool fresh = liftlogic::GroundFresh(obj != 0, frame, g_groundFrame.load(std::memory_order_relaxed));
    float z = 0;
    bool have = fresh && ObjectZ(obj, &z);
    double now = CamSeconds();
    liftlogic::Ride::Result r = g_ride.Step(have, have ? obj : 0, z, now);
    // Diagnostic (a lift report, 2026-12-08: no ride seen in an elevator): Death moving up or down steadily on the
    // on-foot camera without a ride is logged with what the ground object check saw, at most every 3 s.
    {
        static float lastZ = NAN;
        static double lastT = 0, runFrom = 0, logAt = 0;
        static float runZ = 0;
        float cz = 0;
        if (!g_ride.Riding() && ObjectZ(chr, &cz)) {
            float dz = std::isfinite(lastZ) ? cz - lastZ : 0.0f;
            double dt = now - lastT;
            bool moving = dt > 0 && dt < 0.2 && std::fabs(dz) / dt >= 15.0;
            if (!moving) runFrom = 0;
            else if (runFrom == 0) runFrom = now, runZ = lastZ;
            if (runFrom && now - runFrom >= 0.5 && now >= logAt) {
                logAt = now + 3;
                char name[96] = "not read";  // a stale object may be freed: no vtable calls on it
                if (obj && fresh) ObjectClassName(obj, name, sizeof name);
                logger::Info("Camera: Death moves {} {:.0f} units in {:.1f} s with no lift ride: ground object {} ({}{}), "
                             "object height {}",
                             cz > runZ ? "up" : "down", std::fabs(cz - runZ), now - runFrom, obj ? name : "none",
                             fresh ? "fresh" : "stale", have ? "" : ", no position",
                             have ? std::to_string(static_cast<int>(z)) : std::string("-"));
            }
        }
        lastZ = cz;
        lastT = now;
    }
    if (g_ride.Riding()) g_lastRideAt.store(now, std::memory_order_relaxed);
    if (r.event == liftlogic::Ride::Event::Ended || r.restarted) EndRide(r.why);
    if (r.event == liftlogic::Ride::Event::Started) {
        g_riding = true;
        g_ridingPub.store(true, std::memory_order_relaxed);
        g_rides.fetch_add(1, std::memory_order_relaxed);
        g_rideStart = now;
        g_rideTotal = 0;
        g_rideFrames = 0;
        char name[96];
        ObjectClassName(obj, name, sizeof name);
        logger::Info("Camera: moving platform ride: Death stands on a {} moving {} ({:.0f} units in {:.2f} s, {:.0f} "
                     "units/s); the on-foot camera rides along",
                     name, r.travel > 0 ? "up" : "down", std::fabs(r.travel),
                     r.speed > 0 ? std::fabs(r.travel) / r.speed : 0.0f, r.speed);
    }
    float deathZ = 0;
    const bool haveDeath = m && ObjectZ(chr, &deathZ);
    const double dt = now > g_holdPrevT && now - g_holdPrevT < 0.2 ? now - g_holdPrevT : 0.0;
    g_holdPrevT = now;
    if (!haveDeath) return;
    float* look = reinterpret_cast<float*>(state + 0x150);
    if (!g_ride.Riding()) {
        g_hold.Record(now, m[14] - deathZ, look[2] - deathZ);
        return;
    }
    if (r.event == liftlogic::Ride::Event::Started) {
        const double run = r.speed > 0 ? std::fabs(r.travel) / r.speed : 0.0;
        if (!g_hold.Start(now - run - 1.0 / 60.0)) g_hold.Record(now, m[14] - deathZ, look[2] - deathZ), g_hold.Start(now);
        logger::Info("Camera: moving platform ride holds the camera {:+.0f} and the look-at {:+.0f} above Death "
                     "(now {:+.0f} / {:+.0f})",
                     g_hold.CamRel(), g_hold.LookRel(), m[14] - deathZ, look[2] - deathZ);
    }
    // Before the game's follow step and clamp: the camera back at Death's height plus the pre-ride offset (the game
    // then only adds its sideways follow); the look-at the same way in OnAerialUpdate.
    const float camZ = liftlogic::Hold::Step(m[14], deathZ + g_hold.CamRel(), r.dz, dt);
    const float carry = camZ - m[14];
    m[14] = camZ;
    g_rideTotal += carry;
    ++g_rideFrames;
    g_rideTotalPub.store(g_rideTotal, std::memory_order_relaxed);
    g_rideDz = r.dz;
    g_rideDt = dt;
    g_rideLookTarget = deathZ + g_hold.LookRel();
    g_rideDzState = state;
    g_rideDzFrame = frame;
}

// The object's world position (vtbl[0x70], as ObjectZ).
bool ObjectPos(uintptr_t obj, float* out) {
    __try {
        using PosFn = const float*(__fastcall*)(void*, float*);
        float tmp[4];
        const float* p = reinterpret_cast<PosFn>((*reinterpret_cast<void***>(obj))[0x70 / 8])(
            reinterpret_cast<void*>(obj), tmp);
        if (!p || !std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return false;
        out[0] = p[0], out[1] = p[1], out[2] = p[2];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnAutoCenterFollow(safetyhook::Context& ctx) {  // rbx = Options, rdi = state, rsi = character, r14 = matrix
    RideStep(ctx.rdi, ctx.rsi, reinterpret_cast<float*>(ctx.r14));
    if (!ctx.rbx) return;
    g_options.store(ctx.rbx, std::memory_order_relaxed);
    int on = Read<uint8_t>(ctx.rbx + 0x39) != 0;
    if (on != g_autoCenterLogged) {
        g_autoCenterLogged = on;
        logger::Info("Camera: the game's Camera Autocenter option is {}{}", on ? "on" : "off",
                     on ? "" : " (on-foot camera: no tilt recentering, follows Death sideways only; vertical moves "
                               "such as lifts only reach it through the distance clamp)");
    }
}

void OnAutoCenterRotate(safetyhook::Context& ctx) {  // r13 = Options
    if (ctx.r13) g_options.store(ctx.r13, std::memory_order_relaxed);
}

void OnAutoCenterWallClimb(safetyhook::Context& ctx) {  // rbx = WallClimbCameraState
    NoteGameplayState(ctx.rbx);
    uintptr_t options = g_options.load(std::memory_order_relaxed);
    if (!options || Read<uint8_t>(options + 0x39) != 0) return;  // game option on (or not seen yet): game behaviour
    auto* flag = reinterpret_cast<uint8_t*>(ctx.rbx + 0x130);
    if (!*flag) return;
    if (!g_logWallCenter.exchange(true))
        logger::Write("Camera: wall-climb camera recentering skipped (the game's Camera Autocenter option is off)");
    *flag = 0;
}

// ---- Jump camera hold: the decision (game thread, in the platform camera's update; see jumpcamlogic.h)
constexpr uint16_t kMoveInAir = 0x1, kMoveAirAttack = 0x800;  // CharMoveStateDesc +0xD0: InAir, AirAttack
constexpr uint64_t kCharMoveStateHash = gearlist::NameHash("CharacterMoveState");
jumpcam::Tracker g_tracker;
constexpr unsigned kHoldLogs = 20;  // holds per session whose phase changes are logged (reports)
unsigned g_holdLogs = 0;            // ... logged so far
unsigned g_holdLogged = 0;          // the hold (Tracker::holds) last logged, to log its end too
bool g_holdLogOn = true;            // the hold switch as last seen by the hold log
uintptr_t g_trackState = 0;    // platform camera state the tracker follows
uint64_t g_trackFrame = 0;     // framelimiter frame of its last update
uintptr_t g_moveVt = 0;        // vtable of the last move state checked ...
bool g_moveIsChar = false;     // ... it is a CharacterMoveState (has a CharMoveStateDesc)
constexpr int kNameCache = 32;
constexpr uint8_t kNameJump = 1, kNameSlam = 2, kNameLaunch = 4, kNameEvade = 8, kNameTraversal = 16, kNameGround = 32,
                  kNameTeleport = 64;
uintptr_t g_nameDesc[kNameCache] = {};  // move state descs whose name was checked ...
uint8_t g_nameKind[kNameCache] = {};    // ... kName* bits (jumpcamlogic.h IsJumpName, IsSlamName, ...)
int g_nameNext = 0;

// Flags of the character's current move state (the game's getCurrentMoveStateDesc: character +0x3B0, its desc at
// +0x10), 0 if it has none or it isn't a CharacterMoveState (the camera update makes the same class check). The
// flag bits are the CharMoveStateDesc property setters' (0x14042FExx: InAir sets bit 0, AirAttack bit 11).
// `state` / `descOut` get the move state and its desc (0 if not a CharacterMoveState) for the check's log.
uint16_t MoveStateFlags(uintptr_t chr, uintptr_t* state = nullptr, uintptr_t* descOut = nullptr) {
    uintptr_t ms = chr ? Read<uintptr_t>(chr + 0x3B0) : 0;
    if (state) *state = ms;
    if (descOut) *descOut = 0;
    if (!ms || !g_isAName) return 0;
    uintptr_t vt = Read<uintptr_t>(ms);
    if (vt != g_moveVt) {
        g_moveVt = vt;
        void* cls = ClassOf(ms);
        g_moveIsChar = cls && g_isAName(cls, &kCharMoveStateHash);
    }
    if (!g_moveIsChar) return 0;
    uintptr_t desc = Read<uintptr_t>(ms + 0x10);
    if (descOut) *descOut = desc;
    return desc ? Read<uint16_t>(desc + 0xD0) : 0;
}

// Appends text to a fixed buffer (truncating).
void Append(char* out, size_t size, const char* text) {
    size_t n = std::strlen(out);
    while (*text && n + 1 < size) out[n++] = *text++;
    out[n] = 0;
}

// A name for the jump camera hold (jump states) and its check's log (descs carry no name field of a known offset): the
// Name fields of the move state desc the game's Name table turns into text (8-byte aligned, up to its flags at +0xD0;
// at most 3, with their offsets), else the move state's class name. The Name lookup misses harmlessly (empty text) on other values.
// Game thread, plain data only (SEH).
void MoveName(uintptr_t ms, uintptr_t desc, char* out, size_t size) {
    out[0] = 0;
    __try {
        int found = 0;
        for (int off = 0; desc && off < 0xD0 && found < 3; off += 8) {
            if (Read<uint64_t>(desc + off) == 0) continue;
            const char* s = itemhelp::NameString(reinterpret_cast<const void*>(desc + off));
            if (!s || !*s) continue;
            char at[16];
            std::snprintf(at, sizeof at, "%s+%#x ", found ? ", " : "", off);
            Append(out, size, at);
            Append(out, size, s);
            ++found;
        }
        if (found || !ms) return;
        void* cls = ClassOf(ms);
        const uint64_t* n = cls ? reinterpret_cast<GetNameFn>((*reinterpret_cast<void***>(cls))[2])(cls) : nullptr;
        const char* s = n ? itemhelp::NameString(n) : nullptr;
        Append(out, size, "class ");
        Append(out, size, s && *s ? s : "?");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        Append(out, size, " (read failed)");
    }
}

// Counts a frame in the focus character's current move state (first frame in a desc: its name is looked up).
void RecordMove(uintptr_t ms, uintptr_t desc, uint16_t flags) {
    AerialStats& s = g_stats;
    uintptr_t key = desc ? desc : ms;
    for (int i = 0; i < s.moveCount; ++i)
        if (s.moves[i].desc == key) {
            ++s.moves[i].frames;
            s.current = i;
            return;
        }
    if (s.moveCount == AerialStats::kMaxMoves) {
        ++s.movesDropped;
        s.current = -1;
        return;
    }
    s.current = s.moveCount;
    auto& m = s.moves[s.moveCount++];
    m.desc = key;
    m.flags = flags;
    m.frames = 1;
    MoveName(ms, desc, m.name, sizeof m.name);
}

// Height of a point along the camera's up axis (camera +0x50), as the height step measures it.
float Height(uintptr_t state, uintptr_t point) {
    uintptr_t cam = Read<uintptr_t>(state + 0x38);
    const float* p = reinterpret_cast<const float*>(point);
    if (!cam) return p[2];
    const float* up = reinterpret_cast<const float*>(cam + 0x50);
    return p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
}

// What the move state is by its name (jumpcamlogic.h IsJumpName / IsSlamName / IsLaunchName / IsEvadeName /
// IsTraversalName), looked up once per desc: kName* bits.
uint8_t NameKind(uintptr_t ms, uintptr_t desc) {
    if (!desc) return 0;
    for (int i = 0; i < kNameCache; ++i)
        if (g_nameDesc[i] == desc) return g_nameKind[i];
    char name[128];
    MoveName(ms, desc, name, sizeof name);
    uint8_t kind = (jumpcam::IsJumpName(name) ? kNameJump : 0) | (jumpcam::IsSlamName(name) ? kNameSlam : 0) |
                   (jumpcam::IsLaunchName(name) ? kNameLaunch : 0) | (jumpcam::IsEvadeName(name) ? kNameEvade : 0) |
                   (jumpcam::IsTraversalName(name) ? kNameTraversal : 0) | (jumpcam::IsGroundName(name) ? kNameGround : 0) |
                   (jumpcam::IsTeleportName(name) ? kNameTeleport : 0);
    g_nameDesc[g_nameNext] = desc;
    g_nameKind[g_nameNext] = kind;
    g_nameNext = (g_nameNext + 1) % kNameCache;
    return kind;
}

const char* PhaseName(jumpcam::Phase p) {
    switch (p) {
        case jumpcam::Phase::Ground: return "on the ground";
        case jumpcam::Phase::Tentative: return "held (take-off)";
        case jumpcam::Phase::Hold: return "held";
        case jumpcam::Phase::Free: return "airborne, not held";
    }
    return "?";
}

void Record(uintptr_t ms, uintptr_t desc, uint16_t flags, float focus, bool slam) {
    std::lock_guard lock(g_statsMx);
    AerialStats& s = g_stats;
    if (s.frames++ == 0) {
        s.focus0 = s.focusMax = focus;
        s.holdsBase = g_tracker.holds - (g_tracker.Holding() ? 1u : 0u);
    }
    s.focusMax = std::max(s.focusMax, focus);
    s.focusEnd = focus;
    if (flags & kMoveAirAttack) ++s.attackFrames;
    if (slam) ++s.slamFrames;
    bool hold = g_tracker.Holding();
    if (hold) {
        if (s.holdFrames++ == 0) s.holdFocus0 = s.holdFocusMax = g_tracker.focus0;
        s.holdFocusMax = std::max(s.holdFocusMax, focus);
    }
    s.holding = hold;
    s.holds = g_tracker.holds - s.holdsBase;
    RecordMove(ms, desc, flags);
}

// Right before the distance clamp: a split / rejoin's new state starts from the old state's camera position, moved
// with the focus body, and keeps that target while its transition blend runs (splitcamlogic.h). The update keeps the
// camera position at rsp+0x50 from here on (clamp 0x14017B478 / 0x14017B880, auto-rotate, then the view built toward
// the look-at and written to its matrix).
void SplitKeepStep(uintptr_t state, uintptr_t chr, float* camPos) {
    float pos[3];
    uintptr_t cam = Read<uintptr_t>(state + 0x38);
    if (!cam || !chr || !ObjectPos(chr, pos)) return;
    const float* prev = reinterpret_cast<const float*>(cam + 0xA0);  // the camera as the last update left it
    const bool on = g_splitKeepOn.load(std::memory_order_relaxed);
    const bool switching = g_splitKeep.have && state != g_splitKeep.state && chr != g_splitKeep.body;
    const bool splitter = switching && on && SplitterSwitch();
    float before[3] = {camPos[0], camPos[1], camPos[2]};
    // The state's transition timer (+0x6C): while it runs the base update blends the camera toward this frame's pose.
    const bool blending = Read<float>(state + 0x6C) > 1e-4f;
    const bool newSplit = splitstore::Splits() != g_splitsSeen;
    auto r = g_splitKeep.Step(CamSeconds(), state, chr, pos, prev, camPos, splitter, on, blending);
    g_splitsSeen = splitstore::Splits();
    if (r.kept && !newSplit) {
        float kept[16];  // the view before the rejoin (the held matrix) moved with the body: the kept pose
        std::memcpy(kept, g_splitKeep.cam, sizeof kept);
        for (int i = 0; i < 3; ++i) kept[12 + i] += r.move[i];
        g_splitNear.Kept(state, CamSeconds(), kept);
    }
    static unsigned held = 0;
    if (r.held) {
        ++held;
    } else if (held) {
        if (g_splitKeep.keeps <= 20)
            logger::Info("Camera: Soul Splitter: the kept camera target held for {} frames of the game's blend", held);
        held = 0;
    }
    if (r.kept && g_splitKeep.keeps <= 20)
        logger::Info("Camera: Soul Splitter {}: the new camera keeps the old distance and view ({:.0f} from the body, "
                     "moved {:.0f} with the body you control; the game's start {:.0f} from the body; min distance held "
                     "at {:.0f})",
                     newSplit ? "split" : "rejoin", r.distBefore,
                     std::sqrt(r.move[0] * r.move[0] + r.move[1] * r.move[1] + r.move[2] * r.move[2]),
                     std::sqrt((before[0] - pos[0]) * (before[0] - pos[0]) + (before[1] - pos[1]) * (before[1] - pos[1]) +
                               (before[2] - pos[2]) * (before[2] - pos[2])),
                     g_splitKeep.carriedMin);
    else if (switching && !r.kept && splitter && g_splitKeep.keeps <= 20)
        logger::Info("Camera: Soul Splitter switch left to the game (gap or body move too large)");
}

// The camera state's kind for the rejoin freeze, by its class name (cached per vtable). Game thread.
int SplitStateKind(uintptr_t state) {
    static uintptr_t vts[8] = {};
    static int kinds[8] = {};
    static int next = 0;
    uintptr_t vt = Read<uintptr_t>(state);
    for (int i = 0; i < 8; ++i)
        if (vts[i] == vt) return kinds[i];
    int kind = splitcam::kOther;
    if (void* cls = ClassOf(state)) {
        if (const uint64_t* n = reinterpret_cast<GetNameFn>((*reinterpret_cast<void***>(cls))[2])(cls)) {
            if (*n == gearlist::NameHash("PlatformCameraState")) kind = splitcam::kPlatform;
            if (*n == gearlist::NameHash("FocusObjectCameraState")) kind = splitcam::kFocusObject;
        }
    }
    vts[next] = vt, kinds[next] = kind, next = (next + 1) % 8;
    return kind;
}

// While Death is split (the shared player data +0xE18 of a player body, +0x11 set from splitApart to the end of the
// rejoin; gearscroll::SplitOf): which of his bodies (0 = the body in control, 1-4 = the DeathSplitter's, shared +0x18:
// Death +0x78, stone body +0x18, souls +0x20 / +0x28; 5 = the splitter itself) the camera's focus object is, -1 if
// none. FocusObjectCameraState (0x98 bytes, Update 0x1401CA9A4) holds no target of its own: it looks at the
// StateCamera's focus object (camera +0x170, read through camera vtbl +0xA8, set by vtbl +0xA0). The rejoin's focus
// camera looks at one of the bodies; a puzzle's looks at its own object. SEH: -1 when unreadable.
int SplitFocusBody(uintptr_t body, uintptr_t cam, uintptr_t* target) {
    *target = 0;
    if (!body || !cam) return -1;
    __try {
        *target = *reinterpret_cast<const uintptr_t*>(cam + 0x170);
        uintptr_t shared = *reinterpret_cast<const uintptr_t*>(body + 0xE18);
        if (!*target || !shared || !*reinterpret_cast<const uint8_t*>(shared + 0x11)) return -1;
        uintptr_t splitter = *reinterpret_cast<const uintptr_t*>(shared + 0x18);
        if (!splitter) return -1;
        uintptr_t bodies[6] = {body};
        for (int i = 0; i < 4; ++i) bodies[i + 1] = *reinterpret_cast<const uintptr_t*>(splitter + kSplitterSlots[i]);
        bodies[5] = splitter;
        for (int i = 0; i < 6; ++i)
            if (bodies[i] == *target) return i;
        return -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// A platform camera state's focus point (state +0x140). SEH: false when unreadable.
bool ReadFocusPoint(uintptr_t state, float* out) {
    __try {
        std::memcpy(out, reinterpret_cast<const float*>(state + 0x140), 12);
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// StateCamera update, right after its state's update wrote the camera matrix (camera +0xA0): the rejoin's focus object
// camera keeps the last platform-camera matrix (splitcamlogic.h Freeze). rdi = camera, rsi = its matrix. The split
// bodies come from the last platform camera's focus body, read only on a focus object camera's first frames (right
// after that body's last platform frame, so it is alive).
void OnStateCameraUpdated(safetyhook::Context& ctx) {
    uintptr_t cam = ctx.rdi;
    if (!cam || cam != g_gameplayCam.load(std::memory_order_relaxed)) return;
    uintptr_t state = Read<uintptr_t>(cam + 0x180);
    if (!state) return;
    const bool on = g_splitKeepOn.load(std::memory_order_relaxed);
    const double now = CamSeconds();
    const int kind = SplitStateKind(state);
    static uintptr_t lastFocus = 0;
    static unsigned focusLogs = 0;
    int ref = -1;
    uintptr_t target = 0;
    if (kind == splitcam::kFocusObject && (state != lastFocus || (g_splitFreeze.focusState == state &&
                                                                   now - g_splitFreeze.focusStart <= splitcam::kRejoinWindow)) &&
        g_splitKeep.have && now - g_splitKeep.t <= 0.5)
        ref = SplitFocusBody(g_splitKeep.body, cam, &target);
    const bool started = kind == splitcam::kFocusObject && state != lastFocus;
    if (kind == splitcam::kPlatform && g_splitNear.state == state) {
        float focus[3];
        if (ReadFocusPoint(state, focus)) {
            const unsigned before = g_splitNear.guards;
            g_splitNear.Frame(now, state, focus, reinterpret_cast<float*>(ctx.rsi), on);
            static unsigned nearLogs = 0;
            static uintptr_t nearLogged = 0;
            if (g_splitNear.guards != before && nearLogged != state && nearLogs < 20) {
                ++nearLogs;
                nearLogged = state;
                logger::Info("Camera: Soul Splitter rejoin: the camera kept off Death (it dropped next to him)");
            }
        }
    }
    g_splitFreeze.Frame(now, state, kind, ref >= 0, reinterpret_cast<float*>(ctx.rsi), on);
    if (started && focusLogs < 20) {
        ++focusLogs;
        logger::Info("Camera: focus object camera started ({}; focus object {:#x}, split body {})",
                     g_splitFreeze.frozen ? "Soul Splitter rejoin: held at the view before it, not turned behind Death"
                                          : "the game's",
                     target, ref);
    }
    lastFocus = kind == splitcam::kFocusObject ? state : 0;
}

void OnAerialUpdate(safetyhook::Context& ctx) {  // rdi = PlatformCameraState, rsi = focus character
    SplitKeepStep(ctx.rdi, ctx.rsi, reinterpret_cast<float*>(ctx.rsp + 0x50));
    // Moving platform ride: the look-at (+0x150, still last frame's height here) is held at its pre-ride height above
    // Death too (liftlogic::Hold), so the pitch stays.
    if (g_rideDzFrame == framelimiter::Frame() && g_rideDzState == ctx.rdi) {
        float* look = reinterpret_cast<float*>(ctx.rdi + 0x150);
        look[2] = liftlogic::Hold::Step(look[2], g_rideLookTarget, g_rideDz, g_rideDt);
        g_rideDzFrame = 0;
    }
    uintptr_t state = ctx.rdi;
    uintptr_t ms = 0, desc = 0;
    uint16_t flags = MoveStateFlags(ctx.rsi, &ms, &desc);
    uint64_t frame = framelimiter::Frame();
    bool recording = g_recording.load(std::memory_order_relaxed);
    if (state != g_trackState) {
        // Another platform camera state. Right after the last one (a move state's own camera desc, e.g. the slam's
        // combat platform camera, swapped it mid-air): carry on, a reset would take the slam's height as a new
        // take-off. After a gap (level load, back from another camera): start on the ground.
        bool swap = g_trackState && frame - g_trackFrame <= 3;
        if (!swap) g_tracker = jumpcam::Tracker{};
        if (recording && g_trackState)
            logger::Info("Camera: jump hold: platform camera state changed ({})",
                         swap ? "kept the decision" : "started over");
        g_trackState = state;
    }
    g_trackFrame = frame;
    jumpcam::Frame f;
    f.grounded = Read<uint8_t>(state + 0x1D4) != 0;  // set by the update just before this point
    f.inAir = (flags & kMoveInAir) != 0;
    f.airAttack = (flags & kMoveAirAttack) != 0;
    f.move = desc ? desc : ms;
    f.focus = Height(state, state + 0x140);  // this frame's focus point
    f.now = CamSeconds();
    // Names on the ground too: a launch attack is a take-off while the grounded flag is still set.
    uint8_t kind = NameKind(ms, desc);
    f.jumpName = (kind & kNameJump) != 0;
    f.slam = (kind & kNameSlam) != 0;
    f.launch = (kind & kNameLaunch) != 0;
    f.evade = (kind & kNameEvade) != 0;
    f.traversal = !desc || (kind & kNameTraversal) != 0;
    f.groundName = (kind & kNameGround) != 0;
    f.teleport = (kind & kNameTeleport) != 0;
    unsigned holdsBefore = g_tracker.holds;
    bool on = g_jumpHold.load(std::memory_order_relaxed);
    if (on != g_holdLogOn) {  // the probe switch, as the hold log sees it
        g_holdLogOn = on;
        if (!on) logger::Info("Camera: jump hold off (game camera)");
    }
    // Phase changes are logged while the check records, and for the first kHoldLogs holds of a session (reports);
    // never while the hold is switched off (the game's camera is shown then).
    if (g_tracker.Step(f) && on && (recording || g_holdLogs < kHoldLogs || g_tracker.holds == g_holdLogged)) {
        if (g_tracker.holds != holdsBefore) {
            ++g_holdLogs;
            g_holdLogged = g_tracker.holds;
        }
        char name[128];
        MoveName(ms, desc, name, sizeof name);
        logger::Info("Camera: jump hold: {} ({}; move state {}, flags {:#06x}{}{}, grounded {}, Death {:+.0f} from "
                     "take-off)",
                     PhaseName(g_tracker.phase), g_tracker.why, name, flags, f.slam ? " slam" : "",
                     f.launch ? " launch" : "", f.grounded, f.focus - g_tracker.focus0);
    }
    g_jhId.store(g_tracker.holds, std::memory_order_relaxed);
    g_jhDrop.store(g_tracker.Drop(f.focus), std::memory_order_relaxed);
    g_jhActive.store(g_tracker.Holding(), std::memory_order_relaxed);
    g_jhFrame.store(frame, std::memory_order_relaxed);
    if (recording) Record(ms, desc, flags, f.focus, f.slam);
}

void LoadSettings() {
    g_distance.store(std::clamp(config::GetFloat(kSection, L"Distance", 1.0f), kMinDistance, kMaxDistance));
    g_height.store(std::clamp(config::GetFloat(kSection, L"Height", 0.0f), kMinHeight, kMaxHeight));
    g_side.store(std::clamp(config::GetFloat(kSection, L"Side", 0.0f), -kMaxSide, kMaxSide));
    g_shake.store(std::clamp(config::GetFloat(kSection, L"Shake", 100.0f), 0.0f, 100.0f) / 100.0f);
    for (auto* f : {&g_logDist, &g_logWallDist, &g_logOffset, &g_logAim, &g_logShake, &g_logWallCenter, &g_logAerial})
        f->store(false);
}

void LogSettings() {
    logger::Info("Camera: distance x{:.2f}, height {:+.0f}, side {:+.0f}, shake {:.0f}%, jump camera hold {}, aim higher "
                 "{:.0f} degrees {}",
                 g_distance.load(), g_height.load(), g_side.load(), g_shake.load() * 100.0f,
                 g_jumpHold.load() ? "on (F2 Dev test switch)" : "off (the game's jump camera)", g_aimUpDeg.load(), g_aimHigh.load() ? "on" : "off (probe)");
}

bool HookInline(const PatchSpec& spec, SafetyHookInline& hook, void* detour, const char* what) {
    uintptr_t at = memory::Resolve(spec);
    if (!at) {
        logger::Info("Camera: {} NOT applied (code not found)", what);
        return false;
    }
    hooks::Inline(hook, reinterpret_cast<void*>(at), detour);
    if (!hook) {
        logger::Info("Camera: {} failed to hook {:#x}", what, at);
        return false;
    }
    logger::Info("Camera: {} hooked at {:#x}", what, at);
    return true;
}

bool HookMid(const PatchSpec& spec, SafetyHookMid& hook, safetyhook::MidHookFn fn, const char* what) {
    uintptr_t at = memory::Resolve(spec);
    if (!at) {
        logger::Info("Camera: {} NOT applied (code not found)", what);
        return false;
    }
    hook = safetyhook::create_mid(reinterpret_cast<void*>(at), fn);
    if (!hook) {
        logger::Info("Camera: {} failed to hook {:#x}", what, at);
        return false;
    }
    logger::Info("Camera: {} hooked at {:#x}", what, at);
    return true;
}
}  // namespace

AimSample Aim() {
    return {g_aimSteps.load(std::memory_order_relaxed), g_aimSide.load(std::memory_order_relaxed),
            g_aimUp.load(std::memory_order_relaxed), g_aimZoom.load(std::memory_order_relaxed),
            g_aimFov.load(std::memory_order_relaxed), g_aimYaw.load(std::memory_order_relaxed),
            g_aimPitch.load(std::memory_order_relaxed)};
}

Live GetLive() {
    return {g_distance.load(), g_height.load(), g_side.load(), g_shake.load() * 100.0f};
}

void SetLive(const Live& v) {
    g_distance.store(std::clamp(v.distance, kMinDistance, kMaxDistance));
    g_height.store(std::clamp(v.height, kMinHeight, kMaxHeight));
    g_side.store(std::clamp(v.side, -kMaxSide, kMaxSide));
    g_shake.store(std::clamp(v.shake, 0.0f, 100.0f) / 100.0f);
}

bool FocusCameraActive() {
    return g_gameplayActive.load(std::memory_order_relaxed) && g_focusState.load(std::memory_order_relaxed);
}

bool GameplayCameraActive() {
    return g_gameplayActive.load(std::memory_order_relaxed) && g_gameplayCam.load(std::memory_order_relaxed) &&
           !ScriptedCameraActive();
}

void SetFreeCam(bool on, const FreeCam& c) {
    {
        std::lock_guard lock(g_freeMx);
        g_free = c;
    }
    g_freeOn.store(on, std::memory_order_relaxed);
}

unsigned FreeCamApplied() { return g_freeApplied.load(std::memory_order_relaxed); }

bool RenderedCamera(float* pos, float& yawDeg, float& pitchDeg) {
    for (int i = 0; i < 3; ++i) pos[i] = g_rendered[i].load(std::memory_order_relaxed);
    yawDeg = g_rendered[3].load(std::memory_order_relaxed);
    pitchDeg = g_rendered[4].load(std::memory_order_relaxed);
    return std::isfinite(pos[0]);
}

bool RenderedAxes(float* right, float* forward) {
    for (int i = 0; i < 3; ++i) {
        right[i] = g_renderedAxes[i].load(std::memory_order_relaxed);
        forward[i] = g_renderedAxes[3 + i].load(std::memory_order_relaxed);
    }
    return std::isfinite(right[0]) && std::isfinite(forward[0]);
}

bool FocusPoint(float* p) {
    for (int i = 0; i < 3; ++i) p[i] = g_focus[i].load(std::memory_order_relaxed);
    return std::isfinite(p[0]);
}

void SetOrbit(bool on, float yawDeg, float pitchDeg) {
    g_orbitYaw.store(yawDeg, std::memory_order_relaxed);
    g_orbitPitch.store(pitchDeg, std::memory_order_relaxed);
    g_orbitOn.store(on, std::memory_order_relaxed);
}

void SetProbe(bool on) {
    if (on) {
        std::lock_guard lock(g_probeMutex);
        g_probe = EditorProbe{};
    }
    g_probeOn.store(on, std::memory_order_relaxed);
}

EditorProbe Probe() {
    std::lock_guard lock(g_probeMutex);
    EditorProbe p = g_probe;
    p.platformUpdates = g_platformUpdates.load(std::memory_order_relaxed);  // also while no matrix is probed
    return p;
}

bool JumpHoldEnabled() { return g_jumpHold.load(std::memory_order_relaxed); }
void SetTrace(TraceFn fn) { g_trace.store(fn, std::memory_order_relaxed); }

bool HorseGameAimOn() { return g_horseGameAim.load(std::memory_order_relaxed); }
void SetHorseGameAim(bool on) {
    if (g_horseGameAim.exchange(on) == on) return;
    g_horseAimLogged.store(false);
    logger::Info("Camera: aiming on Despair: {} (horse probe)",
                 on ? "the game's own aim camera"
                    : "the riding view kept (no zoom / FOV change), the game's over-the-shoulder offset stays");
}
bool LiftRide() { return g_liftRide.load(std::memory_order_relaxed); }
void SetLiftRide(bool on) {
    if (g_liftRide.exchange(on) != on)
        logger::Info("Camera: on a moving lift the camera {} (dev sw)",
                     on ? "rides along" : "is the game's (follows only through the distance clamp)");
}
bool LiftJumpGame() { return g_liftJump.load(std::memory_order_relaxed); }
void SetLiftJumpGame(bool on) {
    if (g_liftJump.exchange(on) != on)
        logger::Info("Camera: a jump on a moving lift {} (dev sw)",
                     on ? "keeps the game's camera" : "gets the jump camera hold like any jump");
}
bool RailNoOffset() { return g_railNoOffset.load(std::memory_order_relaxed); }
bool SplitKeep() { return g_splitKeepOn.load(std::memory_order_relaxed); }
bool ConstructGameAim() { return g_constructGameAim.load(std::memory_order_relaxed); }
void SetConstructGameAim(bool on) {
    if (g_constructGameAim.exchange(on) != on)
        logger::Info("Camera: riding a construct, the arm aims with {} (F2 Dev > Testing)",
                     on ? "the game's own aim camera" : "DS2Fix's on-foot aim camera (as before the #7 fix)");
}
void SetSplitKeep(bool on) {
    if (g_splitKeepOn.exchange(on) != on)
        logger::Info("Camera: a Soul Splitter split / rejoin {} (F2 Dev > Testing)",
                     on ? "keeps the camera's distance and view" : "re-frames the camera as the game does");
}
void TestOffsetNow(float& height, float& side, bool& rail) {
    height = g_curHeight, side = g_curSide, rail = g_stateRail;
}
void SetRailNoOffset(bool on) {
    if (g_railNoOffset.exchange(on) != on)
        logger::Info("Camera: rail cameras (elevator rides, TrackCameraState) {} (F2 Dev > Testing)",
                     on ? "get no height / side offset" : "get the height / side offset too");
}



bool AimHighEnabled() { return g_aimHigh.load(std::memory_order_relaxed); }
float AimHighDegrees() { return g_aimUpDeg.load(std::memory_order_relaxed); }

void SetAimHigh(bool on, float upDeg) {
    upDeg = std::clamp(upDeg, aimpitch::kMinUp, aimpitch::kMaxUp);
    bool was = g_aimHigh.exchange(on);
    float old = g_aimUpDeg.exchange(upDeg);
    if (was == on && old == upDeg) return;
    g_logAimHigh.store(false);
    if (on) logger::Info("Camera: aim higher on, up to {:.0f} degrees above level (probe)", upDeg);
    else logger::Write("Camera: aim higher off: the game's aim pitch limits (probe)");
}

AimPitchSample AimPitch() {
    std::lock_guard lock(g_aimPitchMx);
    return g_aimPitchSample;
}

void SetJumpHold(bool on) {
    if (g_jumpHold.exchange(on) == on) return;
    g_logAerial.store(false);
    logger::Info("Camera: jump camera hold {} (probe)", on ? "on" : "off: the game's camera follows jumps");
}

void AerialRecord(bool on) {
    std::lock_guard lock(g_statsMx);
    if (on) g_stats = AerialStats{};
    g_recording.store(on, std::memory_order_relaxed);
}

AerialStats AerialResult() {
    std::lock_guard lock(g_statsMx);
    return g_stats;
}

RideState Ride() {
    return {g_ridingPub.load(std::memory_order_relaxed), g_rides.load(std::memory_order_relaxed),
            g_rideTotalPub.load(std::memory_order_relaxed)};
}

bool CameraAndFocusHeight(float& camZ, float& focusZ) {
    camZ = g_lastCamZ.load(std::memory_order_relaxed);
    focusZ = g_focus[2].load(std::memory_order_relaxed);
    return !std::isnan(camZ) && !std::isnan(focusZ);
}

bool ScriptedCameraActive() {
    uint64_t seen = g_scriptedFrame.load(std::memory_order_relaxed);
    return seen && framelimiter::Frame() - seen <= 3 && g_scripted.load(std::memory_order_relaxed);
}

void SetTestView(bool on, float yawDeg, float pitchDeg) {
    g_testYaw.store(yawDeg, std::memory_order_relaxed);
    g_testPitch.store(pitchDeg, std::memory_order_relaxed);
    g_testView.store(on, std::memory_order_relaxed);
}

unsigned TestViewApplied() { return g_testViewApplied.load(std::memory_order_relaxed); }

bool GameView(float& yawDeg, float& pitchDeg) {
    yawDeg = g_viewYaw.load(std::memory_order_relaxed);
    pitchDeg = g_viewPitch.load(std::memory_order_relaxed);
    return g_viewSeen.load(std::memory_order_relaxed);
}

void Reload() {
    LoadSettings();
    LogSettings();
}

void Install() {
    LoadSettings();
    g_isAName = reinterpret_cast<ClassIsAName_t>(memory::Resolve(patches::kClassIsAName));
    if (!g_isAName) logger::Write("Camera: class check not found, rail cameras get the height/side offset too");
    // Detection first: the NPC dialogue camera is excluded from offsets and shake scaling.
    HookMid(patches::kCamNpcUpdate, g_npcHook, OnNpcUpdate, "NPC dialogue camera");
    HookInline(patches::kCamPlatformMaxDist, g_maxHook, reinterpret_cast<void*>(&MaxDistDetour), "distance (max)");
    HookInline(patches::kCamPlatformMinDist, g_minHook, reinterpret_cast<void*>(&MinDistDetour), "distance (min)");
    HookMid(patches::kCamWallClimbMaxDist, g_wallMaxHook, OnWallClimbMax, "wall-climb distance (max)");
    HookMid(patches::kCamWallClimbMinDist, g_wallMinHook, OnWallClimbMin, "wall-climb distance (min)");
    HookInline(patches::kCamWorldMatrix, g_matrixHook, reinterpret_cast<void*>(&MatrixDetour), "height/side offset");
    HookInline(patches::kCamAimBlend, g_aimHook, reinterpret_cast<void*>(&AimBlendDetour), "aim camera");
    HookInline(patches::kCamAimUpdate, g_aimUpdateHook, reinterpret_cast<void*>(&AimUpdateDetour), "aim pitch");
    HookMid(patches::kCamAimHeight, g_aimHeightHook, OnAimHeight, "aim camera height");
    HookMid(patches::kCamShakeAdd, g_shakeHook, OnShakeAdd, "shake");
    HookMid(patches::kCamAutoCenterFollow, g_followHook, OnAutoCenterFollow, "auto-centering (follow)");
    HookMid(patches::kCamGroundContact, g_groundHook, OnGroundContact, "moving platform (ground contact)");
    HookMid(patches::kCamAutoCenterRotate, g_rotateHook, OnAutoCenterRotate, "auto-centering (recenter)");
    HookMid(patches::kCamAutoCenterWallClimb, g_wallCenterHook, OnAutoCenterWallClimb, "auto-centering (wall climb)");
    // Jump camera hold decision and the moving platform's look-at carry. Without the class check no move state is
    // read: only the grounded flag is left, which alone never starts a hold (jumpcamlogic.h).
    if (!g_isAName) logger::Write("Camera: jump camera hold NOT applied (class check not found)");
    HookMid(patches::kCamAerialUpdate, g_aerialUpdateHook, OnAerialUpdate, "jump camera hold (platform camera update)");
    HookMid(patches::kCamStateCameraUpdated, g_stateCamUpdatedHook, OnStateCameraUpdated,
            "Soul Splitter rejoin camera (state camera update)");
    logger::Write("Camera: installed");
    LogSettings();
}
}  // namespace fixes::camera
