#pragma once
// Shared Direct3D 9 hooks. The game renders with D3D9 (Direct3DCreate9 at 0x14074E2E1). We wrap
// Direct3DCreate9 (exe import), then IDirect3D9::CreateDevice and IDirect3DDevice9::Reset / Present.
// Borderless uses them to force a windowed device; the overlay uses them to draw the menu.

#include <string>

struct IDirect3D9;
struct IDirect3DDevice9;
struct IDirect3DTexture9;
struct IDirect3DBaseTexture9;
struct HWND__;
struct _D3DPRESENT_PARAMETERS_;
struct tagRECT;

namespace d3d9hook {
// Import hook; must run from DllMain before the game creates its device.
void InstallEarly();

// Renderer option (fixes/renderer.cpp), before the game's Direct3DCreate9: `fn` is asked for the IDirect3D9 first (once,
// on the game's thread); nullptr from it = the imported Direct3DCreate9. If CreateDevice fails on the object it gave,
// `onFailed` is told and the device is made with the imported d3d9.dll instead.
void SetCreateProvider(IDirect3D9* (*fn)(unsigned sdk), void (*onFailed)(long hr));
// The d3d9.dll the game's device came from (full path; empty before it exists), and the last CreateDevice result
// (1 before the first call).
std::wstring DeviceModule();
long CreateDeviceResult();

// Set by borderless before the device is created: present parameters are forced to windowed.
void SetForceWindowed(bool on);

// Set by borderless: runs on the present parameters right before CreateDevice / Reset (after the windowed change
// above), with the device window. May change them.
void SetPresentParamsFilter(void (*fn)(_D3DPRESENT_PARAMETERS_* pp, HWND__* window));
// Set by borderless: asked at every Present the game makes with no source / destination rectangle; returning true
// presents the back buffer into `dest` (client pixels of the device window) instead of the whole client area.
void SetPresentDest(bool (*fn)(tagRECT* dest));
// The back buffer size of the last successful CreateDevice / Reset (false before the device exists).
bool BackBufferSize(unsigned& w, unsigned& h);
// The present parameters in effect (as passed to the last successful CreateDevice / Reset, after DS2Fix's changes)
// and counters. For the live VSync / Fullscreen changes (fixes/displaymode.cpp) and the resolution probe.
struct PresentState {
    bool valid = false;           // a device exists
    unsigned interval = 0;        // PresentationInterval (D3DPRESENT_INTERVAL_*)
    unsigned swapEffect = 0;      // D3DSWAPEFFECT_*
    unsigned backBufferCount = 0;
    bool windowed = false;        // Windowed (false = exclusive fullscreen)
    int resetsOk = 0, resetsFailed = 0;
    unsigned long long presents = 0;  // Present calls so far
};
PresentState GetPresentState();

// Callbacks (set by the overlay).
struct Callbacks {
    void (*onDeviceCreated)(IDirect3DDevice9* device, HWND__* window) = nullptr;
    void (*onBeforeReset)() = nullptr;
    void (*onAfterReset)(IDirect3DDevice9* device) = nullptr;
    void (*onPresent)(IDirect3DDevice9* device) = nullptr;
};
void SetCallbacks(const Callbacks& cb);

// Called on the game's thread when it calls CreateDevice, before the device exists, i.e. before the renderer
// creates its resources. For code hooks that must be in place by then.
void SetBeforeCreateDevice(void (*fn)());
// Extra listeners (e.g. post effects drawn before the overlay). Present listeners run before the overlay draws;
// before-reset listeners must release D3DPOOL_DEFAULT resources and state blocks. Safe to call from any thread.
void AddListener(void (*onPresent)(IDirect3DDevice9* device), void (*onBeforeReset)());
// Called (on whatever thread creates it) for every render-target texture the game creates, after it was created. Used
// by the post effects to find the engine's depth buffer. One listener; set it before the device is created.
// format / pool: D3DFORMAT / D3DPOOL values.
void SetRenderTargetTextureListener(void (*fn)(IDirect3DTexture9* tex, unsigned width, unsigned height, unsigned long usage,
                                               int format, int pool));

// Graphics self-test only (DS2Fix_gfxtest "watch"; call before the device exists): counts, per frame, the draw calls
// and clears made while a square depth surface of `atlasSize` (the sun cascades' shadow atlas) is bound. Hooks
// DrawPrimitive / DrawIndexedPrimitive / Clear on the device only when enabled.
void EnableAtlasCounting();
// Test only (graphics bisects; needs atlas counting and SetAtlasSize): sun shadow atlas draws left out, by their index
// in the frame's atlas draws [from, to) (from = to: none) or by the bound pixel shader (up to 8; n = 0: none).
// PsSkipped counts the draws left out so far.
void SetAtlasSkip(int from, int to);
void SetPsSkip(const uintptr_t* list, int n);
uint32_t PsSkipped();
// Draw filter for fixes (one; set before the device exists): `before` runs ahead of every DrawPrimitive /
// DrawIndexedPrimitive on the render thread and returns true when it changed device state, then `after` runs once the
// draw is made to put it back. Setting it also keeps the textures bound per stage and the pixel shader constants.
void SetDrawFilter(bool (*before)(IDirect3DDevice9* device), void (*after)(IDirect3DDevice9* device));
// Diagnostic observer (one; needs a draw filter set so the draw hooks exist): every DrawPrimitive / DrawIndexedPrimitive
// with its arguments, before the draw, on the render thread.
void SetDrawObserver(void (*fn)(IDirect3DDevice9* device, int base, unsigned start, unsigned count, bool indexed));
// The texture bound on a stage / a pixel shader constant (4 floats) as last set; render thread, with a draw filter set.
IDirect3DBaseTexture9* BoundTexture(unsigned stage);
const float* PsConstant(unsigned reg);
void SetAtlasSize(unsigned atlasSize);
struct AtlasFrame {
    unsigned long long frame;  // Present count the numbers belong to (the frame before it)
    int draws, clears, binds;  // draw calls / clears with the atlas bound, times it was bound
};
AtlasFrame LastAtlasFrame();

// Anisotropic filtering ([Graphics] Anisotropy, anisologic.h). SetTexture and SetSamplerState are always hooked; level
// 0 = the game's own filtering (nothing changed), 2..16 = MINFILTER LINEAR -> ANISOTROPIC at that level on samplers
// with a world texture bound (clamped to the device's MaxAnisotropy). Live, any thread.
void SetAnisotropy(int level);
// DS2Fix's own drawing (post effects, the overlay): SetTexture / SetSamplerState calls made on this thread while one is
// alive pass straight through and are not tracked; the pass puts the device state back with a state block.
// Present listeners run inside one already.
struct OwnDrawScope {
    OwnDrawScope();
    ~OwnDrawScope();
    OwnDrawScope(const OwnDrawScope&) = delete;
    OwnDrawScope& operator=(const OwnDrawScope&) = delete;
};
// For the log and the graphics self-test. Counters only grow.
struct AnisoState {
    int requested = 0, level = 0;          // the setting, and what the device gets (0 = Game / not supported)
    unsigned capsMax = 0;                  // device MaxAnisotropy (0 before the device exists)
    bool capsMinAniso = false;             // device can minify anisotropically
    unsigned long long binds[6] = {};      // SetTexture calls by anisologic::Class (index 0 = no texture)
    unsigned long long forced = 0;         // sampler states set to ANISOTROPIC by DS2Fix
    unsigned stagesWorld = 0;              // bit per stage that had a world texture bound
    unsigned stagesForced = 0;             // bit per stage DS2Fix set to ANISOTROPIC
    // Last read-back of the device's sampler states (RequestAnisoReadback), all 16 stages at one world SetTexture:
    unsigned long long readbacks = 0;      // completed read-backs
    int rbWorldAniso = 0;                  // stages with a world texture and MINFILTER ANISOTROPIC at the level
    int rbWorldOther = 0;                  // stages with a world texture and another filter (the game's POINT, or a miss)
    int rbWorldMissed = 0;                 // of those: the game asked LINEAR but the device isn't anisotropic (a miss)
    int rbOtherAniso = 0;                  // stages with a non-world texture that are anisotropic (should be 0)
    int rbOtherKept = 0;                   // stages with a non-world texture at the game's own filter
    int rbCacheMismatch = 0;               // stages whose device state differs from what the hook last set
    unsigned rbMaxAniso = 0;               // MAXANISOTROPY read on an anisotropic world stage
};
AnisoState GetAnisoState();
void RequestAnisoReadback();  // read back at the next world-texture SetTexture on the render thread

// Render scale ([Graphics] RenderScale, renderscalelogic.h): the 3D scene drawn at a fraction of the screen size.
// While a scale below 100 % is in effect:
//   - the render-target textures the game creates at exactly the back buffer's size (its screen targets) are created at
//     the scene size instead (tagged with the full size they stand in for);
//   - viewports, scissor rectangles, clear rectangles and StretchRect rectangles the game gives in full-size pixels on
//     such a target are scaled to it;
//   - inside the main view render (ViewScope) the back buffer is replaced by a scene-sized "proxy" texture (the
//     engine's ScreenDimensions shader constant follows the real target size by itself);
//   - at the end of the view render the proxy is upscaled onto the back buffer (postfx's FSR passes, or a bilinear
//     StretchRect), so the HUD and menus draw at the full size;
//   - outside the view render (the inventory's paper doll) a scaled target the game binds is swapped for a full-size
//     stand-in and its ScreenDimensions constant put back to the full size: those passes draw as at 100 %.
// The scale applies when the game creates its screen targets: at device creation and at every Reset. A change asks
// the game for a device reset (fixes/displaymode.cpp).
void SetRenderScale(int pct);
int RenderScaleWanted();
int RenderScaleApplied();  // the scale of the screen targets in use (100 = full size)
// The main view render (render thread; postfx's detour of it). Calls the game's view render inside it.
class ViewScope {
public:
    explicit ViewScope(IDirect3DDevice9* dev);
    ~ViewScope();  // a proxy picture nobody upscaled: bilinear StretchRect onto the back buffer, which is then bound
    // The scene-sized picture the game drew in this scope (nullptr when it drew straight into the back buffer).
    IDirect3DTexture9* Proxy() const;
    // The caller has put the proxy's picture into the back buffer and bound the back buffer.
    void Resolved();
    ViewScope(const ViewScope&) = delete;
    ViewScope& operator=(const ViewScope&) = delete;

private:
    IDirect3DDevice9* dev_;
    bool outer_;
};
struct RenderScaleState {
    int wanted = 100, applied = 100;
    unsigned sceneW = 0, sceneH = 0;              // the proxy's size (0 before the first scaled frame)
    unsigned long long targetsScaled = 0;          // game screen targets created at the scene size
    unsigned long long proxyFrames = 0;            // view renders that drew into the proxy
    unsigned long long fallbacks = 0;              // proxies put on the back buffer by the bilinear fallback
    unsigned long long viewports = 0, scissors = 0, rects = 0;  // game values scaled
    unsigned long long scaledOutside = 0;          // scaled targets the game bound outside the view render
    unsigned long long twinBinds = 0, dimsPatched = 0;  // their full-size stand-ins bound; screen size constants put back
};
RenderScaleState GetRenderScaleState();
// Logs the device calls of the next scaled view render (and the targets bound after it until Present), once. The first
// scaled view render of a session is traced anyway.
void RequestRenderScaleTrace();
void SetTestViewportFix(bool on);  // test only (dev sw=rsview): gViewport of the scaled targets left as the engine sets it
}  // namespace d3d9hook
