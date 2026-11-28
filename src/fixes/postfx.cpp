// Post-processing options.
//
// The exe contains two renderers: Direct3D 11 (code around 0x140D4xxxx-0x140D7xxxx, never created on PC) and
// the Direct3D 9 one the game actually uses (renderer vtable 0x1415DE3D0, a View subclass). All hooks below are in
// the D3D9 renderer. Its post chain is one function (0x14076BD74), gated by a bit field at renderer+0x24 that is
// refreshed every frame from Renderer/* config values and level scripts (0x1409E75A0, from Game::Tick). DS2Fix
// changes values at the point the game reads them, every frame, so all options apply live and the defaults
// change nothing:
//
//   Depth of field  The DoF pass (0x14076943C) builds BlurParams = {BlurStart, 1/BlurRange, MaxBlur, 1} from the
//                   renderer copy of the level/camera DepthOfFieldDesc (+0x624/+0x628/+0x62C, written each frame
//                   by 0x14011C764). We scale MaxBlur; 0 = sharp. The same pass also applies colour grading, so
//                   the pass itself is never skipped.
//   Colour grading  The DoF pass uses its CLUT materials when bit 5 (Renderer/CLUT) is set and a CLUT is loaded;
//                   clearing the bit in the pass picks the plain DoF material (no colour lookup).
//   God rays        Bit 0x12 in the post chain gates the ray pass (0x140768538) and the ray composite.
//   Heat haze       Bit 0xB gates the distortion composite (0x14076A620): heat haze and other refraction effects.
//   Bloom           The HDR final pass (0x14077A8C0) passes the bloom scale (HDR object +0x38) to the pixel shader
//                   (c6) every frame.
//   Sharpen         Not used by the D3D9 renderer. DS2Fix's own contrast-adaptive sharpen (CAS), run right after the
//                   post chain returns, on the render target it left bound, so the HUD (drawn later) isn't
//                   sharpened. If that never works (other thread, unexpected target format), it runs on the back
//                   buffer at Present instead, HUD included, and the log says so.
//   Film grain      Not in the game (its NoiseTexture is the SSAO rotation noise). DS2Fix draws its own: a tiling
//                   random texture over the frame at Present, modulate-2x blended, offset randomly 30 times a second
//                   (not every frame: the grain would flicker faster, and look finer, the higher the frame rate).
//
// Our passes save and restore all device state with a state block (plus render target, depth surface and stream
// 0, which state blocks don't cover), so the engine's own state cache stays valid.
//
// Threads: the game renders on its own render thread (the post chain runs there) and calls Present from another
// thread; the device is created with D3DCREATE_MULTITHREADED. Sharpening runs on the render thread right after the
// post chain, film grain on the Present thread. Each path has its own state block. (Sharpening used to require the
// Present thread, so it never ran before the HUD and always fell back to Present, HUD included: found by the
// graphics self-test, an in-game check.)
//
// Motion blur: the D3D9 renderer sets up MotionBlur/CameraBlur materials but never renders them, and DS2Fix can't
// reach the scene depth (an engine-owned colour target, no readable depth surface), so it isn't offered.

#include "fixes/postfx.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>

#include <safetyhook.hpp>

#include "config.h"
#include "d3d9hook.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

#include "fixes/shaders/sharpen_ps.h"

