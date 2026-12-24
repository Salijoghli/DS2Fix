#include "d3d9hook.h"

#include <windows.h>
#include <d3d9.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <format>
#include <string>

#include "anisologic.h"
#include "renderscalelogic.h"
#include "diag/perf.h"
#include "localhooks.h"
#include "iat.h"
#include "log.h"
#include "testinput.h"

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
// Render scale.
constexpr int kDeviceStretchRect = 34;
constexpr int kDeviceColorFill = 35;
constexpr int kDeviceSetRenderTarget = 37;
constexpr int kDeviceSetViewport = 47;
constexpr int kDeviceSetScissorRect = 75;
using StretchRect_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, IDirect3DSurface9*,
                                                  const RECT*, D3DTEXTUREFILTERTYPE);
using ColorFill_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, IDirect3DSurface9*, const RECT*, D3DCOLOR);
using SetRenderTarget_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, DWORD, IDirect3DSurface9*);
using SetViewport_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const D3DVIEWPORT9*);
using SetScissorRect_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, const RECT*);
StretchRect_t g_StretchRect;
ColorFill_t g_ColorFill;
SetRenderTarget_t g_SetRenderTarget;
SetViewport_t g_SetViewport;
SetScissorRect_t g_SetScissorRect;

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
// Test only (graphics bisects): sun shadow atlas draws left out, by their index in the
// frame's atlas draws [from, to) or by the bound pixel shader. Render thread reads, any thread writes (plain atomics).
std::atomic<int> g_skipFrom{0}, g_skipTo{0};
std::atomic<uintptr_t> g_skipPs[8];
std::atomic<int> g_skipPsN{0};
std::atomic<uint32_t> g_skipped{0};
bool SkipAtlasDraw(IDirect3DDevice9* device) {
    const int i = g_atlasDraws - 1;
    bool skip = i >= g_skipFrom.load(std::memory_order_relaxed) && i < g_skipTo.load(std::memory_order_relaxed);
    if (!skip) {
        if (const int n = g_skipPsN.load(std::memory_order_relaxed)) {
            IDirect3DPixelShader9* ps = nullptr;
            if (SUCCEEDED(device->GetPixelShader(&ps)) && ps) {
                for (int k = 0; k < n && !skip; ++k) skip = reinterpret_cast<uintptr_t>(ps) == g_skipPs[k].load(std::memory_order_relaxed);
                ps->Release();
            }
        }
    }
    if (skip) g_skipped.fetch_add(1, std::memory_order_relaxed);
    return skip;
}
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
constexpr int kMaxListeners = 20;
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

// ---- render scale (see the header and renderscalelogic.h)
std::atomic<int> g_rsWanted{100};
std::atomic<int> g_rsApplied{100};  // latched at CreateDevice / Reset: the screen targets created after it use it
// The full size a scaled surface stands in for, as private data on the surface (and the texture).
constexpr GUID kScaledGuid = {0x2c8e4b71, 0x0d5a, 0x4f63, {0xb1, 0x9e, 0x47, 0x6a, 0x0c, 0x3f, 0x92, 0xd5}};
struct ScaledTag {
    uint32_t fullW, fullH;
};
// The proxy back buffer (default pool; created on the render thread, released before Reset).
IDirect3DTexture9* g_proxy = nullptr;
IDirect3DSurface9* g_proxySurf = nullptr;
std::atomic<unsigned> g_proxyW{0}, g_proxyH{0};
D3DFORMAT g_proxyFormat = D3DFMT_UNKNOWN;
uintptr_t g_exeLo = 0, g_exeHi = 0;  // the game exe's image (CreateTexture callers)
std::atomic<unsigned long long> g_rsTargets{0}, g_rsProxyFrames{0}, g_rsFallbacks{0}, g_rsViewports{0}, g_rsScissors{0},
    g_rsRects{0}, g_rsOutside{0};
// Render thread state.
thread_local int t_view = 0;                        // inside ViewScope (depth)
thread_local IDirect3DSurface9* t_back = nullptr;   // the back buffer during the outermost ViewScope (a reference)
thread_local bool t_proxyUsed = false, t_resolved = false;
thread_local ScaledTag t_rt0{};                     // RT 0 as last bound on this thread: its tag (0 = not scaled)
thread_local unsigned t_rt0W = 0, t_rt0H = 0;       // and its size
// Trace (RequestRenderScaleTrace): the next scaled view render, then the binds until Present.
std::atomic<bool> g_traceWanted{false};
thread_local int t_trace = 0;       // lines left in the running trace (render thread)
std::atomic<int> g_traceAfter{0};   // binds after the traced view render still to log (until Present)
std::atomic<bool> g_traceAuto{true};  // the first scaled view render of the session is traced on its own

