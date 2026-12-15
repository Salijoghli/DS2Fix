// Graphics self-test (see gfxtest.h). Everything runs in a Present listener on the render thread, the thread the F2
// menu applies settings on too.
//
// Why a test inside the DLL: most graphics settings only show in the 3D picture, and checking ten of them by eye after
// every change is slow and unreliable. Here each value is switched on a still scene and the picture is compared
// against the baseline, together with what the module itself reports (value applied, its hook running, whether the
// game had the effect in this scene at all), so a setting that silently stopped working shows up as FAIL.
//
// Per value: apply (config override + the setting's apply(), exactly what the menu calls after writing the ini),
// wait ~0.7 s of gameplay, capture; restore the player's value, wait, capture again. The world is never perfectly still
// (Death's idle animation, foliage, animated HUD icons), so the change is counted in 16x16 blocks that changed from
// the baseline to the value frame but not from the baseline to the restored frame (gfxmetrics::BlockChangePct):
// animation drops out, a small local effect (a bloom halo, a distant object fading out) stays. A control case (a setting re-applied at the player's own value) measures what "no change"
// looks like in this scene, and every threshold is set above it. If the restored frame doesn't match the baseline
// (the camera drifted), the case is retried; only a repeated mismatch counts as "did not come back".
//
// Effects that a still camera at the save's start spot doesn't show are made to show, never only state-checked:
//   - Depth of field, heat haze and stable lights (still cases with the effect forced into the scene; base, value
//     and restored frames all taken with the same forcing, so only the option differs):
//       postfx::SetTestFocus puts everything in the DoF blur range, so the strength must sharpen / blur the frame
//         (judged by the detail of the native crop going the right way);
//       postfx::SetTestDistortion fills the distortion buffer with offset stripes, so the composite tears the picture
//         wherever HeatHaze lets it run;
//       lightfade::SetTestFadeAll fades every light out while StableLights is off, so the switch must visibly reach
//         the light colour (the game's own fades may light nothing in view).
//   - God rays (camera turn): camera::SetTestView turns the rendered view where the camera stands (Death and the
//     game state don't move), in 6 degree steps all the way round, and once more tilted up for the sky. At every
//     angle: frame, then each setting switched (and a control re-applied at the player's value), then the restored
//     frame, each after a few frames' settling, so the turn's timing can't mix into the comparison. A setting passes
//     when, at some angle, more blocks change than the control ever changes at any angle. The game's own light fades
//     (with the darkening followed along the turn: sudden jumps between neighbouring angles are lights popping,
//     gfxmetrics::CountPops) and natural heat haze are measured along the turn too and reported as notes.
//   - Sun shadows: the camera orbits Death the way mouse look does (mouse moves sent to the game, steered on the
//     rendered view direction; see "camera orbit" below), so the game itself moves the camera and refits the
//     cascades. Main run: at every angle the near-black area of the player's wide-FOV frame against the game-FOV frame.
//     -ShadowSweep launches: every angle saved, each resolution compared block by block with the Game launch at the
//     same angle (dark blocks that appear only with the override fail).
//     Every orbit (and -Cascades launches, which only orbit): the sun cascades as fitted against the rendered view,
//     geometrically: the share of each cascade's view slice that lies outside its shadow box (see "sun cascades"
//     below). tools/gfxtest.ps1 -Cascades runs it at the player's FOV and again at FOV x1.0.
//
// Graphics presets ([Graphics] Preset, presetlogic.h): after the cases, each preset's values are applied the way the
// preset applies them (every member through its own apply; overrides only, so DS2Fix.ini is never written), and the
// modules must then report exactly those values (draw distance, stable lights, sharpen, god rays, heat haze, DS2Fix
// ambient occlusion, the game's SSAO bit as forced or left alone, shadow resolution as configured), the Preset row
// must read back as that preset, and one changed value must read as Custom. The Original and Ultra+ pictures are
// compared too (they differ in draw distance, sharpening, lights and ambient occlusion).
//
// DS2Fix's ambient occlusion and the game's SSAO override are ordinary still cases: the picture must change and come
// back. The occlusion case also reports the depth buffer DS2Fix found (format, decided encoding, value range, sky cut),
// and fails if the brightest 2 % of pixels (light sources) lose more than 10 % or the mean brightness more than 15 %.
// The occlusion at 100 % also runs at FOV x1.0 / x1.7 / x2.5, switched live in the same launch (held for the base,
// value and restored frames), and every occlusion run must use the FOV the game rendered the frame with.
//
// Places (tools/gfxtest.ps1 -Places, flag file lines "place=<name>[ shadow]: <dev toolkit commands>"): the whole run
// once per place, Death put there by the dev toolkit first (fixes::devtools: saves blocked, god mode, then the place's
// commands; the next step waits until the toolkit is idle and checks it logged no failure). Captures go to
// DS2Fix_gfxtest_captures\<place>\, the report gets a section per place and DS2Fix_gfxtest_results.tsv one line per
// verdict (place, status, check). A "shadow" place runs only the baseline and Death's shadow check. Per place also:
//   - the natural effects along the camera turn, counted (not only notes): heat haze, stable lights (the game's own
//     fades), depth of field (the game's own focus) and draw distance, as the game draws them there;
//   - Death's shadow: frames with Death shown and taken out of the scene (appearance::SetDeathHidden, as photo mode),
//     with StableLights at the player's value and switched; gfxmetrics::FindShadow counts blocks where the ground is a
//     darkened copy of itself (his shadow), so a light that loses his shadow with one value shows;
//   - frame times from the arrival on (first visit: shader compiles) with the longest frames and what ran then, and a
//     black picture at the start.
//
// Not an image check, and said so in the report (STATE-ONLY): draw distance when nothing changed on screen, settings
// that need a restart (borderless, shadow resolution: tools/gfxtest.ps1 -ShadowSweep relaunches once per
// resolution), and the always-on timing fix.

#include "gfxtest.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "config.h"
#include <tlhelp32.h>
#include <thread>

#include "anisologic.h"
#include "d3d9hook.h"
#include "diag/perf.h"
#include "gfxmetrics.h"
#include "hudpresetlogic.h"
#include "presetlogic.h"
#include "projmath.h"
#include "input.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "log.h"
#include "settings.h"
#include "timing.h"
#include "fixes/appearance.h"
#include "fixes/borderless.h"
#include "fixes/camera.h"
#include "fixes/devtools.h"
#include "fixes/drawdistance.h"
#include "fixes/fov.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gametiming.h"
#include "fixes/gun.h"
#include "fixes/lightfade.h"
#include "fixes/postfx.h"
#include "fixes/savebackup.h"
#include "fixes/shadows.h"