namespace fixes::postfx {
namespace {
constexpr const wchar_t* kSection = L"PostFX";

std::atomic<float> g_dof{1.0f};
std::atomic<float> g_bloom{1.0f};
std::atomic<float> g_grain{0.0f};    // 0..1
std::atomic<float> g_sharpen{0.0f};  // 0..1
std::atomic<bool> g_clut{true};
std::atomic<bool> g_godRays{true};
std::atomic<bool> g_heatHaze{true};

// Hook counters for GetTestState (render thread writes, any thread reads; a relaxed add per hook per frame).
std::atomic<uint32_t> g_dofHits{0}, g_clutHits{0}, g_clutOn{0}, g_godRayHits{0}, g_godRayOn{0}, g_hazeHits{0},
    g_hazeOn{0}, g_bloomHits{0}, g_sharpenRuns{0}, g_grainDraws{0};
std::atomic<float> g_gameMaxBlur{0}, g_gameBloom{0}, g_gameBlurStart{0}, g_gameBlurRange{0};

// Self-test overrides (SetTestFocus / SetTestDistortion).
std::atomic<bool> g_testFocus{false}, g_testDistortion{false};
std::atomic<uint32_t> g_focusForced{0}, g_distortionFilled{0};
std::atomic<int> g_distortionFormat{0};
constexpr float kTestBlurStart = 0.0f, kTestBlurRange = 1.0f;
float g_savedBlurStart = 0, g_savedBlurRange = 0;  // render thread: the game's focus while ours is written
bool g_focusWritten = false;

SafetyHookMid g_dofHook, g_clutHook, g_godRaysHook, g_distortionHook, g_distortionClearHook, g_bloomHook;
SafetyHookInline g_chainHook;

// ---- engine hooks (render thread)

// At 0x140769677: xmm1 = MaxBlur, stored into BlurParams.z a few instructions later; rdi = renderer. The next
// instructions read BlurStart / BlurRange from [rdi+0x624] / [rdi+0x628] (the game rewrites them every frame).
void OnDofBlur(safetyhook::Context& ctx) {
    g_dofHits.fetch_add(1, std::memory_order_relaxed);
    g_gameMaxBlur.store(ctx.xmm1.f32[0], std::memory_order_relaxed);
    auto* focus = reinterpret_cast<float*>(ctx.rdi + 0x624);
    bool ours = g_focusWritten && focus[0] == kTestBlurStart && focus[1] == kTestBlurRange;
    if (!ours) {  // what the game wrote this frame
        g_savedBlurStart = focus[0];
        g_savedBlurRange = focus[1];
    }
    g_gameBlurStart.store(g_savedBlurStart, std::memory_order_relaxed);
    g_gameBlurRange.store(g_savedBlurRange, std::memory_order_relaxed);
    if (g_testFocus.load(std::memory_order_relaxed)) {
        // Self-test: blur everything in view, so the strength below shows in any scene.
        focus[0] = kTestBlurStart;
        focus[1] = kTestBlurRange;
        g_focusWritten = true;
        if (ctx.xmm1.f32[0] < 0.05f) ctx.xmm1.f32[0] = 0.5f;
        g_focusForced.fetch_add(1, std::memory_order_relaxed);
    } else if (g_focusWritten) {
        // Put the game's focus back, in case it doesn't rewrite it every frame after all.
        if (ours) {
            focus[0] = g_savedBlurStart;
            focus[1] = g_savedBlurRange;
        }
        g_focusWritten = false;
    }
    float k = g_dof.load(std::memory_order_relaxed);
    if (k != 1.0f) ctx.xmm1.f32[0] *= k;
}
// At 0x1407694E8 `shr eax, 5`: eax = renderer flags, bit 5 = colour grading.
void OnClut(safetyhook::Context& ctx) {
    g_clutHits.fetch_add(1, std::memory_order_relaxed);
    if (ctx.rax & (1u << 5)) g_clutOn.fetch_add(1, std::memory_order_relaxed);
    if (!g_clut.load(std::memory_order_relaxed)) ctx.rax &= ~uintptr_t{1u << 5};
}
// At 0x14076BE22 `shr ecx, 0x12`: ecx = renderer flags, bit 0x12 = god rays.
void OnGodRays(safetyhook::Context& ctx) {
    g_godRayHits.fetch_add(1, std::memory_order_relaxed);
    if (ctx.rcx & (1u << 0x12)) g_godRayOn.fetch_add(1, std::memory_order_relaxed);
    if (!g_godRays.load(std::memory_order_relaxed)) ctx.rcx &= ~uintptr_t{1u << 0x12};
}
// At 0x14076BF19 `shr eax, 0xB`: eax = renderer flags, bit 0xB = distortion. The distortion pass (0x1407682E0) sets
// the bit only when it drew at least one distortion object this frame, so the bit is the game's own "something
// distorts in view".
void OnDistortion(safetyhook::Context& ctx) {
    g_hazeHits.fetch_add(1, std::memory_order_relaxed);
    if (ctx.rax & (1u << 0xB)) g_hazeOn.fetch_add(1, std::memory_order_relaxed);
    if (g_testDistortion.load(std::memory_order_relaxed)) ctx.rax |= uintptr_t{1u << 0xB};  // self-test: buffer filled
    if (!g_heatHaze.load(std::memory_order_relaxed)) ctx.rax &= ~uintptr_t{1u << 0xB};
}

std::atomic<IDirect3DDevice9*> g_device{nullptr};  // the game's device, seen at Present

// At 0x140768383 in the distortion pass, right after it cleared the distortion buffer (render target 0 now) to
// "no offset". Self-test only: fill it with full offsets in vertical stripes (64 px on, 64 px off), so wherever the
// composite runs the picture is torn at every stripe edge.
void OnDistortionClear(safetyhook::Context&) {
    if (!g_testDistortion.load(std::memory_order_relaxed)) return;
    IDirect3DDevice9* dev = g_device.load();
    if (!dev) return;
    IDirect3DSurface9* rt = nullptr;
    D3DSURFACE_DESC d{};
    if (FAILED(dev->GetRenderTarget(0, &rt)) || !rt) return;
    bool desc = SUCCEEDED(rt->GetDesc(&d));
    rt->Release();
    if (!desc) return;
    g_distortionFormat.store(static_cast<int>(d.Format), std::memory_order_relaxed);
    D3DRECT stripes[64];
    DWORD n = 0;
    for (UINT x = 0; x < d.Width && n < 64; x += 128) stripes[n++] = {static_cast<LONG>(x), 0, static_cast<LONG>(std::min(x + 64, d.Width)), static_cast<LONG>(d.Height)};
    if (SUCCEEDED(dev->Clear(n, stripes, D3DCLEAR_TARGET, D3DCOLOR_ARGB(255, 255, 255, 255), 1.0f, 0)))
        g_distortionFilled.fetch_add(1, std::memory_order_relaxed);
}
// At 0x14077AA1D, after `movss xmm0, [rsi+0x38]`: xmm0 = bloom scale for this frame.
void OnBloom(safetyhook::Context& ctx) {
    g_bloomHits.fetch_add(1, std::memory_order_relaxed);
    g_gameBloom.store(ctx.xmm0.f32[0], std::memory_order_relaxed);
    float k = g_bloom.load(std::memory_order_relaxed);
    if (k != 1.0f) ctx.xmm0.f32[0] *= k;
}

// ---- shared D3D9 state (render thread)

std::atomic<uint32_t> g_presents{0};               // Present calls so far
IDirect3DStateBlock9* g_state = nullptr;       // Present thread (grain, sharpen fallback); released before Reset
IDirect3DStateBlock9* g_chainState = nullptr;  // render thread (sharpen after the post chain); released before Reset
std::atomic<bool> g_stateFailed{false};

// Saves all device state on construction and restores it on destruction.
class SavedState {
public:
    // `block`: the state block of the calling thread's path (g_state or g_chainState).
    SavedState(IDirect3DDevice9* dev, IDirect3DStateBlock9*& block) : dev_(dev), block_(block) {
        if (!block && !g_stateFailed && FAILED(dev->CreateStateBlock(D3DSBT_ALL, &block))) {
            g_stateFailed = true;
            logger::Write("PostFX: state block could not be created, DS2Fix post effects disabled");
        }
        if (!block) return;
        block->Capture();
        dev->GetRenderTarget(0, &rt_);
        dev->GetDepthStencilSurface(&ds_);
        dev->GetStreamSource(0, &vb_, &vbOffset_, &vbStride_);
        ok_ = true;
    }
    ~SavedState() {
        if (!ok_) return;
        dev_->SetRenderTarget(0, rt_);
        dev_->SetDepthStencilSurface(ds_);
        dev_->SetStreamSource(0, vb_, vbOffset_, vbStride_);
        block_->Apply();  // after SetRenderTarget, which resets the viewport
        if (rt_) rt_->Release();
        if (ds_) ds_->Release();
        if (vb_) vb_->Release();
    }
    bool ok() const { return ok_; }
    SavedState(const SavedState&) = delete;
    SavedState& operator=(const SavedState&) = delete;

private:
    IDirect3DDevice9* dev_;
    IDirect3DStateBlock9*& block_;
    IDirect3DSurface9* rt_ = nullptr;
    IDirect3DSurface9* ds_ = nullptr;
    IDirect3DVertexBuffer9* vb_ = nullptr;
    UINT vbOffset_ = 0, vbStride_ = 0;
    bool ok_ = false;
};

// Full-screen quad states shared by our passes: no depth, stencil, culling, fog or blending; RGB writes only.
void CommonStates(IDirect3DDevice9* dev, IDirect3DSurface9* target) {
    dev->SetRenderTarget(0, target);  // also resets the viewport to the whole target
    dev->SetDepthStencilSurface(nullptr);
    dev->SetVertexShader(nullptr);
    dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_CLIPPLANEENABLE, 0);
    dev->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE,
                        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
}

struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};

