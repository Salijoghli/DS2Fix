#include "d3d9hook.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <format>
#include <string>

#include "anisologic.h"
#include "diag/perf.h"
#include "iat.h"
#include "log.h"

namespace d3d9hook {
namespace {
using Direct3DCreate9_t = IDirect3D9*(WINAPI*)(UINT);
using CreateDevice_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*,
                                                   IDirect3DDevice9**);
using Reset_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);
using Present_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
using EndScene_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*);
using SetDepthStencil_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*);
using CreateTexture_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL,
                                                    IDirect3DTexture9**, HANDLE*);

constexpr int kD3D9CreateDevice = 16;  // IDirect3D9
constexpr int kDeviceReset = 16;       // IDirect3DDevice9
constexpr int kDevicePresent = 17;
constexpr int kDeviceCreateTexture = 23;
constexpr int kDeviceSetDepthStencil = 39;
constexpr int kDeviceEndScene = 42;
constexpr int kDeviceClear = 43;
constexpr int kDeviceDrawPrimitive = 81;
constexpr int kDeviceDrawIndexedPrimitive = 82;
constexpr int kDeviceSetTexture = 65;
constexpr int kDeviceSetPixelShaderConstantF = 109;
constexpr int kDeviceSetSamplerState = 69;

using Clear_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD);
using DrawPrimitive_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
using DrawIndexedPrimitive_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
Clear_t g_Clear;
DrawPrimitive_t g_DrawPrimitive;
DrawIndexedPrimitive_t g_DrawIndexedPrimitive;
using SetTexture_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, IDirect3DBaseTexture9*);
using SetPsConstF_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, UINT, const float*, UINT);
SetTexture_t g_SetTexture;
SetPsConstF_t g_SetPsConstF;
// Draw filter (fixes; set before the device exists): the textures bound on stages 0..15 and the pixel shader
// constants c0..c255 as last set, kept by the render thread.
bool (*g_drawBefore)(IDirect3DDevice9*) = nullptr;
void (*g_drawObserver)(IDirect3DDevice9*, int, unsigned, unsigned, bool) = nullptr;
void (*g_drawAfter)(IDirect3DDevice9*) = nullptr;
IDirect3DBaseTexture9* g_boundTex[16] = {};
float g_psConst[256][4] = {};

// ---- anisotropic filtering (anisologic.h)
using SetSamplerState_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, D3DSAMPLERSTATETYPE, DWORD);
SetSamplerState_t g_SetSamplerState;
thread_local int t_own = 0;  // DS2Fix's own drawing on this thread (OwnDrawScope)
std::atomic<int> g_afRequested{0}, g_afLevel{0};
std::atomic<unsigned> g_afCapsMax{0};
std::atomic<bool> g_afCapsMinAniso{false}, g_afReadback{false};
// Per pixel sampler 0..15, render thread: what the game set (MINFILTER, MAXANISOTROPY; the D3D9 defaults after
// creation and Reset), what DS2Fix put on the device, and the class of the texture bound there.
struct AfSampler {
    DWORD gameMin = D3DTEXF_POINT, gameAniso = 1;
    DWORD appliedMin = D3DTEXF_POINT, appliedAniso = 1;
    uint8_t cls = 0;  // anisologic::Class, 0 = no texture
};
AfSampler g_af[16];
std::atomic<unsigned long long> g_afBinds[anisologic::kClassCount]{}, g_afForced{0}, g_afReadbacks{0};
std::atomic<unsigned> g_afStagesWorld{0}, g_afStagesForced{0};
std::atomic<int> g_rbWorldAniso{0}, g_rbWorldOther{0}, g_rbWorldMissed{0}, g_rbOtherAniso{0}, g_rbOtherKept{0},
    g_rbCacheMismatch{0};
std::atomic<unsigned> g_rbMaxAniso{0};
// The class is tagged on the texture itself (private data), so a pointer reused by a new texture can't inherit it.
constexpr GUID kAfClassGuid = {0x5d2f1a3c, 0x7b41, 0x4c2e, {0x9a, 0x61, 0x3e, 0x0b, 0x52, 0xd4, 0x8f, 0x17}};