namespace gfxtest {
namespace {
using namespace gfxmetrics;

constexpr double kStartGameplaySec = 6.0;
double g_startDelay = 0;  // flag file "delay=<s>": extra gameplay seconds before starting (combined sessions)  // in gameplay this long before starting (streaming, camera settling)
constexpr double kSettleSec = 0.7;         // after a change, before capturing
constexpr double kFpsSettleSec = 1.0;
constexpr double kFpsMeasureSec = 3.0;
constexpr double kTimeoutSec = 600.0;      // from the start of the run (each place's); aborts (settings restored) after this
constexpr int kMaxInterruptions = 5;
constexpr int kMaxRetries = 2;             // per case, when the scene moved during it
constexpr double kStillMaxSec = 25.0;      // wait at most this long for the camera to come to rest
constexpr int kThumbWidth = 480;
constexpr int kCropSize = 512;
// Camera turn: frames to wait after turning the view and after switching a setting (the game, render and Present
// threads run up to a couple of frames apart, so a change shows 2-3 frames later).
constexpr int kTurnPoseFrames = 8;
constexpr int kTurnSwitchFrames = 5;
constexpr float kTurnStep = 6.0f;       // degrees between angles, level ring
constexpr float kTurnSkyStep = 30.0f;   // tilted-up ring (god rays need the sun in view)
constexpr float kTurnSkyPitch = 30.0f;

std::wstring g_dir, g_flag, g_outDir;  // g_outDir: DS2Fix_gfxtest_captures (the flag file has the plain name)
bool g_shadowsOnly = false;  // flag file says "shadows": only the shadow-map state (a -ShadowSweep launch)
// Flag file says "cascades" (tools/gfxtest.ps1 -Cascades): only the camera orbit with the sun cascade coverage check
// (also sets g_shadowsOnly: no setting cases, nothing compared with a Game launch).
bool g_cascadesOnly = false;
// Flag file says "watch" (tools/gfxtest.ps1 -OrbitExtra "watch pose=..."): the sun shadow switching off and on as a
// whole with the camera still (the user's videos, 2026-12-10). The camera is steered to each "pose=<yaw>,<pitch>"
// (absolute, the game camera's degrees as camera::GameView and the problem report give them) and held there
// "hold=<frames>" frames (default 600), the first half with DS2Fix's shadow camera fix, the second with the game's
// distance; "sweep" adds a slow pitch sweep 0..-60 deg before each pose (3 deg steps, 20 frames each). Every frame of
// a hold or a sweep step is logged: scene luma, draw calls / clears into the sun shadow atlas
// (d3d9hook::LastAtlasFrame), the sun shadow setup's counters (shadows::GetSetupStats) and the cascades as fitted; a
// luma step with the camera still is logged as a TOGGLE with both frames saved.
bool g_watch = false, g_watchMove = false, g_watchHw = false;
int g_watchHold = 600;
struct WatchPose {
    float yaw, pitch;  // absolute
    int hold;
    bool gameEyeHalf;  // second half with the game's shadow camera distance
};
std::vector<WatchPose> g_watchAbs;
std::vector<WatchPose> g_watchPlan;  // per g_orbit entry
int g_holdLeft = 0, g_holdTotal = 0, g_toggles = 0, g_toggleShots = 0;
float g_prevLuma = -1, g_prevYaw = 0, g_prevPitch = 0;
Image g_prevThumb;
fixes::shadows::SetupStats g_prevSetup{};
// Flag file says "mount": the orbit runs with Death on Despair (the horse camera; the mount key pressed first).
bool g_mount = false;
int g_mountTries = 0;
// Flag file also says "fov1": after the orbit at the player's FOV, the same orbit again with FOV x1.0 applied live (the
// FOV setting applies without a restart), reported with an "x1.0" prefix that doesn't count towards the result.
bool g_cascadeFov1 = false, g_fov1Pass = false;
// Flag file says "bisect" (tools/gfxtest.ps1 -Bisect): only the camera orbit, looking for the shadow black-out, then
// the orbit again over the bad angles with one DS2Fix feature at a time back at the game's own behaviour.
// "bisect-baseline": the first orbit only (a relaunch with a restart-only setting changed in DS2Fix.ini).
bool g_bisect = false, g_bisectBaselineOnly = false;

// Places (see the top of the file).
struct Place {
    std::string name, cmds;  // cmds: dev toolkit commands, ';'-separated ("" = stay where the save starts)
    bool shadowOnly = false;
};
std::vector<Place> g_places;
size_t g_placeIdx = 0;
bool g_placeReady = false;  // Death is at the current place (its travel finished); always true without places
bool g_toolkitPrimed = false;
int g_travelSub = 0;
double g_travelStart = 0, g_arriveAt = 0;
unsigned g_travelFails = 0;
std::wstring g_outRoot;  // DS2Fix_gfxtest_captures\ (g_outDir is the place's folder in it)
std::vector<std::string> g_results;  // "place\tstatus\tcheck"
std::string PlaceName() { return g_places.empty() ? "start" : g_places[g_placeIdx].name; }
bool PlaceShadowOnly() { return !g_places.empty() && g_places[g_placeIdx].shadowOnly; }

// ---- settings

enum class Id {
    Control, DrawDistance, StableLights, FilmGrain, Sharpen, DepthOfField, Bloom, ColorGrading, GodRays, HeatHaze, MaxFps, Fov, HudHide,
    AmbientOcclusion, GameSsao, Anisotropy, Smaa, Brightness, Contrast, Saturation
};

struct Target {
    Id id;
    const wchar_t* section;
    const wchar_t* key;
    std::vector<float> values;  // values to try (those equal to the player's value are skipped); Choice: index in choices
    bool isBool;
};

// Re-applies Bloom at the player's own value: nothing may change. Measures the scene's noise for the thresholds.
const Target kControl = {Id::Control, L"PostFX", L"Bloom", {}, false};
// Hides the HUD for one frame before the cases: whether the health portrait (where the sharpen check looks for HUD
// sharpening) is on screen at all. The game fades the health HUD out after a while without fighting.
const Target kHudHide = {Id::HudHide, L"HUD", L"HideAll", {1}, true};

const Target kTargets[] = {
    {Id::FilmGrain, L"PostFX", L"FilmGrain", {100, 0}, false},
    {Id::Sharpen, L"PostFX", L"Sharpen", {100, 0}, false},
    {Id::AmbientOcclusion, L"PostFX", L"AmbientOcclusion", {100, 0}, false},
    {Id::GameSsao, L"Graphics", L"GameSSAO", {1, 2, 0}, false},  // On, Off, Game (choice indices)
    {Id::Anisotropy, L"Graphics", L"Anisotropy", {4, 0}, false},  // 16, Game (choice indices)
    {Id::Smaa, L"PostFX", L"Antialiasing", {1, 0}, false},       // SMAA, Off
    {Id::Brightness, L"PostFX", L"Brightness", {1.5f, 0.5f, 1}, false},
    {Id::Contrast, L"PostFX", L"Contrast", {1.5f, 0.5f, 1}, false},
    {Id::Saturation, L"PostFX", L"Saturation", {1.5f, 0.5f, 1}, false},
    {Id::DepthOfField, L"PostFX", L"DepthOfField", {0, 2}, false},
    {Id::Bloom, L"PostFX", L"Bloom", {0, 3}, false},
    {Id::ColorGrading, L"PostFX", L"ColorGrading", {0, 1}, true},
    {Id::HeatHaze, L"PostFX", L"HeatHaze", {0, 1}, true},  // with the distortion buffer filled (Forced)
    {Id::StableLights, L"Lighting", L"StableLights", {0, 1}, true},  // with every light faded while off (Forced)
    {Id::DrawDistance, L"Graphics", L"DrawDistance", {0.5f, 3.0f}, false},
    {Id::MaxFps, L"FrameLimiter", L"MaxFps", {30, 45, 0}, false},
};

// Switched at every angle of the camera turn (the first value that isn't the player's), with nothing forced: heat haze,
// stable lights, depth of field and draw distance here are as the game draws the place (whatever distorts in view,
// the game's own light fades and focus, what stands at the fade edge), each its own verdict next to the forced still
// case's.
const Target kTurnTargets[] = {
    {Id::StableLights, L"Lighting", L"StableLights", {0, 1}, true},
    {Id::GodRays, L"PostFX", L"GodRays", {0, 1}, true},
    {Id::HeatHaze, L"PostFX", L"HeatHaze", {0, 1}, true},
    {Id::DepthOfField, L"PostFX", L"DepthOfField", {0, 2}, false},
    {Id::DrawDistance, L"Graphics", L"DrawDistance", {0.5f, 3.0f}, false},
};
// Death's shadow check: StableLights at the player's value, then switched.
const Target kShadowLights = {Id::StableLights, L"Lighting", L"StableLights", {0, 1}, true};

// Shadow check on the camera orbit, not an FOV test: at every angle the frame at the game's FOV is compared with the
// middle of the player's wider frame (same view, gfxmetrics::CenterZoom). Black areas only in the wide frame mean the
// sun shadow cascades don't cover the widened view.
const Target kFovCheck = {Id::Fov, L"FOV", L"Scale", {1.0f}, false};
// The occlusion case at 100 % runs again at each of these FOV scales, switched live (the menu's apply) in the same
// launch, and every run must use the FOV the frame was drawn with: its vertical FOV within kAoFovTolDeg of what the
// game got from World::GetFOV (fixes/fov.cpp), which in turn must be the camera's FOV times the scale, and its
// horizontal / vertical tangents in the frame's aspect ratio.
constexpr float kAoFovs[] = {1.0f, 1.7f, 2.5f};
constexpr float kAoFovTolDeg = 0.5f;

// Where the 3D scene is compared block by block, as fractions of the frame: inside the HUD (portrait and bars top
// left, gear top right, minimap bottom right, souls bottom left at the default layout).
constexpr float kSceneX0 = 0.08f, kSceneY0 = 0.18f, kSceneX1 = 0.78f, kSceneY1 = 0.84f;
// Dark blocks (gfxmetrics::DarkBlocksPct) above this % at one angle: a shadow blacked out part of the scene.
constexpr float kDarkFailPct = 4.0f;

// Still cases that need the effect forced into the scene (postfx test overrides), on for base, value and restore.
bool Forced(Id id) { return id == Id::DepthOfField || id == Id::HeatHaze || id == Id::StableLights; }

void SetForced(Id id, bool on) {
    if (id == Id::DepthOfField) fixes::postfx::SetTestFocus(on);
    if (id == Id::HeatHaze) fixes::postfx::SetTestDistortion(on);
    if (id == Id::StableLights) fixes::lightfade::SetTestFadeAll(on);
}

// Death taken out of the scene for the shadow check: asked here, done by the game-thread listener (OnGameTick).
std::atomic<bool> g_hideWant{false};
std::atomic<bool> g_hideOk{false};
std::atomic<int> g_hideParts{0};  // Death's mesh parts out of the scene (read on the game thread, OnGameTick)

void ClearTestOverrides() {
    g_hideWant = false;
    fixes::postfx::SetTestFocus(false);
    fixes::postfx::SetTestDistortion(false);
    fixes::lightfade::SetTestFadeAll(false);
    fixes::camera::SetTestView(false);
    fixes::shadows::SetTestGameEye(false);
    fixes::shadows::SetTestPullNear(false);
    fixes::shadows::SetTestNoCasters(false);
}

const settings::Setting* Find(const wchar_t* section, const wchar_t* key) {
    for (auto& s : settings::All())
        if (_wcsicmp(s.section, section) == 0 && _wcsicmp(s.key, key) == 0) return &s;
    return nullptr;
}

std::string Narrow(const std::wstring& s) {
    std::string o;
    for (wchar_t c : s) o += c < 128 ? static_cast<char>(c) : '?';
    return o;
}

std::string Fmt(float v) {
    char b[32];
    std::snprintf(b, sizeof b, "%g", v);
    return b;
}

// The player's value as the module reads it (ini, or the registry default when the key is missing).
float Original(const Target& t) {
    const settings::Setting* s = Find(t.section, t.key);
    if (s && s->kind == settings::Kind::Choice) return static_cast<float>(std::max(0, settings::ChoiceIndex(*s, settings::Read(*s).text)));
    float def = s ? s->def : 0;
    return t.isBool ? (config::GetBool(t.section, t.key, def != 0) ? 1.0f : 0.0f) : config::GetFloat(t.section, t.key, def);
}

// SEH guard for calls into module code (apply functions, D3D). The callee may use C++ objects; this frame has none.
bool Guard(void (*fn)(void*), void* ctx) {
    __try {
        fn(ctx);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void CallApply(void* p) {
    if (auto s = static_cast<const settings::Setting*>(p); s && s->apply) s->apply();
}

std::vector<const settings::Setting*> g_touched;

// Overrides one setting with its ini text and calls its apply (what the menu does after writing the ini).
bool ApplyText(const settings::Setting* s, const std::wstring& text) {
    if (!s) return false;
    config::SetOverride(s->section, s->key, text);
    if (std::find(g_touched.begin(), g_touched.end(), s) == g_touched.end()) g_touched.push_back(s);
    return Guard(CallApply, const_cast<settings::Setting*>(s));
}

bool Apply(const Target& t, float v) {
    const settings::Setting* s = Find(t.section, t.key);
    if (!s) return false;
    if (s->kind == settings::Kind::Choice) {
        size_t i = static_cast<size_t>(std::max(0.0f, v));
        return i < s->choices.size() && ApplyText(s, s->choices[i]);
    }
    return ApplyText(s, t.isBool ? (v != 0 ? L"1" : L"0") : std::to_wstring(v));
}

// Back to the ini values: drop every override and let each touched module re-read.
bool RestoreAll() {
    config::ClearOverrides();
    bool ok = true;
    for (auto s : g_touched) ok &= Guard(CallApply, const_cast<settings::Setting*>(s));
    return ok;
}

// ---- capture

struct Capture {
    Image thumb, crop, hud;  // hud: native-resolution patch of the health portrait, to see whether it got sharpened
    Image body;              // native-resolution middle / lower part where Death stands (shadow check only)
    std::string error;
    bool ok() const { return error.empty() && !thumb.empty(); }
};

struct CaptureCtx {
    IDirect3DDevice9* dev;
    Capture* out;
    bool body;
};

void DoCapture(void* p) {
    auto& c = *static_cast<CaptureCtx*>(p);
    IDirect3DDevice9* dev = c.dev;
    Capture& out = *c.out;
    IDirect3DSurface9* back = nullptr;
    IDirect3DSurface9* resolved = nullptr;
    IDirect3DSurface9* sys = nullptr;
    D3DSURFACE_DESC d{};
    auto release = [&] {
        if (sys) sys->Release();
        if (resolved) resolved->Release();
        if (back) back->Release();
    };
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back || FAILED(back->GetDesc(&d))) {
        out.error = "no back buffer";
        return release();
    }
    if (d.Format != D3DFMT_X8R8G8B8 && d.Format != D3DFMT_A8R8G8B8) {
        out.error = "back buffer format " + std::to_string(static_cast<int>(d.Format)) + " (expected 8-bit RGB)";
        return release();
    }
    IDirect3DSurface9* src = back;
    // GetRenderTargetData can't read a multisampled surface: resolve it into a plain render target first.
    if (d.MultiSampleType != D3DMULTISAMPLE_NONE) {
        if (FAILED(dev->CreateRenderTarget(d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, nullptr)) ||
            FAILED(dev->StretchRect(back, nullptr, resolved, nullptr, D3DTEXF_NONE))) {
            out.error = "resolve of the multisampled back buffer";
            return release();
        }
        src = resolved;
    }
    if (FAILED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) ||
        FAILED(dev->GetRenderTargetData(src, sys))) {
        out.error = "GetRenderTargetData";
        return release();
    }
    D3DLOCKED_RECT r;
    if (FAILED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        out.error = "LockRect";
        return release();
    }
    auto bits = static_cast<const uint8_t*>(r.pBits);
    int w = static_cast<int>(d.Width), h = static_cast<int>(d.Height);
    out.thumb = DownscaleBgra(bits, r.Pitch, w, h, kThumbWidth);
    int cs = std::min({kCropSize, w, h});
    out.crop = CropBgra(bits, r.Pitch, w, h, (w - cs) / 2, (h - cs) / 2, cs, cs);
    // Inside Death's portrait (top left) at the default HUD layout, measured at 16:9: opaque HUD, no 3D behind it.
    out.hud = CropBgra(bits, r.Pitch, w, h, w * 75 / 1000, h * 6 / 100, w * 3 / 100, h * 5 / 100);
    if (c.body) out.body = CropBgra(bits, r.Pitch, w, h, w * 30 / 100, h * 35 / 100, w * 40 / 100, h * 63 / 100);
    sys->UnlockRect();
    release();
}

Capture Grab(IDirect3DDevice9* dev, bool body = false) {
    Capture c;
    CaptureCtx ctx{dev, &c, body};
    if (!Guard(DoCapture, &ctx)) c.error = "exception during capture";
    return c;
}

void SaveBmp(const Image& img, const std::string& name) {
    auto bytes = EncodeBmp(img);
    if (bytes.empty()) return;
    std::ofstream f(g_outDir + std::wstring(name.begin(), name.end()) + L".bmp", std::ios::binary);
    f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

// ---- module state snapshots

struct Snap {
    fixes::postfx::TestState pfx;
    fixes::lightfade::TestState lf;
    fixes::drawdistance::TestState dd;
    double cap;
    fixes::fov::State fov;
    d3d9hook::AnisoState af;
};
Snap TakeSnap() {
    return {fixes::postfx::GetTestState(), fixes::lightfade::GetTestState(), fixes::drawdistance::GetTestState(),
            fixes::framelimiter::GameplayCap(), fixes::fov::GetState(), d3d9hook::GetAnisoState()};
}
// Choice index of [Graphics] Anisotropy -> the level it asks for.
int AnisoLevelOf(float index) { return anisologic::kLevels[std::clamp(static_cast<int>(index), 0, anisologic::kCount - 1)]; }
float AdjustOf(const fixes::postfx::TestState& p, Id id) {
    return id == Id::Brightness ? p.brightness : id == Id::Contrast ? p.contrast : p.saturation;
}
bool AdjustDefaults(const fixes::postfx::TestState& p) { return p.brightness == 1.0f && p.contrast == 1.0f && p.saturation == 1.0f; }

bool Near(float a, float b, float eps = 0.001f) { return std::fabs(a - b) <= eps; }

struct StateResult {
    bool ok = true;       // the module applied the value and its hook ran
    bool inScene = true;  // the game had the effect in this scene (so a visible change is expected)
    std::string text;
};

// What the module reports while value v is applied, over the window s0 (just applied) -> s1 (capture).
// natural: switched as the game draws the scene (camera turn), no test forcing expected.
StateResult CheckState(Id id, float v, const Snap& s0, const Snap& s1, bool natural = false) {
    StateResult r;
    const auto& p = s1.pfx;
    char b[512];
    auto ran = [&](uint32_t before, uint32_t after, const char* what) {
        uint32_t n = after - before;
        if (n == 0 && !natural) r.ok = false;  // as the game draws it, a scene without the effect may skip the pass
        std::snprintf(b, sizeof b, "%s hook ran %u x", what, n);
        return std::string(b);
    };
    switch (id) {
        case Id::FilmGrain:
            r.ok = Near(p.grain, v / 100);
            std::snprintf(b, sizeof b, "grain %.2f applied, drawn %u x", p.grain, p.grainDraws - s0.pfx.grainDraws);
            r.text = b;
            if (v > 0 && p.grainDraws == s0.pfx.grainDraws) r.ok = false;
            if (v == 0 && p.grainDraws != s0.pfx.grainDraws) r.ok = false;
            break;
        case Id::Sharpen:
            r.ok = Near(p.sharpen, v / 100);
            std::snprintf(b, sizeof b, "sharpen %.2f applied, ran %u x (%s)", p.sharpen, p.sharpenRuns - s0.pfx.sharpenRuns,
                          p.sharpenBeforeHud ? "before the HUD" : "at Present");
            r.text = b;
            if (v > 0 && p.sharpenRuns == s0.pfx.sharpenRuns) r.ok = false;
            if (v == 0 && p.sharpenRuns != s0.pfx.sharpenRuns) r.ok = false;
            break;
        case Id::DepthOfField: {
            r.text = ran(s0.pfx.dofHits, p.dofHits, "DoF");
            uint32_t forced = p.focusForced - s0.pfx.focusForced;
            r.ok &= Near(p.dof, v) && (natural || forced > 0);
            r.inScene = p.lastGameMaxBlur > 0.001f;
            std::snprintf(b, sizeof b, ", x%.2f applied, game MaxBlur %.3f (focus %.0f, ramp %.0f), test focus forced %u x", p.dof,
                          p.lastGameMaxBlur, p.lastGameBlurStart, p.lastGameBlurRange, forced);
            r.text += b;
            break;
        }
        case Id::Bloom:
            r.text = ran(s0.pfx.bloomHits, p.bloomHits, "bloom");
            r.ok &= Near(p.bloom, v);
            r.inScene = p.lastGameBloom > 0.001f;
            std::snprintf(b, sizeof b, ", x%.2f applied, game bloom scale %.3f", p.bloom, p.lastGameBloom);
            r.text += b;
            break;
        case Id::ColorGrading:
            r.text = ran(s0.pfx.clutHits, p.clutHits, "grading");
            r.ok &= p.clut == (v != 0);
            r.inScene = p.clutGameOn != s0.pfx.clutGameOn;
            std::snprintf(b, sizeof b, ", %s applied, game grading bit set %u x", p.clut ? "on" : "off", p.clutGameOn - s0.pfx.clutGameOn);
            r.text += b;
            break;
        case Id::GodRays:
            r.text = ran(s0.pfx.godRayHits, p.godRayHits, "god-ray");
            r.ok &= p.godRays == (v != 0);
            r.inScene = p.godRayGameOn != s0.pfx.godRayGameOn;
            std::snprintf(b, sizeof b, ", %s applied, game god-ray bit set %u x", p.godRays ? "on" : "off", p.godRayGameOn - s0.pfx.godRayGameOn);
            r.text += b;
            break;
        case Id::HeatHaze: {
            r.text = ran(s0.pfx.hazeHits, p.hazeHits, "distortion");
            r.ok &= p.heatHaze == (v != 0);
            r.inScene = p.hazeGameOn != s0.pfx.hazeGameOn;
            uint32_t filled = p.distortionFilled - s0.pfx.distortionFilled;
            std::snprintf(b, sizeof b, ", %s applied, game drew distortion objects in %u frames", p.heatHaze ? "on" : "off",
                          p.hazeGameOn - s0.pfx.hazeGameOn);
            r.text += b;
            if (fixes::postfx::GetTestState().distortionFilled || filled) {
                std::snprintf(b, sizeof b, ", test fill %u x (buffer format %d)", filled, p.distortionFormat);
                r.text += b;
            }
            break;
        }
        case Id::StableLights: {
            uint32_t subs = s1.lf.submissions - s0.lf.submissions, faded = s1.lf.faded - s0.lf.faded;
            r.ok = s1.lf.hooked && s1.lf.enabled == (v != 0) && subs > 0;
            r.inScene = faded > 0;
            std::snprintf(b, sizeof b, "stable lights %s applied, %u light submissions, game faded %u of them (lowest x%.2f so far)",
                          s1.lf.enabled ? "on" : "off", subs, faded, s1.lf.lowest);
            r.text = b;
            break;
        }
        case Id::DrawDistance: {
            const auto& d = s1.dd;
            uint32_t cull = d.cullHits - s0.dd.cullHits, lod = d.lodHits - s0.dd.lodHits;
            // The cull check only runs for objects near the cull distance, so 0 calls in a small room is normal.
            r.ok = Near(d.scale, v) && (!d.fadeHooked || Near(d.fadeSeen, d.fadeBase * v, 0.01f)) && d.fadeHooked && d.cullHooked;
            r.inScene = false;  // whether anything sits at the fade / cull edge is unknown: an image change is a bonus
            std::snprintf(b, sizeof b, "x%.2f applied, engine fade modifier %.3f (game %.2f), cull check ran %u x, character LOD %u x%s",
                          d.scale, d.fadeSeen, d.fadeBase, cull, lod, d.fadeHooked && d.cullHooked ? "" : " (a hook is missing)");
            r.text = b;
            break;
        }
        case Id::AmbientOcclusion: {
            uint32_t runs = p.aoRuns - s0.pfx.aoRuns;
            r.ok = Near(p.ao, v / 100) && (v > 0 ? runs > 0 : runs == 0);
            static const char* kModes[] = {"view depth", "post-projection z/w", "view depth / far"};
            std::snprintf(b, sizeof b,
                          "ambient occlusion %.2f applied, ran %u x; depth buffer %s (format %d, %d candidate(s) of %u render targets), "
                          "encoding %s (values %.4g / %.4g / %.4g, sky cut %.6g, cleared value on %d%%), view from the renderer %s%s",
                          p.ao, runs, p.depthFound ? "found" : "NOT found", p.depthFormat, p.depthCandidates, p.renderTargetsCreated,
                          p.depthMode >= 0 && p.depthMode <= 2 ? kModes[p.depthMode] : "not decided", p.depthMin, p.depthMedian,
                          p.depthMax, p.depthSkyCut, p.depthClearPct, p.aoViewFromRenderer ? "yes" : "no (defaults)", p.aoFailed ? ", shaders FAILED" : "");
            r.text = b;
            break;
        }
        case Id::GameSsao: {
            uint32_t hits = p.ssaoHits - s0.pfx.ssaoHits, gameOn = p.ssaoGameOn - s0.pfx.ssaoGameOn, on = p.ssaoOn - s0.pfx.ssaoOn;
            int mode = static_cast<int>(v);
            bool gameBit = gameOn > 0;
            bool want = mode == 1 ? true : mode == 2 ? false : gameBit;
            r.ok = p.ssaoHooked && p.gameSsao == mode && hits > 0 && (on > 0) == want;
            // The picture only changes if the effective SSAO differs from what the player's own setting gives.
            int orig = s0.pfx.gameSsao;  // the player's override, from before the value was applied
            bool before = orig == 1 ? true : orig == 2 ? false : gameBit;
            r.inScene = before != want;
            static const char* kNames[] = {"Game", "On", "Off"};
            std::snprintf(b, sizeof b, "override %s applied, scene passes %u, game's SSAO bit set in %u, SSAO ran in %u%s", kNames[std::clamp(mode, 0, 2)],
                          hits, gameOn, on, p.ssaoHooked ? "" : " (hooks missing)");
            r.text = b;
            break;
        }
        case Id::Anisotropy: {
            const auto& a = s1.af;
            int want = anisologic::Clamp(AnisoLevelOf(v), a.capsMax, a.capsMinAniso);
            unsigned long long worldBinds = a.binds[anisologic::kWorld] - s0.af.binds[anisologic::kWorld];
            unsigned long long otherBinds = 0;
            for (int k = 0; k < anisologic::kClassCount; ++k)
                if (k != anisologic::kWorld) otherBinds += a.binds[k] - s0.af.binds[k];
            bool readback = a.readbacks > s0.af.readbacks;
            r.ok = p.anisotropy == AnisoLevelOf(v) && a.level == want;
            if (want >= 2)  // the device's own sampler states, read back during the case
                r.ok = r.ok && readback && a.rbWorldAniso > 0 && a.rbWorldMissed == 0 && a.rbOtherAniso == 0 &&
                       a.rbMaxAniso == static_cast<unsigned>(want);
            std::snprintf(b, sizeof b,
                          "level %d applied (device max %u); texture binds: %llu world, %llu other (render targets %llu, one mip %llu, "
                          "not 2D %llu, dynamic %llu, none %llu); read-back%s: world stages anisotropic %d (max %u), world at the game's "
                          "filter %d (missed %d), other stages anisotropic %d, other at the game's filter %d, cache mismatch %d; stages "
                          "with world textures %#x, forced %#x",
                          a.level, a.capsMax, worldBinds, otherBinds, a.binds[anisologic::kRenderTarget] - s0.af.binds[anisologic::kRenderTarget],
                          a.binds[anisologic::kOneLevel] - s0.af.binds[anisologic::kOneLevel],
                          a.binds[anisologic::kNotTexture2D] - s0.af.binds[anisologic::kNotTexture2D],
                          a.binds[anisologic::kDynamic] - s0.af.binds[anisologic::kDynamic], a.binds[0] - s0.af.binds[0],
                          readback ? "" : " (none in the window: values from before)", a.rbWorldAniso, a.rbMaxAniso, a.rbWorldOther,
                          a.rbWorldMissed, a.rbOtherAniso, a.rbOtherKept, a.rbCacheMismatch, a.stagesWorld, a.stagesForced);
            r.text = b;
            break;
        }
        case Id::Smaa: {
            uint32_t runs = p.smaaRuns - s0.pfx.smaaRuns;
            r.ok = p.smaa == (v != 0) && !p.smaaFailed && (v != 0 ? runs > 0 : runs == 0);
            std::snprintf(b, sizeof b, "SMAA %s applied, ran %u x%s", p.smaa ? "on" : "off", runs, p.smaaFailed ? " (FAILED: see the PostFX lines)" : "");
            r.text = b;
            break;
        }
        case Id::Brightness:
        case Id::Contrast:
        case Id::Saturation: {
            uint32_t runs = p.gradeRuns - s0.pfx.gradeRuns;
            r.ok = Near(AdjustOf(p, id), v) && (AdjustDefaults(p) ? runs == 0 : runs > 0);
            std::snprintf(b, sizeof b, "brightness %.2f, contrast %.2f, saturation %.2f applied, pass ran %u x", p.brightness, p.contrast,
                          p.saturation, runs);
            r.text = b;
            break;
        }
        case Id::Control:
            r.ok = Near(p.bloom, v);
            r.text = "bloom re-applied at the player's value";
            break;
        case Id::Fov:
            r.text = "FOV x" + Fmt(v) + " applied";
            break;
        case Id::HudHide:
            break;
        case Id::MaxFps:
            r.ok = Near(static_cast<float>(s1.cap), v < 15 && v > 0 ? 15 : v);
            std::snprintf(b, sizeof b, "cap in use %g", s1.cap);
            r.text = b;
            break;
    }
    return r;
}

// Module state back at the player's values after a restore.
bool StateAtOriginal(Id id, float orig) {
    auto p = fixes::postfx::GetTestState();
    switch (id) {
        case Id::FilmGrain: return Near(p.grain, std::clamp(orig, 0.0f, 100.0f) / 100);
        case Id::Sharpen: return Near(p.sharpen, std::clamp(orig, 0.0f, 100.0f) / 100);
        case Id::DepthOfField: return Near(p.dof, std::clamp(orig, 0.0f, 2.0f));
        case Id::Bloom:
        case Id::Control: return Near(p.bloom, std::clamp(orig, 0.0f, 3.0f));
        case Id::ColorGrading: return p.clut == (orig != 0);
        case Id::GodRays: return p.godRays == (orig != 0);
        case Id::HeatHaze: return p.heatHaze == (orig != 0);
        case Id::StableLights: return fixes::lightfade::GetTestState().enabled == (orig != 0);
        case Id::DrawDistance: return Near(fixes::drawdistance::GetTestState().scale, std::clamp(orig, 0.5f, 3.0f));
        case Id::AmbientOcclusion: return Near(p.ao, std::clamp(orig, 0.0f, 100.0f) / 100);
        case Id::GameSsao: return p.gameSsao == static_cast<int>(orig);
        case Id::Anisotropy: return p.anisotropy == AnisoLevelOf(orig);
        case Id::Smaa: return p.smaa == (orig != 0);
        case Id::Brightness:
        case Id::Contrast:
        case Id::Saturation: return Near(AdjustOf(p, id), std::clamp(orig, 0.5f, 1.5f));
        case Id::Fov: return true;  // no module state to read; the shadow check compares pictures
        case Id::HudHide: return true;
        case Id::MaxFps: {
            float want = orig <= 0 ? 0 : std::max(orig, 15.0f);
            return Near(static_cast<float>(fixes::framelimiter::GameplayCap()), want);
        }
    }
    return false;
}

// ---- report

std::vector<std::string> g_report;
int g_pass = 0, g_fail = 0, g_stateOnly = 0, g_warn = 0;

void Report(const char* status, const std::string& name, const std::string& text) {
    if (g_fov1Pass) {  // the FOV x1.0 comparison pass: shown, not counted
        char head[96];
        std::snprintf(head, sizeof head, "x1.0-%-5s %-28s ", status, name.c_str());
        g_report.push_back(head + text);
        logger::Info("GfxTest: {}", g_report.back());
        return;
    }
    g_results.push_back(PlaceName() + "\t" + status + "\t" + name);
    if (!std::strcmp(status, "PASS")) ++g_pass;
    else if (!std::strcmp(status, "FAIL")) ++g_fail;
    else if (!std::strcmp(status, "STATE-ONLY")) ++g_stateOnly;
    else if (!std::strcmp(status, "WARN")) ++g_warn;
    char head[96];
    std::snprintf(head, sizeof head, "%-10s %-28s ", status, name.c_str());
    g_report.push_back(head + text);
    logger::Info("GfxTest: {}", g_report.back());
}

void Note(const std::string& text) {
    g_report.push_back("           " + text);
    logger::Info("GfxTest: {}", text);
}

// ---- run state (render thread)

struct Case {
    const Target* t;
    float value, original;
    std::string name;  // "PostFX.Bloom = 0"
    std::string file;  // capture name
    float fov = 0;     // FOV scale held (switched live) for base, value and restored frames; 0 = the player's
};

enum class Phase { WaitGameplay, Travel, Still, Baseline, HudProbe, Cases, Cost, Presets, DeathShadow, Turn, Orbit, Finish, Done };
const char* PhaseName(Phase p) {
    static const char* kNames[] = {"waiting", "travel", "camera settling", "baseline", "HUD probe", "cases", "cost", "presets",
                                   "Death's shadow", "camera turn", "camera orbit", "finish", "done"};
    return kNames[static_cast<int>(p)];
}
Phase g_phase = Phase::WaitGameplay;
timing::Sustain g_gameplay;
double g_lastPresent = 0, g_runStart = 0;
double g_waitLeft = 0;
bool g_interrupted = false;
int g_interruptions = 0;
int g_sub = 0;
size_t g_case = 0;
std::vector<Case> g_cases;
Capture g_base, g_value;
std::vector<Capture> g_baselines;
float g_noise = 0, g_hfNoise = 0;
float g_baseStable = 0;          // % of the picture still across the baseline frames (as far apart as base / rest)
float g_controlBlocks = 0;       // changed blocks % in the control case
int g_attempt = 0;               // retries of the current case
Capture g_prevStill;             // camera-at-rest check
double g_stillStart = 0;
int g_stillPairs = 0;
Snap g_s0, g_s1;
std::vector<double> g_intervals;
FrameStats g_baseFps;
std::string g_abort;
FILETIME g_iniTime{};
ULONGLONG g_iniSize = 0;
bool g_forcedOn = false;  // the current still case's forced effect (postfx test override) is on
float g_caseFov = 0;      // FOV scale held for the current case(s) (Case::fov), 0 = none held
int g_framesLeft = 0;     // camera turn: frames to wait

// ---- camera turn state

struct Pose {
    float yaw, pitch;
    bool level;  // level ring: every turn variant; tilted ring: god rays (and the control) only
};

struct TurnVariant {
    const Target* t;  // nullptr = control (Bloom re-applied at the player's value)
    float value, original;
    std::string name, file;
    bool levelOnly = false;  // switched on the level ring only
    // Results over the turn
    bool stateOk = true;
    std::string stateText;  // first failing state, else the last one
    float best = 0;         // most blocks changed at one angle
    Pose bestPose{};
    Capture bestBase, bestValue, bestRest;
    std::vector<float> blocks;     // per level-ring angle (also kept for the report line)
    std::vector<float> darkening;  // per level-ring angle (stable lights)
    uint32_t inScene = 0;          // angles where the game had the effect (god-ray bit, faded lights, distortion objects)
    // FOV shadow check: dark blocks in the wide frame's middle vs the game-FOV frame, and the other way round (noise)
    std::vector<float> dark, darkRev;
    float worstDark = -1;
    Pose worstPose{};
    Image worstWide, worstGame;
};

std::vector<Pose> g_poses;
std::vector<TurnVariant> g_turn;
size_t g_pose = 0, g_variant = 0;
Capture g_turnBase, g_turnPrevBase;
std::vector<Capture> g_turnCaps;
std::vector<std::pair<Snap, Snap>> g_turnSnaps;
unsigned g_viewAppliedAtPose = 0;
bool g_viewTurned = true;
float g_turnMoved = 0;  // mean picture difference between neighbouring angles (the view really turned)
int g_turnMovedN = 0;

// Shadow sweep launches (flag "shadows"): the turn's frames at this resolution, saved as shadows_<res>_yaw<angle>,
// and compared with the Game launch's (the sweep runs Game first) at the same angle.
std::string g_shadowTag;
std::vector<float> g_shadowDark, g_shadowDarkRev, g_shadowBlack;
float g_shadowWorst = -1;
Pose g_shadowWorstPose{};
Image g_shadowWorstImg, g_shadowWorstRef;
int g_shadowRefs = 0;

// ---- camera orbit (shadow checks)
//
// The sun shadow cascades are fitted to where the camera is and where it looks, and in play the camera orbits Death
// (mouse look). Turning the view in place (camera::SetTestView) keeps the camera position, so the shadow checks orbit
// the real way instead: mouse movement is sent to the game (input::Send, the same raw input the game reads), and the
// game's own camera state moves the camera round Death and fits the cascades itself. Steered in a closed loop on
// the view direction the game renders (camera::GameView), since mouse sensitivity and camera smoothing are unknown:
// a probe first measures mouse counts per degree, then each angle is approached until within a degree (the game's
// Camera Autocenter option, when on, only recenters after a while without camera input, and the closed loop corrects
// for it). The camera is steered back to where it started at the end. Death doesn't move: mouse look only moves the
// camera.
struct OrbitPose {
    float yaw, pitch;  // relative to the start, degrees
};
std::vector<OrbitPose> g_orbit;
size_t g_orbitIdx = 0;
bool g_orbitStarted = false, g_orbitReturning = false, g_orbitFailed = false;
std::string g_orbitError;
float g_orbitYaw0 = 0, g_orbitPitch0 = 0;
float g_gainX = 0, g_gainY = 0;  // mouse counts per degree of yaw / pitch (signed)
float g_probeYaw = 0, g_probePitch = 0;
int g_steps = 0;                 // mouse moves sent for the current angle
float g_orbitWorstErr = 0;       // largest yaw / pitch miss accepted at an angle
int g_orbitMissed = 0;           // angles not reached within the step limit (taken where the camera was)
float g_orbitPitchMin = 0, g_orbitPitchMax = 0;
Capture g_orbitBase;
TurnVariant g_orbitFov{&kFovCheck, 1.0f, 1.0f, "FOV shadow check", "orbit_fov", false, true, "FOV x1 applied at every angle"};

constexpr float kOrbitStep = 6.0f;
constexpr float kOrbitDownStep = 12.0f;
constexpr float kOrbitDownPitch = -15.0f;  // the tilted ring: looking down a bit more, as players do
constexpr float kOrbitTolerance = 1.0f;
constexpr int kOrbitMaxSteps = 14;
constexpr int kOrbitStepFrames = 4;        // after a mouse move, before looking where the camera went

float WrapDeg(float a) {
    while (a > 180.0f) a -= 360.0f;
    while (a < -180.0f) a += 360.0f;
    return a;
}

void BuildOrbit() {
    for (float yaw = 0; yaw < 359.0f; yaw += kOrbitStep) g_orbit.push_back({yaw, 0.0f});
    for (float yaw = 0; yaw < 359.0f; yaw += kOrbitDownStep) g_orbit.push_back({yaw, kOrbitDownPitch});
}

std::string OrbitTag(const OrbitPose& p) {
    char t[32];
    std::snprintf(t, sizeof t, "yaw%03.0f%s", p.yaw, p.pitch < 0 ? "_down" : "");
    return t;
}


bool IniStamp(FILETIME& t, ULONGLONG& size) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW((g_dir + L"DS2Fix.ini").c_str(), GetFileExInfoStandard, &a)) return false;
    t = a.ftLastWriteTime;
    size = (static_cast<ULONGLONG>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
    return true;
}

void BuildPoses(bool levelOnly) {
    for (float yaw = 0; yaw < 359.0f; yaw += kTurnStep) g_poses.push_back({yaw, 0.0f, true});
    if (!levelOnly)
        for (float yaw = 0; yaw < 359.0f; yaw += kTurnSkyStep) g_poses.push_back({yaw, kTurnSkyPitch, false});
}

void BuildCases() {
    int n = 1;
    {
        float orig = Original(kControl);
        g_cases.push_back({&kControl, orig, orig, "Control (no change)", "00_control"});
    }
    for (auto& t : kTargets) {
        float orig = Original(t);
        for (float v : t.values) {
            if (Near(v, orig)) continue;  // the player's own value: nothing would change
            Case c{&t, v, orig, Narrow(t.section) + "." + Narrow(t.key) + " = " + Fmt(v), {}};
            char f[96];
            std::snprintf(f, sizeof f, "%02d_%s_%s", n++, Narrow(t.key).c_str(), Fmt(v).c_str());
            c.file = f;
            g_cases.push_back(std::move(c));
            if (t.id == Id::AmbientOcclusion && v > 0) {
                // The same at other FOV scales, switched live in this launch: the occlusion must follow the FOV the
                // frame is drawn with (see kAoFovs). The player's own FOV is the case just added.
                float userFov = Original(kFovCheck);
                for (float k : kAoFovs) {
                    if (Near(k, userFov, 0.01f)) continue;
                    Case a{&t, v, orig, Narrow(t.section) + "." + Narrow(t.key) + " = " + Fmt(v) + " at FOV x" + Fmt(k), {}, k};
                    std::snprintf(f, sizeof f, "%02d_%s_%s_fov%s", n++, Narrow(t.key).c_str(), Fmt(v).c_str(), Fmt(k).c_str());
                    a.file = f;
                    g_cases.push_back(std::move(a));
                }
            }
        }
    }

    // Camera turn: the control, then the first changed value of each turn setting.
    {
        float orig = Original(kControl);
        TurnVariant v{&kControl, orig, orig, "Control (camera turn)", "turn_control"};
        g_turn.push_back(std::move(v));
    }
    for (auto& t : kTurnTargets) {
        if (!Find(t.section, t.key)) continue;
        float orig = Original(t);
        for (float val : t.values) {
            if (Near(val, orig)) continue;
            TurnVariant v{&t, val, orig, Narrow(t.section) + "." + Narrow(t.key) + " = " + Fmt(val) + " (camera turn)", {}};
            char f[96];
            std::snprintf(f, sizeof f, "%02d_%s_%s_turn", n++, Narrow(t.key).c_str(), Fmt(val).c_str());
            v.file = f;
            v.levelOnly = t.id != Id::GodRays;
            if (t.id == Id::Fov && std::fabs(orig - 1.0f) < 0.05f) continue;  // the game's FOV already: nothing to compare
            g_turn.push_back(std::move(v));
            break;
        }
    }
    BuildPoses(false);
}

float HfChange(const Capture& a, const Capture& b) {
    float ha = HighFreq(a.crop), hb = HighFreq(b.crop);
    return ha > 0 ? hb / ha - 1.0f : 0.0f;
}

// Whether `cap` shows the change, and whether `rest` is back at the baseline. Fine-detail settings (grain, sharpen)
// are judged on the native-resolution crop, the rest on the whole frame (downscaled).
struct ImageResult {
    bool visible, restored;
    std::string text;
};

// Changed blocks % a real effect has to reach: above the control case. Calibrated on a still scene: no-change cases
// give 0-0.4%, bloom halos 1.5-2%, colour grading off ~85%.
float BlockNeed() { return std::max(0.6f, g_controlBlocks * 1.5f + 0.4f); }
// The same at 8x8 blocks, for bloom: in a dark scene its halos are a few small spots that fill no 16x16 block.
float g_controlBlocks8 = 0;
float BlockNeed8() { return std::max(0.6f, g_controlBlocks8 * 1.5f + 0.4f); }

// Ambient occlusion at 100 %: visible contact shading, not a dimmed frame. The mean brightness must drop at least
// kAoMeanDropMin (less is too faint to see: session 7c's crease-only version gave 0.0 %) and at most kAoMeanDropMax
// (session 6b's first version took 37 % off the whole frame); the brightest 2 % of pixels (flames, lamps, glow) may
// lose at most kAoBrightLossMax; and the darkening must sit in the dark, detailed parts of the frame
// (gfxmetrics::CreaseConcentration at least kAoCreaseMin: 1 = spread evenly, a uniform dimming stays below 1).
constexpr float kAoBrightLossMax = 0.10f, kAoMeanDropMin = 0.02f, kAoMeanDropMax = 0.15f, kAoCreaseMin = 1.0f;

bool g_dofSharper = false;  // the DoF case being judged lowers the strength (expects more detail)
bool c_afUp = true;         // the anisotropy case being judged raises the level (expects more detail)
bool c_smaaOn = true;       // the SMAA case being judged switches it on
float c_adjustRatio = 1;    // brightness / contrast / saturation: the value over the player's value
std::string c_caseFile;     // the case's capture name
bool g_hudPresent = true;   // the health portrait is where the sharpen check looks (HUD probe)
float g_hudProbeDiff = 0;
// HUD probe patches (shown / hidden): whether the health portrait is still on screen in a later frame (the game fades
// the health HUD out after a while without fighting).
Image g_hudShownPatch, g_hudHiddenPatch;
bool HudShownIn(const Capture& c) {
    if (!g_hudPresent || g_hudShownPatch.empty()) return false;
    Diff ds = Compare(c.hud, g_hudShownPatch), dh = Compare(c.hud, g_hudHiddenPatch);
    return ds.valid && dh.valid && ds.meanAbs < dh.meanAbs && ds.meanAbs < 4.0f;
}

float HudHfChange(const Capture& a, const Capture& b) {
    float ha = HighFreq(a.hud), hb = HighFreq(b.hud);
    return ha > 0 ? hb / ha - 1.0f : 0.0f;
}

ImageResult CompareImages(Id id, const Capture& base, const Capture& cap, const Capture& rest) {
    ImageResult r{};
    StableDiff sd = CompareStable(base.thumb, cap.thumb, rest.thumb);
    float blocks = BlockChangePct(base.thumb, cap.thumb, rest.thumb);
    Diff dv = Compare(base.thumb, cap.thumb);
    Stats sb = Measure(base.thumb), sv = Measure(cap.thumb);
    float hv = HfChange(base, cap), hr = HfChange(base, rest);
    char b[400];
    std::snprintf(b, sizeof b,
                  "image: %.1f%% of blocks changed (need %.2f%%), %.1f%% of still px, still %.0f%% (baseline %.0f%%); whole "
                  "frame diff %.2f, luma %.1f -> %.1f, RGB %.0f/%.0f/%.0f -> %.0f/%.0f/%.0f, detail %+.1f%% (noise %.1f%%), "
                  "restored detail %+.1f%%",
                  blocks, BlockNeed(), sd.changedPct, sd.stablePct, g_baseStable, dv.meanAbs, sb.luma, sv.luma, sb.r, sb.g, sb.b,
                  sv.r, sv.g, sv.b, hv * 100, g_hfNoise * 100, hr * 100);
    r.text = b;
    // Back at the baseline: about as much of the picture still as between the baseline frames.
    r.restored = sd.valid && sd.stablePct >= g_baseStable - 10.0f;
    if (id == Id::FilmGrain || id == Id::Sharpen) {
        r.visible = std::fabs(hv) > std::max(0.08f, g_hfNoise * 3);
        r.restored = r.restored && std::fabs(hr) <= std::max(0.05f, g_hfNoise * 2 + 0.03f);
    } else if (id == Id::Anisotropy) {
        // Sharper texture detail where surfaces are seen at an angle: more fine detail in the native crop (16x) or less
        // (back to the game's), never a different picture otherwise.
        bool up = c_afUp;
        r.visible = std::fabs(hv) > std::max(0.02f, g_hfNoise * 3) && (hv > 0) == up;
        r.restored = r.restored && std::fabs(hr) <= std::max(0.02f, g_hfNoise * 2 + 0.01f);
    } else if (id == Id::Smaa) {
        // Edge pixels change, flat pixels don't (native crop), against what the restored frame changes (animation).
        EdgeChange e = EdgeFlatChange(base.crop, cap.crop, rest.crop);
        char t[300];
        std::snprintf(t, sizeof t,
                      "; edge pixels %d: luma moved %.2f (restored %.2f), flat pixels %d: moved %.3f (restored %.3f), flat pixels "
                      "moved by more than 2: %+.2f%% vs restored",
                      e.edgePx, e.edge, e.edgeRest, e.flatPx, e.flat, e.flatRest, e.flatMovedPct);
        r.text += t;
        bool edgesMoved = e.edge - e.edgeRest >= 0.5f;
        bool flatKept = e.flat - e.flatRest <= 0.3f && e.flatMovedPct <= 0.5f;
        r.visible = e.edgePx >= 100 && edgesMoved && flatKept;
        // Switching it on: the verdict comes from the same frame right before and after the pass (no animation in
        // between), the middle crop: edges must move, flat pixels must stay exactly.
        fixes::postfx::SmaaGrab g;
        if (c_smaaOn && fixes::postfx::TakeSmaaGrab(g) && g.w > 0) {
            Image before, after;
            before.w = after.w = g.w, before.h = after.h = g.h;
            before.rgb = g.before, after.rgb = g.after;
            EdgeChange s = EdgeFlatChange(before, after, before);
            Diff all = Compare(before, after, 2);
            std::snprintf(t, sizeof t,
                          "; same frame before / after the pass (%dx%d): edge pixels %d moved %.2f, flat pixels %d moved %.4f "
                          "(%.2f%% by more than 2), %.2f%% of all pixels changed by more than 2",
                          g.w, g.h, s.edgePx, s.edge, s.flatPx, s.flat, s.flatMovedPct, all.changedPct);
            r.text += t;
            r.visible = s.edgePx >= 100 && s.flatPx >= 100 && s.edge >= 0.5f && s.flat <= 0.05f && s.flatMovedPct <= 0.1f;
            SaveBmp(before, c_caseFile + "_same_a_before");
            SaveBmp(after, c_caseFile + "_same_b_after");
        } else if (c_smaaOn) {
            r.text += "; no same-frame grab from the pass";
        }
    } else if (id == Id::Brightness || id == Id::Contrast || id == Id::Saturation) {
        Stats mb = Measure(base.thumb), mv = Measure(cap.thumb);
        PictureSpread pb = MeasureSpread(base.thumb), pv = MeasureSpread(cap.thumb);
        float lumaRatio = mb.luma > 0 ? mv.luma / mb.luma : 0, stdRatio = pb.lumaStd > 0 ? pv.lumaStd / pb.lumaStd : 0,
              chromaRatio = pb.chroma > 0 ? pv.chroma / pb.chroma : 0;
        char t[200];
        std::snprintf(t, sizeof t, "; mean luma x%.3f, contrast (luma spread) x%.3f, saturation (chroma) x%.3f", lumaRatio, stdRatio,
                      chromaRatio);
        r.text += t;
        float ratio = id == Id::Brightness ? lumaRatio : id == Id::Contrast ? stdRatio : chromaRatio;
        float want = c_adjustRatio;  // the value over the player's
        // Down to 0.5: about the ratio (no clipping); up: clipping takes some, so at least 40% of the step.
        if (want < 1.0f) r.visible = ratio < 1.0f - (1.0f - want) * 0.6f && ratio > want * 0.8f;
        else if (want > 1.0f) r.visible = ratio > 1.0f + (want - 1.0f) * 0.4f;
        else r.visible = std::fabs(ratio - 1.0f) < 0.01f;
    } else if (id == Id::DepthOfField) {
        // With the forced focus everything is in the blur range: a lower strength must sharpen the frame, a higher one
        // blur it. Judged on the detail of the native crop: blur hardly moves block averages, least in a dark scene.
        r.visible = std::fabs(hv) > std::max(0.15f, g_hfNoise * 3) && (hv > 0) == g_dofSharper;
    } else if (id == Id::Bloom) {
        float blocks8 = BlockChangePct(base.thumb, cap.thumb, rest.thumb, 8);
        char t[96];
        std::snprintf(t, sizeof t, "; 8px blocks %.1f%% (need %.2f%%)", blocks8, BlockNeed8());
        r.text += t;
        r.visible = blocks >= BlockNeed() || blocks8 >= BlockNeed8();
    } else if (id == Id::HeatHaze) {
        // The filled buffer shifts the picture by a few pixels: plain in the native crop, faint in the thumbnail.
        Diff cv = Compare(base.crop, cap.crop), cr = Compare(base.crop, rest.crop);
        char t[160];
        std::snprintf(t, sizeof t, "; native crop diff %.2f (restored %.2f)", cv.meanAbs, cr.meanAbs);
        r.text += t;
        r.visible = blocks >= BlockNeed() || (cv.valid && cv.meanAbs > std::max(1.5f, cr.meanAbs * 3));
    } else {
        r.visible = blocks >= BlockNeed();
    }
    return r;
}

// The FOV the occlusion used against the FOV the game rendered with, at the value frame (s1). heldFov: the scale the
// case switched to (0 = the player's). Appends to `text`; false on a mismatch.
bool CheckAoFov(float heldFov, const Snap& s1, const Image& frame, std::string& text) {
    const auto& p = s1.pfx;
    const auto& f = s1.fov;
    static const char* kSources[] = {"the engine's default", "the frame's projection", "the game camera's FOV"};
    float aoY = projmath::FovDeg(p.aoTanY), aoX = projmath::FovDeg(p.aoTanX);
    float aspect = frame.h > 0 ? static_cast<float>(frame.w) / frame.h : 0;
    float want = f.cinematic ? f.cameraDeg : std::clamp(projmath::ScaleFov(f.cameraDeg, f.scale), 1.0f, 150.0f);
    char b[400];
    std::snprintf(b, sizeof b,
                  "; FOV: ambient occlusion used %.2f deg vertical (%.1f across, tan %.3f x %.3f, from %s), the game rendered %.2f deg "
                  "vertical (camera %.2f deg x%.2f%s), frame aspect %.3f",
                  aoY, aoX, p.aoTanX, p.aoTanY, p.aoFovSource >= 0 && p.aoFovSource <= 2 ? kSources[p.aoFovSource] : "no AO frame",
                  f.renderedDeg, f.cameraDeg, f.scale, f.cinematic ? ", cinematic: unscaled" : "", aspect);
    text += b;
    if (!f.hooked || f.calls == 0) {
        text += "; the FOV hook is missing or never ran: nothing to compare";
        return false;
    }
    bool ok = true;
    if (heldFov > 0 && !Near(f.scale, heldFov, 0.001f)) ok = false, text += "; the FOV scale was not applied live";
    if (std::fabs(f.renderedDeg - want) > 0.05f) ok = false, text += "; the game did not get the scaled FOV";
    if (p.aoFovSource != 1) ok = false, text += "; the frame's projection was not readable (fallback used)";
    if (!(std::fabs(aoY - f.renderedDeg) <= kAoFovTolDeg)) ok = false, text += "; the occlusion's FOV does NOT match the rendered FOV";
    if (aspect > 0 && !(p.aoTanY > 0 && std::fabs(p.aoTanX / p.aoTanY / aspect - 1.0f) <= 0.02f))
        ok = false, text += "; the occlusion's horizontal FOV is not the frame's aspect ratio";
    if (ok) text += "; match";
    return ok;
}

// Returns false when the case should be run again (the scene moved during it).
bool Evaluate(const Case& c, const Capture& rest) {
    Id id = c.t->id;
    StateResult st = CheckState(id, c.value, g_s0, g_s1);
    bool back = StateAtOriginal(id, c.original);
    g_dofSharper = c.value < c.original;
    c_afUp = AnisoLevelOf(c.value) > AnisoLevelOf(c.original);
    c_smaaOn = c.value != 0;
    c_adjustRatio = c.original > 0 ? c.value / c.original : 1;
    c_caseFile = c.file;
    if (id == Id::HeatHaze && g_s1.pfx.distortionFilled == g_s0.pfx.distortionFilled) {
        st.ok = false;
        st.text += "; the test fill of the distortion buffer never ran (postfx.distortionClear hook missing?)";
    }
    if (!g_value.ok() || !rest.ok()) {
        Report("FAIL", c.name, "capture: " + (g_value.ok() ? rest.error : g_value.error) + "; state: " + st.text);
        return true;
    }
    ImageResult im = CompareImages(id, g_base, g_value, rest);
    if (!im.restored && st.ok && back && g_attempt < kMaxRetries) {
        ++g_attempt;
        Note(c.name + ": the picture moved during the case (" + im.text.substr(0, im.text.find(';')) + "), retrying");
        return false;
    }
    if (id == Id::Control) {
        float blocks = BlockChangePct(g_base.thumb, g_value.thumb, rest.thumb);
        g_controlBlocks = im.restored ? blocks : 0;
        g_controlBlocks8 = im.restored ? BlockChangePct(g_base.thumb, g_value.thumb, rest.thumb, 8) : 0;
        SaveBmp(g_value.thumb, c.file);
        bool quiet = im.restored && blocks < 1.0f;
        Report(st.ok && quiet ? "PASS" : "WARN", c.name,
               im.text + "; state: " + st.text + (quiet ? "" : "; the scene is noisy, image verdicts below are less reliable"));
        return true;
    }
    std::string text = im.text + "; state: " + st.text + (back ? "" : "; module NOT back at the player's value");
    SaveBmp(g_value.thumb, c.file);
    if (id == Id::FilmGrain || id == Id::Sharpen || id == Id::DepthOfField || id == Id::AmbientOcclusion || id == Id::Anisotropy ||
        id == Id::Smaa)
        SaveBmp(g_value.crop, c.file + "_crop");
    if (id == Id::Anisotropy || id == Id::Smaa) SaveBmp(g_base.crop, c.file + "_a_base_crop");
    if (id == Id::DepthOfField) SaveBmp(g_base.crop, c.file + "_a_base_crop");
    if (id == Id::Sharpen) {
        SaveBmp(g_base.hud, c.file + "_hud_a_base");
        SaveBmp(g_value.hud, c.file + "_hud_b_value");
    }
    SaveBmp(g_base.thumb, c.file + "_a_base");
    SaveBmp(rest.thumb, c.file + "_c_restored");

    const char* status;
    if (!st.ok || !back) status = "FAIL";
    else if (!im.restored && g_baseStable < 70.0f)
        status = "WARN", text += "; did not return to the baseline, but the place is too animated to tell (baseline " +
                                   std::to_string(static_cast<int>(g_baseStable)) + "% still)";
    else if (!im.restored) status = "FAIL", text += "; picture did not return to the baseline";
    else if (im.visible) status = "PASS", text += !Forced(id)                ? ""
                                                 : id == Id::DepthOfField ? "; with the test focus (everything in the blur range)"
                                                 : id == Id::HeatHaze     ? "; with the distortion buffer filled by the test"
                                                                          : "; with every light faded out while the fix is off";
    // The forced cases put the effect into every scene: no change there means the option doesn't reach the picture.
    else if (id == Id::FilmGrain || id == Id::Sharpen || id == Id::AmbientOcclusion || id == Id::Smaa || id == Id::Brightness ||
             id == Id::Contrast || id == Id::Saturation || Forced(id)) {
        status = "FAIL";
        text += id == Id::DepthOfField ? "; no (or the wrong) change with everything in the blur range" : "; no visible change";
    }
    else if (id == Id::DrawDistance || id == Id::Anisotropy) status = "STATE-ONLY", text += "; no visible change from a still camera";
    else if (!st.inScene) status = "STATE-ONLY", text += "; effect not in this scene";
    else status = "WARN", text += "; effect active in the scene but no visible change";
    if (id == Id::Sharpen && st.ok) {
        // Sharpening belongs before the HUD: the HUD corner's detail must stay where it was.
        float hud = HudHfChange(g_base, g_value), hudRest = HudHfChange(g_base, rest);
        char h[160];
        std::snprintf(h, sizeof h, "; HUD corner detail %+.1f%% (restored %+.1f%%)", hud * 100, hudRest * 100);
        text += h;
        // Only where the portrait is where we look: default health layout, 16:9.
        bool layout = config::GetFloat(L"HUDLayout", L"HealthX", 0) == 0 && config::GetFloat(L"HUDLayout", L"HealthY", 0) == 0 &&
                      config::GetFloat(L"HUDLayout", L"HealthScale", 100) == 100 &&
                      hudpresets::CornerIndex(config::GetString(L"HUDLayout", L"HealthSide").c_str()) <= hudpresets::kTopLeft &&
                      g_value.thumb.w * 9 == g_value.thumb.h * 16;
        bool hudChecked = layout && g_hudPresent;
        if (!layout) text += " (not judged: HUD layout or aspect ratio not the default)";
        else if (!g_hudPresent) text += " (not judged: the health portrait isn't on screen, the 3D scene shows there)";
        bool hudSharpened = hudChecked && std::fabs(hud) > std::max(0.10f, std::fabs(hudRest) * 3);
        if (!fixes::postfx::GetTestState().sharpenBeforeHud || hudSharpened) {
            text += "; the HUD is sharpened too (sharpening ran at Present, see the PostFX lines in DS2Fix.log)";
            if (!std::strcmp(status, "PASS")) status = "FAIL";
        }
    }
    if (id == Id::Smaa || id == Id::Brightness || id == Id::Contrast || id == Id::Saturation) {
        // These work on the 3D picture before the HUD. The health portrait patch is only a note here: it is at a fixed
        // place (the default layout) and the game fades the health HUD out, so it often shows the scene. The verdict
        // is "Picture adjust before the HUD" (cost phase: HUD shown / hidden frames, gfxmetrics::HudKept).
        Diff hv = Compare(g_base.hud, g_value.hud), hr = Compare(g_base.hud, rest.hud);
        char h[200];
        std::snprintf(h, sizeof h, "; portrait patch diff %.2f (restored %.2f)%s", hv.meanAbs, hr.meanAbs,
                      HudShownIn(g_base) ? "" : " (the portrait may not be there)");
        text += h;
    }
    if (id == Id::Anisotropy && !std::strcmp(status, "STATE-ONLY")) text += " (no surface at a shallow angle in the crop?)";
    if (id == Id::AmbientOcclusion && c.value > c.original) {
        // Occlusion darkens creases, not the frame, and never light sources: the brightest 2 % of the baseline (flames,
        // lamps, glow) must keep their brightness, the frame's mean brightness must drop visibly but not much, and the
        // darkening must be concentrated where geometry meets. (Blocks changed: the general rule above.)
        float bright = BrightLoss(g_base.thumb, g_value.thumb, 2.0f);
        float lb = Measure(g_base.thumb).luma, lv = Measure(g_value.thumb).luma;
        float drop = lb > 0 ? 1.0f - lv / lb : 0.0f;
        float crease = CreaseConcentration(g_base.thumb, g_value.thumb);
        char t[300];
        std::snprintf(t, sizeof t,
                      "; brightest 2%% of pixels %.1f%% darker (max %.0f%%), mean brightness %.1f -> %.1f (%.1f%% darker, %.0f-%.0f%%), "
                      "darkening in dark detailed areas x%.2f of even (min x%.2f)",
                      bright * 100, kAoBrightLossMax * 100, lb, lv, drop * 100, kAoMeanDropMin * 100, kAoMeanDropMax * 100, crease, kAoCreaseMin);
        text += t;
        if (!std::strcmp(status, "PASS")) {  // changed and back: now whether the change is the right kind
            if (bright > kAoBrightLossMax) status = "FAIL", text += "; light sources are darkened";
            if (drop > kAoMeanDropMax) status = "FAIL", text += "; the whole frame is dimmed";
            if (drop < kAoMeanDropMin) status = "FAIL", text += "; too faint to see";
            if (drop >= kAoMeanDropMin && crease < kAoCreaseMin) status = "FAIL", text += "; the darkening is not in creases";
        }
        if (!CheckAoFov(c.fov, g_s1, g_value.thumb, text)) status = "FAIL";
    }
    Report(status, c.name, text);
    return true;
}

void EvaluateFps(const Case& c) {
    FrameStats f = Frames(g_intervals);
    StateResult st = CheckState(Id::MaxFps, c.value, g_s0, g_s1);
    bool back = StateAtOriginal(Id::MaxFps, c.original);
    char b[256];
    std::snprintf(b, sizeof b, "frames: %d, mean %.1f fps (%.2f ms), min %.2f ms, max %.2f ms, 99th %.2f ms (baseline %.1f fps); state: %s%s",
                  f.frames, f.meanFps, f.meanMs, f.minMs, f.maxMs, f.p99Ms, g_baseFps.meanFps, st.text.c_str(),
                  back ? "" : "; cap NOT back at the player's value");
    if (!st.ok || !back || f.frames < 10) {
        Report("FAIL", c.name, b);
    } else if (c.value > 0) {
        if (HoldsCap(f.meanFps, c.value)) Report("PASS", c.name, b);
        else if (f.meanFps < c.value * 0.95 && g_baseFps.meanFps < c.value * 0.95)
            Report("STATE-ONLY", c.name, std::string(b) + "; the game runs below this cap anyway");
        else Report("FAIL", c.name, std::string(b) + "; mean fps not within 5% of the cap");
    } else {
        // Uncapped: the frame rate must be free to go above the caps tested before.
        if (f.meanFps > 50) Report("PASS", c.name, std::string(b) + "; runs above the tested caps");
        else Report("STATE-ONLY", c.name, std::string(b) + "; the game can't run much faster here (GPU or vsync)");
    }
}

// ---- camera turn

bool RunsAt(const TurnVariant& v, const Pose& p) { return p.level || !v.levelOnly; }

// All captures of one angle are in: base (g_turnBase), one per variant switched here (g_turnCaps), and `rest`.
void EvaluatePose(const Capture& rest, const Capture& prevBase) {
    const Pose& p = g_poses[g_pose];
    if (p.level && prevBase.ok() && g_turnBase.ok() && g_pose > 0 && g_poses[g_pose - 1].level) {
        g_turnMoved += Compare(prevBase.thumb, g_turnBase.thumb).meanAbs;
        ++g_turnMovedN;
    }
    size_t k = 0;
    for (auto& v : g_turn) {
        if (!RunsAt(v, p)) continue;
        if (k >= g_turnCaps.size()) break;
        const Capture& cap = g_turnCaps[k];
        const Snap& s0 = g_turnSnaps[k].first;
        const Snap& s1 = g_turnSnaps[k].second;
        ++k;
        StateResult st = CheckState(v.t->id, v.value, s0, s1, true);
        if (v.stateOk) v.stateText = st.text;
        if (!st.ok) v.stateOk = false;
        if (st.inScene) ++v.inScene;
        if (!cap.ok() || !rest.ok() || !g_turnBase.ok()) {
            v.stateOk = false;
            v.stateText = "capture failed: " + (cap.ok() ? rest.error : cap.error);
            continue;
        }
        if (v.t->id == Id::Fov) {
            // The wide frame's middle against the game-FOV frame; both directions, the reverse is the noise.
            Image wide = CenterZoom(g_turnBase.thumb, v.original);
            float d = DarkBlocksPct(cap.thumb, wide, kSceneX0, kSceneY0, kSceneX1, kSceneY1);
            float rev = DarkBlocksPct(wide, cap.thumb, kSceneX0, kSceneY0, kSceneX1, kSceneY1);
            v.dark.push_back(d);
            v.darkRev.push_back(rev);
            if (d > v.worstDark) {
                v.worstDark = d;
                v.worstPose = p;
                v.worstWide = std::move(wide);
                v.worstGame = cap.thumb;
            }
            continue;
        }
        float blocks = BlockChangePct(g_turnBase.thumb, cap.thumb, rest.thumb);
        if (p.level) {
            v.blocks.push_back(blocks);
            v.darkening.push_back(Darkening(g_turnBase.thumb, cap.thumb, rest.thumb));
        }
        if (blocks > v.best || v.bestBase.thumb.empty()) {
            v.best = blocks;
            v.bestPose = p;
            v.bestBase = g_turnBase;
            v.bestValue = cap;
            v.bestRest = rest;
        }
    }
}

std::string Series(const std::vector<float>& s) {
    std::string o;
    char b[16];
    for (float v : s) {
        std::snprintf(b, sizeof b, "%s%.1f", o.empty() ? "" : " ", v);
        o += b;
    }
    return o;
}

// FOV shadow check (see kTurnTargets).
void ReportFovShadows(const TurnVariant& v, bool turned) {
    float worstRev = v.darkRev.empty() ? 0 : *std::max_element(v.darkRev.begin(), v.darkRev.end());
    float need = std::max(kDarkFailPct, worstRev * 2 + 1.0f);
    char b[400];
    std::snprintf(b, sizeof b,
                  "shadows at FOV x%s vs the game's FOV at the same orbit angle: the wide frame has up to %.1f%% more near-black "
                  "scene blocks (yaw %.0f%s; fail above %.1f%%), the game-FOV frame up to %.1f%% more; per angle: ",
                  Fmt(v.original).c_str(), std::max(0.0f, v.worstDark), v.worstPose.yaw, v.worstPose.pitch < 0 ? " down" : "", need,
                  worstRev);
    std::string text = b + Series(v.dark) + "; state: " + v.stateText;
    bool bad = v.worstDark > need;
    if (bad || v.worstDark >= 1.0f) {
        std::string tag = "_" + OrbitTag({v.worstPose.yaw, v.worstPose.pitch});
        SaveBmp(v.worstWide, v.file + tag + "_wide");
        SaveBmp(v.worstGame, v.file + tag + "_game_fov");
    }
    const char* status = "PASS";
    if (!v.stateOk) status = "FAIL";
    else if (!turned) status = "FAIL", text += "; the camera did not orbit, nothing judged";
    else if (bad) status = "FAIL", text += "; the sun shadows black out parts of the widened view (cascades fitted to the game's FOV?)";
    Report(status, "Shadows at FOV x" + Fmt(v.original) + " (camera orbit)", text);
}

void ReportTurn() {
    if (g_turn.empty()) return;
    const TurnVariant& control = g_turn[0];
    Pops controlPops = CountPops(control.darkening, 1e9f);
    float need = std::max(BlockNeed(), control.best * 1.5f + 0.4f);
    float moved = g_turnMovedN ? g_turnMoved / g_turnMovedN : 0;
    char b[512];
    std::snprintf(b, sizeof b,
                  "camera turn: %zu angles (%.0f deg steps level, %.0f deg tilted up %.0f deg), picture diff between neighbouring "
                  "angles %.1f (still noise %.2f), view turn %s",
                  g_poses.size(), kTurnStep, kTurnSkyStep, kTurnSkyPitch, moved, g_noise, g_viewTurned ? "applied" : "NOT applied");
    Note(b);
    bool turned = g_viewTurned && moved > std::max(4.0f, g_noise * 3);
    // The view turned, but the still picture moves about as much (fire, enemies): too animated to judge here.
    bool noisy = g_viewTurned && !turned && moved > 4.0f;
    char noisyText[160];
    std::snprintf(noisyText, sizeof noisyText, "; the place moves too much to judge a turn (still noise %.1f against %.1f between angles)", g_noise, moved);
    std::snprintf(b, sizeof b, "most blocks changed at one angle %.1f%% (yaw %.0f, pitch %.0f), darkening jumps up to %.2f; per level angle: ",
                  control.best, control.bestPose.yaw, control.bestPose.pitch, controlPops.maxJump);
    Report(control.stateOk && turned ? "PASS" : "WARN", control.name,
           std::string(b) + Series(control.blocks) + "; state: " + control.stateText + (turned ? "" : "; the view did not turn"));
    // Light pops: a jump in the darkening clearly above what the control shows between neighbouring angles.
    float jump = std::max(0.25f, controlPops.maxJump * 2 + 0.1f);

    for (size_t i = 1; i < g_turn.size(); ++i) {
        const TurnVariant& v = g_turn[i];
        Id id = v.t->id;
        if (id == Id::Fov) {
            ReportFovShadows(v, turned);
            continue;
        }
        std::snprintf(b, sizeof b, "image: most blocks changed at one angle %.1f%% (need %.2f%%) at yaw %.0f, pitch %.0f; per level angle: ",
                      v.best, need, v.bestPose.yaw, v.bestPose.pitch);
        std::string text = b + Series(v.blocks);
        if (id == Id::StableLights && v.value < v.original) {
            Pops pops = CountPops(v.darkening, jump);
            float most = v.darkening.empty() ? 0 : *std::max_element(v.darkening.begin(), v.darkening.end());
            std::snprintf(b, sizeof b,
                          "; without the fix the frame is darker by up to %.2f (mean luma per block), %d sudden jump(s) between "
                          "neighbouring angles (up to %.2f, threshold %.2f from the control's %.2f); darkening per level angle: ",
                          most, pops.count, pops.maxJump, jump, controlPops.maxJump);
            text += b + Series(v.darkening);
        }
        std::snprintf(b, sizeof b, "; game had the effect at %u of %zu angles", v.inScene,
                      v.levelOnly ? static_cast<size_t>(std::count_if(g_poses.begin(), g_poses.end(), [](const Pose& p) { return p.level; }))
                                  : g_poses.size());
        text += b;
        text += "; state: " + v.stateText;
        bool visible = v.best >= need;
        if (visible) {
            char yaw[48];
            std::snprintf(yaw, sizeof yaw, "_yaw%03.0f_pitch%02.0f", v.bestPose.yaw, v.bestPose.pitch);
            SaveBmp(v.bestBase.thumb, v.file + yaw + "_a_base");
            SaveBmp(v.bestValue.thumb, v.file + yaw);
            SaveBmp(v.bestRest.thumb, v.file + yaw + "_c_restored");
        }
        // Natural effects as the game draws this place (the forced still cases are the option's own check): counted,
        // so a place where the effect is in view must show it.
        if (id == Id::HeatHaze || id == Id::StableLights || id == Id::DepthOfField || id == Id::DrawDistance) {
            const char* status;
            if (!v.stateOk) status = "FAIL";
            else if (!turned) status = noisy ? "WARN" : "FAIL", text += noisy ? noisyText : "; the view did not turn, nothing judged";
            else if (visible) status = "PASS", text += "; visible as the game draws this place";
            else if (id == Id::DrawDistance) status = "STATE-ONLY", text += "; nothing at the fade / cull edge in view here";
            else if (v.inScene == 0)
                status = "STATE-ONLY", text += id == Id::HeatHaze       ? "; no heat haze objects drawn here"
                                             : id == Id::DepthOfField   ? "; the game has no depth of field here"
                                                                        : "; the game faded no light at any angle";
            else if (id == Id::StableLights && fixes::lightfade::GetTestState().lowest > 0.8f)
                status = "STATE-ONLY", text += "; the game's fades here are too slight to see (no light below x0.8)";
            else status = "WARN", text += "; the game had the effect here but the picture didn't change";
            Report(status, v.name, text);
            continue;
        }
        const char* status;
        if (!v.stateOk) status = "FAIL";
        else if (!turned) status = noisy ? "WARN" : "FAIL", text += noisy ? noisyText : "; the view did not turn, nothing judged";
        else if (visible) status = "PASS";
        else if (id == Id::StableLights && v.inScene == 0) status = "STATE-ONLY", text += "; the game faded no light at any angle";
        else if (id == Id::StableLights && fixes::lightfade::GetTestState().lowest > 0.8f)
            status = "STATE-ONLY", text += "; the game's fades here are too slight to see (no light below x0.8)";
        else if (id == Id::StableLights) status = "WARN", text += "; the game faded lights but the picture didn't change";
        else status = "WARN", text += "; no light shafts at any angle (sun never in view?)";
        Report(status, v.name, text);
    }
}

// ---- graphics presets (see the top of the file)

int g_presetLevel = 0;
Capture g_presetBase, g_presetOriginal, g_presetUltraPlus;
Snap g_presetS0;

// Every member of `level` applied as the preset applies it (through each member's own apply), overrides only.
bool ApplyPresetLevel(int level) {
    bool ok = true;
    for (auto& m : presets::kMembers) ok &= ApplyText(Find(m.section, m.key), m.values[level]);
    return ok;
}

float MemberNum(int level, const wchar_t* section, const wchar_t* key) {
    for (auto& m : presets::kMembers)
        if (!_wcsicmp(m.section, section) && !_wcsicmp(m.key, key)) return static_cast<float>(std::wcstod(m.values[level], nullptr));
    return NAN;
}
std::wstring MemberText(int level, const wchar_t* section, const wchar_t* key) {
    for (auto& m : presets::kMembers)
        if (!_wcsicmp(m.section, section) && !_wcsicmp(m.key, key)) return m.values[level];
    return L"";
}

// The modules' state while preset `level` is applied (window s0 -> s1): every member at the preset's value.
void CheckPreset(int level, const Snap& s0, const Snap& s1) {
    const auto& p = s1.pfx;
    std::string bad, text;
    char b[200];
    auto check = [&](bool ok, const std::string& what) {
        text += (text.empty() ? "" : ", ") + what + (ok ? "" : " (WRONG)");
        if (!ok) bad += (bad.empty() ? "" : ", ") + what;
    };
    float dd = MemberNum(level, L"Graphics", L"DrawDistance");
    std::snprintf(b, sizeof b, "draw distance x%.2f", s1.dd.scale);
    check(Near(s1.dd.scale, dd), b);
    bool stable = MemberNum(level, L"Lighting", L"StableLights") != 0;
    check(s1.lf.enabled == stable, std::string("stable lights ") + (s1.lf.enabled ? "on" : "off"));
    std::snprintf(b, sizeof b, "sharpen %.0f%%", p.sharpen * 100);
    check(Near(p.sharpen, MemberNum(level, L"PostFX", L"Sharpen") / 100), b);
    check(p.godRays == (MemberNum(level, L"PostFX", L"GodRays") != 0), std::string("god rays ") + (p.godRays ? "on" : "off"));
    check(p.heatHaze == (MemberNum(level, L"PostFX", L"HeatHaze") != 0), std::string("heat haze ") + (p.heatHaze ? "on" : "off"));
    float ao = MemberNum(level, L"PostFX", L"AmbientOcclusion") / 100;
    uint32_t aoRuns = p.aoRuns - s0.pfx.aoRuns;
    std::snprintf(b, sizeof b, "DS2Fix ambient occlusion %.0f%% (ran %u x)", p.ao * 100, aoRuns);
    check(Near(p.ao, ao) && (ao > 0 ? aoRuns > 0 || !p.depthFound : aoRuns == 0), b);
    if (ao > 0 && !p.depthFound) text += " (no depth buffer: see the AmbientOcclusion case)";
    std::wstring ssao = MemberText(level, L"Graphics", L"GameSSAO");
    int mode = !_wcsicmp(ssao.c_str(), L"On") ? 1 : !_wcsicmp(ssao.c_str(), L"Off") ? 2 : 0;
    uint32_t hits = p.ssaoHits - s0.pfx.ssaoHits, gameOn = p.ssaoGameOn - s0.pfx.ssaoGameOn, on = p.ssaoOn - s0.pfx.ssaoOn;
    bool want = mode == 1 ? true : mode == 2 ? false : gameOn > 0;
    std::snprintf(b, sizeof b, "game SSAO %s (ran in %u of %u scene passes, the game's switch %s)", settings::Narrow(ssao).c_str(), on, hits,
                  gameOn ? "on" : "off");
    check(p.gameSsao == mode && hits > 0 && (on > 0) == want, b);
    // Restart-only: what the shadow module will use at the next start.
    const settings::Setting* res = Find(L"Shadows", L"Resolution");
    std::wstring resText = res ? settings::Read(*res).text : L"";
    check(presets::SameValue(resText, MemberText(level, L"Shadows", L"Resolution")),
          "shadow resolution " + settings::Narrow(resText) + " (restart-only)");
    const settings::Setting* preset = Find(L"Graphics", L"Preset");
    std::wstring shown = preset ? settings::Read(*preset).text : L"";
    check(shown == presets::kNames[level], "menu shows " + settings::Narrow(shown));
    Report(bad.empty() ? "STATE-ONLY" : "FAIL", "Preset " + settings::Narrow(presets::kNames[level]),
           (bad.empty() ? "every value applied: " : "not applied: " + bad + "; ") + text);
}

// One changed member after a preset: the menu must show Custom; and the two ends of the scale must look different
// (Original, Ultra+, then Original again: what changed both ways is the presets, not the scene's own animation).
void CheckPresetCustomAndPicture(const Capture& originalAgain) {
    const Capture& rest = originalAgain;
    ApplyPresetLevel(presets::kMedium);
    ApplyText(Find(L"PostFX", L"Sharpen"), L"13");
    const settings::Setting* preset = Find(L"Graphics", L"Preset");
    std::wstring shown = preset ? settings::Read(*preset).text : L"";
    Report(shown == L"Custom" ? "STATE-ONLY" : "FAIL", "Preset Custom",
           "Medium with Sharpen = 13: the menu shows " + settings::Narrow(shown) + " (expected Custom)");
    RestoreAll();
    if (!g_presetOriginal.ok() || !g_presetUltraPlus.ok() || !rest.ok()) {
        Report("WARN", "Presets (picture)", "a capture failed, Original and Ultra+ not compared");
        return;
    }
    float blocks = BlockChangePct(g_presetOriginal.thumb, g_presetUltraPlus.thumb, rest.thumb);
    Diff d = Compare(g_presetOriginal.thumb, g_presetUltraPlus.thumb);
    char b[240];
    std::snprintf(b, sizeof b, "Ultra+ against Original: %.1f%% of blocks changed (need %.2f%%), whole frame diff %.2f, luma %.1f -> %.1f",
                  blocks, BlockNeed(), d.meanAbs, Measure(g_presetOriginal.thumb).luma, Measure(g_presetUltraPlus.thumb).luma);
    SaveBmp(g_presetOriginal.thumb, "preset_Original");
    SaveBmp(g_presetUltraPlus.thumb, "preset_UltraPlus");
    Report(blocks >= BlockNeed() ? "PASS" : "WARN", "Presets (picture)",
           std::string(b) + (blocks >= BlockNeed() ? "" : "; the presets look the same here"));
}

// Restart-only and always-on parts: checked from their state once.
void StateChecks(IDirect3DDevice9* dev) {
    char b[320];
    {
        auto s = fixes::shadows::GetTestState();
        int expected = s.configured;
        if (expected > 0)
            while (expected > 256 && expected * 2 > s.maxTexture) expected /= 2;
        else
            expected = s.gameSize;
        bool ok = s.hooked && s.timesComputed > 0 && s.usedSize == expected;
        std::snprintf(b, sizeof b,
                      "setting %s; renderer set up shadow maps %d x, game picked %d, using %d (sun atlas %d, point lights %d), "
                      "max texture %d. Restart-only: tools/gfxtest.ps1 -ShadowSweep checks the other sizes",
                      s.configured ? std::to_string(s.configured).c_str() : "Game", s.timesComputed, s.gameSize, s.usedSize,
                      s.usedSize * 2, s.usedSize / 2, s.maxTexture);
        Report(ok ? "STATE-ONLY" : "FAIL", "Shadows.Resolution", b);
    }
    if (g_shadowsOnly || g_bisect) return;
    {
        D3DDEVICE_CREATION_PARAMETERS cp{};
        if (SUCCEEDED(dev->GetCreationParameters(&cp))) {
            std::snprintf(b, sizeof b, "D3D9 device behaviour flags %#lx (%s), Present on thread %lu", cp.BehaviorFlags,
                          cp.BehaviorFlags & D3DCREATE_MULTITHREADED ? "multithreaded" : "not multithreaded", GetCurrentThreadId());
            Note(b);
        }
    }
    {
        bool want = config::GetBool(L"Borderless", L"Enabled", true);
        HWND w = fixes::borderless::Window();
        bool windowed = false, swapOk = false;
        IDirect3DSwapChain9* sc = nullptr;
        if (SUCCEEDED(dev->GetSwapChain(0, &sc)) && sc) {
            D3DPRESENT_PARAMETERS pp{};
            if (SUCCEEDED(sc->GetPresentParameters(&pp))) {
                swapOk = true;
                windowed = pp.Windowed != FALSE;
            }
            sc->Release();
        }
        bool ok;
        if (want) {
            RECT wr{}, mr{};
            LONG style = w ? GetWindowLongW(w, GWL_STYLE) : 0;
            if (w) GetWindowRect(w, &wr);
            MONITORINFO mi{sizeof mi};
            if (w && GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), &mi)) mr = mi.rcMonitor;
            bool covers = EqualRect(&wr, &mr) != FALSE;
            bool frameless = !(style & (WS_CAPTION | WS_THICKFRAME));
            ok = w && swapOk && windowed && covers && frameless;
            std::snprintf(b, sizeof b, "on: window %s, %s, %ldx%ld %s the monitor (%ldx%ld), D3D9 device %s. Restart-only, not toggled",
                          w ? "found" : "MISSING", frameless ? "no frame" : "HAS A FRAME", wr.right - wr.left, wr.bottom - wr.top,
                          covers ? "covering" : "NOT covering", mr.right - mr.left, mr.bottom - mr.top,
                          windowed ? "windowed" : "EXCLUSIVE FULLSCREEN");
        } else {
            ok = w == nullptr;
            std::snprintf(b, sizeof b, "off: no borderless window (%s), D3D9 device %s. Restart-only, not toggled", w ? "but one exists" : "ok",
                          windowed ? "windowed" : "fullscreen");
        }
        Report(ok ? "STATE-ONLY" : "FAIL", "Borderless.Enabled", b);
    }
    {
        auto t = fixes::gametiming::GetTestState();
        // Timer resolution: Sleep(1) takes ~1-2 ms at 1 ms resolution, ~15.6 ms at the Windows default.
        double t0 = timing::Seconds();
        for (int i = 0; i < 10; ++i) Sleep(1);
        double sleepMs = (timing::Seconds() - t0) * 100.0;
        bool ok = t.hooked && t.slices > 0 && sleepMs < 3.0;
        std::snprintf(b, sizeof b,
                      "always on: streaming slice hooked %s, %u slices so far (%u shortened), frame work %.2f ms; Sleep(1) = %.2f ms "
                      "(timer resolution %s)",
                      t.hooked ? "yes" : "NO", t.slices, t.shortened, t.workMs, sleepMs, sleepMs < 3.0 ? "1 ms" : "NOT 1 ms");
        Report(ok ? "STATE-ONLY" : "FAIL", "GameTiming (high fps)", b);
    }
    {
        // The new picture options at their defaults draw nothing and change no sampler state (so the frame is the
        // game's own), as far as the player's settings are at the defaults.
        auto p = fixes::postfx::GetTestState();
        auto a = d3d9hook::GetAnisoState();
        std::string text;
        bool ok = true, any = false;
        auto add = [&](bool atDefault, bool fine, const std::string& what) {
            if (!atDefault) return;
            any = true;
            ok &= fine;
            text += (text.empty() ? "" : "; ") + what + (fine ? "" : " (NOT idle)");
        };
        add(p.anisotropy == 0, a.forced == 0, "Anisotropy Game: " + std::to_string(a.forced) + " sampler states changed");
        add(!p.smaa, p.smaaRuns == 0, "Antialiasing Off: SMAA drawn " + std::to_string(p.smaaRuns) + " x");
        add(AdjustDefaults(p), p.gradeRuns == 0, "brightness / contrast / saturation 1.0: pass drawn " + std::to_string(p.gradeRuns) + " x");
        // The counters run from the start of the launch: only the first place has seen no case yet.
        if (any && g_placeIdx == 0) Report(ok ? "PASS" : "FAIL", "Picture options at defaults", text + " since the start");
    }
}