void DrawQuad(IDirect3DDevice9* dev, float w, float h, D3DCOLOR c, float u0, float v0, float u1, float v1) {
    Vertex v[4] = {{-0.5f, -0.5f, 0, 1, c, u0, v0},
                   {w - 0.5f, -0.5f, 0, 1, c, u1, v0},
                   {-0.5f, h - 0.5f, 0, 1, c, u0, v1},
                   {w - 0.5f, h - 0.5f, 0, 1, c, u1, v1}};
    dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(Vertex));
}

// Inside the game's scene BeginScene fails; outside (at Present) we need our own.
template <class F>
void InScene(IDirect3DDevice9* dev, F&& draw) {
    bool began = SUCCEEDED(dev->BeginScene());
    draw();
    if (began) dev->EndScene();
}

// ---- sharpen

IDirect3DPixelShader9* g_sharpenPS = nullptr;  // not a pool resource: survives Reset
IDirect3DTexture9* g_copy = nullptr;           // default pool: released before Reset
UINT g_copyW = 0, g_copyH = 0;
D3DFORMAT g_copyFormat = D3DFMT_UNKNOWN;
bool g_sharpenFailed = false;
std::atomic<bool> g_chainWorks{false};  // sharpened before the HUD at least once
uint32_t g_lastChainPresent = ~0u;       // render thread: g_presents when the post chain last sharpened
int g_sharpenOnFrames = 0;               // Present thread: frames in a row with sharpening on
bool g_loggedChainMode = false, g_loggedPresentMode = false, g_loggedSkip = false, g_loggedFormat = false, g_loggedCopy = false;