uint8_t ClassOf(IDirect3DBaseTexture9* tex) {
    if (!tex) return 0;
    uint8_t cls = 0;
    DWORD size = sizeof cls;
    if (SUCCEEDED(tex->GetPrivateData(kAfClassGuid, &cls, &size)) && size == sizeof cls && cls) return cls;
    D3DRESOURCETYPE type = tex->GetType();
    unsigned levels = tex->GetLevelCount();
    unsigned long usage = 0;
    if (type == D3DRTYPE_TEXTURE) {
        D3DSURFACE_DESC d{};
        if (SUCCEEDED(static_cast<IDirect3DTexture9*>(tex)->GetLevelDesc(0, &d))) usage = d.Usage;
    }
    cls = anisologic::Classify(static_cast<int>(type), levels, usage);
    tex->SetPrivateData(kAfClassGuid, &cls, sizeof cls, 0);
    return cls;
}

// Puts what the stage should have on the device (only what differs from what DS2Fix last set).
void AfSync(IDirect3DDevice9* dev, DWORD stage, int level) {
    AfSampler& a = g_af[stage];
    anisologic::Want w = anisologic::For(a.gameMin, a.gameAniso, a.cls == anisologic::kWorld, level);
    if (w.maxAniso != a.appliedAniso) {
        g_SetSamplerState(dev, stage, D3DSAMP_MAXANISOTROPY, w.maxAniso);
        a.appliedAniso = w.maxAniso;
    }
    if (w.minFilter != a.appliedMin) {
        g_SetSamplerState(dev, stage, D3DSAMP_MINFILTER, w.minFilter);
        a.appliedMin = w.minFilter;
        if (w.minFilter == D3DTEXF_ANISOTROPIC && a.gameMin != D3DTEXF_ANISOTROPIC) {
            g_afForced.fetch_add(1, std::memory_order_relaxed);
            g_afStagesForced.fetch_or(1u << stage, std::memory_order_relaxed);
        }
    }
}

// The device's sampler states of all 16 stages against the texture classes and what the hook set (graphics self-test).
void AfReadback(IDirect3DDevice9* dev, int level) {
    int worldAniso = 0, worldOther = 0, worldMissed = 0, otherAniso = 0, otherKept = 0, mismatch = 0;
    unsigned maxAniso = 0;
    for (DWORD s = 0; s < 16; ++s) {
        const AfSampler& a = g_af[s];
        if (!a.cls) continue;
        DWORD mn = 0, an = 0;
        if (FAILED(dev->GetSamplerState(s, D3DSAMP_MINFILTER, &mn)) || FAILED(dev->GetSamplerState(s, D3DSAMP_MAXANISOTROPY, &an))) return;
        if (mn != a.appliedMin || an != a.appliedAniso) ++mismatch;
        if (a.cls == anisologic::kWorld) {
            if (mn == D3DTEXF_ANISOTROPIC) ++worldAniso, maxAniso = std::max<unsigned>(maxAniso, an);
            else {
                ++worldOther;
                if (level >= 2 && a.gameMin == D3DTEXF_LINEAR) ++worldMissed;
            }
        } else if (mn == D3DTEXF_ANISOTROPIC && a.gameMin != D3DTEXF_ANISOTROPIC) {
            ++otherAniso;
        } else {
            ++otherKept;
        }
    }
    g_rbWorldAniso = worldAniso, g_rbWorldOther = worldOther, g_rbWorldMissed = worldMissed;
    g_rbOtherAniso = otherAniso, g_rbOtherKept = otherKept, g_rbCacheMismatch = mismatch, g_rbMaxAniso = maxAniso;
    g_afReadbacks.fetch_add(1);
}