bool CalledFromExe(void* ret) {
    auto a = reinterpret_cast<uintptr_t>(ret);
    return g_exeLo && a >= g_exeLo && a < g_exeHi;
}

bool TagOf(IDirect3DResource9* r, ScaledTag& out) {
    out = {};
    if (!r) return false;
    DWORD size = sizeof out;
    return SUCCEEDED(r->GetPrivateData(kScaledGuid, &out, &size)) && size == sizeof out && out.fullW;
}
void SurfSize(IDirect3DSurface9* s, unsigned& w, unsigned& h) {
    D3DSURFACE_DESC d{};
    w = h = 0;
    if (s && SUCCEEDED(s->GetDesc(&d))) w = d.Width, h = d.Height;
}
renderscale::Rect ToRs(const RECT& r) { return {r.left, r.top, r.right, r.bottom}; }
RECT FromRs(const renderscale::Rect& r) { return {r.l, r.t, r.r, r.b}; }

template <class... Args>
void Trace(std::format_string<Args...> fmt, Args&&... args) {
    if (t_trace <= 0) return;
    if (--t_trace == 0) {
        logger::Write("RenderScale: trace: line limit reached");
        return;
    }
    logger::Info("RenderScale: trace: {}", std::format(fmt, std::forward<Args>(args)...));
}
std::string SurfText(IDirect3DSurface9* s) {
    if (!s) return "null";
    D3DSURFACE_DESC d{};
    s->GetDesc(&d);
    ScaledTag t;
    bool scaled = TagOf(s, t);
    return std::format("{:p} {}x{} fmt {}{}", static_cast<void*>(s), d.Width, d.Height, static_cast<int>(d.Format),
                       scaled ? std::format(" (scaled, for {}x{})", t.fullW, t.fullH) : std::string());
}

// Full-size stand-ins for the scaled screen targets, for passes outside the main view render (the inventory's paper
// doll draws with fixed 1024 x 1024 viewports and composites into a 1024 x 1024 target by pixel position: on the scaled
// targets it came out cut, too big and with the lighting off). Made when such a pass first binds the target, kept
// until the next Reset (render thread).
struct Twin {
    IDirect3DTexture9* orig = nullptr;  // the game's scaled texture and its level 0 (not referenced)
    IDirect3DSurface9* origSurf = nullptr;
    IDirect3DTexture9* tex = nullptr;   // the full-size stand-in (ours)
    IDirect3DSurface9* surf = nullptr;
    D3DFORMAT format = D3DFMT_UNKNOWN;
};
constexpr int kMaxTwins = 24;
Twin g_twins[kMaxTwins];
int g_twinCount = 0;
bool g_twinFailedLogged = false;
std::atomic<unsigned long long> g_rsTwinBinds{0}, g_rsDimsPatched{0};
std::atomic<bool> g_rsViewportFix{true};  // dev sw=rsview
// The scaled textures the game made (pointer + level 0), to tell them apart without a private-data query per bind.
struct ScaledTex {
    IDirect3DTexture9* tex;
    IDirect3DSurface9* surf;
};
constexpr int kMaxScaled = 64;
ScaledTex g_scaled[kMaxScaled];
std::atomic<int> g_scaledCount{0};

void ReleaseTwins() {
    for (int i = 0; i < g_twinCount; ++i) {
        if (g_twins[i].surf) g_twins[i].surf->Release();
        if (g_twins[i].tex) g_twins[i].tex->Release();
        g_twins[i] = {};
    }
    g_twinCount = 0;
}

bool KnownScaled(const void* p) {
    if (!p) return false;
    for (int i = 0, n = std::min(g_scaledCount.load(std::memory_order_acquire), kMaxScaled); i < n; ++i)
        if (g_scaled[i].tex == p || g_scaled[i].surf == p) return true;
    return false;
}

