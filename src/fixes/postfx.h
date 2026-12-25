#pragma once
#include <cstdint>
#include <vector>
struct IDirect3DDevice9;
struct IDirect3DTexture9;
// Post-processing options: film grain, sharpening, ambient occlusion, SMAA and brightness / contrast / saturation
// (DS2Fix's own; the game has only a weaker SSAO and a post AA of its own), depth of field strength, bloom strength,
// on/off for colour grading, god rays and heat haze, and an override of the game's own SSAO option. Accessibility ([Vision]): a colour-blind filter, flash
// reduction and a centre dot. Defaults leave the game's look unchanged.

namespace fixes::postfx {
void InstallEarly();  // from DllMain, before the device exists: collects the game's render-target textures (depth buffer)
void Install();       // code hooks (off the loader lock)
void Reload();   // re-read [PostFX] (menu changes apply live)
// A default-pool render-target texture for DS2Fix's own use (kept out of the depth buffer search). format: D3DFORMAT.
long CreateOwnRenderTexture(IDirect3DDevice9* dev, unsigned w, unsigned h, int format, IDirect3DTexture9** out);
// Flash reduction ([Vision] FlashReduction) is not checked in game yet: while false the value is ignored (no flash
// pass, no shaders or textures for it) and its Mod Settings row is greyed out. Set to true once checked in game.
constexpr bool kFlashAvailable = true;
inline bool FlashAvailable() { return kFlashAvailable; }

// For the graphics self-test: the live values and how often each hook ran. The counters only ever grow,
// so a caller compares two snapshots. "Game*" = what the game itself had this frame, before DS2Fix changed it: a bit
// that is never set means the effect isn't in the current scene at all.
struct TestState {
    float dof, bloom, grain, sharpen;  // as applied (grain / sharpen 0..1)
    bool clut, godRays, heatHaze;
    uint32_t dofHits, clutHits, clutGameOn, godRayHits, godRayGameOn, hazeHits, hazeGameOn, bloomHits;
    uint32_t sharpenRuns, grainDraws;
    float lastGameMaxBlur, lastGameBloom;        // the game's own values in the latest frame
    bool bloomLimit;                             // bloom above 1x goes through the soft limit (its pass works)
    uint32_t bloomAddRuns;                       // soft-limit passes drawn (bloom above 1x)
    float lastGameBlurStart, lastGameBlurRange;  // the game's DoF focus (view depth where blur starts, ramp length)
    bool sharpenBeforeHud;                       // sharpening runs before the HUD (else at Present)
    uint32_t focusForced;                        // DoF passes run with the test focus (SetTestFocus)
    uint32_t distortionFilled;                   // distortion buffers filled by the test (SetTestDistortion)
    int distortionFormat;                        // D3DFORMAT of the distortion buffer (0 = not seen yet)
    // Game SSAO override ([Graphics] GameSSAO: 0 = the game's option, 1 = on, 2 = off) and the scene pass's SSAO bit.
    float ao;                                    // DS2Fix ambient occlusion strength as applied (0..1)
    int gameSsao;
    bool ssaoHooked;
    uint32_t ssaoHits, ssaoGameOn, ssaoOn;       // scene passes; with the game's bit set; with the bit set after DS2Fix
    // DS2Fix ambient occlusion: runs, and the depth buffer it found.
    uint32_t aoRuns;
    bool aoFailed;                               // shaders unavailable: AO disabled for the session
    int depthCandidates;                         // screen-sized float render targets held as candidates
    uint32_t renderTargetsCreated;               // render-target textures the game created so far (any size / format)
    bool depthFound;                             // a candidate of the frame's size was picked (last AO frame)
    int depthFormat;                             // its D3DFORMAT
    int depthMode;                               // -1 = not decided, 0 = view depth, 1 = z/w, 2 = view depth / far
    float depthMin, depthMedian, depthMax;       // the values the encoding was decided from (latest probe)
    float depthSkyCut;                           // raw depth at or above which pixels count as sky / cleared
    int depthClearPct;                           // % of the probe that had the cleared (top) value
    bool aoViewFromRenderer;                     // near / far read from the renderer (else defaults)
    int aoFovSource;                             // FOV of the last AO frame from: -1 no AO frame yet, 0 the engine's
                                                 // default (no camera), 1 the frame's projection, 2 the game camera's FOV
    float aoTanX, aoTanY;                        // tan(fov/2) across / up the AO used (last AO frame)
    // Accessibility ([Vision]).
    int colorBlind;                              // accvisual::Cvd (0 = off)
    float colorBlindStrength;                    // 0..1
    bool colorBlindHud;                          // at Present, HUD included (else before the HUD)
    uint32_t colorRuns, colorHudRuns;            // colour-blind filter passes before the HUD / at Present
    float flashReduction;                        // 0..1
    uint32_t flashRuns;                          // flash limiter frames (before the HUD)
    bool centerDot;                              // the option (shown only in gameplay, not in photo mode)
    uint32_t dotRuns;                            // frames the centre dot was drawn
    // Gameplay picture options (before the HUD) and [Graphics] Anisotropy as set (d3d9hook::GetAnisoState for the device).
    bool smaa, smaaFailed;
    uint32_t smaaRuns;                           // SMAA passes drawn
    float brightness, contrast, saturation;      // as applied (1 = unchanged)
    uint32_t gradeRuns;                          // brightness / contrast / saturation passes drawn
    int anisotropy;                              // 0 = Game, else 2..16
};
TestState GetTestState();
// Graphics self-test: the next SMAA pass keeps the middle (up to 512 x 512) of the picture right before and right
// after it, same frame (so nothing in the scene moves between the two). rgb: w * h * 3, row-major.
struct SmaaGrab {
    int w = 0, h = 0;
    std::vector<uint8_t> before, after;
};
void RequestSmaaGrab();
bool TakeSmaaGrab(SmaaGrab& out);  // false while none is ready

// Graphics self-test only. They make an effect show in any scene, so the test can see whether the option itself
// changes the picture; the option values are applied on top exactly as in play.
//   SetTestFocus: the DoF pass blurs everything from the camera on (focus start 0, ramp 1 unit), at the game's
//     MaxBlur (0.5 where the scene has none) times the DepthOfField strength.
//   SetTestDistortion: the distortion buffer is filled with a constant offset instead of only what heat haze /
//     refraction objects draw, and the composite is asked for; HeatHaze = 0 still skips it.
void SetTestFocus(bool on);
void SetTestDistortion(bool on);


// Photo mode (menu/photomode.cpp): a look drawn at Present (one pass, shaders/photo.hlsl) and the film grain. While
// active the grain pattern holds still (the frozen picture stays the same). A default PhotoLook = off.
constexpr int kPhotoFilterCount = 11;  // none, black and white, sepia, warm, cold, noir, vivid, faded film,
                                       // teal and orange, cel, clarity
const char* PhotoFilterName(int filter);
struct PhotoLook {
    bool active = false;
    int filter = 0;
    float vignette = 0;                                  // 0..1
    float grain = -1;                                    // 0..1; < 0 = [PostFX] FilmGrain as set
    float brightness = 1, contrast = 1, saturation = 1;  // 1 = unchanged
};
void SetPhoto(const PhotoLook& look);
struct PhotoState {
    uint32_t filterRuns;  // look passes drawn (counts up)
};
PhotoState GetPhotoState();
void SetTestRaysFix(bool on);  // dev sw=rays: off = the god rays as the game draws them
}  // namespace fixes::postfx