void AfResetState() {
    for (auto& a : g_af) a = AfSampler{};
}
// Sun atlas counting (graphics self-test): render thread writes, Present publishes.
bool g_atlasCounting = false;
std::atomic<unsigned> g_atlasSize{0};
bool g_atlasBound = false;
int g_atlasDraws = 0, g_atlasClears = 0, g_atlasBinds = 0;
std::atomic<int> g_pubDraws{0}, g_pubClears{0}, g_pubBinds{0};
std::atomic<unsigned long long> g_pubFrame{0};
Direct3DCreate9_t g_Direct3DCreate9;
CreateDevice_t g_CreateDevice;
Reset_t g_Reset;
Present_t g_Present;
CreateTexture_t g_CreateTexture;
EndScene_t g_EndScene;
SetDepthStencil_t g_SetDepthStencil;
std::atomic<void (*)(IDirect3DTexture9*, unsigned, unsigned, unsigned long, int, int)> g_onRenderTarget{nullptr};
bool g_forceWindowed = false;
void (*g_paramsFilter)(D3DPRESENT_PARAMETERS*, HWND) = nullptr;
bool (*g_presentDest)(RECT*) = nullptr;
std::atomic<unsigned> g_bbW{0}, g_bbH{0};
// The present parameters in effect (last successful CreateDevice / Reset) and counters (see PresentState).
std::atomic<unsigned> g_interval{0}, g_swap{0}, g_count{0};
std::atomic<bool> g_windowed{false}, g_haveParams{false};
std::atomic<int> g_resetsOk{0}, g_resetsFailed{0};
std::atomic<uint64_t> g_presents{0};
UINT g_loweredCount = 0;  // the game's back buffer count while COPY gets 1 (render thread)
HWND g_deviceWindow = nullptr;
Callbacks g_cb;
void (*g_beforeCreateDevice)() = nullptr;
// Renderer option: another Direct3DCreate9 (DXVK) asked first, and the object it gave (CreateDevice falls back to the
// imported d3d9.dll when it fails there).
IDirect3D9* (*g_provider)(unsigned) = nullptr;
void (*g_onProviderFailed)(long) = nullptr;
bool g_providerOff = false;     // it failed: the imported Direct3DCreate9 from then on
void** g_providerVtbl = nullptr;  // its IDirect3D9 vtable, and that vtable's own CreateDevice
CreateDevice_t g_CreateDeviceProvider;
UINT g_sdk = D3D_SDK_VERSION;
std::atomic<long> g_createHr{1};  // 1 = no CreateDevice yet
wchar_t g_deviceModule[MAX_PATH];
std::atomic<bool> g_haveDeviceModule{false};

std::wstring ModuleOf(const void* address) {
    HMODULE mod = nullptr;
    wchar_t path[MAX_PATH] = {};
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(address), &mod))
        GetModuleFileNameW(mod, path, MAX_PATH);
    return path;
}
std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

struct Listener {
    void (*onPresent)(IDirect3DDevice9*);
    void (*onBeforeReset)();
};
constexpr int kMaxListeners = 12;
Listener g_listeners[kMaxListeners];
std::atomic<int> g_listenerCount{0};

void* SwapVtable(void* object, int slot, void* replacement) {
    void** vtbl = *reinterpret_cast<void***>(object);
    void* original = vtbl[slot];
    if (original == replacement) return nullptr;
    DWORD old;
    VirtualProtect(&vtbl[slot], sizeof(void*), PAGE_READWRITE, &old);
    vtbl[slot] = replacement;
    VirtualProtect(&vtbl[slot], sizeof(void*), old, &old);
    return original;
}

// Returns true if the game asked for exclusive fullscreen.
bool MakeWindowed(D3DPRESENT_PARAMETERS* pp) {
    bool wasFullscreen = !pp->Windowed;
    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;  // must be 0 when windowed
    return wasFullscreen;
}

void NoteBackBuffer(const D3DPRESENT_PARAMETERS* pp) {
    g_bbW.store(pp->BackBufferWidth);
    g_bbH.store(pp->BackBufferHeight);
    g_interval.store(pp->PresentationInterval);
    g_swap.store(static_cast<unsigned>(pp->SwapEffect));
    g_count.store(pp->BackBufferCount);
    g_windowed.store(pp->Windowed != FALSE);
    g_haveParams.store(true);
}

// D3DSWAPEFFECT_COPY allows one back buffer. The game creates its device with two in exclusive fullscreen with V-sync
// on, and its own fullscreen -> windowed switch (Reset with COPY, never used in the shipped game before DS2Fix made
// Fullscreen live) keeps that count: the Reset would fail with D3DERR_INVALIDCALL and the game would retry it every
// frame. The present parameters are the game's own (renderer +0x150), so the count is put back when the swap effect
// is no longer COPY. Before / after the borderless filter (which uses COPY with one back buffer itself).
void RestoreBufferCount(D3DPRESENT_PARAMETERS* pp) {
    if (g_loweredCount && pp->SwapEffect != D3DSWAPEFFECT_COPY) {
        pp->BackBufferCount = g_loweredCount;
        g_loweredCount = 0;
    }
}
void LimitCopyBuffers(D3DPRESENT_PARAMETERS* pp) {
    if (pp->SwapEffect == D3DSWAPEFFECT_COPY && pp->BackBufferCount > 1) {
        logger::Info("D3D9: swap effect COPY with {} back buffers (not allowed): 1", pp->BackBufferCount);
        g_loweredCount = pp->BackBufferCount;
        pp->BackBufferCount = 1;
    }
}