bool SharpenableFormat(D3DFORMAT f) {
    return f == D3DFMT_A8R8G8B8 || f == D3DFMT_X8R8G8B8 || f == D3DFMT_A2R10G10B10 || f == D3DFMT_A2B10G10R10;
}

void ReleaseCopy() {
    if (g_copy) g_copy->Release();
    g_copy = nullptr;
    g_copyW = g_copyH = 0;
}

// Sharpens `target` in place (copy it, then draw the CAS pass from the copy back into it). Returns false if the
// target isn't suitable.
bool Sharpen(IDirect3DDevice9* dev, IDirect3DSurface9* target, float strength, bool beforeHud) {
    D3DSURFACE_DESC desc;
    if (FAILED(target->GetDesc(&desc))) return false;
    if (!SharpenableFormat(desc.Format)) {
        if (!g_loggedFormat) {
            g_loggedFormat = true;
            logger::Info("PostFX: {} target format {} can't be sharpened", beforeHud ? "post chain" : "back buffer",
                         static_cast<int>(desc.Format));
        }
        return false;
    }

    if (!g_sharpenPS && FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(kSharpenPS), &g_sharpenPS))) {
        g_sharpenFailed = true;
        logger::Write("PostFX: sharpen shader could not be created, sharpening disabled");
        return false;
    }
    if (!g_copy || g_copyW != desc.Width || g_copyH != desc.Height || g_copyFormat != desc.Format) {
        ReleaseCopy();
        if (FAILED(dev->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, desc.Format, D3DPOOL_DEFAULT,
                                      &g_copy, nullptr))) {
            logger::Info("PostFX: sharpen copy texture {}x{} format {} could not be created", desc.Width, desc.Height,
                         static_cast<int>(desc.Format));
            g_copy = nullptr;
            return false;
        }
        g_copyW = desc.Width;
        g_copyH = desc.Height;
        g_copyFormat = desc.Format;
    }
    IDirect3DSurface9* copySurf = nullptr;
    if (FAILED(g_copy->GetSurfaceLevel(0, &copySurf))) return false;
    HRESULT hr = dev->StretchRect(target, nullptr, copySurf, nullptr, D3DTEXF_NONE);
    copySurf->Release();
    if (FAILED(hr)) {
        if (!g_loggedCopy) {
            g_loggedCopy = true;
            logger::Info("PostFX: copying the {} for sharpening didn't work ({:#x})", beforeHud ? "post chain target" : "back buffer",
                         static_cast<uint32_t>(hr));
        }
        return false;
    }

    {
        SavedState saved(dev, beforeHud ? g_chainState : g_state);
        if (!saved.ok()) return false;
        CommonStates(dev, target);
        dev->SetPixelShader(g_sharpenPS);
        dev->SetTexture(0, g_copy);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
        float s = std::clamp(strength, 0.0f, 1.0f);
        // CAS sharpness 0..1, faded in over the first 25% so low values are subtle.
        float c0[4] = {1.0f / desc.Width, 1.0f / desc.Height, s, std::min(1.0f, s * 4.0f)};
        dev->SetPixelShaderConstantF(0, c0, 1);
        InScene(dev, [&] {
            DrawQuad(dev, static_cast<float>(desc.Width), static_cast<float>(desc.Height), 0xFFFFFFFF, 0, 0, 1, 1);
        });
    }
    g_sharpenRuns.fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedChainMode && beforeHud) {
        g_loggedChainMode = true;
        logger::Info("PostFX: sharpening the 3D scene before the HUD ({}x{}, format {})", desc.Width, desc.Height,
                     static_cast<int>(desc.Format));
    }
    if (!g_loggedPresentMode && !beforeHud) {
        g_loggedPresentMode = true;
        logger::Info("PostFX: sharpening at Present, the HUD is sharpened too ({}x{})", desc.Width, desc.Height);
    }
    return true;
}