// The stand-in for a scaled texture (or its level-0 surface): nullptr if `r` is not one of the game's scaled
// targets or the stand-in can't be made.
Twin* TwinOf(IDirect3DDevice9* dev, IDirect3DResource9* r) {
    if (!r || !KnownScaled(r)) return nullptr;
    ScaledTag tag;
    if (!TagOf(r, tag)) return nullptr;  // address reused by something else
    IDirect3DTexture9* tex = nullptr;
    IDirect3DSurface9* surf = nullptr;
    if (r->GetType() == D3DRTYPE_TEXTURE) {
        tex = static_cast<IDirect3DTexture9*>(r);
    } else if (r->GetType() == D3DRTYPE_SURFACE) {
        surf = static_cast<IDirect3DSurface9*>(r);
    } else {
        return nullptr;
    }
    for (int i = 0; i < g_twinCount; ++i)
        if ((tex && g_twins[i].orig == tex) || (surf && g_twins[i].origSurf == surf)) return &g_twins[i];
    // A new one: find the texture and its level 0 of the pair.
    for (int i = 0, n = std::min(g_scaledCount.load(std::memory_order_acquire), kMaxScaled); i < n; ++i)
        if (g_scaled[i].tex == r || g_scaled[i].surf == r) tex = g_scaled[i].tex, surf = g_scaled[i].surf;
    D3DSURFACE_DESC d{};
    if (!tex || FAILED(tex->GetLevelDesc(0, &d)) || g_twinCount >= kMaxTwins) return nullptr;
    Twin t;
    t.orig = tex, t.origSurf = surf, t.format = d.Format;
    if (FAILED(g_CreateTexture(dev, tag.fullW, tag.fullH, 1, d.Usage, d.Format, D3DPOOL_DEFAULT, &t.tex, nullptr)) || !t.tex ||
        FAILED(t.tex->GetSurfaceLevel(0, &t.surf)) || !t.surf) {
        if (t.tex) t.tex->Release();
        if (!g_twinFailedLogged) logger::Info("RenderScale: no full-size {}x{} target (format {}) for a pass outside the view render", tag.fullW, tag.fullH, static_cast<int>(d.Format));
        g_twinFailedLogged = true;
        return nullptr;
    }
    g_twins[g_twinCount] = t;
    logger::Info("RenderScale: full-size {}x{} stand-in (format {}) for the {}x{} target outside the view render", tag.fullW,
                 tag.fullH, static_cast<int>(d.Format), d.Width, d.Height);
    return &g_twins[g_twinCount++];
}

// Outside the view render, on the game's own calls, with a scale in effect.
bool OutsideView() { return t_view == 0 && !t_own && g_rsApplied.load(std::memory_order_relaxed) < 100; }

void ReleaseProxy() {
    if (g_proxySurf) g_proxySurf->Release();
    if (g_proxy) g_proxy->Release();
    g_proxySurf = nullptr;
    g_proxy = nullptr;
    g_proxyW = g_proxyH = 0;
}

// The proxy for a back buffer of w x h, format f at the applied scale (created or re-created to match).
bool EnsureProxy(IDirect3DDevice9* dev, unsigned w, unsigned h, D3DFORMAT f) {
    renderscale::Size s = renderscale::Scaled(w, h, g_rsApplied.load());
    if (g_proxy && g_proxyW == s.w && g_proxyH == s.h && g_proxyFormat == f) return true;
    ReleaseProxy();
    if (FAILED(g_CreateTexture(dev, s.w, s.h, 1, D3DUSAGE_RENDERTARGET, f, D3DPOOL_DEFAULT, &g_proxy, nullptr)) || !g_proxy) {
        g_proxy = nullptr;
        static bool logged = false;
        if (!logged) logger::Info("RenderScale: the {}x{} picture target (format {}) could not be created: full size", s.w, s.h, static_cast<int>(f));
        logged = true;
        return false;
    }
    g_proxy->GetSurfaceLevel(0, &g_proxySurf);
    ScaledTag tag{w, h};
    g_proxy->SetPrivateData(kScaledGuid, &tag, sizeof tag, 0);
    if (g_proxySurf) g_proxySurf->SetPrivateData(kScaledGuid, &tag, sizeof tag, 0);
    g_proxyW = s.w, g_proxyH = s.h, g_proxyFormat = f;
    logger::Info("RenderScale: 3D picture at {}x{} ({}% of {}x{}), upscaled before the HUD", s.w, s.h, g_rsApplied.load(), w, h);
    return g_proxySurf != nullptr;
}

// Scales a full-size rectangle for a surface tagged with `t` whose real size is w x h.
RECT ScaleFor(const RECT& r, const ScaledTag& t, unsigned w, unsigned h) {
    return FromRs(renderscale::ScaleRect(ToRs(r), {t.fullW, t.fullH}, {w, h}));
}