const char* IntervalName(unsigned i) {
    switch (i) {
        case D3DPRESENT_INTERVAL_DEFAULT: return "default";
        case D3DPRESENT_INTERVAL_ONE: return "ONE (v-sync)";
        case D3DPRESENT_INTERVAL_TWO: return "TWO";
        case D3DPRESENT_INTERVAL_IMMEDIATE: return "IMMEDIATE (no v-sync)";
        default: return "other";
    }
}

std::string ParamsText(const D3DPRESENT_PARAMETERS* pp) {
    return std::format("swap effect {}, {} back buffer(s), present interval {}", static_cast<int>(pp->SwapEffect),
                       pp->BackBufferCount, IntervalName(pp->PresentationInterval));
}

HRESULT STDMETHODCALLTYPE HookReset(IDirect3DDevice9* device, D3DPRESENT_PARAMETERS* pp) {
    bool fs = g_forceWindowed && pp && MakeWindowed(pp);
    if (pp) RestoreBufferCount(pp);
    if (pp && g_paramsFilter) g_paramsFilter(pp, pp->hDeviceWindow ? pp->hDeviceWindow : g_deviceWindow);
    if (pp) LimitCopyBuffers(pp);
    for (int i = 0, n = g_listenerCount.load(); i < n; ++i)
        if (g_listeners[i].onBeforeReset) g_listeners[i].onBeforeReset();
    if (g_cb.onBeforeReset) g_cb.onBeforeReset();
    diag::perf::OnBeforeReset();
    HRESULT hr = g_Reset(device, pp);
    if (pp)
        logger::Info("D3D9: device reset {}x{} {}; {} -> {:#x}", pp->BackBufferWidth, pp->BackBufferHeight,
                     std::string(g_forceWindowed ? (fs ? "windowed (game asked for fullscreen)" : "windowed")
                                                 : (pp->Windowed ? "windowed" : "fullscreen")),
                     ParamsText(pp), static_cast<uint32_t>(hr));
    if (SUCCEEDED(hr) && pp) NoteBackBuffer(pp);
    if (SUCCEEDED(hr)) AfResetState();  // Reset puts every sampler state back to the defaults
    (SUCCEEDED(hr) ? g_resetsOk : g_resetsFailed).fetch_add(1);
    if (SUCCEEDED(hr) && g_cb.onAfterReset) g_cb.onAfterReset(device);
    return hr;
}

HRESULT STDMETHODCALLTYPE HookPresent(IDirect3DDevice9* device, const RECT* src, const RECT* dst, HWND wnd,
                                      const RGNDATA* dirty) {
    g_presents.fetch_add(1, std::memory_order_relaxed);
    if (g_atlasCounting) {
        g_pubDraws.store(g_atlasDraws), g_pubClears.store(g_atlasClears), g_pubBinds.store(g_atlasBinds);
        g_pubFrame.store(g_presents.load());
        g_atlasDraws = g_atlasClears = g_atlasBinds = 0;
    }
    {
        diag::perf::CpuScope scope(diag::perf::kOurPresent);
        OwnDrawScope own;  // DS2Fix's drawing: not the game's sampler states
        for (int i = 0, n = g_listenerCount.load(); i < n; ++i)
            if (g_listeners[i].onPresent) g_listeners[i].onPresent(device);
        if (g_cb.onPresent) g_cb.onPresent(device);
        diag::perf::OnPresent(device);  // GPU timing frame boundary
    }
    RECT fit;
    if (!src && !dst && g_presentDest && g_presentDest(&fit)) dst = &fit;  // back buffer smaller than the window
    diag::perf::CpuScope scope(diag::perf::kPresent);
    return g_Present(device, src, dst, wnd, dirty);
}

HRESULT STDMETHODCALLTYPE HookEndScene(IDirect3DDevice9* device) {
    diag::perf::OnEndScene();
    diag::perf::CpuScope scope(diag::perf::kEndScene);
    return g_EndScene(device);
}

// Shadow map spans for the GPU timing (diag/perf).
HRESULT STDMETHODCALLTYPE HookSetDepthStencil(IDirect3DDevice9* device, IDirect3DSurface9* surface) {
    diag::perf::OnSetDepthStencil(device, surface);
    if (g_atlasCounting) {
        D3DSURFACE_DESC d{};
        unsigned want = g_atlasSize.load(std::memory_order_relaxed);
        g_atlasBound = surface && want && SUCCEEDED(surface->GetDesc(&d)) && d.Width == want && d.Height == want;
        if (g_atlasBound) ++g_atlasBinds;
    }
    return g_SetDepthStencil(device, surface);
}

