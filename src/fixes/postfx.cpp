// Post-processing options.
//
// The game's D3D9 renderer runs its post chain in one function (0x140D68330, renderer vtable 0x1412D6438 slot
// 0x13), gated by a bit field at renderer+0x24. The engine bits come from Renderer/* config values and level
// scripts, refreshed every frame (0x1409E75A0, from Game::Tick). DS2Fix changes values at the point the game
// reads them, every frame, so all options apply live and the defaults change nothing:
//
//   Depth of field  The DoF pass (0x140D5F8A4) builds BlurParams = {BlurStart, 1/BlurRange, MaxBlur, 1} from the
//                   renderer copy of the level/camera DepthOfFieldDesc (+0x624/+0x628/+0x62C, written each frame
//                   by 0x14011C764). We scale MaxBlur; 0 = sharp. The same pass also applies colour grading, so
//                   the pass itself is never skipped.
//   Colour grading  The DoF pass uses its CLUT materials when bit 5 (Renderer/CLUT) is set and a CLUT is loaded;
//                   clearing the bit in the pass picks the plain DoF material (no colour lookup).
//   God rays        Bit 0x12 in the post chain gates the ray pass (0x140D610CC) and the ray composite.
//   Heat haze       Bit 0xB gates the distortion composite (0x140D5DB60): heat haze and other refraction effects.
//   Bloom           The HDR final pass (0x140D79234) copies the bloom scale (HDR object +0x38) into the
//                   g_fBloomScale shader parameter every frame, on both the tone-mapped and plain paths.
//   Film grain      Not in the game (its NoiseTexture is the SSAO rotation noise). DS2Fix draws its own: a tiling
//                   random texture over the frame at Present, modulate-2x blended, offset randomly every frame.
//                   Fixed function only, all device state saved and restored with a state block.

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

namespace fixes::postfx {
namespace {
constexpr const wchar_t* kSection = L"PostFX";

std::atomic<float> g_dof{1.0f};
std::atomic<float> g_bloom{1.0f};
std::atomic<float> g_grain{0.0f};  // 0..1
std::atomic<bool> g_clut{true};
std::atomic<bool> g_godRays{true};
std::atomic<bool> g_heatHaze{true};

SafetyHookMid g_dofHook, g_clutHook, g_godRaysHook, g_distortionHook, g_bloomToneHook, g_bloomFinalHook;

// ---- engine hooks (render thread)

// At 0x140D5F9FD: xmm1 = MaxBlur, stored into BlurParams.z a few instructions later.
void OnDofBlur(safetyhook::Context& ctx) {
    float k = g_dof.load(std::memory_order_relaxed);
    if (k != 1.0f) ctx.xmm1.f32[0] *= k;
}
// At 0x140D5FA37 `shr eax, 5`: eax = renderer flags, bit 5 = colour grading.
void OnClut(safetyhook::Context& ctx) {
    if (!g_clut.load(std::memory_order_relaxed)) ctx.rax &= ~uintptr_t{1u << 5};
}
// At 0x140D68390 `shr ecx, 0x12`: ecx = renderer flags, bit 0x12 = god rays.
void OnGodRays(safetyhook::Context& ctx) {
    if (!g_godRays.load(std::memory_order_relaxed)) ctx.rcx &= ~uintptr_t{1u << 0x12};
}
// At 0x140D68447 `shr eax, 0xB`: eax = renderer flags, bit 0xB = distortion.
void OnDistortion(safetyhook::Context& ctx) {
    if (!g_heatHaze.load(std::memory_order_relaxed)) ctx.rax &= ~uintptr_t{1u << 0xB};
}
// Before `mov rax, [rdi+0x188]; movss [rax+0x20], xmm0`: xmm0 = bloom scale for this frame.
void OnBloom(safetyhook::Context& ctx) {
    float k = g_bloom.load(std::memory_order_relaxed);
    if (k != 1.0f) ctx.xmm0.f32[0] *= k;
}

// ---- film grain (Present, render thread)

constexpr UINT kNoiseSize = 256;
IDirect3DTexture9* g_noise = nullptr;  // managed pool: survives Reset
IDirect3DStateBlock9* g_state = nullptr;  // released before Reset
IDirect3DDevice9* g_noiseDevice = nullptr;
bool g_grainFailed = false;
bool g_grainLogged = false;
uint32_t g_rng = 0x9E3779B9u;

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

struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};

void DrawGrain(IDirect3DDevice9* dev, float strength) {
    if (g_noiseDevice != dev) {  // first use, or a new device
        if (g_noise) g_noise->Release();
        g_noise = nullptr;
        if (g_state) g_state->Release();
        g_state = nullptr;
        if (!CreateNoise(dev)) {
            g_grainFailed = true;
            logger::Write("PostFX: film grain texture could not be created, grain disabled");
            return;
        }
    }
    if (!g_state && FAILED(dev->CreateStateBlock(D3DSBT_ALL, &g_state))) {
        g_grainFailed = true;
        logger::Write("PostFX: film grain state block could not be created, grain disabled");
        return;
    }

    IDirect3DSurface9* back = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);