HRESULT STDMETHODCALLTYPE HookSetRenderTarget(IDirect3DDevice9* device, DWORD index, IDirect3DSurface9* surface) {
    if (framecap::Recording()) framecap::OnSetRenderTarget(device, index, surface);
    if (g_rsApplied.load(std::memory_order_relaxed) >= 100 && !g_proxy) {
        if (index == 0) t_rt0 = {};
        return g_SetRenderTarget(device, index, surface);
    }
    bool redirected = false, twin = false;
    if (!t_own && t_view > 0 && surface && surface == t_back && g_proxySurf) {
        surface = g_proxySurf;
        redirected = true;
        t_proxyUsed = true;
        t_resolved = false;
    }
    IDirect3DSurface9* asked = surface;
    if (OutsideView() && surface)
        if (Twin* t = TwinOf(device, surface)) {
            surface = t->surf;
            twin = true;
            g_rsTwinBinds.fetch_add(1, std::memory_order_relaxed);
        }
    HRESULT hr = g_SetRenderTarget(device, index, surface);
    if (index == 0 && SUCCEEDED(hr)) {
        TagOf(surface, t_rt0);
        SurfSize(surface, t_rt0W, t_rt0H);
        if (!t_own && t_view == 0 && (twin || t_rt0.fullW)) {
            g_rsOutside.fetch_add(1, std::memory_order_relaxed);
            static int logged = 0;
            if (logged < 3 && ++logged)
                logger::Info("RenderScale: a scaled target was bound outside the view render: {}{}", SurfText(asked),
                             twin ? " (drawn into its full-size stand-in)" : "");
        }
    }
    if (t_trace > 0 && !t_own)
        Trace("SetRenderTarget({}, {}){}", index, SurfText(surface), redirected ? " <- back buffer" : twin ? " <- stand-in" : "");
    else if (!t_own && t_view == 0 && g_traceAfter.load(std::memory_order_relaxed) > 0 && index == 0) {
        g_traceAfter.fetch_sub(1);
        logger::Info("RenderScale: trace: after the view: SetRenderTarget(0, {})", SurfText(surface));
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE HookSetViewport(IDirect3DDevice9* device, const D3DVIEWPORT9* vp) {
    if (!vp || t_own || !t_rt0.fullW) return g_SetViewport(device, vp);
    D3DVIEWPORT9 v = *vp;
    RECT r = ScaleFor({static_cast<LONG>(vp->X), static_cast<LONG>(vp->Y), static_cast<LONG>(vp->X + vp->Width),
                       static_cast<LONG>(vp->Y + vp->Height)},
                      t_rt0, t_rt0W, t_rt0H);
    v.X = r.left, v.Y = r.top, v.Width = std::max<LONG>(1, r.right - r.left), v.Height = std::max<LONG>(1, r.bottom - r.top);
    g_rsViewports.fetch_add(1, std::memory_order_relaxed);
    Trace("SetViewport {},{} {}x{} -> {},{} {}x{}", vp->X, vp->Y, vp->Width, vp->Height, v.X, v.Y, v.Width, v.Height);
    return g_SetViewport(device, &v);
}

HRESULT STDMETHODCALLTYPE HookSetScissorRect(IDirect3DDevice9* device, const RECT* r) {
    if (!r || t_own || !t_rt0.fullW) return g_SetScissorRect(device, r);
    RECT s = ScaleFor(*r, t_rt0, t_rt0W, t_rt0H);
    g_rsScissors.fetch_add(1, std::memory_order_relaxed);
    Trace("SetScissorRect {},{},{},{} -> {},{},{},{}", r->left, r->top, r->right, r->bottom, s.left, s.top, s.right, s.bottom);
    return g_SetScissorRect(device, &s);
}

// Local test tools: draws from user memory, only for the frame capture.
using DrawUP_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT);
using DrawIndexedUP_t = HRESULT(STDMETHODCALLTYPE*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT,
                                                    const void*, UINT);
DrawUP_t g_DrawUP;
DrawIndexedUP_t g_DrawIndexedUP;
HRESULT STDMETHODCALLTYPE HookDrawUP(IDirect3DDevice9* device, D3DPRIMITIVETYPE t, UINT count, const void* v, UINT stride) {
    const bool fc = framecap::Recording();
    if (fc) framecap::OnDraw(device, 2, t, 0, 0, 0, 0, count);
    HRESULT hr = g_DrawUP(device, t, count, v, stride);
    if (fc) framecap::AfterDraw(device);
    return hr;
}
HRESULT STDMETHODCALLTYPE HookDrawIndexedUP(IDirect3DDevice9* device, D3DPRIMITIVETYPE t, UINT minIdx, UINT nv, UINT count,
                                            const void* idx, D3DFORMAT f, const void* v, UINT stride) {
    const bool fc = framecap::Recording();
    if (fc) framecap::OnDraw(device, 3, t, 0, minIdx, nv, 0, count);
    HRESULT hr = g_DrawIndexedUP(device, t, minIdx, nv, count, idx, f, v, stride);
    if (fc) framecap::AfterDraw(device);
    return hr;
}

HRESULT STDMETHODCALLTYPE HookStretchRect(IDirect3DDevice9* device, IDirect3DSurface9* src, const RECT* sr, IDirect3DSurface9* dst,
                                          const RECT* dr, D3DTEXTUREFILTERTYPE filter) {
    if (framecap::Recording()) framecap::OnStretchRect(device, src, sr, dst, dr, static_cast<int>(filter));
    if (t_own || (g_rsApplied.load(std::memory_order_relaxed) >= 100 && !g_proxy)) return g_StretchRect(device, src, sr, dst, dr, filter);
    if (t_view > 0 && g_proxySurf && t_back) {
        if (src == t_back) src = g_proxySurf;
        if (dst == t_back) {
            dst = g_proxySurf;
            t_proxyUsed = true;
            t_resolved = false;
        }
    }
    if (OutsideView()) {
        if (Twin* t = TwinOf(device, src)) src = t->surf;
        if (Twin* t = TwinOf(device, dst)) dst = t->surf;
    }
    RECT s2, d2;
    ScaledTag t;
    unsigned w, h;
    if (sr && TagOf(src, t)) {
        SurfSize(src, w, h);
        s2 = ScaleFor(*sr, t, w, h);
        sr = &s2;
        g_rsRects.fetch_add(1, std::memory_order_relaxed);
    }
    if (dr && TagOf(dst, t)) {
        SurfSize(dst, w, h);
        d2 = ScaleFor(*dr, t, w, h);
        dr = &d2;
        g_rsRects.fetch_add(1, std::memory_order_relaxed);
    }
    Trace("StretchRect {} -> {}{}{}", SurfText(src), SurfText(dst), sr ? " (source rect)" : "", dr ? " (dest rect)" : "");
    return g_StretchRect(device, src, sr, dst, dr, filter);
}

HRESULT STDMETHODCALLTYPE HookColorFill(IDirect3DDevice9* device, IDirect3DSurface9* s, const RECT* r, D3DCOLOR c) {
    if (framecap::Recording()) framecap::OnColorFill(device, s, r, c);
    ScaledTag t;
    if (OutsideView())
        if (Twin* tw = TwinOf(device, s)) s = tw->surf;
    if (t_own || !r || !TagOf(s, t)) return g_ColorFill(device, s, r, c);
    unsigned w, h;
    SurfSize(s, w, h);
    RECT r2 = ScaleFor(*r, t, w, h);
    g_rsRects.fetch_add(1, std::memory_order_relaxed);
    return g_ColorFill(device, s, &r2, c);
}

void LatchRenderScale() {
    int want = g_rsWanted.load();
    int was = g_rsApplied.exchange(want);
    if (was != want) {
        logger::Info("RenderScale: {}% from this device {} on", want, g_haveParams.load() ? "reset" : "creation");
    }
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
    framecap::OnBeforeReset();
    ReleaseProxy();
    ReleaseTwins();
    g_scaledCount = 0;  // the game made its targets again after the Reset
    LatchRenderScale();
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
        framecap::OnPresent(device);
        diag::perf::OnPresent(device);  // GPU timing frame boundary
    }
    RECT fit;
    if (!src && !dst && g_presentDest && g_presentDest(&fit)) dst = &fit;  // back buffer smaller than the window
    diag::perf::CpuScope scope(diag::perf::kPresent);
    HRESULT hr = g_Present(device, src, dst, wnd, dirty);
    framecap::AfterPresent();
    return hr;
}