HRESULT STDMETHODCALLTYPE HookClear(IDirect3DDevice9* device, DWORD n, const D3DRECT* r, DWORD flags, D3DCOLOR c, float z, DWORD st) {
    if (g_atlasBound) ++g_atlasClears;
    return g_Clear(device, n, r, flags, c, z, st);
}
HRESULT STDMETHODCALLTYPE HookDrawPrimitive(IDirect3DDevice9* device, D3DPRIMITIVETYPE t, UINT start, UINT count) {
    if (g_atlasBound) ++g_atlasDraws;
    if (g_drawObserver) g_drawObserver(device, 0, start, count, false);
    bool changed = g_drawBefore && g_drawBefore(device);
    HRESULT hr = g_DrawPrimitive(device, t, start, count);
    if (changed) g_drawAfter(device);
    return hr;
}
HRESULT STDMETHODCALLTYPE HookDrawIndexedPrimitive(IDirect3DDevice9* device, D3DPRIMITIVETYPE t, INT base, UINT minIdx, UINT nv,
                                                   UINT start, UINT count) {
    if (g_atlasBound) ++g_atlasDraws;
    if (g_drawObserver) g_drawObserver(device, base, start, count, true);
    bool changed = g_drawBefore && g_drawBefore(device);
    HRESULT hr = g_DrawIndexedPrimitive(device, t, base, minIdx, nv, start, count);
    if (changed) g_drawAfter(device);
    return hr;
}
HRESULT STDMETHODCALLTYPE HookSetTexture(IDirect3DDevice9* device, DWORD stage, IDirect3DBaseTexture9* tex) {
    if (stage < 16) g_boundTex[stage] = tex;
    HRESULT hr = g_SetTexture(device, stage, tex);
    if (stage >= 16 || t_own || !g_SetSamplerState) return hr;
    AfSampler& a = g_af[stage];
    int level = g_afLevel.load(std::memory_order_relaxed);
    // At Game with the stage already at the game's own state there is nothing to do (no texture query).
    if (level < 2 && a.appliedMin == a.gameMin && a.appliedAniso == a.gameAniso) {
        a.cls = 0xFF;  // not classified: AfSync treats it as not a world texture
        return hr;
    }
    a.cls = ClassOf(tex);
    g_afBinds[a.cls < anisologic::kClassCount ? a.cls : 0].fetch_add(1, std::memory_order_relaxed);
    if (a.cls == anisologic::kWorld) g_afStagesWorld.fetch_or(1u << stage, std::memory_order_relaxed);
    AfSync(device, stage, level);
    if (a.cls == anisologic::kWorld && level >= 2 && g_afReadback.exchange(false)) AfReadback(device, level);
    return hr;
}
HRESULT STDMETHODCALLTYPE HookSetSamplerState(IDirect3DDevice9* device, DWORD stage, D3DSAMPLERSTATETYPE type, DWORD value) {
    if (stage >= 16 || t_own || (type != D3DSAMP_MINFILTER && type != D3DSAMP_MAXANISOTROPY))
        return g_SetSamplerState(device, stage, type, value);
    AfSampler& a = g_af[stage];
    (type == D3DSAMP_MINFILTER ? a.gameMin : a.gameAniso) = value;
    // Always passed on (with what the stage should have): the device may hold something else after a state block.
    anisologic::Want w = anisologic::For(a.gameMin, a.gameAniso, a.cls == anisologic::kWorld,
                                         g_afLevel.load(std::memory_order_relaxed));
    HRESULT hr = g_SetSamplerState(device, stage, type, type == D3DSAMP_MINFILTER ? w.minFilter : w.maxAniso);
    (type == D3DSAMP_MINFILTER ? a.appliedMin : a.appliedAniso) = type == D3DSAMP_MINFILTER ? w.minFilter : w.maxAniso;
    if (type == D3DSAMP_MINFILTER && w.minFilter == D3DTEXF_ANISOTROPIC && value != D3DTEXF_ANISOTROPIC) {
        g_afForced.fetch_add(1, std::memory_order_relaxed);
        g_afStagesForced.fetch_or(1u << stage, std::memory_order_relaxed);
    }
    AfSync(device, stage, g_afLevel.load(std::memory_order_relaxed));  // the other state of the pair
    return hr;
}
HRESULT STDMETHODCALLTYPE HookSetPsConstF(IDirect3DDevice9* device, UINT start, const float* data, UINT count) {
    if (data)
        for (UINT i = 0; i < count && start + i < 256; ++i) std::memcpy(g_psConst[start + i], data + 4 * i, 16);
    return g_SetPsConstF(device, start, data, count);
}

