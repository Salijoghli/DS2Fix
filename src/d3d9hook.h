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
}  // namespace d3d9hook