void WriteReport() {
    std::string text = "DS2Fix graphics self-test\n";
    char b[256];
    std::snprintf(b, sizeof b, "Result: %s - %d PASS, %d STATE-ONLY, %d WARN, %d FAIL\n", g_fail ? "FAIL" : "PASS", g_pass, g_stateOnly,
                  g_warn, g_fail);
    text += b;
    text +=
        "PASS = the picture (or frame rate) changed as expected and came back; STATE-ONLY = only the module state could be\n"
        "checked (effect not visible from a still camera, not in this scene, or restart-only); WARN = state fine and the effect\n"
        "is in the scene, but no visible change. \"(camera turn)\" = judged while the view turns all the way round where the\n"
        "camera stands. Captures: DS2Fix_gfxtest_captures\\*.bmp (00_baseline = before any change; with places one\n"
        "folder per place).\n\n";
    for (auto& l : g_report) text += l + "\n";
    std::ofstream(g_dir + L"DS2Fix_gfxtest.txt", std::ios::binary) << text;
    std::string tsv = "place\tstatus\tcheck\n";
    for (auto& l : g_results) tsv += l + "\n";
    std::ofstream(g_dir + L"DS2Fix_gfxtest_results.tsv", std::ios::binary) << tsv;
}

// ---- frame times per place (from the arrival: the first visit compiles shaders and streams)