// Only render-target textures are reported (the engine's screen buffers); everything else passes straight through.
HRESULT STDMETHODCALLTYPE HookCreateTexture(IDirect3DDevice9* device, UINT w, UINT h, UINT levels, DWORD usage,
                                            D3DFORMAT format, D3DPOOL pool, IDirect3DTexture9** out, HANDLE* shared) {
    HRESULT hr = g_CreateTexture(device, w, h, levels, usage, format, pool, out, shared);
    if (SUCCEEDED(hr) && (usage & D3DUSAGE_RENDERTARGET) && out && *out)
        if (auto fn = g_onRenderTarget.load(std::memory_order_acquire)) fn(*out, w, h, usage, static_cast<int>(format), static_cast<int>(pool));
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateDevice(IDirect3D9* d3d, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                           D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    if (g_beforeCreateDevice) g_beforeCreateDevice();
    bool fs = g_forceWindowed && pp && MakeWindowed(pp);
    if (pp && g_paramsFilter) g_paramsFilter(pp, pp->hDeviceWindow ? pp->hDeviceWindow : focus);
    if (pp) LimitCopyBuffers(pp);
    bool fromProvider = g_providerVtbl && *reinterpret_cast<void***>(d3d) == g_providerVtbl;
    HRESULT hr = (fromProvider ? g_CreateDeviceProvider : g_CreateDevice)(d3d, adapter, type, focus, flags, pp, out);
    if (FAILED(hr) && fromProvider && g_Direct3DCreate9) {
        // The renderer option's d3d9 (DXVK) could not make a device: make it with the imported d3d9.dll instead (the
        // game keeps the other IDirect3D9 for its other calls). Its CreateDevice is called directly: the original when
        // that vtable is hooked already, else the slot itself.
        g_providerOff = true;
        if (g_onProviderFailed) g_onProviderFailed(hr);
        if (IDirect3D9* sys = g_Direct3DCreate9(g_sdk)) {
            auto create = g_CreateDevice ? g_CreateDevice
                                         : reinterpret_cast<CreateDevice_t>((*reinterpret_cast<void***>(sys))[kD3D9CreateDevice]);
            hr = create(sys, adapter, type, focus, flags, pp, out);
        }
    }
    g_createHr.store(hr);
    if (pp)
        logger::Info("D3D9: device created {}x{} {}; {} -> {:#x}", pp->BackBufferWidth, pp->BackBufferHeight,
                     std::string(g_forceWindowed ? (fs ? "windowed (game asked for fullscreen)" : "windowed (game asked for windowed)")
                                                 : (pp->Windowed ? "windowed" : "fullscreen")),
                     pp ? ParamsText(pp) : std::string(), static_cast<uint32_t>(hr));
    if (SUCCEEDED(hr) && out && *out) {
        if (pp) NoteBackBuffer(pp);
        g_deviceWindow = pp && pp->hDeviceWindow ? pp->hDeviceWindow : focus;
        if (auto o = SwapVtable(*out, kDeviceReset, reinterpret_cast<void*>(&HookReset))) g_Reset = reinterpret_cast<Reset_t>(o);
        if (auto o = SwapVtable(*out, kDevicePresent, reinterpret_cast<void*>(&HookPresent)))
            g_Present = reinterpret_cast<Present_t>(o);
        if (auto o = SwapVtable(*out, kDeviceCreateTexture, reinterpret_cast<void*>(&HookCreateTexture)))
            g_CreateTexture = reinterpret_cast<CreateTexture_t>(o);
        if (auto o = SwapVtable(*out, kDeviceEndScene, reinterpret_cast<void*>(&HookEndScene)))
            g_EndScene = reinterpret_cast<EndScene_t>(o);
        if (auto o = SwapVtable(*out, kDeviceSetDepthStencil, reinterpret_cast<void*>(&HookSetDepthStencil)))
            g_SetDepthStencil = reinterpret_cast<SetDepthStencil_t>(o);
        if (g_atlasCounting || g_drawBefore) {
            if (auto o = SwapVtable(*out, kDeviceDrawPrimitive, reinterpret_cast<void*>(&HookDrawPrimitive)))
                g_DrawPrimitive = reinterpret_cast<DrawPrimitive_t>(o);
            if (auto o = SwapVtable(*out, kDeviceDrawIndexedPrimitive, reinterpret_cast<void*>(&HookDrawIndexedPrimitive)))
                g_DrawIndexedPrimitive = reinterpret_cast<DrawIndexedPrimitive_t>(o);
        }
        // SetTexture / SetSamplerState: always (anisotropic filtering is switched live; at Game they pass through).
        if (auto o = SwapVtable(*out, kDeviceSetTexture, reinterpret_cast<void*>(&HookSetTexture)))
            g_SetTexture = reinterpret_cast<SetTexture_t>(o);
        if (auto o = SwapVtable(*out, kDeviceSetSamplerState, reinterpret_cast<void*>(&HookSetSamplerState)))
            g_SetSamplerState = reinterpret_cast<SetSamplerState_t>(o);
        AfResetState();
        {
            D3DCAPS9 caps{};
            if (SUCCEEDED((*out)->GetDeviceCaps(&caps))) {
                g_afCapsMax = caps.MaxAnisotropy;
                g_afCapsMinAniso = (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC) != 0;
            }
            SetAnisotropy(g_afRequested.load());
            logger::Info("D3D9: anisotropic filtering up to {}x{}; setting {}", g_afCapsMax.load(),
                         g_afCapsMinAniso.load() ? "" : " (no anisotropic minification)",
                         g_afLevel.load() ? std::to_string(g_afLevel.load()) + "x" : std::string("Game"));
        }
        if (g_drawBefore) {
            if (auto o = SwapVtable(*out, kDeviceSetPixelShaderConstantF, reinterpret_cast<void*>(&HookSetPsConstF)))
                g_SetPsConstF = reinterpret_cast<SetPsConstF_t>(o);
        }
        if (g_atlasCounting) {
            if (auto o = SwapVtable(*out, kDeviceClear, reinterpret_cast<void*>(&HookClear))) g_Clear = reinterpret_cast<Clear_t>(o);
            logger::Write("D3D9: sun shadow atlas draw counting on (graphics self-test)");
        }
        std::wstring mod = ModuleOf(*reinterpret_cast<void**>(*out));  // the module holding the device's vtable
        logger::Info("D3D9: device from {}", mod.empty() ? std::string("no module (the vtable is an overlay's copy?)") : Narrow(mod));
        if (!g_haveDeviceModule.load()) {
            wcsncpy_s(g_deviceModule, mod.c_str(), _TRUNCATE);
            g_haveDeviceModule.store(true);
        }
        HWND window = pp && pp->hDeviceWindow ? pp->hDeviceWindow : focus;
        if (g_cb.onDeviceCreated) g_cb.onDeviceCreated(*out, window);
    }
    return hr;
}

IDirect3D9* WINAPI HookDirect3DCreate9(UINT sdk) {
    g_sdk = sdk;
    IDirect3D9* d3d = nullptr;
    bool fromProvider = false;
    if (g_provider && !g_providerOff) {
        d3d = g_provider(sdk);
        fromProvider = d3d != nullptr;
        g_providerOff = !fromProvider;
    }
    if (!d3d) d3d = g_Direct3DCreate9(sdk);
    if (!d3d) return d3d;
    void** vtbl = *reinterpret_cast<void***>(d3d);
    logger::Info("D3D9: Direct3DCreate9 from {}", Narrow(ModuleOf(vtbl)));
    if (fromProvider) g_providerVtbl = vtbl;
    // Each d3d9.dll's IDirect3D9 has its own vtable, so each keeps its own original CreateDevice.
    if (auto o = SwapVtable(d3d, kD3D9CreateDevice, reinterpret_cast<void*>(&HookCreateDevice)))
        (fromProvider ? g_CreateDeviceProvider : g_CreateDevice) = reinterpret_cast<CreateDevice_t>(o);
    return d3d;
}
}  // namespace