HRESULT STDMETHODCALLTYPE HookEndScene(IDirect3DDevice9* device) {
    diag::perf::OnEndScene();
    diag::perf::CpuScope scope(diag::perf::kEndScene);
    return g_EndScene(device);
}

// Shadow map spans for the GPU timing (diag/perf).
HRESULT STDMETHODCALLTYPE HookSetDepthStencil(IDirect3DDevice9* device, IDirect3DSurface9* surface) {
    diag::perf::OnSetDepthStencil(device, surface);
    if (framecap::Recording()) framecap::OnSetDepthStencil(device, surface);
    if (g_atlasCounting) {
        D3DSURFACE_DESC d{};
        unsigned want = g_atlasSize.load(std::memory_order_relaxed);
        g_atlasBound = surface && want && SUCCEEDED(surface->GetDesc(&d)) && d.Width == want && d.Height == want;
        if (g_atlasBound) ++g_atlasBinds;
    }
    return g_SetDepthStencil(device, surface);
}

HRESULT STDMETHODCALLTYPE HookClear(IDirect3DDevice9* device, DWORD n, const D3DRECT* r, DWORD flags, D3DCOLOR c, float z, DWORD st) {
    if (framecap::Recording()) framecap::OnClear(device, n, r, flags, c, z, st);
    if (g_atlasBound) ++g_atlasClears;
    if (r && n && n <= 64 && !t_own && t_rt0.fullW) {  // render scale: rectangles in full-size pixels
        D3DRECT s[64];
        for (DWORD i = 0; i < n; ++i) {
            RECT o = ScaleFor({r[i].x1, r[i].y1, r[i].x2, r[i].y2}, t_rt0, t_rt0W, t_rt0H);
            s[i] = {o.left, o.top, o.right, o.bottom};
        }
        g_rsRects.fetch_add(1, std::memory_order_relaxed);
        Trace("Clear {} rect(s), flags {:#x}", n, flags);
        return g_Clear(device, n, s, flags, c, z, st);
    }
    if (t_trace > 0 && !t_own) Trace("Clear flags {:#x}", flags);
    return g_Clear(device, n, r, flags, c, z, st);
}
HRESULT STDMETHODCALLTYPE HookDrawPrimitive(IDirect3DDevice9* device, D3DPRIMITIVETYPE t, UINT start, UINT count) {
    if (g_atlasBound) ++g_atlasDraws;
    if (g_atlasBound && SkipAtlasDraw(device)) return D3D_OK;
    if (g_drawObserver) g_drawObserver(device, 0, start, count, false);
    bool changed = g_drawBefore && g_drawBefore(device);
    const bool fc = framecap::Recording();
    if (fc) framecap::OnDraw(device, 0, t, 0, 0, 0, start, count);
    HRESULT hr = g_DrawPrimitive(device, t, start, count);
    if (fc) framecap::AfterDraw(device);
    if (changed) g_drawAfter(device);
    return hr;
}
HRESULT STDMETHODCALLTYPE HookDrawIndexedPrimitive(IDirect3DDevice9* device, D3DPRIMITIVETYPE t, INT base, UINT minIdx, UINT nv,
                                                   UINT start, UINT count) {
    if (g_atlasBound) ++g_atlasDraws;
    if (g_atlasBound && SkipAtlasDraw(device)) return D3D_OK;
    if (g_drawObserver) g_drawObserver(device, base, start, count, true);
    bool changed = g_drawBefore && g_drawBefore(device);
    const bool fc = framecap::Recording();
    if (fc) framecap::OnDraw(device, 1, t, base, minIdx, nv, start, count);
    HRESULT hr = g_DrawIndexedPrimitive(device, t, base, minIdx, nv, start, count);
    if (fc) framecap::AfterDraw(device);
    if (changed) g_drawAfter(device);
    return hr;
}
HRESULT STDMETHODCALLTYPE HookSetTexture(IDirect3DDevice9* device, DWORD stage, IDirect3DBaseTexture9* tex) {
    if (tex && OutsideView() && KnownScaled(tex))
        if (Twin* t = TwinOf(device, tex)) tex = t->tex;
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
    float patched[4 * 32];
    if (data && g_twinCount > 0 && count <= 32 && OutsideView()) {  // ScreenDimensions of a scaled target -> full size
        unsigned bw = g_bbW.load(std::memory_order_relaxed), bh = g_bbH.load(std::memory_order_relaxed);
        renderscale::Size scene = renderscale::Scaled(bw, bh, g_rsApplied.load(std::memory_order_relaxed));
        bool any = false;
        for (UINT i = 0; i < count && !any; ++i) any = renderscale::IsScreenDims(data + 4 * i, scene);
        if (any) {
            std::memcpy(patched, data, 16 * count);
            g_rsDimsPatched.fetch_add(renderscale::PatchScreenDims(patched, count, scene, {bw, bh}), std::memory_order_relaxed);
            data = patched;
        }
    }
    constexpr UINT kVp = renderscale::kViewportRegister;
    if (data && t_view > 0 && !t_own && start <= kVp && start + count > kVp && count <= 32 &&
        g_rsApplied.load(std::memory_order_relaxed) < 100) {  // the 3D picture is smaller: gViewport as at full size
        unsigned bw = g_bbW.load(std::memory_order_relaxed), bh = g_bbH.load(std::memory_order_relaxed);
        float v[4];
        std::memcpy(v, data + 4 * (kVp - start), sizeof v);
        if (g_rsViewportFix.load(std::memory_order_relaxed) &&
            renderscale::FixViewportShare(v, renderscale::Scaled(bw, bh, g_rsApplied.load(std::memory_order_relaxed)), {bw, bh})) {
            if (data != patched) std::memcpy(patched, data, 16 * count);
            std::memcpy(patched + 4 * (kVp - start), v, sizeof v);
            data = patched;
        }
    }
    if (data && g_drawBefore)
        for (UINT i = 0; i < count && start + i < 256; ++i) std::memcpy(g_psConst[start + i], data + 4 * i, 16);
    return g_SetPsConstF(device, start, data, count);
}