// Detour for the post chain (0x14076BD74, render thread): run it, then sharpen the render target it leaves bound.
// At most once per presented frame: the render thread may run a frame ahead of Present, so "this frame" is "since
// the Present count last changed".
void __fastcall PostChainDetour(void* renderer) {
    g_chainHook.call(renderer);
    float s = g_sharpen.load(std::memory_order_relaxed);
    if (s <= 0.0f || g_sharpenFailed) return;
    IDirect3DDevice9* dev = g_device.load();
    uint32_t presents = g_presents.load(std::memory_order_relaxed);
    if (!dev || presents == g_lastChainPresent) return;

    IDirect3DSurface9* rt = nullptr;
    IDirect3DSurface9* back = nullptr;
    bool done = false;
    if (SUCCEEDED(dev->GetRenderTarget(0, &rt)) && rt && SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) {
        D3DSURFACE_DESC rd, bd;
        // Only a full-size target: smaller ones are render-to-texture views (reflections, previews).
        if (SUCCEEDED(rt->GetDesc(&rd)) && SUCCEEDED(back->GetDesc(&bd)) && rd.Width == bd.Width && rd.Height == bd.Height)
            done = Sharpen(dev, rt, s, true);
        else if (!g_loggedSkip) {
            g_loggedSkip = true;
            logger::Info("PostFX: post chain ended on a {}x{} target (back buffer {}x{}), not sharpened there", rd.Width,
                         rd.Height, bd.Width, bd.Height);
        }
    }
    if (back) back->Release();
    if (rt) rt->Release();
    if (done) {
        g_lastChainPresent = presents;
        g_chainWorks = true;
    }
}