constexpr double kFirstVisitSec = 15.0;  // after the arrival: the "first visit" window
constexpr double kSpikeMs = 100.0;       // frames this long are listed with what ran
constexpr double kHitchFailMs = 250.0;   // after the first visit window: WARN above this
struct FrameLog {
    int frames = 0, firstOver50 = 0, restOver50 = 0, restOver100 = 0;
    double firstMax = 0, restMax = 0;
    std::vector<std::string> spikes;  // the longest, with time and what ran
};
FrameLog g_frameLog;
std::string g_frameWhat;  // the current case / variant, for spike labels

void LogFrame(double dt, double now) {
    if (dt <= 0 || g_arriveAt <= 0 || !fixes::gamestate::InGameplay()) return;
    double ms = dt * 1000.0, t = now - g_arriveAt;
    auto& f = g_frameLog;
    ++f.frames;
    if (t < kFirstVisitSec) {
        f.firstMax = std::max(f.firstMax, ms);
        if (ms > 50) ++f.firstOver50;
    } else {
        f.restMax = std::max(f.restMax, ms);
        if (ms > 50) ++f.restOver50;
        if (ms > 100) ++f.restOver100;
    }
    if (ms >= kSpikeMs && f.spikes.size() < 12) {
        char b[200];
        bool named = (g_phase == Phase::Cases || g_phase == Phase::DeathShadow) && !g_frameWhat.empty();
        std::snprintf(b, sizeof b, "%.0f ms at +%.1f s (%s%s%s)", ms, t, PhaseName(g_phase), named ? ": " : "",
                      named ? g_frameWhat.c_str() : "");
        f.spikes.push_back(b);
        logger::Info("GfxTest: long frame {}", b);
    }
}

void ReportFrames() {
    auto& f = g_frameLog;
    char b[400];
    std::snprintf(b, sizeof b,
                  "%d frames in gameplay since the arrival; first %.0f s (first visit): longest %.0f ms, %d over 50 ms; after: "
                  "longest %.0f ms, %d over 50 ms, %d over 100 ms",
                  f.frames, kFirstVisitSec, f.firstMax, f.firstOver50, f.restMax, f.restOver50, f.restOver100);
    std::string text = b;
    if (!f.spikes.empty()) {
        text += "; frames over 100 ms: ";
        for (size_t i = 0; i < f.spikes.size(); ++i) text += (i ? ", " : "") + f.spikes[i];
    }
    bool bad = f.restMax > kHitchFailMs;
    if (bad) text += "; a hitch over 250 ms after the first visit window";
    Report(f.frames < 60 ? "WARN" : bad ? "WARN" : "PASS", "Frame times", text);
}

void ResetRun();
void WriteReport();

// After a place (or the run without places): the next place, or the end of the test.
void NextPlaceOrDone() {
    if (!g_places.empty() && g_placeIdx + 1 < g_places.size()) {
        WriteReport();  // so far (the game may die at the next place)
        ResetRun();
        ++g_placeIdx;
        g_placeReady = false;
        g_travelSub = 0;
        g_gameplay.Reset();
        g_phase = Phase::WaitGameplay;
        return;
    }
    WriteReport();
    logger::Info("GfxTest: done - {} - {} PASS, {} STATE-ONLY, {} WARN, {} FAIL{} -> DS2Fix_gfxtest.txt", g_fail ? "FAIL" : "PASS",
                 g_pass, g_stateOnly, g_warn, g_fail,
                 g_places.empty() ? "" : (" over " + std::to_string(g_places.size()) + " place(s)").c_str());
    g_phase = Phase::Done;
}

void Finish() {
    ClearTestOverrides();
    bool restored = RestoreAll();
    bool allBack = true;
    for (auto& t : kTargets)
        if (Find(t.section, t.key)) allBack &= StateAtOriginal(t.id, Original(t));
    for (auto& t : kTurnTargets)
        if (Find(t.section, t.key)) allBack &= StateAtOriginal(t.id, Original(t));
    FILETIME ft{};
    ULONGLONG size = 0;
    bool stamp = IniStamp(ft, size);
    bool iniSame = stamp && CompareFileTime(&ft, &g_iniTime) == 0 && size == g_iniSize;
    Report(restored && allBack && iniSame ? "PASS" : "FAIL", "Restore",
           std::string(allBack ? "every module back at the DS2Fix.ini values" : "a module is NOT back at its DS2Fix.ini value") +
               (restored ? "" : ", exception in a reload") + (iniSame ? ", DS2Fix.ini untouched" : ", DS2Fix.ini CHANGED during the test"));
    if (!g_abort.empty()) Report("FAIL", "Run", "aborted: " + g_abort);
    ReportFrames();
    if (!g_places.empty())
        logger::Info("GfxTest: place {}/{} {}: done in {:.0f} s", g_placeIdx + 1, g_places.size(), PlaceName(),
                     timing::Seconds() - g_runStart);
    NextPlaceOrDone();
}

std::wstring Widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }

void Start() {
    g_runStart = timing::Seconds();
    DeleteFileW(g_flag.c_str());  // runs once, also if the game dies during the run
    CreateDirectoryW(g_outRoot.c_str(), nullptr);
    if (!g_places.empty()) {
        g_outDir = g_outRoot + Widen(PlaceName()) + L"\\";
        logger::Info("GfxTest: place {}/{} {}: start", g_placeIdx + 1, g_places.size(), PlaceName());
    }
    if (g_arriveAt <= 0) g_arriveAt = g_runStart;
    CreateDirectoryW(g_outDir.c_str(), nullptr);
    // A -ShadowSweep launch adds its capture next to the main run's instead of clearing them.
    WIN32_FIND_DATAW fd;
    HANDLE h = g_shadowsOnly ? INVALID_HANDLE_VALUE : FindFirstFileW((g_outDir + L"*.bmp").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do DeleteFileW((g_outDir + fd.cFileName).c_str());
        while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    IniStamp(g_iniTime, g_iniSize);
    if (!g_shadowsOnly && !g_bisect && !PlaceShadowOnly()) BuildCases();
    BuildOrbit();
    logger::Info("GfxTest: start, {} value(s) to test{}", g_cases.size(),
                 g_bisect ? " (shadow black-out bisect)" : g_shadowsOnly ? " (shadow map state only)" : "");
}

// Gameplay time: waits only count while the player is in gameplay. A menu, pause or cutscene mid-case interrupts it.
bool Interrupt() {
    if (fixes::gamestate::InGameplay()) return false;
    if (!g_interrupted) g_gameplay.Reset();
    g_interrupted = true;
    // A cutscene or menu must not get a turned view or a forced effect.
    ClearTestOverrides();
    g_forcedOn = false;
    return true;
}

bool Wait(double dt) {
    if (Interrupt()) return false;
    g_waitLeft -= dt;
    return g_waitLeft <= 0;
}

// Camera turn: waits count frames (the turn and the switches show a fixed number of frames later).
bool WaitFrames() {
    if (Interrupt()) return false;
    return --g_framesLeft <= 0;
}

// Camera turn: switch the next variant that runs at this angle, or go on to the restored frame.
void NextVariant() {
    const Pose& p = g_poses[g_pose];
    while (g_variant < g_turn.size() && !RunsAt(g_turn[g_variant], p)) ++g_variant;
    g_framesLeft = kTurnSwitchFrames;
    if (g_variant >= g_turn.size()) {
        g_sub = 3;
        return;
    }
    const TurnVariant& v = g_turn[g_variant];
    g_turnSnaps.push_back({TakeSnap(), {}});
    if (!Apply(*v.t, v.value)) {
        Report("FAIL", v.name, "exception while applying the value");
        g_abort = "exception in " + v.name;
        g_phase = Phase::Finish;
        return;
    }
    g_sub = 2;
}

bool g_presetsDone = false;

bool g_deathShadowDone = false;

// ---- cost window: what the new picture options cost, frame rate uncapped (MaxFps 0 for these few seconds only).
// Each setting off / on twice, alternating, so a drift of the scene's own cost doesn't land on one side; per window
// 1 s settling and 3 s of frame times, plus the GPU time of DS2Fix's SMAA / picture adjust passes (timestamp queries).
struct CostStep {
    const wchar_t* section;
    const wchar_t* key;
    const wchar_t* value;
    int group;  // 0 anisotropy, 1 SMAA, 2 picture adjust
    bool on;
};
const CostStep kCostSteps[] = {
    {L"Graphics", L"Anisotropy", L"Game", 0, false}, {L"Graphics", L"Anisotropy", L"16", 0, true},
    {L"Graphics", L"Anisotropy", L"Game", 0, false}, {L"Graphics", L"Anisotropy", L"16", 0, true},
    {L"PostFX", L"Antialiasing", L"Off", 1, false},  {L"PostFX", L"Antialiasing", L"SMAA", 1, true},
    {L"PostFX", L"Antialiasing", L"Off", 1, false},  {L"PostFX", L"Antialiasing", L"SMAA", 1, true},
    {L"PostFX", L"Saturation", L"1", 2, false},      {L"PostFX", L"Saturation", L"1.2", 2, true},
};
constexpr double kCostSettleSec = 1.0, kCostMeasureSec = 3.0;
struct CostResult {
    double ms = 0;
    int frames = 0;
    double gpuMs = 0;  // per frame the pass ran in
};
std::vector<CostResult> g_costRes;
Capture g_hudCaps[4];  // HUD check: brightness 1.0 / 0.5 x HUD shown / hidden
size_t g_costStep = 0;
int g_hudStep = 0;
double g_costGpu0 = 0;
uint64_t g_costGpuF0 = 0;
diag::perf::Gpu CostGpuKind(int group) { return group == 2 ? diag::perf::kGpuGrade : diag::perf::kGpuSmaa; }

void ReportCost() {
    static const char* kNames[] = {"anisotropic filtering 16x", "SMAA", "picture adjust (saturation 1.2)"};
    for (int g = 0; g < 3; ++g) {
        double off = 0, on = 0, gpu = 0;
        int nOff = 0, nOn = 0, nGpu = 0, frames = 0;
        for (size_t i = 0; i < g_costRes.size() && i < std::size(kCostSteps); ++i) {
            if (kCostSteps[i].group != g) continue;
            const CostResult& r = g_costRes[i];
            frames += r.frames;
            if (kCostSteps[i].on) {
                on += r.ms, ++nOn;
                if (r.gpuMs > 0) gpu += r.gpuMs, ++nGpu;
            } else {
                off += r.ms, ++nOff;
            }
        }
        if (!nOff || !nOn) continue;
        off /= nOff, on /= nOn;
        char b[300];
        std::snprintf(b, sizeof b, "uncapped: off %.2f ms (%.0f fps), on %.2f ms (%.0f fps): %+.2f ms per frame (%+.1f%%), %d frames%s",
                      off, off > 0 ? 1000 / off : 0, on, on > 0 ? 1000 / on : 0, on - off, off > 0 ? (on / off - 1) * 100 : 0, frames,
                      g == 0 ? "" : nGpu ? "" : "; GPU time: not measured (no timed frames)");
        std::string text = b;
        if (g > 0 && nGpu) {
            std::snprintf(b, sizeof b, "; GPU time of the pass %.3f ms", gpu / nGpu);
            text += b;
        }
        Report("INFO", std::string("Cost: ") + kNames[g], text);
    }
}

bool g_costDone = false;  // once per launch (the first place)
Phase AfterCases() {
    if (g_shadowsOnly || g_bisect) return Phase::Orbit;
    if (PlaceShadowOnly()) return g_deathShadowDone ? Phase::Finish : Phase::DeathShadow;
    if (!g_costDone) return Phase::Cost;
    if (!g_presetsDone) return Phase::Presets;
    if (!g_deathShadowDone) return Phase::DeathShadow;
    return !g_poses.empty() && g_turn.size() >= 2 ? Phase::Turn : Phase::Orbit;
}

// Main run: the FOV shadow check needs a widened FOV; a sweep launch always orbits.
bool OrbitWanted() { return g_shadowsOnly || g_bisect || std::fabs(Original(kFovCheck) - 1.0f) >= 0.05f; }

// % of the scene's blocks that are close to pitch black (mean luma below 8).
float BlackPct(const Image& img) {
    if (img.empty()) return 0;
    auto l = BlockLuma(img);
    int bw = img.w / 16, bh = img.h / 16, in = 0, black = 0;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            if (bx * 16 < kSceneX0 * img.w || (bx + 1) * 16 > kSceneX1 * img.w || by * 16 < kSceneY0 * img.h ||
                (by + 1) * 16 > kSceneY1 * img.h)
                continue;
            ++in;
            if (l[static_cast<size_t>(by) * bw + bx] < 8.0f) ++black;
        }
    return in ? 100.0f * black / in : 0;
}

bool LoadBmp(const std::string& name, Image& out) {
    std::ifstream f(g_outDir + std::wstring(name.begin(), name.end()) + L".bmp", std::ios::binary);
    if (!f) return false;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    return DecodeBmp(bytes, out);
}

void ReportShadowTurn() {
    float black = g_shadowBlack.empty() ? 0 : *std::max_element(g_shadowBlack.begin(), g_shadowBlack.end());
    char b[400];
    std::snprintf(b, sizeof b, "%zu angles; near-black blocks per angle (scene area, %% ): ", g_orbit.size());
    std::string blackText = b + Series(g_shadowBlack);
    if (g_shadowTag == "Game") {
        std::snprintf(b, sizeof b, "reference for the other resolutions saved; most near-black %.1f%%; ", black);
        Report("STATE-ONLY", "Shadows.Resolution Game (camera orbit)", b + blackText);
        return;
    }
    std::string name = "Shadows.Resolution " + g_shadowTag + " (camera orbit)";
    if (!g_shadowRefs) {
        Report("WARN", name, "no Game frames to compare with (the sweep launches Game first); " + blackText);
        return;
    }
    float rev = *std::max_element(g_shadowDarkRev.begin(), g_shadowDarkRev.end());
    float need = std::max(kDarkFailPct, rev * 2 + 1.0f);
    std::snprintf(b, sizeof b,
                  "vs Game at the same angle (%d angles): up to %.1f%% of the scene's blocks black only here (yaw %.0f%s; fail "
                  "above %.1f%%), the other way round up to %.1f%%; per angle: ",
                  g_shadowRefs, std::max(0.0f, g_shadowWorst), g_shadowWorstPose.yaw, g_shadowWorstPose.pitch < 0 ? " down" : "", need,
                  rev);
    std::string text = b + Series(g_shadowDark) + "; " + blackText;
    bool bad = g_shadowWorst > need;
    if (bad || g_shadowWorst >= 1.0f) {
        std::string tag = OrbitTag({g_shadowWorstPose.yaw, g_shadowWorstPose.pitch});
        SaveBmp(g_shadowWorstImg, "shadows_" + g_shadowTag + "_" + tag + "_worst");
        SaveBmp(g_shadowWorstRef, "shadows_Game_" + tag + "_ref_for_" + g_shadowTag);
    }
    if (bad) text += "; large areas go black with this resolution that are lit at the game's";
    Report(bad ? "FAIL" : "PASS", name, text);
}

bool SendMouse(long dx, long dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    return input::Send(in);
}

void OrbitFail(const std::string& why) {
    g_orbitFailed = true;
    if (g_orbitError.empty()) g_orbitError = why;
}

// One orbit angle's frames are in (g_orbitBase, and for the main run the game-FOV frame).
void OrbitShadowPose(const OrbitPose& p) {
    if (!g_orbitBase.ok()) return;
    if (g_shadowTag.empty()) {
        int size = fixes::shadows::GetTestState().configured;
        g_shadowTag = size ? std::to_string(size) : "Game";
    }
    std::string file = "shadows_" + g_shadowTag + "_" + OrbitTag(p);
    SaveBmp(g_orbitBase.thumb, file);
    g_shadowBlack.push_back(BlackPct(g_orbitBase.thumb));
    if (g_shadowTag == "Game") return;
    Image ref;
    if (!LoadBmp("shadows_Game_" + OrbitTag(p), ref) || ref.w != g_orbitBase.thumb.w || ref.h != g_orbitBase.thumb.h) return;
    ++g_shadowRefs;
    float d = DarkBlocksPct(ref, g_orbitBase.thumb, kSceneX0, kSceneY0, kSceneX1, kSceneY1);
    g_shadowDark.push_back(d);
    g_shadowDarkRev.push_back(DarkBlocksPct(g_orbitBase.thumb, ref, kSceneX0, kSceneY0, kSceneX1, kSceneY1));
    if (d > g_shadowWorst) {
        g_shadowWorst = d;
        g_shadowWorstPose = {p.yaw, p.pitch, p.pitch == 0};
        g_shadowWorstImg = g_orbitBase.thumb;
        g_shadowWorstRef = std::move(ref);
    }
}

// The game reframes its camera when the FOV changes (the frames don't line up block by block as they do for a turn in
// place), so the orbit compares how much of each frame is near-black: a cascade that misses the widened view leaves
// pitch-black areas, which the game-FOV frame of the same angle doesn't have.
void OrbitFovPose(const OrbitPose& p, const Capture& gameFov) {
    TurnVariant& v = g_orbitFov;
    if (!g_orbitBase.ok() || !gameFov.ok()) return;
    const Image& wide = g_orbitBase.thumb;
    float bw = BlackPct(wide), bg = BlackPct(gameFov.thumb);
    float d = std::max(0.0f, bw - bg), rev = std::max(0.0f, bg - bw);
    v.dark.push_back(d);
    v.darkRev.push_back(rev);
    if (d > v.worstDark) {
        v.worstDark = d;
        v.worstPose = {p.yaw, p.pitch, p.pitch == 0};
        v.worstWide = wide;
        v.worstGame = gameFov.thumb;
    }
}

// ---- sun direction along the orbit
//
// The sun shadows looked locked to the camera (Death's shadow pointing the same way on screen at every orbit angle).
// Measured directly: at every orbit angle the sun angles and the cascade light rows (shadows::GetSunState) are read;
// a sun fixed in the world keeps them constant, one that follows the camera turns them with the orbit.
struct SunSample {
    float camYaw;      // the game's camera yaw (degrees, world)
    uint32_t fits;     // cascade fits so far (the probe really runs every frame, not once at load)
    float azimuth[3];  // world azimuth of each light row (degrees; NAN if the row is near vertical)
    float a1, a2;      // the sun's two angles
};
std::vector<SunSample> g_sun;  // the current orbit pass

void SampleSun(float camYaw) {
    auto s = fixes::shadows::GetSunState();
    SunSample v{camYaw, s.fits, {NAN, NAN, NAN}, s.angle1, s.angle2};
    // The sun's cascades are fitted every frame it casts shadows: no new fit since the last angle (several frames)
    // means the game drew this view without sun shadows (the Weeping Crag "everything goes flat" report).
    if (!g_sun.empty() && s.fits == g_sun.back().fits)
        logger::Info("GfxTest: no sun cascade fit between camera yaw {:.0f} and {:.0f} (no sun shadows drawn there?)",
                     g_sun.back().camYaw, camYaw);
    for (int r = 0; r < 3; ++r) {
        float x = s.rows[r][0], y = s.rows[r][1];
        if (std::sqrt(x * x + y * y) > 0.2f) v.azimuth[r] = std::atan2(y, x) * 57.29578f;
    }
    g_sun.push_back(v);
}

// Largest wrapped spread of a list of angles (degrees).
float Spread(const std::vector<float>& a) {
    if (a.size() < 2) return 0;
    float ref = a[0], lo = 0, hi = 0;
    for (float v : a) {
        float d = WrapDeg(v - ref);
        lo = std::min(lo, d);
        hi = std::max(hi, d);
    }
    return hi - lo;
}

struct SunResult {
    float rowSpread = 0, angleSpread = 0;  // degrees over the pass
    float follow = 0;                      // how much of the camera's turn the light turned with (1 = locked to it)
    int samples = 0;
};

SunResult AnalyzeSun() {
    SunResult r;
    r.samples = static_cast<int>(g_sun.size());
    if (g_sun.size() < 2) return r;
    for (int row = 0; row < 3; ++row) {
        std::vector<float> az;
        for (auto& s : g_sun)
            if (!std::isnan(s.azimuth[row])) az.push_back(s.azimuth[row]);
        if (az.size() == g_sun.size()) r.rowSpread = std::max(r.rowSpread, Spread(az));
    }
    std::vector<float> a1, a2;
    for (auto& s : g_sun) a1.push_back(s.a1), a2.push_back(s.a2);
    // The angles may be radians or degrees: spread in their own unit, scaled to degrees if they look like radians.
    auto spreadAny = [](const std::vector<float>& v) {
        float lo = *std::min_element(v.begin(), v.end()), hi = *std::max_element(v.begin(), v.end());
        return hi - lo;
    };
    r.angleSpread = std::max(spreadAny(a1), spreadAny(a2));
    // Follow: mean of |change of the most horizontal row's azimuth| / |change of camera yaw| between samples.
    int best = -1;
    for (int row = 0; row < 3; ++row)
        if (!std::isnan(g_sun[0].azimuth[row]) && (best < 0)) best = row;
    if (best >= 0) {
        double num = 0, den = 0;
        for (size_t i = 1; i < g_sun.size(); ++i) {
            if (std::isnan(g_sun[i].azimuth[best]) || std::isnan(g_sun[i - 1].azimuth[best])) continue;
            num += std::fabs(WrapDeg(g_sun[i].azimuth[best] - g_sun[i - 1].azimuth[best]));
            den += std::fabs(WrapDeg(g_sun[i].camYaw - g_sun[i - 1].camYaw));
        }
        r.follow = den > 0 ? static_cast<float>(num / den) : 0;
    }
    return r;
}

std::string SunText(const SunResult& r) {
    char b[360];
    uint32_t fits = g_sun.size() > 1 ? g_sun.back().fits - g_sun.front().fits : 0;
    float a1 = g_sun.empty() ? 0 : g_sun.front().a1, a2 = g_sun.empty() ? 0 : g_sun.front().a2;
    std::snprintf(b, sizeof b,
                  "sun over %d angles: cascade light rows turned up to %.1f deg (%.2f of the camera's turn), sun angles (%.3f, %.3f) "
                  "changed up to %.3f; %u cascade fits during the orbit",
                  r.samples, r.rowSpread, r.follow, a1, a2, r.angleSpread, fits);
    return b;
}

std::string SunSeries() {
    std::string o;
    char b[64];
    for (auto& s : g_sun) {
        std::snprintf(b, sizeof b, "%s%.0f:%.0f", o.empty() ? "" : " ", s.camYaw, std::isnan(s.azimuth[0]) ? -999.0f : s.azimuth[0]);
        o += b;
    }
    return o;
}

constexpr float kSunLockedSpread = 10.0f;  // light rows turning more than this over an orbit: the sun follows the camera

// ---- sun cascades against the rendered view (every orbit)
//
// What shows as shadows coming and going on world-fixed terrain while the camera turns: each sun cascade is an
// orthographic shadow camera fitted to a slice of the view, and the parts of the slice outside its box are shaded
// wrongly (no shadow, or a black area cut by the box's straight edge). At every orbit angle the cascades as the game
// last fitted them (shadows::GetFitSnapshot: box, depth range, split distances) are checked against the view as it
// is rendered (camera matrix and the projection's FOV): the share of each slice's sample points outside its box
// (gfxmetrics::CoverSlice). The image checks above look for near-black blocks and miss a cascade that leaves
// terrain lit; this one doesn't depend on what the scene looks like.
constexpr float kCascadeMissFailPct = 0.5f;
struct CascadeStats {
    float worst = 0, worstDepth = 0, worstBehind = 0;
    OrbitPose worstPose{};
    float minNear = 1e30f, maxRadius = 0;
};
struct CascadeRun {
    CascadeStats st[4];
    int count = 0, angles = 0;
    float fovDeg = 0;
    std::vector<float> series;  // worst cascade per angle (% outside)
};
// fixed: as rendered (DS2Fix's shadow camera fix on). game: -Cascades launches also refit at every angle with the
// game's own shadow camera distance (shadows::SetTestGameEye), to show what the fix changes.
CascadeRun g_cascadeFixed, g_cascadeGame;
// -Cascades: the picture with the game's distance against the picture with the fix, per angle (RelitBlocksPct over the
// scene area): what the cascade miss does on screen. Split by whether the game's fit missed at that angle.
std::vector<float> g_cascadeRelit;
float g_relitMissMax = 0, g_relitCoveredMax = 0, g_relitMissPct = 0;
int g_relitMissAngles = 0, g_relitCoveredAngles = 0;
OrbitPose g_relitWorstPose{};
// The fix must not shade near ground darker: blocks round Death (bottom middle of the screen; the near cascades) that
// are much darker with the fix than with the game's distance, per angle, and the same over the whole scene.
constexpr float kNearX0 = 0.25f, kNearY0 = 0.50f, kNearX1 = 0.75f, kNearY1 = 0.95f;
constexpr float kNearDarkFailPct = 2.0f;
std::vector<float> g_fixDarkerNear;
float g_fixDarkerNearMax = 0, g_fixDarkerSceneMax = 0;
OrbitPose g_fixDarkerPose{};
uint32_t g_cascadeSerial = 0;

// -Cascades: sun shadow at every angle (the Weeping Crag / Z1_OS_06 reports: "looking in some directions the shadows
// vanish and everything goes flat"). Two more frames per angle: the near plane pulled back to the shadow camera
// (shadows::SetTestPullNear: casters on the sun side of the view slice that the game's depth range clips come back)
// and no caster in range (shadows::SetTestNoCasters: the frame without sun shadows, the reference). Sun shadow at an
// angle = blocks of the scene clearly darker than without sun shadows (and the mean luma drop). Checked: the pulled
// near plane adds no shadow the rendered frame lacks (beyond the frame-to-frame noise, i.e. the reverse difference),
// and the shadow share never drops abruptly from one angle to the next on a ring (a vanish).
struct NearSample {
    OrbitPose p;
    float shade, shadePull;  // % of the scene's blocks in sun shadow (darker than the no-caster frame)
    float drop, dropPull;    // mean scene luma drop against the no-caster frame (%)
    float clipped, noise;    // blocks darker with the pulled near plane than as rendered, and the reverse
};
std::vector<NearSample> g_near;
Capture g_nearPullCap;
fixes::shadows::FitSnapshot g_nearSnap{};  // the fit of the angle's main frame (the later frames refit)
constexpr float kNearClipMarginPct = 8.0f;  // clipped above the reverse difference by this much = casters clipped
constexpr float kShadowPopPct = 30.0f;      // the shadow share dropping this much between neighbouring angles = a vanish

float SceneLuma(const Image& img) {
    if (img.empty()) return 0;
    double l = 0;
    size_t n = 0;
    for (int y = static_cast<int>(kSceneY0 * img.h); y < static_cast<int>(kSceneY1 * img.h); ++y)
        for (int x = static_cast<int>(kSceneX0 * img.w); x < static_cast<int>(kSceneX1 * img.w); ++x, ++n)
            l += Luma(&img.rgb[(static_cast<size_t>(y) * img.w + x) * 3]);
    return n ? static_cast<float>(l / n) : 0;
}
float ShadeBlocks(const Image& ref, const Image& img) {
    return DarkBlocksPct(ref, img, kSceneX0, kSceneY0, kSceneX1, kSceneY1, 16, 0.85f, 6.0f);
}

// One angle into DS2Fix.log: the camera, the sun direction, the shadow measures and each cascade as rendered (split
// distances, near and far plane from the shadow camera, half-size of its box).
void LogNearAngle(const NearSample& n) {
    const fixes::shadows::FitSnapshot& s = g_nearSnap;
    std::string cas;
    if (s.serial)
        for (int i = 0; i < s.count; ++i) {
            const auto& c = s.c[i];
            char b[160];
            std::snprintf(b, sizeof b, "%sc%d %.0f..%.0f near %.0f far %.0f half %.0f", i ? "; " : "", i, c.splitNear, c.splitFar,
                          c.gameNearZ, c.farZ, c.width * 0.5f);
            cas += b;
        }
    float yaw = 0, pitch = 0;
    fixes::camera::GameView(yaw, pitch);
    char b[420];
    std::snprintf(b, sizeof b,
                  "GfxTest: sun shadow at yaw %.0f%s (camera yaw %.1f pitch %.1f, at %.0f,%.0f,%.0f; sun dir %.3f,%.3f,%.3f): %.1f%% "
                  "of the scene, %.1f%% with the near plane pulled back (luma drop %.1f%% / %.1f%%), clipped %.1f%%, reverse %.1f%%; ",
                  n.p.yaw, n.p.pitch < 0 ? " down" : "", yaw, pitch, s.cam[3][0], s.cam[3][1], s.cam[3][2], s.c[0].rows[2][0],
                  s.c[0].rows[2][1], s.c[0].rows[2][2], n.shade, n.shadePull, n.drop, n.dropPull, n.clipped, n.noise);
    logger::Write(b + cas);
}

void ReportNear() {
    if (g_near.empty()) return;
    const char* name = "Sun shadow at every camera angle";
    auto st = fixes::shadows::GetNearStats();
    float clipMax = 0, popMax = 0, minShade = 1e9f;
    OrbitPose clipPose{}, popPose{}, minPose{};
    std::vector<float> shade, clipped;
    std::string clipAt;
    const NearSample* prev[2] = {nullptr, nullptr};  // per ring: level, down
    for (auto& n : g_near) {
        shade.push_back(n.shade), clipped.push_back(n.clipped);
        float c = n.clipped - n.noise;
        if (c > clipMax) clipMax = c, clipPose = n.p;
        if (c > kNearClipMarginPct) clipAt += (clipAt.empty() ? "" : " ") + OrbitTag(n.p);
        if (n.shade < minShade) minShade = n.shade, minPose = n.p;
        const NearSample*& pr = prev[n.p.pitch < 0 ? 1 : 0];
        if (pr && pr->shade - n.shade > popMax) popMax = pr->shade - n.shade, popPose = n.p;
        pr = &n;
    }
    char b[700];
    std::snprintf(b, sizeof b,
                  "%zu angles, near plane probe %s (pulled back in %u fits, up to %.0f units); least sun shadow %.1f%% of the scene "
                  "(yaw %.0f%s), largest drop between neighbouring angles %.1f points (at yaw %.0f%s; fail above %.0f); the pulled "
                  "near plane adds up to %.1f%% shadowed blocks beyond the reverse difference (yaw %.0f%s; fail above %.0f%%; "
                  "near_*_worst.bmp)%s%s; per angle, sun shadow %%: ",
                  g_near.size(), fixes::shadows::CascadeNearHooked() ? "hooked" : "NOT hooked", st.pulls, st.pullMax, minShade,
                  minPose.yaw, minPose.pitch < 0 ? " down" : "", popMax, popPose.yaw, popPose.pitch < 0 ? " down" : "", kShadowPopPct,
                  clipMax, clipPose.yaw, clipPose.pitch < 0 ? " down" : "", kNearClipMarginPct,
                  clipAt.empty() ? "" : ", casters clipped at ", clipAt.c_str());
    std::string text = b + Series(shade) + "; added by the pulled near plane %: " + Series(clipped);
    bool bad = !fixes::shadows::CascadeNearHooked() || popMax > kShadowPopPct || !clipAt.empty();
    if (popMax > kShadowPopPct) text += "; the sun shadow vanishes between two neighbouring angles";
    if (!clipAt.empty()) text += "; the cascades' near plane clips casters (shadows missing at those angles)";
    Report(bad ? "FAIL" : "PASS", name, text);
}