// Only render-target textures are reported (the engine's screen buffers); everything else passes straight through.
HRESULT STDMETHODCALLTYPE HookCreateTexture(IDirect3DDevice9* device, UINT w, UINT h, UINT levels, DWORD usage,
                                            D3DFORMAT format, D3DPOOL pool, IDirect3DTexture9** out, HANDLE* shared) {
    int pct = g_rsApplied.load();
    bool scale = pct < 100 && (usage & D3DUSAGE_RENDERTARGET) && !t_own && CalledFromExe(_ReturnAddress()) &&
                 renderscale::IsScreenTarget(w, h, g_bbW.load(), g_bbH.load());
    UINT cw = w, ch = h;
    if (scale) {
        renderscale::Size s = renderscale::Scaled(w, h, pct);
        cw = s.w, ch = s.h;
    }
    HRESULT hr = g_CreateTexture(device, cw, ch, levels, usage, format, pool, out, shared);
    if (FAILED(hr) && scale) {  // never fail the game's target over the scale: full size then
        cw = w, ch = h, scale = false;
        hr = g_CreateTexture(device, w, h, levels, usage, format, pool, out, shared);
    }
    if (SUCCEEDED(hr) && scale && out && *out) {
        ScaledTag tag{w, h};
        (*out)->SetPrivateData(kScaledGuid, &tag, sizeof tag, 0);
        IDirect3DSurface9* s0 = nullptr;
        if (SUCCEEDED((*out)->GetSurfaceLevel(0, &s0)) && s0) {
            s0->SetPrivateData(kScaledGuid, &tag, sizeof tag, 0);
            s0->Release();
        }
        IDirect3DSurface9* lvl = nullptr;
        if (SUCCEEDED((*out)->GetSurfaceLevel(0, &lvl)) && lvl) lvl->Release();  // the level lives as long as the texture
        int slot = g_scaledCount.load();
        if (slot < kMaxScaled) {
            g_scaled[slot] = {*out, lvl};
            g_scaledCount.store(slot + 1, std::memory_order_release);
        }
        unsigned long long n = g_rsTargets.fetch_add(1) + 1;
        if (n <= 16)
            logger::Info("RenderScale: game screen target {}x{} format {} created at {}x{}", w, h, static_cast<int>(format), cw, ch);
    }
    if (SUCCEEDED(hr) && (usage & D3DUSAGE_RENDERTARGET) && out && *out)
        if (auto fn = g_onRenderTarget.load(std::memory_order_acquire)) fn(*out, cw, ch, usage, static_cast<int>(format), static_cast<int>(pool));
    return hr;
}