// ---- film grain

constexpr UINT kNoiseSize = 256;
constexpr double kGrainHz = 30;  // new grain pattern this many times a second, at any frame rate
IDirect3DTexture9* g_noise = nullptr;  // managed pool: survives Reset
IDirect3DDevice9* g_noiseDevice = nullptr;
bool g_grainFailed = false;
bool g_grainLogged = false;
uint32_t g_rng = 0x9E3779B9u;
int64_t g_grainPeriod = -1;  // timing::Period of the current offset
float g_grainU = 0, g_grainV = 0;

uint32_t Rand() {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

bool CreateNoise(IDirect3DDevice9* dev) {
    if (FAILED(dev->CreateTexture(kNoiseSize, kNoiseSize, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_noise, nullptr)))
        return false;
    D3DLOCKED_RECT r;
    if (FAILED(g_noise->LockRect(0, &r, nullptr, 0))) {
        g_noise->Release();
        g_noise = nullptr;
        return false;
    }
    for (UINT y = 0; y < kNoiseSize; ++y) {
        auto row = reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(r.pBits) + y * r.Pitch);
        for (UINT x = 0; x < kNoiseSize; ++x) {
            // Sum of two uniforms: a softer, roughly bell-shaped grain than plain white noise.
            uint32_t v = ((Rand() & 0xFF) + (Rand() & 0xFF)) >> 1;
            row[x] = 0xFF000000u | (v << 16) | (v << 8) | v;
        }
    }
    g_noise->UnlockRect(0);
    g_noiseDevice = dev;
    return true;
}