void InstallEarly() {
    iat::Hook("d3d9.dll", "Direct3DCreate9", reinterpret_cast<void*>(&HookDirect3DCreate9), g_Direct3DCreate9);
    logger::Write(g_Direct3DCreate9 ? "D3D9: hooks installed" : "D3D9: import d3d9.dll!Direct3DCreate9 not found");
}

void SetCreateProvider(IDirect3D9* (*fn)(unsigned sdk), void (*onFailed)(long hr)) {
    g_provider = fn;
    g_onProviderFailed = onFailed;
}
std::wstring DeviceModule() { return g_haveDeviceModule.load() ? std::wstring(g_deviceModule) : std::wstring(); }
long CreateDeviceResult() { return g_createHr.load(); }

void SetForceWindowed(bool on) { g_forceWindowed = on; }
void SetCallbacks(const Callbacks& cb) { g_cb = cb; }
void SetPresentParamsFilter(void (*fn)(D3DPRESENT_PARAMETERS*, HWND__*)) { g_paramsFilter = fn; }
void SetPresentDest(bool (*fn)(RECT* dest)) { g_presentDest = fn; }

bool BackBufferSize(unsigned& w, unsigned& h) {
    w = g_bbW.load();
    h = g_bbH.load();
    return w && h;
}

PresentState GetPresentState() {
    PresentState s;
    s.valid = g_haveParams.load();
    s.interval = g_interval.load();
    s.swapEffect = g_swap.load();
    s.backBufferCount = g_count.load();
    s.windowed = g_windowed.load();
    s.resetsOk = g_resetsOk.load();
    s.resetsFailed = g_resetsFailed.load();
    s.presents = g_presents.load(std::memory_order_relaxed);
    return s;
}
void SetBeforeCreateDevice(void (*fn)()) { g_beforeCreateDevice = fn; }