HRESULT STDMETHODCALLTYPE HookCreateDevice(IDirect3D9* d3d, UINT adapter, D3DDEVTYPE type, HWND focus, DWORD flags,
                                           D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    if (g_beforeCreateDevice) g_beforeCreateDevice();
    bool fs = g_forceWindowed && pp && MakeWindowed(pp);
    if (pp && g_paramsFilter) g_paramsFilter(pp, pp->hDeviceWindow ? pp->hDeviceWindow : focus);
    if (pp) LimitCopyBuffers(pp);
    LatchRenderScale();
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
        if (auto o = SwapVtable(*out, kDeviceSetRenderTarget, reinterpret_cast<void*>(&HookSetRenderTarget)))
            g_SetRenderTarget = reinterpret_cast<SetRenderTarget_t>(o);
        if (auto o = SwapVtable(*out, kDeviceSetViewport, reinterpret_cast<void*>(&HookSetViewport)))
            g_SetViewport = reinterpret_cast<SetViewport_t>(o);
        if (auto o = SwapVtable(*out, kDeviceSetScissorRect, reinterpret_cast<void*>(&HookSetScissorRect)))
            g_SetScissorRect = reinterpret_cast<SetScissorRect_t>(o);
        if (auto o = SwapVtable(*out, kDeviceStretchRect, reinterpret_cast<void*>(&HookStretchRect)))
            g_StretchRect = reinterpret_cast<StretchRect_t>(o);
        if (auto o = SwapVtable(*out, kDeviceColorFill, reinterpret_cast<void*>(&HookColorFill)))
            g_ColorFill = reinterpret_cast<ColorFill_t>(o);
        // Always: render scale puts the screen size constant back to full size outside the view render.
        if (auto o = SwapVtable(*out, kDeviceSetPixelShaderConstantF, reinterpret_cast<void*>(&HookSetPsConstF)))
                g_SetPsConstF = reinterpret_cast<SetPsConstF_t>(o);
        if (auto o = SwapVtable(*out, kDeviceClear, reinterpret_cast<void*>(&HookClear))) g_Clear = reinterpret_cast<Clear_t>(o);
        if (g_atlasCounting || g_drawBefore) {
            if (auto o = SwapVtable(*out, kDeviceDrawPrimitive, reinterpret_cast<void*>(&HookDrawPrimitive)))
                g_DrawPrimitive = reinterpret_cast<DrawPrimitive_t>(o);
            if (auto o = SwapVtable(*out, kDeviceDrawIndexedPrimitive, reinterpret_cast<void*>(&HookDrawIndexedPrimitive)))
                g_DrawIndexedPrimitive = reinterpret_cast<DrawIndexedPrimitive_t>(o);
        }
        if (testinput::Active()) {  // local test tools: the frame capture
            if (auto o = SwapVtable(*out, 83, reinterpret_cast<void*>(&HookDrawUP))) g_DrawUP = reinterpret_cast<DrawUP_t>(o);
            if (auto o = SwapVtable(*out, 84, reinterpret_cast<void*>(&HookDrawIndexedUP)))
                g_DrawIndexedUP = reinterpret_cast<DrawIndexedUP_t>(o);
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
        if (g_atlasCounting) logger::Write("D3D9: sun shadow atlas draw counting on (graphics self-test)");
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
    if (auto* exe = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr))) {
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(exe);
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(exe + dos->e_lfanew);
        g_exeLo = reinterpret_cast<uintptr_t>(exe);
        g_exeHi = g_exeLo + nt->OptionalHeader.SizeOfImage;
    }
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
    if (i >= kMaxListeners) return logger::Write("D3D9: listener list full, a listener was NOT installed");
    g_listeners[i] = {onPresent, onBeforeReset};
    g_listenerCount.fetch_add(1);  // published after the slot is written
}
void EnableAtlasCounting() { g_atlasCounting = true; }
void SetAtlasSkip(int from, int to) {
    g_skipFrom.store(from);
    g_skipTo.store(to);
}
void SetPsSkip(const uintptr_t* list, int n) {
    n = std::clamp(n, 0, 8);
    for (int i = 0; i < n; ++i) g_skipPs[i].store(list[i]);
    g_skipPsN.store(n);
}
uint32_t PsSkipped() { return g_skipped.load(); }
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