void DrawGrain(IDirect3DDevice9* dev, IDirect3DSurface9* back, float strength) {
    if (g_noiseDevice != dev) {  // first use, or a new device
        if (g_noise) g_noise->Release();
        g_noise = nullptr;
        if (!CreateNoise(dev)) {
            g_grainFailed = true;
            logger::Write("PostFX: film grain texture could not be created, grain disabled");
            return;
        }
    }
    D3DSURFACE_DESC desc;
    if (FAILED(back->GetDesc(&desc))) return;

    {
        SavedState saved(dev, g_state);
        if (!saved.ok()) return;
        CommonStates(dev, back);
        dev->SetPixelShader(nullptr);
        dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
        // Modulate 2x: out = 2 * src * dst, src = 0.5 + k * (noise - 0.5)  ->  dst * (1 + 2k * (noise - 0.5)).
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR);
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
        float k = std::clamp(strength, 0.0f, 1.0f) * 0.35f;  // 100% = +-35% brightness at the extremes
        auto kb = static_cast<DWORD>(k * 255.0f + 0.5f);
        auto half = static_cast<DWORD>((1.0f - k) * 0.5f * 255.0f + 0.5f);
        dev->SetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(255, kb, kb, kb));
        // Stage 0: noise * k. Stage 1: + 0.5 * (1 - k) from the vertex colour.
        dev->SetTexture(0, g_noise);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_TFACTOR);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
        dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
        dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
        dev->SetTexture(1, nullptr);
        dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_ADD);
        dev->SetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
        dev->SetTextureStageState(1, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        dev->SetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_CURRENT);
        dev->SetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 0);
        dev->SetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
        dev->SetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);

        // One grain cell about one pixel at 1080p; scaled with the resolution so it looks the same at 1440p/4K.
        float w = static_cast<float>(desc.Width), h = static_cast<float>(desc.Height);
        float cell = std::max(1.0f, h / 1080.0f);
        float su = w / (kNoiseSize * cell), sv = h / (kNoiseSize * cell);
        if (int64_t period = timing::Period(timing::Seconds(), kGrainHz); period != g_grainPeriod) {
            g_grainPeriod = period;
            g_grainU = static_cast<float>(Rand() % kNoiseSize) / kNoiseSize;
            g_grainV = static_cast<float>(Rand() % kNoiseSize) / kNoiseSize;
        }
        float ou = g_grainU, ov = g_grainV;
        InScene(dev, [&] { DrawQuad(dev, w, h, D3DCOLOR_ARGB(255, half, half, half), ou, ov, ou + su, ov + sv); });
    }
    g_grainDraws.fetch_add(1, std::memory_order_relaxed);
    if (!g_grainLogged) {
        g_grainLogged = true;
        logger::Info("PostFX: film grain drawing at {}x{}", desc.Width, desc.Height);
    }
}

// ---- Present / Reset listeners

void OnPresent(IDirect3DDevice9* dev) {
    if (!dev) return;
    g_device = dev;
    g_presents.fetch_add(1, std::memory_order_relaxed);

    float sharpen = g_sharpen.load(std::memory_order_relaxed);
    float grain = g_grain.load(std::memory_order_relaxed);
    // Present fallback for sharpening only if the before-HUD path hasn't worked in the first 30 frames with sharpening
    // on (once it has worked, frames without a 3D scene, e.g. menus, are left alone).
    g_sharpenOnFrames = sharpen > 0.0f ? g_sharpenOnFrames + 1 : 0;
    bool sharpenHere = sharpen > 0.0f && !g_sharpenFailed && !g_chainWorks && g_sharpenOnFrames > 30;
    bool grainHere = grain > 0.0f && !g_grainFailed;
    if (!sharpenHere && !grainHere) return;
    if (g_stateFailed) return;

    IDirect3DSurface9* back = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
    if (sharpenHere) Sharpen(dev, back, sharpen, false);
    if (grainHere) DrawGrain(dev, back, grain);
    back->Release();
}

void OnBeforeReset() {
    if (g_state) g_state->Release();
    g_state = nullptr;
    if (g_chainState) g_chainState->Release();
    g_chainState = nullptr;
    ReleaseCopy();
}

// ---- setup

void LoadSettings() {
    g_dof = std::clamp(config::GetFloat(kSection, L"DepthOfField", 1.0f), 0.0f, 2.0f);
    g_bloom = std::clamp(config::GetFloat(kSection, L"Bloom", 1.0f), 0.0f, 3.0f);
    g_grain = std::clamp(config::GetFloat(kSection, L"FilmGrain", 0.0f), 0.0f, 100.0f) / 100.0f;
    g_sharpen = std::clamp(config::GetFloat(kSection, L"Sharpen", 0.0f), 0.0f, 100.0f) / 100.0f;
    g_clut = config::GetBool(kSection, L"ColorGrading", true);
    g_godRays = config::GetBool(kSection, L"GodRays", true);
    g_heatHaze = config::GetBool(kSection, L"HeatHaze", true);
}

