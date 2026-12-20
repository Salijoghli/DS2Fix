#pragma once
#include <cstdint>
#include <string>

namespace fixes::shadows {
// Idempotent; called from the hook thread and from the D3D9 CreateDevice hook (whichever runs first), so the hook
// is in place before the renderer creates its shadow maps.
void Install();
// Still lights' shadow maps drawn again after a device reset (shadows.cpp). Any thread.
struct StillLights {
    bool hooked;
    uint32_t resets;   // device resets seen
    uint32_t redraws;  // times the maps were marked to be drawn again (several resets before a frame count once)
    bool pending;      // a reset whose maps are not marked yet
    int lights;        // the last time: maps that were kept as drawn
};
StillLights GetStillLights();
// For the graphics self-test: the configured size (0 = game), and what the renderer last computed and used.
struct TestState {
    bool hooked;
    int configured;
    int timesComputed;   // shadow map setups seen (renderer start, Shadow quality changes)
    int gameSize, usedSize, maxTexture;
};
TestState GetTestState();

// The sun as the renderer last set it up (graphics self-test): the two angles the game builds the sun's rotation from,
// and the rotation rows the sun shadow cascades were fitted with (world space). A sun fixed in the world keeps these
// constant while the camera orbits.
struct SunState {
    bool hooked;
    uint32_t setups, fits;  // counts (any thread reads)
    float angle1, angle2;   // sun data +0x1C, +0x20
    float rows[3][3];       // cascade light rows (x, y, z each)
};
SunState GetSunState();

// The sun cascades as last fitted, with the view they were fitted to (graphics self-test: does every cascade's shadow
// camera box contain its slice of the rendered view?). World space; the shadow camera looks along rows[2] from eye,
// and covers x / y within +-width/2 / +-height/2 of it (along rows[0] / rows[1]) and depth nearZ..farZ along rows[2].
struct CascadeFit {
    float splitNear, splitFar;  // the slice of the view (distance along the view direction)
    float rows[3][3];
    float eye[3];
    float nearZ, farZ, width, height;
    float gameNearZ;  // the near plane the game fitted (nearZ differs only in the self-test's comparison frames)
};
struct FitSnapshot {
    uint32_t serial;     // counts up per completed set of fits
    int count;           // cascades (up to 4)
    CascadeFit c[4];
    float cam[4][3];     // the view's camera: right, up, back rows and position (it looks along -back)
    float tanX, tanY;    // the view's rendered projection: tan of the half FOV across / up (1 / P00, 1 / P11)
};
bool GetFitSnapshot(FitSnapshot& out);  // false before the first fit
// The cascade shadow camera fix (see shadows.cpp): whether it is hooked, and for the self-test's comparison only, the
// game's own camera distance back on (true) or the fix again (false). Any thread.
bool CascadeEyeHooked();
void SetTestGameEye(bool on);
bool TestGameEye();
struct EyeStats {
    uint32_t moves;   // cascade fits where the shadow camera was moved back
    float extraMax;   // the largest move (world units)
};
EyeStats GetEyeStats();

// Sun cascade near plane probe (graphics self-test only, see shadows.cpp): the game fits each cascade's depth range to
// the view slice; the self-test pulls the near plane back toward the shadow camera for a comparison frame
// (SetTestPullNear; SetTestNearPull: how far in units, <= 0 = all the way), or empties the range (SetTestNoCasters:
// no caster drawn, the frame without sun shadows). Any thread.
bool CascadeNearHooked();
void SetTestNearPull(float units);
void SetTestPullNear(bool on);
void SetTestNoCasters(bool on);
// Sun shadow setup probe (graphics self-test): counters since the start (any thread reads). entries = calls of the
// sun shadow setup; the early-outs are counted by the first check that fails (disabled +0x18, intensity <= 0.01
// +0x24, the view's flag +0x14 zero); setups = reached the light rotation (a view sun slot was free); fits = cascade
// fits; last* = the values at the last entry (the sun's flags and intensity, its shadow flag +0x19).
struct SetupStats {
    uint32_t entries, offDisabled, offIntensity, offView, setups, fits;
    int lastEnabled, lastShadows, lastViewFlag;
    float lastIntensity;
};
SetupStats GetSetupStats();
// The sun setup calls after sequence number `afterSeq` (= SetupStats::entries at an earlier read; the last 16 at most):
// "[sun <addr> view <addr> en <0/1> sh <0/1> in <intensity> SLOT|no slot]" each (SLOT = it got the view's one sun slot
// and set up its shadow cascades).
std::string SetupEntriesSince(uint32_t afterSeq);
uintptr_t LastSetupView();
uintptr_t LastSetupSun();   // the sun data of the last sun setup call (0 before one)  // the view of the last sun setup call (0 before one)
// Zone types round the camera (graphics self-test probe, see shadows.cpp). Any thread.
struct ZoneStats {
    bool hooked;
    uint32_t frames;    // zone updates given to the view
    int lastCombined;   // the combined type the game gave the view (1 = sun with shadow, 2 = without, 0 = no sun)
    unsigned lastMask;  // zone types round the camera at the last update (bit per type)
};
ZoneStats GetZoneStats();
// The zones round the camera of the last zone update, each with its type (vtable +8), environment (vtable +0x40), the
// environment's type byte (+0x102) and light mask (+0x108), and the view it was given to (r14: its +0x14 = the
// combined type). Recorded only after SetZoneListRecording(true) (local test tools, test sessions); off for players.
struct ZoneEntry {
    uintptr_t zone = 0, env = 0;
    int type = -1, envType = -1;
    uint32_t lightMask = 0;
};
void SetZoneListRecording(bool on);
// Copies up to cap entries of the last finished update; returns how many there were (-1: nothing recorded yet).
int LastZoneList(ZoneEntry* out, int cap, uint32_t& update, uintptr_t& view, int& combined);
// The zone manager of the last recorded update (0 before one): its zones +0x30 (count +0x38), the frame's light list
// +0xA0 (count +0xA8), the combined type +0x18. Local test tools only.
uintptr_t LastZoneManager();
struct NearStats {
    uint32_t pulls;   // cascade fits whose near plane was moved
    float pullMax;    // the largest move (world units)
};
NearStats GetNearStats();
// Diagnostic (dev envlog=<n>): log the zones combined in a view update whenever that list changes, n lines at most.
void SetZoneLog(int lines);
// Test only (dev sw=portalclip=0): the zone behind a doorway in view is combined with the whole frustum, not the one
// narrowed to the doorway's opening.
void SetTestPortalClip(bool on);
// Test only (dev sw=occluders=0): world occluders hide nothing (envlog lists the boxes they hide when on).
void SetTestOccluders(bool on);
// Test only (dev visin=all | none | x,y,z/...): visuals passed as in view (all, or those with that box min).
std::string SetTestVisualsIn(const std::string& arg);
// Test only (dev objin=all | none | x,y,z/...): zone objects (lights, ambient volumes) passed as in view.
std::string SetTestObjectsIn(const std::string& arg);
}
