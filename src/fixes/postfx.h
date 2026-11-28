#pragma once
#include <cstdint>
// Post-processing options: film grain (DS2Fix's own overlay; the game has none), depth of field strength, bloom
// strength, and on/off for colour grading, god rays and heat haze. Defaults leave the game's look unchanged.

namespace fixes::postfx {
void Install();  // code hooks (off the loader lock)
void Reload();   // re-read [PostFX] (menu changes apply live)

// For the graphics self-test (gfxtest.cpp): the live values and how often each hook ran. The counters only ever grow,
// so a caller compares two snapshots. "Game*" = what the game itself had this frame, before DS2Fix changed it: a bit
// that is never set means the effect isn't in the current scene at all.
struct TestState {
    float dof, bloom, grain, sharpen;  // as applied (grain / sharpen 0..1)
    bool clut, godRays, heatHaze;
    uint32_t dofHits, clutHits, clutGameOn, godRayHits, godRayGameOn, hazeHits, hazeGameOn, bloomHits;
    uint32_t sharpenRuns, grainDraws;
    float lastGameMaxBlur, lastGameBloom;        // the game's own values in the latest frame
    float lastGameBlurStart, lastGameBlurRange;  // the game's DoF focus (view depth where blur starts, ramp length)
    bool sharpenBeforeHud;                       // sharpening runs before the HUD (else at Present)
    uint32_t focusForced;                        // DoF passes run with the test focus (SetTestFocus)
    uint32_t distortionFilled;                   // distortion buffers filled by the test (SetTestDistortion)
    int distortionFormat;                        // D3DFORMAT of the distortion buffer (0 = not seen yet)
};
TestState GetTestState();

// Graphics self-test only. They make an effect show in any scene, so the test can see whether the option itself
// changes the picture; the option values are applied on top exactly as in play.
//   SetTestFocus: the DoF pass blurs everything from the camera on (focus start 0, ramp 1 unit), at the game's
//     MaxBlur (0.5 where the scene has none) times the DepthOfField strength.
//   SetTestDistortion: the distortion buffer is filled with a constant offset instead of only what heat haze /
//     refraction objects draw, and the composite is asked for; HeatHaze = 0 still skips it.
void SetTestFocus(bool on);
void SetTestDistortion(bool on);
}  // namespace fixes::postfx