bool Hook(SafetyHookMid& out, const PatchSpec& spec, safetyhook::MidHookFn fn) {
    uintptr_t at = memory::Resolve(spec);
    if (!at) return false;
    out = safetyhook::create_mid(reinterpret_cast<void*>(at), fn);
    if (!out) {
        logger::Info("PostFX: failed to hook {} at {:#x}", spec.name, at);
        return false;
    }
    return true;
}
}  // namespace

void Reload() { LoadSettings(); }

TestState GetTestState() {
    constexpr auto r = std::memory_order_relaxed;
    TestState t{};
    t.dof = g_dof.load(r);
    t.bloom = g_bloom.load(r);
    t.grain = g_grain.load(r);
    t.sharpen = g_sharpen.load(r);
    t.clut = g_clut.load(r);
    t.godRays = g_godRays.load(r);
    t.heatHaze = g_heatHaze.load(r);
    t.dofHits = g_dofHits.load(r);
    t.clutHits = g_clutHits.load(r);
    t.clutGameOn = g_clutOn.load(r);
    t.godRayHits = g_godRayHits.load(r);
    t.godRayGameOn = g_godRayOn.load(r);
    t.hazeHits = g_hazeHits.load(r);
    t.hazeGameOn = g_hazeOn.load(r);
    t.bloomHits = g_bloomHits.load(r);
    t.sharpenRuns = g_sharpenRuns.load(r);
    t.grainDraws = g_grainDraws.load(r);
    t.lastGameMaxBlur = g_gameMaxBlur.load(r);
    t.lastGameBloom = g_gameBloom.load(r);
    t.lastGameBlurStart = g_gameBlurStart.load(r);
    t.lastGameBlurRange = g_gameBlurRange.load(r);
    t.sharpenBeforeHud = g_chainWorks;
    t.focusForced = g_focusForced.load(r);
    t.distortionFilled = g_distortionFilled.load(r);
    t.distortionFormat = g_distortionFormat.load(r);
    return t;
}

void SetTestFocus(bool on) { g_testFocus = on; }

void SetTestDistortion(bool on) {
    // Without the fill hook the bit alone would composite an empty buffer: nothing to see, so don't force it.
    g_testDistortion = on && static_cast<bool>(g_distortionClearHook);
}

void Install() {
    // Always hooked (pass-through at the defaults) so the menu can change everything live.
    LoadSettings();
    std::string ok, missing;
    auto add = [&](bool hooked, const char* name) {
        std::string& list = hooked ? ok : missing;
        if (!list.empty()) list += ", ";
        list += name;
    };
    add(Hook(g_dofHook, patches::kPostDofBlur, OnDofBlur), "depth of field");
    add(Hook(g_clutHook, patches::kPostClut, OnClut), "colour grading");
    add(Hook(g_godRaysHook, patches::kPostGodRays, OnGodRays), "god rays");
    add(Hook(g_distortionHook, patches::kPostDistortion, OnDistortion), "heat haze");
    add(Hook(g_distortionClearHook, patches::kPostDistortionClear, OnDistortionClear), "heat haze test fill");
    add(Hook(g_bloomHook, patches::kPostBloom, OnBloom), "bloom");

    bool chain = false;
    if (uintptr_t at = memory::Resolve(patches::kPostChain)) {
        g_chainHook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&PostChainDetour));
        chain = static_cast<bool>(g_chainHook);
        if (!chain) logger::Info("PostFX: failed to hook {} at {:#x}", patches::kPostChain.name, at);
    }
    add(chain, "sharpen before HUD");
    if (!chain) logger::Write("PostFX: sharpening will run at Present (HUD included)");

    d3d9hook::AddListener(&OnPresent, &OnBeforeReset);
    add(true, "film grain");
    logger::Info("PostFX: hooked {}{}{}", ok, missing.empty() ? "" : "; NOT found (unchanged): ", missing);
}
}  // namespace fixes::postfx
