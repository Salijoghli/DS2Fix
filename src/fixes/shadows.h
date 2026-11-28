#pragma once
#include <cstdint>

namespace fixes::shadows {
// Idempotent; called from the hook thread and from the D3D9 CreateDevice hook (whichever runs first), so the hook
// is in place before the renderer creates its shadow maps.
void Install();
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
struct EyeStats {
    uint32_t moves;   // cascade fits where the shadow camera was moved back
    float extraMax;   // the largest move (world units)
};
EyeStats GetEyeStats();
}