void SetRenderTargetTextureListener(void (*fn)(IDirect3DTexture9*, unsigned, unsigned, unsigned long, int, int)) {
    g_onRenderTarget.store(fn, std::memory_order_release);
}

void AddListener(void (*onPresent)(IDirect3DDevice9*), void (*onBeforeReset)()) {
    static std::atomic<int> next{0};
    int i = next.fetch_add(1);
    if (i >= kMaxListeners) return;
    g_listeners[i] = {onPresent, onBeforeReset};
    g_listenerCount.fetch_add(1);  // published after the slot is written
}
void EnableAtlasCounting() { g_atlasCounting = true; }
void SetDrawFilter(bool (*before)(IDirect3DDevice9*), void (*after)(IDirect3DDevice9*)) {
    g_drawAfter = after;
    g_drawBefore = before;
}
void SetDrawObserver(void (*fn)(IDirect3DDevice9*, int, unsigned, unsigned, bool)) { g_drawObserver = fn; }
IDirect3DBaseTexture9* BoundTexture(unsigned stage) { return stage < 16 ? g_boundTex[stage] : nullptr; }
const float* PsConstant(unsigned reg) { return reg < 256 ? g_psConst[reg] : nullptr; }
void SetAtlasSize(unsigned atlasSize) { g_atlasSize.store(atlasSize); }
AtlasFrame LastAtlasFrame() { return {g_pubFrame.load(), g_pubDraws.load(), g_pubClears.load(), g_pubBinds.load()}; }

OwnDrawScope::OwnDrawScope() { ++t_own; }
OwnDrawScope::~OwnDrawScope() { --t_own; }

void SetAnisotropy(int level) {
    g_afRequested = level;
    int use = anisologic::Clamp(level, g_afCapsMax.load(), g_afCapsMinAniso.load());
    if (!g_afCapsMax.load()) use = level >= 2 ? level : 0;  // before the device: clamped once its caps are known
    if (g_afLevel.exchange(use) != use && g_afCapsMax.load())
        logger::Info("D3D9: anisotropic filtering {}{}", use ? std::to_string(use) + "x on world textures" : std::string("Game (the game's own filtering)"),
                     use != level && level >= 2 ? std::format(" ({}x asked, the device does {}x)", level, g_afCapsMax.load()) : std::string());
}

AnisoState GetAnisoState() {
    AnisoState a;
    a.requested = g_afRequested.load();
    a.level = g_afLevel.load();
    a.capsMax = g_afCapsMax.load();
    a.capsMinAniso = g_afCapsMinAniso.load();
    for (int i = 0; i < anisologic::kClassCount; ++i) a.binds[i] = g_afBinds[i].load();
    a.forced = g_afForced.load();
    a.stagesWorld = g_afStagesWorld.load();
    a.stagesForced = g_afStagesForced.load();
    a.readbacks = g_afReadbacks.load();
    a.rbWorldAniso = g_rbWorldAniso.load();
    a.rbWorldOther = g_rbWorldOther.load();
    a.rbWorldMissed = g_rbWorldMissed.load();
    a.rbOtherAniso = g_rbOtherAniso.load();
    a.rbOtherKept = g_rbOtherKept.load();
    a.rbCacheMismatch = g_rbCacheMismatch.load();
    a.rbMaxAniso = g_rbMaxAniso.load();
    return a;
}
void RequestAnisoReadback() { g_afReadback = true; }
}  // namespace d3d9hook