// Watch: who writes the sun's view flag (view+0x14, 1 with sun shadows, 2 without in the user's spot). A hardware
// write breakpoint (DR0) on it in every thread of the process while a hold runs; the vectored handler notes where each
// write came from (the instruction after it) and continues. Test only.
std::atomic<uintptr_t> g_hwAddr{0};
std::atomic<bool> g_hwReads{false};  // read/write mode: the handler must not read the address itself (it would re-trigger)
struct HwHit {
    std::atomic<uintptr_t> rip{0};
    std::atomic<uint32_t> count{0};
    std::atomic<int> value{0};
    std::atomic<DWORD> tid{0};
};
HwHit g_hwHits[24];
PVOID g_hwVeh = nullptr;
LONG CALLBACK HwVeh(EXCEPTION_POINTERS* ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ep->ContextRecord;
    if (!(c->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t a = g_hwAddr.load(std::memory_order_relaxed);
    const uintptr_t rip = c->Rip;
    for (auto& h : g_hwHits) {
        uintptr_t cur = h.rip.load(std::memory_order_relaxed);
        if (cur == rip || (cur == 0 && h.rip.compare_exchange_strong(cur, rip))) {
            h.count.fetch_add(1, std::memory_order_relaxed);
            if (a && !g_hwReads.load(std::memory_order_relaxed)) h.value.store(*reinterpret_cast<const int*>(a), std::memory_order_relaxed);
            h.tid.store(GetCurrentThreadId(), std::memory_order_relaxed);
            break;
        }
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}
// Sets (addr != 0) or clears DR0 in every thread but the helper's own (the caller included: a helper thread does it).
void HwArm(uintptr_t addr, bool reads = false) {
    if (!g_hwVeh) g_hwVeh = AddVectoredExceptionHandler(1, HwVeh);
    g_hwAddr.store(addr);
    g_hwReads.store(addr && reads);
    std::thread t([addr, reads] {
        const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) return;
        THREADENTRY32 te{sizeof te};
        int n = 0;
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
            HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
            if (!h) continue;
            if (SuspendThread(h) != static_cast<DWORD>(-1)) {
                CONTEXT c{};
                c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
                if (GetThreadContext(h, &c)) {
                    c.Dr0 = addr;
                    c.Dr7 = (c.Dr7 & ~0x000F0003ull) | (addr ? (1ull | ((reads ? 3ull : 1ull) << 16) | (3ull << 18)) : 0);  // L0, write (or read/write), 4 bytes
                    if (SetThreadContext(h, &c)) ++n;
                }
                ResumeThread(h);
            }
            CloseHandle(h);
        }
        CloseHandle(snap);
        logger::Info("GfxTest: watch: data breakpoint {} in {} thread(s){}", addr ? "set" : "cleared", n,
                     addr ? (reads ? " on the view flag (view+0x14), reads and writes" : " on the view flag (view+0x14)") : "");
    });
    t.join();
}
std::string HwHitsText() {
    std::string o;
    for (auto& h : g_hwHits) {
        uintptr_t r = h.rip.load();
        if (!r) continue;
        char b[120];
        std::snprintf(b, sizeof b, "%s%#llx x%u (last value %d, thread %lu)", o.empty() ? "" : "; ", static_cast<unsigned long long>(r),
                      h.count.load(), h.value.load(), h.tid.load());
        o += b;
    }
    return o.empty() ? "none" : o;
}

// One frame of a watch hold: measure, log, detect a toggle.
void WatchFrame(const Capture& cap, const OrbitPose& p) {
    float yaw = 0, pitch = 0;
    fixes::camera::GameView(yaw, pitch);
    float lu = cap.ok() ? SceneLuma(cap.thumb) : -1;
    auto at = d3d9hook::LastAtlasFrame();
    auto st = fixes::shadows::GetSetupStats();
    fixes::shadows::FitSnapshot fs{};
    bool haveFit = fixes::shadows::GetFitSnapshot(fs);
    std::string cas;
    if (haveFit)
        for (int i = 0; i < fs.count; ++i) {
            const auto& c = fs.c[i];
            char b[200];
            std::snprintf(b, sizeof b, " c%d %.0f..%.0f n%.0f f%.0f h%.0f eye %.0f,%.0f,%.0f", i, c.splitNear, c.splitFar, c.nearZ, c.farZ,
                          c.width * 0.5f, c.eye[0], c.eye[1], c.eye[2]);
            cas += b;
        }
    char b[640];
    std::snprintf(b, sizeof b,
                  "GfxTest: watch %s frame %d: cam yaw %.2f pitch %.2f at %.0f,%.0f,%.0f, luma %.2f; atlas draws %d clears %d binds %d; "
                  "sun setup +%u (off: disabled +%u, intensity +%u, view +%u; reached +%u) fits +%u, enabled %d shadows %d "
                  "intensity %.3f view %d; fit serial %u n%d;",
                  OrbitTag(p).c_str(), g_holdTotal - g_holdLeft, yaw, pitch, fs.cam[3][0], fs.cam[3][1], fs.cam[3][2], lu, at.draws,
                  at.clears, at.binds, st.entries - g_prevSetup.entries, st.offDisabled - g_prevSetup.offDisabled,
                  st.offIntensity - g_prevSetup.offIntensity, st.offView - g_prevSetup.offView, st.setups - g_prevSetup.setups,
                  st.fits - g_prevSetup.fits, st.lastEnabled, st.lastShadows, st.lastIntensity, st.lastViewFlag, fs.serial, fs.count);
    // Words of the sun data (0x00..0x100) and of the view (0x00..0x200) that changed since the last frame (watch only).
    static uint32_t prevSun[64], prevView[128];
    static uintptr_t prevSunPtr = 0, prevViewPtr = 0;
    std::string diff;
    auto diffWords = [&diff](const char* what, uintptr_t base, uint32_t* prev, int n, uintptr_t& prevPtr) {
        if (!base) return;
        __try {
            for (int i = 0; i < n; ++i) {
                uint32_t v = reinterpret_cast<const uint32_t*>(base)[i];
                if (prevPtr == base && v != prev[i]) {
                    char t[64];
                    std::snprintf(t, sizeof t, " %s+%#x %#x->%#x", what, i * 4, prev[i], v);
                    if (diff.size() < 900) diff += t;
                }
                prev[i] = v;
            }
            prevPtr = base;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    };
    diffWords("sun", fixes::shadows::LastSetupSun(), prevSun, 64, prevSunPtr);
    diffWords("view", fixes::shadows::LastSetupView(), prevView, 128, prevViewPtr);
    auto zs = fixes::shadows::GetZoneStats();
    char z[120];
    std::snprintf(z, sizeof z, "; zone types %#x combined %d", zs.lastMask, zs.lastCombined);
    logger::Write(b + cas + z + "; setups " + fixes::shadows::SetupEntriesSince(g_prevSetup.entries) + "; changed:" + diff);
    g_prevSetup = st;
    if (!cap.ok()) return;  // a frame without a capture: logged only
    const float turned = std::max(std::fabs(WrapDeg(yaw - g_prevYaw)), std::fabs(pitch - g_prevPitch));
    const bool still = turned < 0.3f;
    // Still: a step of 5 luma; turning slowly (under 3 deg between captures): 7, more than the view change makes here.
    if (g_prevLuma >= 0 && lu >= 0 && (still ? std::fabs(lu - g_prevLuma) >= 5.0f : turned < 3.0f && std::fabs(lu - g_prevLuma) >= 7.0f)) {
        ++g_toggles;
        char t[200];
        std::snprintf(t, sizeof t, "GfxTest: TOGGLE at %s frame %d: luma %.1f -> %.1f (%s), camera turned %.2f deg",
                      OrbitTag(p).c_str(), g_holdTotal - g_holdLeft, g_prevLuma, lu, lu > g_prevLuma ? "lit: shadow OFF" : "shadow ON", turned);
        logger::Write(t);
        if (g_toggleShots < 12) {
            ++g_toggleShots;
            SaveBmp(g_prevThumb, "toggle" + std::to_string(g_toggleShots) + "_a");
            SaveBmp(cap.thumb, "toggle" + std::to_string(g_toggleShots) + "_b");
        }
    }
    g_prevLuma = lu, g_prevYaw = yaw, g_prevPitch = pitch;
    if (cap.ok()) g_prevThumb = cap.thumb;
}

void SampleCascades(CascadeRun& run, const OrbitPose& p) {
    fixes::shadows::FitSnapshot s{};
    if (!fixes::shadows::GetFitSnapshot(s) || s.serial == g_cascadeSerial || s.count <= 0) return;
    g_cascadeSerial = s.serial;
    ViewCamera v{};
    std::memcpy(v.cam, s.cam, sizeof v.cam);
    v.tanX = s.tanX;
    v.tanY = s.tanY;
    run.fovDeg = 2.0f * std::atan(s.tanY) * 57.29578f;
    run.count = std::max(run.count, s.count);
    ++run.angles;
    float angleWorst = 0;
    for (int i = 0; i < s.count; ++i) {
        const auto& c = s.c[i];
        ShadowBox b{};
        std::memcpy(b.rows, c.rows, sizeof b.rows);
        std::memcpy(b.eye, c.eye, sizeof b.eye);
        b.nearZ = c.nearZ;
        b.farZ = c.farZ;
        b.width = c.width;
        b.height = c.height;
        SliceCoverage cov = CoverSlice(v, c.splitNear, c.splitFar, b);
        CascadeStats& st = run.st[i];
        st.minNear = std::min(st.minNear, c.nearZ);
        st.maxRadius = std::max(st.maxRadius, c.width * 0.5f);
        st.worstBehind = std::max(st.worstBehind, cov.behindMax);
        if (cov.outsidePct > st.worst || run.angles == 1) {
            st.worst = cov.outsidePct;
            st.worstDepth = cov.depthPct;
            st.worstPose = p;
        }
        angleWorst = std::max(angleWorst, cov.outsidePct);
    }
    run.series.push_back(angleWorst);
}

float CascadeWorst(const CascadeRun& run) {
    float w = 0;
    for (int i = 0; i < run.count; ++i) w = std::max(w, run.st[i].worst);
    return w;
}

std::string CascadeText(const CascadeRun& run) {
    std::string per;
    for (int i = 0; i < run.count; ++i) {
        const auto& st = run.st[i];
        char b[260];
        std::snprintf(b, sizeof b,
                      "%scascade %d: up to %.1f%% of its view slice outside its shadow box (%.1f%% only in depth; yaw %.0f%s), slice "
                      "reaches up to %.0f in front of the near plane, nearest near plane %.0f, box half-size up to %.0f",
                      i ? "; " : "", i, st.worst, st.worstDepth, st.worstPose.yaw, st.worstPose.pitch < 0 ? " down" : "",
                      st.worstBehind, st.minNear, st.maxRadius);
        per += b;
    }
    return per + "; worst cascade per angle (%): " + Series(run.series);
}

void ReportCascades() {
    const char* name = "Sun cascades cover the view (camera orbit)";
    if (!g_cascadeFixed.angles) {
        Report("FAIL", name, fixes::shadows::GetSunState().hooked ? "no cascade fit seen during the orbit" : "cascade probes not hooked");
        return;
    }
    float worst = CascadeWorst(g_cascadeFixed);
    char head[240];
    std::snprintf(head, sizeof head, "%d angles, rendered vertical FOV %.1f deg (FOV x%s), shadow camera fix %s; fail above %.1f%%: ",
                  g_cascadeFixed.angles, g_cascadeFixed.fovDeg, Fmt(g_fov1Pass ? 1.0f : Original(kFovCheck)).c_str(),
                  fixes::shadows::CascadeEyeHooked() ? "on" : "NOT hooked", kCascadeMissFailPct);
    bool bad = worst > kCascadeMissFailPct;
    std::string text = head + CascadeText(g_cascadeFixed);
    if (bad) text += "; parts of the view get their sun shadow from outside the cascade (terrain gains / loses shadow as the camera turns)";
    Report(bad ? "FAIL" : "PASS", name, text);
    if (g_relitMissAngles + g_relitCoveredAngles) {
        char b[420];
        std::snprintf(b, sizeof b,
                      "picture with the game's distance vs with the fix, same angle: up to %.1f%% of the scene's blocks shaded "
                      "differently at the %d angle(s) where the game's fit misses part of the view (yaw %.0f%s, where %.1f%% of a "
                      "slice was outside; cascades_game_* / cascades_fix_*.bmp), up to %.1f%% at the %d angle(s) where it covers "
                      "it; per angle: ",
                      g_relitMissMax, g_relitMissAngles, g_relitWorstPose.yaw, g_relitWorstPose.pitch < 0 ? " down" : "",
                      g_relitMissPct, g_relitCoveredMax, g_relitCoveredAngles);
        Note(b + Series(g_cascadeRelit));
    }
    if (!g_fixDarkerNear.empty()) {
        auto e = fixes::shadows::GetEyeStats();
        char b[400];
        std::snprintf(b, sizeof b,
                      "round Death (near cascades) up to %.1f%% of the blocks much darker with the fix than with the game's distance "
                      "(yaw %.0f%s; fail above %.1f%%; cascades_*_neardark.bmp), whole scene up to %.1f%%; shadow camera moved in %u "
                      "fits, at most %.0f units; per angle: ",
                      g_fixDarkerNearMax, g_fixDarkerPose.yaw, g_fixDarkerPose.pitch < 0 ? " down" : "", kNearDarkFailPct,
                      g_fixDarkerSceneMax, e.moves, e.extraMax);
        Report(g_fixDarkerNearMax > kNearDarkFailPct ? "FAIL" : "PASS", "Sun cascade fix keeps near shadows", b + Series(g_fixDarkerNear));
    }
    if (g_cascadeGame.angles) {
        char b[200];
        std::snprintf(b, sizeof b, "the same orbit refitted with the game's own shadow camera distance (fix off, %d angles): up to %.1f%% outside; ",
                      g_cascadeGame.angles, CascadeWorst(g_cascadeGame));
        Note(b + CascadeText(g_cascadeGame));
    }
}

// ---- shadow black-out bisect (flag "bisect")

struct Override {
    const wchar_t* section;
    const wchar_t* key;
    const wchar_t* value;
};
struct BisectFeature {
    const char* name;
    std::vector<Override> set;  // applied live (config override + the setting's apply), like the F2 menu
};
// One DS2Fix feature at a time back at the game's own behaviour, then all of them together. Shadow resolution is
// restart-only: tools/gfxtest.ps1 -Bisect relaunches with it at Game ("bisect-baseline").
std::vector<BisectFeature> MakeBisectFeatures() {
    std::vector<BisectFeature> f;
    f.push_back({"StableLights off", {}});
    f.back().set.push_back({L"Lighting", L"StableLights", L"0"});
    f.push_back({"FOV x1.0", {}});
    f.back().set.push_back({L"FOV", L"Scale", L"1"});
    f.push_back({"DrawDistance x1.0", {}});
    f.back().set.push_back({L"Graphics", L"DrawDistance", L"1"});
    f.push_back({"PostFX at game defaults", {}});
    for (auto [k, v] : {std::pair{L"DepthOfField", L"1"}, {L"Bloom", L"1"}, {L"FilmGrain", L"0"}, {L"Sharpen", L"0"},
                        {L"ColorGrading", L"1"}, {L"GodRays", L"1"}, {L"HeatHaze", L"1"}})
        f.back().set.push_back({L"PostFX", k, v});
    f.push_back({"camera offsets at defaults", {}});
    for (auto [k, v] : {std::pair{L"Distance", L"1"}, {L"Height", L"0"}, {L"Side", L"0"}, {L"Shake", L"100"}})
        f.back().set.push_back({L"Camera", k, v});
    BisectFeature all{"all of the above", {}};
    for (auto& x : f) all.set.insert(all.set.end(), x.set.begin(), x.set.end());
    f.push_back(all);
    return f;
}

const std::vector<BisectFeature>& BisectFeatures() {
    static const std::vector<BisectFeature> f = MakeBisectFeatures();
    return f;
}

constexpr float kBlackLuma = 10.0f;   // a block this dark (mean luma) counts as blacked out
constexpr float kBisectBadMin = 5.0f; // an angle with at least this % of the scene blacked out ...
constexpr float kBisectBadOver = 5.0f;  // ... and this much more than the launch's median angle shows the black-out

int g_bisectPass = 0;                  // 0 = user settings over the full orbit, k = feature k-1 over the bad angles
std::vector<OrbitPose> g_bisectBad;    // bad angles of pass 0
std::vector<float> g_bisectBadBlack;   // their near-black % in pass 0
std::vector<float> g_bisectPassBlack;  // the current pass, per angle of g_orbit
float g_bisectMedian = 0, g_bisectNeed = 0;
std::vector<std::string> g_bisectGone;  // features that made the black-out go away

float BlackPctAt(const Image& img, float luma) {
    if (img.empty()) return 0;
    auto l = BlockLuma(img);
    int bw = img.w / 16, bh = img.h / 16, in = 0, black = 0;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            if (bx * 16 < kSceneX0 * img.w || (bx + 1) * 16 > kSceneX1 * img.w || by * 16 < kSceneY0 * img.h ||
                (by + 1) * 16 > kSceneY1 * img.h)
                continue;
            ++in;
            if (l[static_cast<size_t>(by) * bw + bx] < luma) ++black;
        }
    return in ? 100.0f * black / in : 0;
}

void ApplyBisectPass() {
    if (g_bisectPass <= 0) return;
    for (auto& o : BisectFeatures()[g_bisectPass - 1].set) {
        const settings::Setting* s = Find(o.section, o.key);
        if (!s) continue;
        config::SetOverride(o.section, o.key, o.value);
        if (std::find(g_touched.begin(), g_touched.end(), s) == g_touched.end()) g_touched.push_back(s);
        Guard(CallApply, const_cast<settings::Setting*>(s));
    }
}

std::string BisectFile(int pass, const OrbitPose& p) {
    std::string tag = pass == 0 ? "user" : "off" + std::to_string(pass);
    int size = fixes::shadows::GetTestState().configured;
    return "bisect_" + std::string(size ? std::to_string(size) : "Game") + "_" + tag + "_" + OrbitTag(p);
}

// End of one orbit pass. Returns true when another pass follows (g_orbit replaced by its angles).
std::vector<float> g_bisectSunSpread;  // per pass

bool BisectPassDone() {
    char b[300];
    SunResult sun = AnalyzeSun();
    g_bisectSunSpread.push_back(sun.rowSpread);
    bool sunLocked = sun.rowSpread > kSunLockedSpread;
    {
        std::string what = g_bisectPass == 0 ? std::string("user settings") : BisectFeatures()[g_bisectPass - 1].name;
        Note("BISECT SUN: " + what + ": " + SunText(sun) + (sunLocked ? " -> the sun FOLLOWS the camera" : " -> sun fixed in the world") +
             "; camera yaw:light azimuth per angle: " + SunSeries());
    }
    g_sun.clear();
    if (g_bisectPass == 0 && sunLocked)
        Report("FAIL", "Sun direction (camera orbit)", SunText(sun) + "; the sun shadows turn with the camera");
    else if (g_bisectPass == 0)
        Report("PASS", "Sun direction (camera orbit)", SunText(sun));
    if (g_bisectPass == 0) {
        std::vector<float> sorted = g_bisectPassBlack;
        std::sort(sorted.begin(), sorted.end());
        g_bisectMedian = sorted.empty() ? 0 : sorted[sorted.size() / 2];
        g_bisectNeed = std::max(kBisectBadMin, g_bisectMedian + kBisectBadOver);
        std::vector<std::pair<float, size_t>> bad;
        for (size_t i = 0; i < g_bisectPassBlack.size(); ++i)
            if (g_bisectPassBlack[i] >= g_bisectNeed) bad.push_back({g_bisectPassBlack[i], i});
        std::sort(bad.rbegin(), bad.rend());
        if (bad.size() > 12) bad.resize(12);  // the worst dozen are enough to tell
        float worst = sorted.empty() ? 0 : sorted.back();
        std::snprintf(b, sizeof b,
                      "user settings, %zu angles: near-black (block luma < %.0f) share of the scene per angle, median %.1f%%, worst "
                      "%.1f%%; black-out = at least %.1f%%; %zu angle(s) over it; per angle: ",
                      g_orbit.size(), kBlackLuma, g_bisectMedian, worst, g_bisectNeed, bad.size());
        std::string text = b + Series(g_bisectPassBlack);
        if (bad.empty()) {
            Report("PASS", "Shadow black-out (camera orbit)", text + "; no black-out at this spot");
            if (!sunLocked || g_bisectBaselineOnly) return false;
            // No black-out, but the sun follows the camera: bisect that, over every 5th angle of the level ring.
            for (size_t i = 0; i < g_orbit.size(); i += 5) {
                if (g_orbit[i].pitch != 0) continue;
                g_bisectBad.push_back(g_orbit[i]);
                g_bisectBadBlack.push_back(g_bisectPassBlack[i]);
            }
            Note("BISECT: the sun follows the camera; bisecting it over " + std::to_string(g_bisectBad.size()) + " angles");
        } else {
        std::string list;
        for (auto& [v, i] : bad) {
            g_bisectBad.push_back(g_orbit[i]);
            g_bisectBadBlack.push_back(v);
            char t[48];
            std::snprintf(t, sizeof t, "%s%s %.1f%%", list.empty() ? "" : ", ", OrbitTag(g_orbit[i]).c_str(), v);
            list += t;
        }
        Report("FAIL", "Shadow black-out (camera orbit)", text + "; black-out at: " + list);
        Note("BISECT: black-out at " + list);
        }
        if (g_bisectBaselineOnly) return false;
    } else {
        const BisectFeature& f = BisectFeatures()[g_bisectPass - 1];
        std::string per;
        bool gone = true;
        float worstAfter = 0;
        for (size_t i = 0; i < g_bisectBad.size() && i < g_bisectPassBlack.size(); ++i) {
            char t[64];
            std::snprintf(t, sizeof t, "%s%s %.1f -> %.1f", per.empty() ? "" : ", ", OrbitTag(g_bisectBad[i]).c_str(), g_bisectBadBlack[i],
                          g_bisectPassBlack[i]);
            per += t;
            worstAfter = std::max(worstAfter, g_bisectPassBlack[i]);
            if (g_bisectPassBlack[i] >= g_bisectNeed) gone = false;
        }
        if (gone && g_bisectBadBlack.size() && *std::max_element(g_bisectBadBlack.begin(), g_bisectBadBlack.end()) >= g_bisectNeed)
            g_bisectGone.push_back(std::string(f.name) + " (black-out)");
        if (g_bisectSunSpread.size() && g_bisectSunSpread[0] > kSunLockedSpread && !sunLocked)
            g_bisectGone.push_back(std::string(f.name) + " (sun fixed again)");
        std::snprintf(b, sizeof b, "BISECT: %s: black-out %s (worst bad angle now %.1f%%, black-out = at least %.1f%%); ", f.name,
                      gone ? "GONE" : "still there", worstAfter, g_bisectNeed);
        Note(b + per);
    }
    if (++g_bisectPass > static_cast<int>(BisectFeatures().size())) {
        std::string res = g_bisectGone.empty() ? "the black-out stays with every live feature at the game's behaviour (next: shadow "
                                                 "resolution Game, relaunch; then likely vanilla)"
                                               : "the problem goes away with: ";
        for (size_t i = 0; i < g_bisectGone.size(); ++i) res += (i ? ", " : "") + g_bisectGone[i];
        Note("BISECT RESULT: " + res);
        return false;
    }
    g_orbit = g_bisectBad;
    g_orbitIdx = 0;
    g_bisectPassBlack.clear();
    RestoreAll();
    ApplyBisectPass();
    return true;
}

std::string OrbitSummary() {
    char b[300];
    std::snprintf(b, sizeof b,
                  "camera orbit by mouse look: %zu angles (%.0f deg steps level, %.0f deg steps %.0f deg down), %.1f mouse counts "
                  "per degree yaw, %.1f pitch; pitch seen %.0f..%.0f deg; %d angle(s) not reached within %.0f deg (worst miss %.1f "
                  "deg)",
                  g_orbit.size(), kOrbitStep, kOrbitDownStep, -kOrbitDownPitch, g_gainX, g_gainY, g_orbitPitchMin, g_orbitPitchMax,
                  g_orbitMissed, kOrbitTolerance, g_orbitWorstErr);
    return b;
}

// ---- places: travel with the dev toolkit

std::vector<std::string> SplitCmds(const std::string& s) {
    std::vector<std::string> out;
    size_t p = 0;
    while (p <= s.size()) {
        size_t q = s.find(';', p);
        std::string part = s.substr(p, q == std::string::npos ? std::string::npos : q - p);
        size_t a = part.find_first_not_of(" \t"), b = part.find_last_not_of(" \t\r\n");
        if (a != std::string::npos) out.push_back(part.substr(a, b - a + 1));
        if (q == std::string::npos) break;
        p = q + 1;
    }
    return out;
}

void SkipPlace(const std::string& why) {
    Report("FAIL", "Travel", why);
    logger::Info("GfxTest: place {}/{} {}: skipped ({})", g_placeIdx + 1, g_places.size(), PlaceName(), why);
    NextPlaceOrDone();
}

void TravelTick(double now) {
    const Place& p = g_places[g_placeIdx];
    if (g_travelSub == 0) {
        g_report.push_back("");
        g_report.push_back("=== Place " + std::to_string(g_placeIdx + 1) + "/" + std::to_string(g_places.size()) + ": " + p.name +
                           (p.cmds.empty() ? " (where the save starts)" : " (" + p.cmds + ")") +
                           (p.shadowOnly ? ", Death's shadow only" : "") + " ===");
        logger::Info("GfxTest: place {}/{} {}: travelling ({})", g_placeIdx + 1, g_places.size(), p.name,
                     p.cmds.empty() ? "stays" : p.cmds);
        if (!fixes::devtools::Ready()) return SkipPlace("the dev toolkit is not installed (see the Dev: line in DS2Fix.log)");
        g_travelFails = fixes::devtools::FailCount();
        bool ok = true;
        if (!g_toolkitPrimed) {  // the first place: saves blocked for the session, Death can't die meanwhile
            ok &= fixes::devtools::Queue("saves=block");
            ok &= fixes::devtools::Queue("god=1");
            g_toolkitPrimed = true;
        }
        for (auto& c : SplitCmds(p.cmds)) ok &= fixes::devtools::Queue(c);
        if (!ok) return SkipPlace("the dev toolkit's queue is full");
        g_travelStart = now;
        g_travelSub = 1;
        return;
    }
    if (now - g_travelStart < 1.0) return;
    bool idle = fixes::devtools::Busy().empty() && fixes::devtools::Pending() == 0;
    if (!idle) {
        if (now - g_travelStart > 180) return SkipPlace("the dev toolkit did not finish within 180 s");
        return;
    }
    auto recent = fixes::devtools::Recent();
    std::string last = recent.empty() ? "" : recent.back();
    if (fixes::devtools::FailCount() != g_travelFails) return SkipPlace("the dev toolkit failed: " + last);
    logger::Info("GfxTest: place {}/{} {}: arrived ({:.0f} s; {})", g_placeIdx + 1, g_places.size(), p.name,
                 now - g_travelStart, last);
    if (!p.cmds.empty()) {
        std::string world;
        float pos[3] = {};
        char at[96] = "";
        if (fixes::devtools::Where(world, pos))
            std::snprintf(at, sizeof at, "Death in %s at %.0f, %.0f, %.0f; ", world.c_str(), pos[0], pos[1], pos[2]);
        Report("PASS", "Travel", std::string(at) + "after " + std::to_string(static_cast<int>(now - g_travelStart)) + " s: " + last);
    }
    g_placeReady = true;
    g_arriveAt = now;
    g_travelSub = 0;
    g_gameplay.Reset();
    g_phase = Phase::WaitGameplay;
}

// ---- Death's shadow (see the top of the file)

constexpr int kShadowMinBlocks = 24;  // shadow blocks (8x8 native px) that count as "Death casts a shadow"
int g_shadowRound = 0;                // 0: StableLights at the player's value, 1: switched
Capture g_shadowShown[2], g_shadowHidden[2];
gfxmetrics::ShadowBlocks g_shadowFound[2];
int g_shadowHiddenParts[2] = {};

void ReportDeathShadow() {
    float user = Original(kShadowLights), other = user != 0 ? 0.0f : 1.0f;
    float val[2] = {user, other};
    char b[600];
    std::string text;
    bool has[2];
    for (int i = 0; i < 2; ++i) {
        const auto& f = g_shadowFound[i];
        has[i] = f.shadow >= kShadowMinBlocks;
        std::snprintf(b, sizeof b, "%sStableLights %s%s: %d shadow block(s) of %d changed (%d in all, %d mesh parts hidden)",
                      i ? "; " : "", val[i] != 0 ? "on" : "off", i ? "" : " (user)", f.shadow, f.changed, f.total,
                      g_shadowHiddenParts[i]);
        text += b;
        std::string tag = std::string("death_shadow_sl") + (val[i] != 0 ? "1" : "0");
        SaveBmp(g_shadowShown[i].body, tag + "_shown");
        SaveBmp(g_shadowHidden[i].body, tag + "_hidden");
        SaveBmp(gfxmetrics::ShadowOverlay(g_shadowShown[i].body, f), tag + "_found");
    }
    int on = val[0] != 0 ? 0 : 1, off = 1 - on;
    const char* status;
    if (!g_hideOk || g_shadowHiddenParts[0] == 0 || g_shadowHiddenParts[1] == 0) {
        status = "STATE-ONLY";
        text += "; Death could not be taken out of the scene, nothing judged";
    } else if (has[on] && has[off]) {
        status = "PASS";
        text += "; Death casts a shadow with StableLights on and off";
    } else if (!has[on] && !has[off]) {
        status = "WARN";
        text += "; no shadow of Death found with either value (no shadow-casting light on him here, or too faint: see the "
                "death_shadow pictures)";
    } else if (has[on]) {
        status = "PASS";
        text += "; a shadow only with StableLights on (the game's own light fade takes it away)";
    } else {
        status = "FAIL";
        text += "; StableLights on takes Death's shadow away (there with it off)";
    }
    Report(status, "Death's shadow (StableLights on / off)", text);
}

void DeathShadowTick(IDirect3DDevice9* dev, double dt) {
    g_frameWhat = "Death's shadow";
    switch (g_sub) {
        case 0:  // start (also after an interruption): Death shown, the player's StableLights
            g_shadowRound = 0;
            g_hideWant = false;
            g_waitLeft = kSettleSec;
            g_sub = 1;
            return;
        case 1:  // shown frame, then hide him
            if (!Wait(dt)) return;
            g_shadowShown[g_shadowRound] = Grab(dev, true);
            g_hideWant = true;
            g_waitLeft = kSettleSec;
            g_sub = 2;
            return;
        case 2: {  // hidden frame, then show him again and switch StableLights (or finish)
            if (!Wait(dt)) return;
            g_shadowHidden[g_shadowRound] = Grab(dev, true);
            g_shadowHiddenParts[g_shadowRound] = g_hideOk ? g_hideParts.load() : 0;
            g_hideWant = false;
            const Capture &sh = g_shadowShown[g_shadowRound], &hi = g_shadowHidden[g_shadowRound];
            if (sh.body.empty() || hi.body.empty()) {
                Report("FAIL", "Death's shadow (StableLights on / off)", "capture: " + (sh.ok() ? hi.error : sh.error));
                RestoreAll();
                g_deathShadowDone = true;
                g_waitLeft = kSettleSec;
                g_sub = 4;
                return;
            }
            g_shadowFound[g_shadowRound] = gfxmetrics::FindShadow(sh.body, hi.body);
            if (g_shadowRound == 0) {
                float user = Original(kShadowLights);
                if (!Apply(kShadowLights, user != 0 ? 0.0f : 1.0f)) {
                    Report("FAIL", "Death's shadow (StableLights on / off)", "exception while switching StableLights");
                    g_abort = "exception in the shadow check";
                    g_phase = Phase::Finish;
                    return;
                }
                g_shadowRound = 1;
                g_waitLeft = kSettleSec;
                g_sub = 1;
                return;
            }
            RestoreAll();
            ReportDeathShadow();
            g_deathShadowDone = true;
            g_waitLeft = kSettleSec;
            g_sub = 4;
            return;
        }
        default:  // settled back at the player's values: fresh baseline, then on
            if (!Wait(dt)) return;
            if (Capture rest = Grab(dev); rest.ok()) g_base = std::move(rest);
            g_sub = 0;
            g_phase = AfterCases();
            return;
    }
}

// Game thread: Death out of the scene while the shadow check asks for it (as photo mode does), back afterwards.
void OnGameTick() {
    static bool hiding = false;
    if (g_hideWant.load()) {
        g_hideOk = fixes::appearance::SetDeathHidden(true, fixes::gun::HeldGun(), false);  // mesh parts only (shadow)
        g_hideParts = fixes::appearance::GetHideState().bodyParts;  // game thread, as the hide itself
        hiding = true;
    } else if (hiding) {
        fixes::appearance::SetDeathHidden(false);
        hiding = false;
    }
}

// Everything one place's run collected, back to the start (the report, its counts and the results stay).
void ResetRun() {
    ClearTestOverrides();
    g_waitLeft = 0;
    g_interrupted = false;
    g_interruptions = 0;
    g_sub = 0;
    g_case = 0;
    g_cases.clear();
    g_base = {};
    g_value = {};
    g_baselines.clear();
    g_noise = g_hfNoise = g_baseStable = g_controlBlocks = g_controlBlocks8 = 0;
    g_attempt = 0;
    g_prevStill = {};
    g_stillStart = 0;
    g_stillPairs = 0;
    g_s0 = {};
    g_s1 = {};
    g_intervals.clear();
    g_baseFps = {};
    g_abort.clear();
    g_forcedOn = false;
    g_caseFov = 0;
    g_framesLeft = 0;
    g_poses.clear();
    g_turn.clear();
    g_pose = g_variant = 0;
    g_turnBase = {};
    g_turnPrevBase = {};
    g_turnCaps.clear();
    g_turnSnaps.clear();
    g_viewAppliedAtPose = 0;
    g_viewTurned = true;
    g_turnMoved = 0;
    g_turnMovedN = 0;
    g_shadowTag.clear();
    g_shadowDark.clear();
    g_shadowDarkRev.clear();
    g_shadowBlack.clear();
    g_shadowWorst = -1;
    g_shadowWorstPose = {};
    g_shadowWorstImg = {};
    g_shadowWorstRef = {};
    g_shadowRefs = 0;
    g_orbit.clear();
    g_orbitIdx = 0;
    g_orbitStarted = g_orbitReturning = g_orbitFailed = false;
    g_orbitError.clear();
    g_orbitYaw0 = g_orbitPitch0 = g_gainX = g_gainY = g_probeYaw = g_probePitch = 0;
    g_steps = 0;
    g_orbitWorstErr = 0;
    g_orbitMissed = 0;
    g_orbitPitchMin = g_orbitPitchMax = 0;
    g_orbitBase = {};
    g_orbitFov = TurnVariant{&kFovCheck, 1.0f, 1.0f, "FOV shadow check", "orbit_fov", false, true, "FOV x1 applied at every angle"};
    g_dofSharper = false;
    g_hudPresent = true;
    g_hudProbeDiff = 0;
    g_presetLevel = 0;
    g_presetBase = {};
    g_presetOriginal = {};
    g_presetUltraPlus = {};
    g_presetS0 = {};
    g_presetsDone = false;
    g_sun.clear();
    g_cascadeFixed = {};
    g_cascadeGame = {};
    g_cascadeSerial = 0;
    g_cascadeRelit.clear();
    g_relitMissMax = g_relitCoveredMax = g_relitMissPct = 0;
    g_relitMissAngles = g_relitCoveredAngles = 0;
    g_relitWorstPose = {};
    g_fixDarkerNear.clear();
    g_fixDarkerNearMax = g_fixDarkerSceneMax = 0;
    g_fixDarkerPose = {};
    g_fov1Pass = false;
    g_deathShadowDone = false;
    g_shadowRound = 0;
    for (int i = 0; i < 2; ++i) {
        g_shadowShown[i] = {};
        g_shadowHidden[i] = {};
        g_shadowFound[i] = {};
        g_shadowHiddenParts[i] = 0;
    }
    g_frameLog = {};
    g_frameWhat.clear();
    g_arriveAt = 0;
}

void Tick(IDirect3DDevice9* dev) {
    double now = timing::Seconds();
    double dt = g_lastPresent > 0 ? now - g_lastPresent : 0;
    g_lastPresent = now;
    if (g_phase != Phase::Travel && g_phase != Phase::Done) LogFrame(dt, now);

    if (g_phase == Phase::Travel) {
        TravelTick(now);
        return;
    }
    if (g_phase == Phase::WaitGameplay) {
        // The first place waits the start delay; the next ones only the usual settling after their travel.
        double need = kStartGameplaySec + (g_places.empty() || (g_placeIdx == 0 && !g_placeReady) ? g_startDelay : 0);
        if (g_gameplay.Update(fixes::gamestate::InGameplay(), now, 60, need)) {
            if (!g_places.empty() && !g_placeReady) {
                g_phase = Phase::Travel;
                g_travelSub = 0;
                return;
            }
            Start();
            g_phase = Phase::Still;
            g_stillStart = now;
            g_sub = 0;
            g_waitLeft = 0;
            g_intervals.clear();
        }
        return;
    }
    if (g_phase == Phase::Done) return;
    if (g_phase != Phase::Finish && now - g_runStart > kTimeoutSec) {
        g_abort = "took longer than " + std::to_string(static_cast<int>(kTimeoutSec)) + " s";
        g_phase = Phase::Finish;
    }

    // An interruption (menu, pause, cutscene): put the player's values back, wait for gameplay to settle again, take a
    // fresh baseline and redo the current case.
    if (g_interrupted && g_phase != Phase::Finish) {
        if (!fixes::gamestate::InGameplay()) {
            g_gameplay.Reset();
            return;
        }
        if (!g_gameplay.Update(true, now, 30, 2.0)) return;
        g_interrupted = false;
        if (++g_interruptions > kMaxInterruptions) {
            g_abort = "gameplay interrupted too often (menus, pause or cutscenes)";
            g_phase = Phase::Finish;
        } else {
            ClearTestOverrides();
            g_forcedOn = false;
            g_caseFov = 0;  // RestoreAll drops the held FOV: the case switches it again
            RestoreAll();
            Note("interrupted (not in gameplay: " + std::string(fixes::gamestate::Reason()) + "), case restarted");
            if (g_phase == Phase::HudProbe) g_sub = 0;
            g_base = Grab(dev);
            g_sub = 0;
        }
        return;
    }

    switch (g_phase) {
        case Phase::Still: {
            // The camera keeps settling for a while after loading: wait until two frames in a row match the one before.
            if (!Wait(dt)) return;
            g_waitLeft = kSettleSec;
            Capture c = Grab(dev);
            if (!c.ok()) {
                g_abort = "back buffer capture: " + c.error;
                g_phase = Phase::Finish;
                return;
            }
            float d = g_prevStill.ok() ? Compare(g_prevStill.thumb, c.thumb).meanAbs : 1e9f;
            g_stillPairs = d < 3.0f ? g_stillPairs + 1 : 0;
            g_prevStill = std::move(c);
            bool timeout = now - g_stillStart > kStillMaxSec;
            if (g_stillPairs >= 2 || timeout) {
                char t[128];
                std::snprintf(t, sizeof t, "camera %s after %.1f s", timeout ? "still moving (continuing anyway)" : "at rest",
                              now - g_stillStart);
                Note(t);
                g_phase = Phase::Baseline;
                g_waitLeft = 0;
                g_intervals.clear();
            }
            return;
        }
        case Phase::Baseline:
            // Three frames 0.7 s apart: the noise floor. The frame rate is measured meanwhile, at the player's settings.
            if (fixes::gamestate::InGameplay() && dt > 0) g_intervals.push_back(dt);
            if (!Wait(dt)) return;
            g_baselines.push_back(Grab(dev));
            g_waitLeft = kSettleSec;
            if (!g_baselines.back().ok()) {
                g_abort = "back buffer capture: " + g_baselines.back().error;
                g_phase = Phase::Finish;
                return;
            }
            if (g_baselines.size() < 3) return;
            {
                auto& b = g_baselines;
                g_noise = std::max(Compare(b[0].thumb, b[1].thumb).meanAbs, Compare(b[1].thumb, b[2].thumb).meanAbs);
                g_hfNoise = std::max(std::fabs(HfChange(b[0], b[1])), std::fabs(HfChange(b[1], b[2])));
                g_baseStable = CompareStable(b[0].thumb, b[1].thumb, b[2].thumb).stablePct;
                g_base = b[2];
                g_baseFps = Frames(g_intervals);
                if (g_shadowsOnly || g_bisect) {
                    int size = fixes::shadows::GetTestState().configured;
                    std::string tag = size ? std::to_string(size) : "Game";
                    SaveBmp(g_base.thumb, "shadows_" + tag);
                    SaveBmp(g_base.crop, "shadows_" + tag + "_crop");
                } else {
                    SaveBmp(g_base.thumb, "00_baseline");
                    SaveBmp(g_base.crop, "00_baseline_crop");
                }
                char t[200];
                std::snprintf(t, sizeof t,
                              "baseline: %dx%d capture, %.0f%% of the picture still, frame-to-frame diff %.2f, detail %.1f%%, %.1f fps "
                              "at the player's settings",
                              g_base.thumb.w, g_base.thumb.h, g_baseStable, g_noise, g_hfNoise * 100, g_baseFps.meanFps);
                Note(t);
                {
                    // A black (or nearly black) picture where the game should draw the scene: a renderer problem.
                    Stats st = Measure(g_base.thumb);
                    std::snprintf(t, sizeof t, "mean luma %.1f (RGB %.0f/%.0f/%.0f) at the start", st.luma, st.r, st.g, st.b);
                    Report(st.luma < 3.0f ? "FAIL" : "PASS", "Picture (not black)", t);
                }
                if (g_baseStable < 60.0f) Note("less than 60% of the picture is still: image verdicts are less reliable");
            }
            StateChecks(dev);
            g_phase = g_cases.empty() ? AfterCases() : Phase::HudProbe;
            g_case = 0;
            g_sub = 0;
            return;

        case Phase::Cases: {
            const Case& c = g_cases[g_case];
            g_frameWhat = c.name;
            bool fps = c.t->id == Id::MaxFps;
            switch (g_sub) {
                case 0:
                    if (c.fov > 0 && g_caseFov != c.fov) {
                        // The case's FOV first, switched live the way the menu does, then a fresh baseline with it.
                        if (!Apply(kFovCheck, c.fov)) {
                            Report("FAIL", c.name, "exception while switching the FOV");
                            g_abort = "exception in " + c.name;
                            g_phase = Phase::Finish;
                            return;
                        }
                        g_caseFov = c.fov;
                        g_waitLeft = kSettleSec;
                        g_sub = 6;
                        return;
                    }
                    if (Forced(c.t->id) && !g_forcedOn) {
                        // The effect forced into the scene first, then a fresh baseline with it.
                        SetForced(c.t->id, true);
                        g_forcedOn = true;
                        g_waitLeft = kSettleSec;
                        g_sub = 6;
                        return;
                    }
                    g_s0 = TakeSnap();
                    if (!Apply(*c.t, c.value)) {
                        Report("FAIL", c.name, "exception while applying the value");
                        g_abort = "exception in " + c.name;
                        g_phase = Phase::Finish;
                        return;
                    }
                    if (c.t->id == Id::Anisotropy) d3d9hook::RequestAnisoReadback();
                    if (c.t->id == Id::Smaa && c.value != 0) fixes::postfx::RequestSmaaGrab();
                    g_waitLeft = fps ? kFpsSettleSec : kSettleSec;
                    g_intervals.clear();
                    g_sub = 1;
                    return;
                case 1:
                    if (!Wait(dt)) return;
                    if (fps) {
                        g_waitLeft = kFpsMeasureSec;
                        g_sub = 2;
                        return;
                    }
                    g_value = Grab(dev);
                    g_s1 = TakeSnap();
                    RestoreAll();
                    if (g_caseFov > 0) Apply(kFovCheck, g_caseFov);  // held: only the case's own setting goes back
                    g_waitLeft = kSettleSec;
                    g_sub = 3;
                    return;
                case 2:  // frame rate under the cap
                    if (fixes::gamestate::InGameplay() && dt > 0) g_intervals.push_back(dt);
                    if (!Wait(dt)) return;
                    g_s1 = TakeSnap();
                    RestoreAll();
                    if (g_caseFov > 0) Apply(kFovCheck, g_caseFov);
                    EvaluateFps(c);
                    g_waitLeft = kFpsSettleSec;
                    g_sub = 4;
                    return;
                case 3: {
                    if (!Wait(dt)) return;
                    Capture rest = Grab(dev);
                    bool done = Evaluate(c, rest);
                    if (rest.ok()) g_base = std::move(rest);  // the restored frame is the next (or repeated) case's baseline
                    g_sub = done ? 5 : 0;
                    // Forcing ends after the last case of its setting: settle without it and take a fresh baseline.
                    if (done && g_forcedOn && (g_case + 1 >= g_cases.size() || g_cases[g_case + 1].t->id != c.t->id)) {
                        SetForced(c.t->id, false);
                        g_forcedOn = false;
                        g_waitLeft = kSettleSec;
                        g_sub = 7;
                    }
                    // A held FOV goes back to the player's after the last case that wants it (a different one is
                    // switched by the next case itself).
                    if (done && g_caseFov > 0 && (g_case + 1 >= g_cases.size() || g_cases[g_case + 1].fov == 0)) {
                        RestoreAll();
                        g_caseFov = 0;
                        g_waitLeft = kSettleSec;
                        g_sub = 7;
                    }
                    return;
                }
                case 4:  // settle after a frame-rate case before the next capture
                    if (!Wait(dt)) return;
                    g_base = Grab(dev);
                    g_sub = 5;
                    return;
                case 6:  // forced effect on: baseline with it
                    if (!Wait(dt)) return;
                    g_base = Grab(dev);
                    g_sub = 0;
                    return;
                case 7:  // forced effect off again: baseline without it
                    if (!Wait(dt)) return;
                    g_base = Grab(dev);
                    g_sub = 5;
                    return;
                default:
                    g_sub = 0;
                    g_attempt = 0;
                    if (++g_case >= g_cases.size()) g_phase = AfterCases();
                    return;
            }
        }
        case Phase::Cost: {
            g_frameWhat = "cost window";
            const CostStep& st = kCostSteps[g_costStep];
            switch (g_sub) {
                case 0:
                    if (g_costStep == 0) g_costRes.assign(std::size(kCostSteps), CostResult{});
                    ApplyText(Find(L"FrameLimiter", L"MaxFps"), L"0");
                    ApplyText(Find(st.section, st.key), st.value);
                    g_waitLeft = kCostSettleSec;
                    g_sub = 1;
                    return;
                case 1:
                    if (!Wait(dt)) return;
                    g_intervals.clear();
                    diag::perf::GpuTotal(CostGpuKind(st.group), g_costGpu0, g_costGpuF0);
                    g_waitLeft = kCostMeasureSec;
                    g_sub = 2;
                    return;
                case 2: {
                    if (fixes::gamestate::InGameplay() && dt > 0) g_intervals.push_back(dt);
                    if (!Wait(dt)) return;
                    FrameStats f = Frames(g_intervals);
                    double gms = 0;
                    uint64_t gf = 0;
                    diag::perf::GpuTotal(CostGpuKind(st.group), gms, gf);
                    CostResult& r = g_costRes[g_costStep];
                    r.ms = f.meanMs;
                    r.frames = f.frames;
                    r.gpuMs = gf > g_costGpuF0 ? (gms - g_costGpu0) / static_cast<double>(gf - g_costGpuF0) : 0;
                    g_sub = 0;
                    if (++g_costStep >= std::size(kCostSteps)) {
                        RestoreAll();
                        ReportCost();
                        g_costStep = 0;
                        g_hudStep = 0;
                        g_sub = 10;
                    }
                    return;
                }
                // Before the HUD: brightness 1.0 / 0.5, each with the HUD shown and hidden (gfxmetrics::HudKept).
                case 10:
                    ApplyText(Find(L"PostFX", L"Brightness"), g_hudStep < 2 ? L"1" : L"0.5");
                    ApplyText(Find(L"HUD", L"HideAll"), g_hudStep % 2 ? L"1" : L"0");
                    g_waitLeft = kSettleSec * 1.5;
                    g_sub = 11;
                    return;
                case 11: {
                    if (!Wait(dt)) return;
                    g_hudCaps[g_hudStep] = Grab(dev);
                    if (++g_hudStep < 4) {
                        g_sub = 10;
                        return;
                    }
                    RestoreAll();
                    HudKeep k = HudKept(g_hudCaps[0].thumb, g_hudCaps[1].thumb, g_hudCaps[2].thumb, g_hudCaps[3].thumb);
                    char b[300];
                    std::snprintf(b, sizeof b,
                                  "brightness 0.5 against 1.0, HUD shown / hidden: %d HUD pixels, %d over a scene that changed, "
                                  "%.1f%% of those kept their value (opaque HUD: needs 25%%); %.1f%% of the scene changed",
                                  k.hudPx, k.eligible, k.keptPct, k.sceneMovedPct);
                    bool judged = k.eligible >= 50 && k.sceneMovedPct >= 50;
                    Report(!judged ? "STATE-ONLY" : k.keptPct >= 25 ? "PASS" : "FAIL", "Picture adjust before the HUD",
                           std::string(b) + (judged ? "" : " (not judged: too few HUD pixels on screen)"));
                    SaveBmp(g_hudCaps[0].thumb, "hudcheck_a_off_shown");
                    SaveBmp(g_hudCaps[2].thumb, "hudcheck_b_on_shown");
                    SaveBmp(g_hudCaps[3].thumb, "hudcheck_c_on_hidden");
                    for (auto& c : g_hudCaps) c = Capture{};
                    g_costDone = true;
                    g_waitLeft = kFpsSettleSec;
                    g_base = Grab(dev);
                    g_sub = 0;
                    g_phase = AfterCases();
                    return;
                }
            }
            return;
        }
        case Phase::HudProbe:
            switch (g_sub) {
                case 0:
                    Apply(kHudHide, 1);
                    g_waitLeft = kSettleSec;
                    g_sub = 1;
                    return;
                case 1: {
                    if (!Wait(dt)) return;
                    Capture hidden = Grab(dev);
                    RestoreAll();
                    Diff d = Compare(g_base.hud, hidden.hud);
                    g_hudProbeDiff = d.meanAbs;
                    g_hudPresent = d.valid && d.meanAbs > 4.0f;
                    g_hudShownPatch = g_base.hud;
                    g_hudHiddenPatch = hidden.hud;
                    char t[160];
                    std::snprintf(t, sizeof t, "HUD probe: health portrait %s (patch diff %.1f with the HUD hidden)",
                                  g_hudPresent ? "on screen" : "NOT on screen", g_hudProbeDiff);
                    Note(t);
                    g_waitLeft = kSettleSec;
                    g_sub = 2;
                    return;
                }
                default:
                    if (!Wait(dt)) return;
                    g_base = Grab(dev);
                    g_sub = 0;
                    g_phase = Phase::Cases;
                    return;
            }
        case Phase::Presets:
            switch (g_sub) {
                case 0:  // apply the next preset
                    if (g_presetLevel == 0) logger::Info("GfxTest: graphics presets");
                    g_presetS0 = TakeSnap();
                    if (!ApplyPresetLevel(g_presetLevel)) {
                        Report("FAIL", "Preset " + settings::Narrow(presets::kNames[g_presetLevel]), "exception while applying the values");
                        g_abort = "exception in a preset";
                        g_phase = Phase::Finish;
                        return;
                    }
                    g_waitLeft = kSettleSec;
                    g_sub = 1;
                    return;
                case 1: {
                    if (!Wait(dt)) return;
                    Capture c = Grab(dev);
                    CheckPreset(g_presetLevel, g_presetS0, TakeSnap());
                    SaveBmp(c.thumb, "preset_" + std::to_string(g_presetLevel) + "_" + settings::Narrow(presets::kNames[g_presetLevel]));
                    if (g_presetLevel == presets::kOriginal) g_presetOriginal = std::move(c);
                    else if (g_presetLevel == presets::kUltraPlus) g_presetUltraPlus = std::move(c);
                    if (++g_presetLevel < presets::kCount) {
                        g_sub = 0;
                        return;
                    }
                    ApplyPresetLevel(presets::kOriginal);
                    g_waitLeft = kSettleSec;
                    g_sub = 2;
                    return;
                }
                case 2:  // Original again, for the picture check
                    if (!Wait(dt)) return;
                    g_presetBase = Grab(dev);
                    RestoreAll();
                    g_waitLeft = kSettleSec;
                    g_sub = 3;
                    return;
                default: {  // back at the player's values: Custom and picture verdicts, a fresh baseline, then on
                    if (!Wait(dt)) return;
                    CheckPresetCustomAndPicture(g_presetBase);
                    Capture rest = Grab(dev);
                    if (rest.ok()) g_base = std::move(rest);
                    g_presetsDone = true;
                    g_sub = 0;
                    g_phase = AfterCases();
                    return;
                }
            }
        case Phase::DeathShadow:
            DeathShadowTick(dev, dt);
            return;
        case Phase::Turn: {
            switch (g_sub) {
                case 0:  // turn the view to this angle
                    if (g_pose == 0 && g_turnCaps.empty()) logger::Info("GfxTest: camera turn, {} angles", g_poses.size());
                    fixes::camera::SetTestView(true, g_poses[g_pose].yaw, g_poses[g_pose].pitch);
                    g_viewAppliedAtPose = fixes::camera::TestViewApplied();
                    g_framesLeft = kTurnPoseFrames;
                    g_variant = 0;
                    g_turnCaps.clear();
                    g_turnSnaps.clear();
                    g_sub = 1;
                    return;
                case 1:  // settled: base frame, then the first switch
                    if (!WaitFrames()) return;
                    if (fixes::camera::TestViewApplied() == g_viewAppliedAtPose) g_viewTurned = false;
                    g_turnBase = Grab(dev);
                    NextVariant();
                    return;
                case 2:  // a variant has settled: capture, restore, next
                    if (!WaitFrames()) return;
                    g_turnCaps.push_back(Grab(dev));
                    g_turnSnaps.back().second = TakeSnap();
                    RestoreAll();
                    ++g_variant;
                    NextVariant();
                    return;
                case 3: {  // restored frame; evaluate this angle
                    if (!WaitFrames()) return;
                    Capture rest = Grab(dev);
                    EvaluatePose(rest, g_turnPrevBase);
                    g_turnPrevBase = g_turnBase;  // for "did the view move" at the next angle
                    g_sub = 0;
                    if (++g_pose >= g_poses.size()) {
                        fixes::camera::SetTestView(false);
                        ReportTurn();
                        g_phase = Phase::Orbit;
                    }
                    return;
                }
                default:
                    g_sub = 0;
                    return;
            }
        }
        case Phase::Orbit: {
            // Decided once: the FOV check itself overrides the FOV while it takes the game-FOV frame.
            if (!g_orbitStarted && g_sub == 0 && !OrbitWanted()) {
                g_phase = Phase::Finish;
                return;
            }
            float yaw = 0, pitch = 0;
            bool seen = fixes::camera::GameView(yaw, pitch);
            auto finishOrbit = [&] {
                RestoreAll();
                Note(OrbitSummary() + (g_orbitFailed ? "; ORBIT FAILED: " + g_orbitError : ""));
                if (g_bisect) {
                    // reported pass by pass (BisectPassDone)
                } else {
                    SunResult sun = AnalyzeSun();
                    Report(sun.rowSpread > kSunLockedSpread ? "FAIL" : "PASS", "Sun direction (camera orbit)",
                           SunText(sun) + "; camera yaw:light azimuth per angle: " + SunSeries());
                }
                if (!g_bisect && !g_watch) ReportCascades();
                if (g_cascadesOnly) ReportNear();
                if (g_watch)
                    Report(g_toggles ? "FAIL" : "PASS", "Sun shadow steady (watch)",
                           std::to_string(g_toggles) + " toggle(s) (TOGGLE lines in DS2Fix.log, toggle*_a/_b.bmp) over " +
                               std::to_string(g_watchAbs.size()) + " pose(s)");
                if (g_bisect || g_cascadesOnly) {
                } else if (g_shadowsOnly && !g_watch) ReportShadowTurn();
                else {
                    g_orbitFov.original = Original(kFovCheck);
                    ReportFovShadows(g_orbitFov, !g_orbitFailed);
                }
                if (g_orbitFailed) Report("FAIL", "Camera orbit", g_orbitError);
                if (g_cascadesOnly && g_cascadeFov1 && !g_fov1Pass && !g_orbitFailed &&
                    std::fabs(Original(kFovCheck) - 1.0f) >= 0.05f) {
                    // The same orbit once more at FOV x1.0 (applied live), from the start angle the camera is back at.
                    g_fov1Pass = true;
                    g_cascadeFixed = {};
                    g_cascadeGame = {};
                    g_cascadeRelit.clear();
                    g_relitMissMax = g_relitCoveredMax = g_relitMissPct = 0;
                    g_relitMissAngles = g_relitCoveredAngles = 0;
                    g_fixDarkerNear.clear();
                    g_fixDarkerNearMax = g_fixDarkerSceneMax = 0;
                    g_near.clear();
                    g_sun.clear();
                    g_orbitIdx = 0;
                    g_orbitReturning = false;
                    g_orbitMissed = 0;
                    g_orbitWorstErr = 0;
                    Apply(kFovCheck, 1.0f);
                    Note("FOV x1.0 applied live: the orbit again for comparison (x1.0-* lines don't count)");
                    g_framesLeft = kTurnPoseFrames * 3;
                    g_sub = 0;
                    return;
                }
                if (g_fov1Pass) RestoreAll();  // the player's FOV back; the Restore check below counts again
                g_fov1Pass = false;
                g_cascadeFov1 = false;
                g_phase = Phase::Finish;
            };
            switch (g_sub) {
                case 0:  // where the camera is now
                    if (g_mount && !g_orbitStarted && !fixes::gearscroll::Riding() && g_mountTries < 3) {
                        int vk = fixes::keybinds::BoundKey(0x1D);  // Mount
                        if (vk > 0) {
                            ++g_mountTries;
                            INPUT in{};
                            UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
                            in.type = INPUT_KEYBOARD;
                            in.ki.wScan = static_cast<WORD>(scan & 0xFF);
                            in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0);
                            input::Send(in);
                            g_framesLeft = 12;
                            g_sub = 11;
                            return;
                        }
                    }
                    if (g_mount && !g_orbitStarted && g_sub == 0 && g_mountTries)
                        Note(fixes::gearscroll::Riding() ? "orbit on Despair (mounted)" : "orbit: Despair did NOT come, on foot");
                    ApplyBisectPass();
                    g_framesLeft = kTurnPoseFrames;
                    g_sub = g_orbitStarted ? 4 : 1;
                    return;
                case 1:  // probe: how far a known mouse move turns the camera
                    if (!WaitFrames()) return;
                    if (!seen) {
                        OrbitFail("no gameplay camera seen");
                        finishOrbit();
                        return;
                    }
                    g_orbitYaw0 = g_probeYaw = yaw;
                    g_orbitPitch0 = g_probePitch = pitch;
                    g_orbitPitchMin = g_orbitPitchMax = pitch;
                    if (!SendMouse(60, 30)) {
                        OrbitFail("the game window is not the active window, mouse look can't be sent");
                        finishOrbit();
                        return;
                    }
                    g_framesLeft = kTurnPoseFrames * 2;
                    g_sub = 2;
                    return;
                case 2: {
                    if (!WaitFrames()) return;
                    float dyaw = WrapDeg(yaw - g_probeYaw), dpitch = pitch - g_probePitch;
                    char t[160];
                    std::snprintf(t, sizeof t, "orbit probe: mouse (60, 30) turned the camera %.2f deg yaw, %.2f deg pitch", dyaw, dpitch);
                    Note(t);
                    if (std::fabs(dyaw) < 0.3f) {
                        OrbitFail("mouse look did not turn the camera (probe moved it " + Fmt(dyaw) + " deg)");
                        finishOrbit();
                        return;
                    }
                    g_gainX = 60.0f / dyaw;
                    // Pitch may sit at a limit; then use the yaw gain's size and a guess at the sign (mouse down = look down).
                    g_gainY = std::fabs(dpitch) > 0.3f ? 30.0f / dpitch : -std::fabs(g_gainX);
                    g_orbitStarted = true;
                    if (g_watch) {
                        g_orbit.clear();
                        g_watchPlan.clear();
                        for (auto& w : g_watchAbs) {
                            g_orbit.push_back({WrapDeg(w.yaw - g_orbitYaw0), w.pitch - g_orbitPitch0});
                            g_watchPlan.push_back(w);
                        }
                    }
                    g_sub = 4;
                    g_steps = 0;
                    return;
                }
                case 4: {  // steer toward the current angle (or back to the start)
                    if (!WaitFrames()) return;
                    OrbitPose target = g_orbitReturning ? OrbitPose{0, 0} : g_orbit[g_orbitIdx];
                    float ey = WrapDeg(g_orbitYaw0 + target.yaw - yaw);
                    float ep = g_orbitPitch0 + target.pitch - pitch;
                    g_orbitPitchMin = std::min(g_orbitPitchMin, pitch);
                    g_orbitPitchMax = std::max(g_orbitPitchMax, pitch);
                    bool close = std::fabs(ey) <= kOrbitTolerance && std::fabs(ep) <= kOrbitTolerance;
                    if (close || g_steps >= kOrbitMaxSteps) {
                        if (g_orbitReturning) {
                            char t[120];
                            std::snprintf(t, sizeof t, "orbit: camera steered back to the start (off by %.1f deg yaw, %.1f pitch)", ey, ep);
                            Note(t);
                            finishOrbit();
                            return;
                        }
                        if (!close) ++g_orbitMissed;
                        g_orbitWorstErr = std::max({g_orbitWorstErr, close ? 0.0f : std::fabs(ey), close ? 0.0f : std::fabs(ep)});
                        g_framesLeft = kTurnPoseFrames;  // let the cascades follow
                        g_sub = 5;
                        return;
                    }
                    long dx = std::lround(std::clamp(ey * g_gainX, -600.0f, 600.0f));
                    long dy = std::fabs(ep) > kOrbitTolerance ? std::lround(std::clamp(ep * g_gainY, -300.0f, 300.0f)) : 0;
                    if (!SendMouse(dx, dy)) {
                        OrbitFail("the game window stopped being the active window during the orbit");
                        finishOrbit();
                        return;
                    }
                    ++g_steps;
                    g_framesLeft = kOrbitStepFrames;
                    return;
                }
                case 5:  // at the angle: the frame at the player's settings
                    if (!WaitFrames()) return;
                    if (g_watch) {
                        g_holdTotal = g_holdLeft = g_watchPlan[g_orbitIdx].hold;
                        g_prevLuma = -1;
                        g_prevSetup = fixes::shadows::GetSetupStats();
                        d3d9hook::SetAtlasSize(static_cast<unsigned>(fixes::shadows::GetTestState().usedSize * 2));
                        if (g_watchPlan[g_orbitIdx].gameEyeHalf)
                            if (uintptr_t v = fixes::shadows::LastSetupView(); v && g_watchHw) HwArm(v + 0x14);
                        g_sub = 14;
                        return;
                    }
                    g_orbitBase = Grab(dev);
                    SampleSun(yaw);
                    SampleCascades(g_cascadeFixed, g_orbit[g_orbitIdx]);
                    if (!fixes::shadows::GetFitSnapshot(g_nearSnap)) g_nearSnap = {};
                    if (g_bisect) {
                        float black = g_orbitBase.ok() ? BlackPctAt(g_orbitBase.thumb, kBlackLuma) : 0;
                        g_bisectPassBlack.push_back(black);
                        // Pass 0: every angle (to see the black-out and its edges); later passes: the bad angles.
                        SaveBmp(g_orbitBase.thumb, BisectFile(g_bisectPass, g_orbit[g_orbitIdx]));
                        g_framesLeft = 1;
                        g_sub = 7;
                        return;
                    }
                    if (g_cascadesOnly) {  // and once more with the game's own shadow camera distance
                        fixes::shadows::SetTestGameEye(true);
                        g_framesLeft = kTurnSwitchFrames;
                        g_sub = 8;
                        return;
                    }
                    if (g_shadowsOnly) {
                        OrbitShadowPose(g_orbit[g_orbitIdx]);
                        g_sub = 7;
                        return;
                    }
                    Apply(kFovCheck, 1.0f);
                    g_framesLeft = kTurnSwitchFrames;
                    g_sub = 6;
                    return;
                case 6: {  // main run: the same view at the game's FOV
                    if (!WaitFrames()) return;
                    Capture gameFov = Grab(dev);
                    RestoreAll();
                    OrbitFovPose(g_orbit[g_orbitIdx], gameFov);
                    g_framesLeft = kTurnSwitchFrames;
                    g_sub = 7;
                    return;
                }
                case 8:  // -Cascades: the game's shadow camera distance at this angle, then the fix back on
                    if (!WaitFrames()) return;
                {
                    size_t before = g_cascadeGame.series.size();
                    SampleCascades(g_cascadeGame, g_orbit[g_orbitIdx]);
                    Capture game = Grab(dev);
                    fixes::shadows::SetTestGameEye(false);
                    if (g_orbitBase.ok() && game.ok() && g_cascadeGame.series.size() > before) {
                        const OrbitPose& p = g_orbit[g_orbitIdx];
                        float miss = g_cascadeGame.series.back();
                        float d = RelitBlocksPct(game.thumb, g_orbitBase.thumb, kSceneX0, kSceneY0, kSceneX1, kSceneY1);
                        g_cascadeRelit.push_back(d);
                        // darker with the fix: DarkBlocksPct(ref = game, img = fix)
                        float dn = DarkBlocksPct(game.thumb, g_orbitBase.thumb, kNearX0, kNearY0, kNearX1, kNearY1, 16, 0.75f, 12.0f);
                        float ds = DarkBlocksPct(game.thumb, g_orbitBase.thumb, kSceneX0, kSceneY0, kSceneX1, kSceneY1, 16, 0.75f, 12.0f);
                        g_fixDarkerNear.push_back(dn);
                        g_fixDarkerSceneMax = std::max(g_fixDarkerSceneMax, ds);
                        if (dn > g_fixDarkerNearMax) {
                            g_fixDarkerNearMax = dn;
                            g_fixDarkerPose = p;
                            SaveBmp(game.thumb, "cascades_game_neardark");
                            SaveBmp(g_orbitBase.thumb, "cascades_fix_neardark");
                        }
                        if (miss > kCascadeMissFailPct) {
                            ++g_relitMissAngles;
                            if (d > g_relitMissMax || g_relitMissAngles == 1) {
                                g_relitMissMax = d;
                                g_relitMissPct = miss;
                                g_relitWorstPose = p;
                                SaveBmp(game.thumb, "cascades_game_worst");
                                SaveBmp(g_orbitBase.thumb, "cascades_fix_worst");
                            }
                        } else {
                            ++g_relitCoveredAngles;
                            g_relitCoveredMax = std::max(g_relitCoveredMax, d);
                        }
                    }
                }
                    // and the near plane pulled back, then no caster at all, at this angle
                    fixes::shadows::SetTestPullNear(true);
                    g_framesLeft = kTurnSwitchFrames;
                    g_sub = 9;
                    return;
                case 14: {  // watch: one frame of the hold
                    const WatchPose& w = g_watchPlan[g_orbitIdx];
                    if (w.gameEyeHalf && g_holdLeft == g_holdTotal / 2) {
                        fixes::shadows::SetTestGameEye(true);
                    }
                    // A capture every 4th frame only: one every frame halves the frame rate (the user plays at 60).
                    const int fi = g_holdTotal - g_holdLeft;
                    if (w.gameEyeHalf && g_hwAddr.load() && fi == 60) {  // who reads the flag: 3 frames of read/write hits
                        uintptr_t a = g_hwAddr.load();
                        HwArm(0);
                        logger::Info("GfxTest: watch: writes to the view flag so far: {}", HwHitsText());
                        for (auto& h : g_hwHits) h.rip = 0, h.count = 0;
                        HwArm(a, true);
                    } else if (w.gameEyeHalf && g_hwAddr.load() && fi == 63) {
                        uintptr_t a = g_hwAddr.load();
                        HwArm(0);
                        logger::Info("GfxTest: watch: reads and writes of the view flag in 3 frames: {}", HwHitsText());
                        for (auto& h : g_hwHits) h.rip = 0, h.count = 0;
                        HwArm(a);
                    }
                    if (g_watchMove && w.gameEyeHalf) {  // "move": a slow turn back and forth round the pose, as a player looks round
                        long mx = (fi / 90) % 2 ? 3 : -3, my = (fi / 45) % 2 ? 2 : -2;
                        SendMouse(mx, my);
                    }
                    Capture c;
                    if (fi % 4 == 0) c = Grab(dev);
                    WatchFrame(c, g_orbit[g_orbitIdx]);
                    if (--g_holdLeft > 0) return;
                    fixes::shadows::SetTestGameEye(false);
                    if (g_hwAddr.load()) {
                        HwArm(0);
                        logger::Info("GfxTest: watch: writes to the view flag during the hold: {}", HwHitsText());
                    }
                    g_framesLeft = 1;
                    g_sub = 7;
                    return;
                }
                case 11: {  // mount key up, then wait for Despair
                    if (!WaitFrames()) return;
                    int vk = fixes::keybinds::BoundKey(0x1D);
                    INPUT in{};
                    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
                    in.type = INPUT_KEYBOARD;
                    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
                    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | KEYEVENTF_KEYUP;
                    input::Send(in);
                    g_framesLeft = 240;
                    g_sub = 12;
                    return;
                }
                case 12:
                    if (!WaitFrames()) return;
                    g_sub = 0;
                    return;
                case 9:  // -Cascades: the near plane pulled back at this angle
                    if (!WaitFrames()) return;
                    g_nearPullCap = Grab(dev);
                    fixes::shadows::SetTestPullNear(false);
                    fixes::shadows::SetTestNoCasters(true);
                    g_framesLeft = kTurnSwitchFrames;
                    g_sub = 10;
                    return;
                case 10: {  // -Cascades: no sun shadows (the reference), then the angle's sun shadow measures
                    if (!WaitFrames()) return;
                    Capture unlit = Grab(dev);
                    fixes::shadows::SetTestNoCasters(false);
                    if (g_orbitBase.ok() && g_nearPullCap.ok() && unlit.ok()) {
                        const Image &base = g_orbitBase.thumb, &pull = g_nearPullCap.thumb, &un = unlit.thumb;
                        NearSample n{g_orbit[g_orbitIdx]};
                        n.shade = ShadeBlocks(un, base);
                        n.shadePull = ShadeBlocks(un, pull);
                        float lu = SceneLuma(un);
                        n.drop = lu > 0 ? 100.0f * (1.0f - SceneLuma(base) / lu) : 0;
                        n.dropPull = lu > 0 ? 100.0f * (1.0f - SceneLuma(pull) / lu) : 0;
                        n.clipped = ShadeBlocks(base, pull);
                        n.noise = ShadeBlocks(pull, base);
                        float worst = -1e9f;
                        for (auto& o : g_near) worst = std::max(worst, o.clipped - o.noise);
                        const std::string pre = g_fov1Pass ? "x1_near_" : "near_";
                        if (g_near.empty() || n.clipped - n.noise > worst) {
                            SaveBmp(base, pre + "rendered_worst");
                            SaveBmp(pull, pre + "pulled_worst");
                            SaveBmp(un, pre + "unlit_worst");
                        }
                        const std::string tag = pre + OrbitTag(n.p);
                        SaveBmp(base, tag + "_rendered");
                        SaveBmp(pull, tag + "_pulled");
                        SaveBmp(un, tag + "_unlit");
                        g_near.push_back(n);
                        LogNearAngle(n);
                    }
                    g_framesLeft = kTurnSwitchFrames;
                    g_sub = 7;
                    return;
                }
                default:  // next angle
                    if (!WaitFrames()) return;
                    g_steps = 0;
                    g_sub = 4;
                    if (++g_orbitIdx >= g_orbit.size()) {
                        if (g_bisect && !g_orbitReturning && BisectPassDone()) {
                            g_framesLeft = kTurnPoseFrames;  // the new pass's settings settle while steering
                            return;
                        }
                        g_orbitReturning = true;
                    }
                    return;
            }
        }
        case Phase::Finish:
            Finish();
            return;
        default:
            return;
    }
}