void SetRenderScale(int pct) {
    pct = std::clamp(pct, renderscale::kMinPct, renderscale::kMaxPct);
    if (g_rsWanted.exchange(pct) != pct) logger::Info("RenderScale: {}% asked (now {}%)", pct, g_rsApplied.load());
}
int RenderScaleWanted() { return g_rsWanted.load(); }
int RenderScaleApplied() { return g_rsApplied.load(); }

ViewScope::ViewScope(IDirect3DDevice9* dev) : dev_(dev), outer_(t_view == 0) {
    ++t_view;
    if (!outer_ || !dev_) return;
    t_proxyUsed = t_resolved = false;
    if (g_rsApplied.load(std::memory_order_relaxed) >= 100) return;
    IDirect3DSurface9* back = nullptr;
    if (FAILED(dev_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
    D3DSURFACE_DESC d{};
    if (FAILED(back->GetDesc(&d)) || !EnsureProxy(dev_, d.Width, d.Height, d.Format)) {
        back->Release();
        return;
    }
    t_back = back;
    if (g_traceWanted.exchange(false) || g_traceAuto.exchange(false)) {
        t_trace = 80;
        g_traceAfter = 12;
        logger::Info("RenderScale: trace of one view render at {}% (back buffer {}x{}, picture {}x{})", g_rsApplied.load(),
                     d.Width, d.Height, g_proxyW.load(), g_proxyH.load());
    }
}

ViewScope::~ViewScope() {
    --t_view;
    if (!outer_) return;
    if (t_trace > 0) {
        t_trace = 0;
        logger::Info("RenderScale: trace: end of the view render (picture {}, {})", t_proxyUsed ? "in the proxy" : "not in the proxy",
                     t_resolved ? "upscaled by the post effects" : "not upscaled yet");
    }
    if (t_back && t_proxyUsed) {
        g_rsProxyFrames.fetch_add(1, std::memory_order_relaxed);
        if (!t_resolved && g_proxySurf) {
            OwnDrawScope own;
            g_StretchRect(dev_, g_proxySurf, nullptr, t_back, nullptr, D3DTEXF_LINEAR);
            g_SetRenderTarget(dev_, 0, t_back);
            t_rt0 = {};
            SurfSize(t_back, t_rt0W, t_rt0H);
            g_rsFallbacks.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (t_back) t_back->Release();
    t_back = nullptr;
    t_proxyUsed = t_resolved = false;
}

IDirect3DTexture9* ViewScope::Proxy() const { return t_back && t_proxyUsed ? g_proxy : nullptr; }

void ViewScope::Resolved() {
    t_resolved = true;
    t_rt0 = {};
    SurfSize(t_back, t_rt0W, t_rt0H);
}

void SetTestViewportFix(bool on) { g_rsViewportFix = on; }
RenderScaleState GetRenderScaleState() {
    RenderScaleState s;
    s.wanted = g_rsWanted.load();
    s.applied = g_rsApplied.load();
    s.sceneW = g_proxyW.load(), s.sceneH = g_proxyH.load();
    s.targetsScaled = g_rsTargets.load();
    s.proxyFrames = g_rsProxyFrames.load();
    s.fallbacks = g_rsFallbacks.load();
    s.viewports = g_rsViewports.load(), s.scissors = g_rsScissors.load(), s.rects = g_rsRects.load();
    s.scaledOutside = g_rsOutside.load();
    s.twinBinds = g_rsTwinBinds.load(), s.dimsPatched = g_rsDimsPatched.load();
    return s;
}
void RequestRenderScaleTrace() { g_traceWanted = true; }
}  // namespace d3d9hook