    g_state->Capture();
    IDirect3DSurface9* oldRt = nullptr;
    IDirect3DSurface9* oldDs = nullptr;
    IDirect3DVertexBuffer9* oldVb = nullptr;
    UINT oldVbOffset = 0, oldVbStride = 0;
    dev->GetRenderTarget(0, &oldRt);
    dev->GetDepthStencilSurface(&oldDs);
    dev->GetStreamSource(0, &oldVb, &oldVbOffset, &oldVbStride);

    if (SUCCEEDED(dev->BeginScene())) {
        dev->SetRenderTarget(0, back);  // also resets the viewport to the whole back buffer
        dev->SetDepthStencilSurface(nullptr);
        dev->SetPixelShader(nullptr);
        dev->SetVertexShader(nullptr);
        dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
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
        dev->SetRenderState(D3DRS_SHADEMODE, D3DSHADE_GOURAUD);
        dev->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                                                        D3DCOLORWRITEENABLE_BLUE);
        // Modulate 2x: out = 2 * src * dst, src = 0.5 + k * (noise - 0.5)  ->  dst * (1 + 2k * (noise - 0.5)).
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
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
        float ou = static_cast<float>(Rand() % kNoiseSize) / kNoiseSize;
        float ov = static_cast<float>(Rand() % kNoiseSize) / kNoiseSize;
        D3DCOLOR c = D3DCOLOR_ARGB(255, half, half, half);
        Vertex v[4] = {{-0.5f, -0.5f, 0, 1, c, ou, ov},
                       {w - 0.5f, -0.5f, 0, 1, c, ou + su, ov},
                       {-0.5f, h - 0.5f, 0, 1, c, ou, ov + sv},
                       {w - 0.5f, h - 0.5f, 0, 1, c, ou + su, ov + sv}};
        dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(Vertex));
        dev->EndScene();
    }

    dev->SetRenderTarget(0, oldRt);
    dev->SetDepthStencilSurface(oldDs);
    dev->SetStreamSource(0, oldVb, oldVbOffset, oldVbStride);
    g_state->Apply();  // after SetRenderTarget, which resets the viewport
    if (oldRt) oldRt->Release();
    if (oldDs) oldDs->Release();
    if (oldVb) oldVb->Release();
    back->Release();

    if (!g_grainLogged) {
        g_grainLogged = true;
        logger::Info("PostFX: film grain drawing at {}x{}", desc.Width, desc.Height);
    }
}

void OnPresent(IDirect3DDevice9* dev) {
    float s = g_grain.load(std::memory_order_relaxed);
    if (s <= 0.0f || g_grainFailed || !dev) return;
    DrawGrain(dev, s);
}

void OnBeforeReset() {
    if (g_state) g_state->Release();
    g_state = nullptr;
}

// ---- setup

void LoadSettings() {
    g_dof = std::clamp(config::GetFloat(kSection, L"DepthOfField", 1.0f), 0.0f, 2.0f);
    g_bloom = std::clamp(config::GetFloat(kSection, L"Bloom", 1.0f), 0.0f, 3.0f);
    g_grain = std::clamp(config::GetFloat(kSection, L"FilmGrain", 0.0f), 0.0f, 100.0f) / 100.0f;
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
    bool bloomA = Hook(g_bloomToneHook, patches::kPostBloomToneMap, OnBloom);
    bool bloomB = Hook(g_bloomFinalHook, patches::kPostBloomFinal, OnBloom);
    add(bloomA && bloomB, "bloom");
    d3d9hook::AddListener(&OnPresent, &OnBeforeReset);
    add(true, "film grain");
    logger::Info("PostFX: hooked {}{}{}", ok, missing.empty() ? "" : "; NOT found (unchanged): ", missing);
}
}  // namespace fixes::postfx