void OnPresent(IDirect3DDevice9* dev) {
    if (dev && g_phase != Phase::Done) Tick(dev);
}
}  // namespace

void InstallEarly(const std::wstring& gameDir) {
    std::string text;
    if (FILE* f = _wfopen((gameDir + L"DS2Fix_gfxtest").c_str(), L"rb")) {
        char buf[4096];
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        text = buf;
        std::fclose(f);
    }
    if (text.find("watch") != std::string::npos) d3d9hook::EnableAtlasCounting();
}

void Install(const std::wstring& gameDir) {
    g_dir = gameDir;
    g_flag = gameDir + L"DS2Fix_gfxtest";
    if (GetFileAttributesW(g_flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;  // normal play: nothing registered
    g_outRoot = g_outDir = gameDir + L"DS2Fix_gfxtest_captures\\";
    // Mode words and delay= anywhere outside "place=" lines; one place per "place=<name>[ shadow]: <commands>" line.
    std::string head;
    if (FILE* f = _wfopen(g_flag.c_str(), L"rb")) {
        char line[1024];
        while (std::fgets(line, sizeof line, f)) {
            std::string l = line;
            if (l.rfind("\xEF\xBB\xBF", 0) == 0) l.erase(0, 3);
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            if (l.rfind("place=", 0) != 0) {
                head += l + "\n";
                continue;
            }
            size_t colon = l.find(':');
            Place pl;
            std::string name = l.substr(6, colon == std::string::npos ? std::string::npos : colon - 6);
            if (name.size() > 7 && name.compare(name.size() - 7, 7, " shadow") == 0) {
                pl.shadowOnly = true;
                name.resize(name.size() - 7);
            }
            for (char& c : name)
                if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) c = '_';
            pl.name = name.empty() ? "place" + std::to_string(g_places.size() + 1) : name;
            if (colon != std::string::npos) {
                pl.cmds = l.substr(colon + 1);
                size_t a = pl.cmds.find_first_not_of(" \t");
                pl.cmds = a == std::string::npos ? "" : pl.cmds.substr(a);
            }
            g_places.push_back(std::move(pl));
        }
        std::fclose(f);
    }
    const char* buf = head.c_str();
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_startDelay = d;
    }
    if (const char* s = std::strstr(buf, "nearpull=")) fixes::shadows::SetTestNearPull(static_cast<float>(std::atof(s + 9)));
    g_cascadesOnly = std::strstr(buf, "cascades") != nullptr;
    g_cascadeFov1 = g_cascadesOnly && std::strstr(buf, "fov1") != nullptr;
    g_mount = std::strstr(buf, "mount") != nullptr;
    g_shadowsOnly = g_cascadesOnly || std::strstr(buf, "shadows") != nullptr;
    g_watch = std::strstr(buf, "watch") != nullptr;
    g_watchMove = std::strstr(buf, " move") != nullptr;
    g_watchHw = std::strstr(buf, "hwwatch") != nullptr;     // the data breakpoint on the view's zone type
    if (g_watch) {
        if (const char* h = std::strstr(buf, "hold=")) g_watchHold = std::clamp(std::atoi(h + 5), 10, 6000);
        bool sweep = std::strstr(buf, "sweep") != nullptr;
        for (const char* q = std::strstr(buf, "pose="); q; q = std::strstr(q + 5, "pose=")) {
            float y = 0, pt = 0;
            if (std::sscanf(q + 5, "%f,%f", &y, &pt) != 2) continue;
            if (sweep)
                for (float sp = 0; sp >= -60.0f; sp -= 3.0f) g_watchAbs.push_back({y, sp, 20, false});
            g_watchAbs.push_back({y, pt, g_watchHold, true});
        }
        if (g_watchAbs.empty()) g_watch = false;
        else g_cascadesOnly = false, g_cascadeFov1 = false, g_shadowsOnly = true;  // the watch replaces the orbit's checks
    }
    g_bisect = std::strstr(buf, "bisect") != nullptr;
    g_bisectBaselineOnly = std::strstr(buf, "bisect-baseline") != nullptr;
    if (!g_places.empty() && (g_shadowsOnly || g_bisect)) g_places.clear();  // those modes stay at the start spot
    g_placeReady = g_places.empty();
    // The places move Death with the dev toolkit: saves are redirected from the start, before the Continue autosave.
    if (!g_places.empty()) fixes::savebackup::SetDevGuard(true, "graphics test at places");
    d3d9hook::AddListener(&OnPresent, nullptr);
    fixes::framelimiter::AddTickListener(&OnGameTick);
    logger::Info("GfxTest: DS2Fix_gfxtest found, the graphics self-test runs once in gameplay{}{}",
                 g_cascadesOnly ? " (sun cascade coverage only)" : g_shadowsOnly ? " (shadow map state only)" : "",
                 g_places.empty() ? "" : ", at " + std::to_string(g_places.size()) + " place(s)");
}
}  // namespace gfxtest
