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
//                   Fix (#75, always on): the pass radiates the rays from the sun's projected screen point, which
//                   flies off and comes back mirrored as the sun goes beside / behind the camera (shafts jumping or
//                   pointing the wrong way). After the projection (patches::kPostGodRayLight) DS2Fix projects the same
//                   point itself, and when it is far off screen or behind it scales the ray shader's final
//                   multiplier (pRayParams.w) down to 0 (projmath::GodRayFade); on screen nothing changes.
//   Heat haze       Bit 0xB gates the distortion composite (0x14076A620): heat haze and other refraction effects.
//   Bloom           The HDR final pass (0x14077A8C0) passes the bloom scale (HDR object +0x38) to the pixel shader
//                   (c6) every frame; up to 1.0 DS2Fix scales it. Above 1.0 (soft limit, bloomlogic.h) the game keeps
//                   its own 1x and DS2Fix draws the rest right after the pass's quad (patches::kPostBloomDrawn), from
//                   the bloom texture still bound to sampler 1, through a soft knee on the bloom's brightest channel
//                   that keeps its colour (ceiling growing ever slower above 2.0), its white part held back,
//                   screen-blended (shaders/bloom_add.hlsl): the glow grows into dark areas, pixels that are already
//                   bright (lava) get almost nothing and never clip or turn cream. If that pass can't run, the plain
//                   scale is used. F2 Dev Testing switch while it is being tried.
//   Sharpen         Not used by the D3D9 renderer. DS2Fix's own contrast-adaptive sharpen (CAS), run right after the
//                   post chain returns, on the render target it left bound, so the HUD (drawn later) isn't
//                   sharpened. If that never works (other thread, unexpected target format), it runs on the back
//                   buffer at Present instead, HUD included, and the log says so.
//   SMAA            [PostFX] Antialiasing = SMAA: DS2Fix's SMAA 1x (the reference shaders, shaders/smaa.hlsl), right
//                   after the post chain like sharpening (before it), so after the game's tonemap and its own post AA
//                   option and before the HUD. With the game's AA on too, SMAA finds fewer edges left to smooth.
//   Brightness /    [PostFX] Brightness, Contrast, Saturation (0.5..1.5): the photo mode grade (shaders/photo.hlsl) with
//   contrast /      no look, after sharpening, before the HUD; all three at 1.0 = the pass doesn't run. In photo mode
//   saturation      the photo look runs instead, with its values multiplied by these (picturelogic.h).
//   (Anisotropic filtering, [Graphics] Anisotropy, is read here but applied in d3d9hook.cpp: anisologic.h.)
//   Film grain      Not in the game (its NoiseTexture is the SSAO rotation noise). DS2Fix draws its own: a tiling
//                   random texture over the frame at Present, modulate-2x blended, offset randomly 30 times a second
//                   (not every frame: the grain would flicker faster, and look finer, the higher the frame rate).
//
//   Game SSAO       The scene pass (renderer vfunc 0xA8, 0x14076B5D8) runs the game's SSAO (0x140768D44) when bit 4 of
//                   the renderer flags is set, and tells the ambient pass to use it from the same bit (shader bool 14).
//                   The bit mirrors the config bool behind the Options screen's SSAO switch (Options +0x58, refreshed
//                   every frame by 0x1409E75A0). The SSAO target is created with the other screen targets whatever the
//                   option says (0x1407639F0), so forcing the bit on at both reads is the same as the option on.
//   Ambient         DS2Fix's own screen-space ambient occlusion (shaders/ao.hlsl, ao_blur.hlsl), from the engine's
//   occlusion       depth buffer, run right after the post chain like sharpening (before it), so the HUD isn't
//                   darkened. The engine is a light pre-pass renderer: a depth pass renders scene depth into a
//                   render-target texture that its own SSAO, DoF and soft particles sample as "DepthBuffer" (there
//                   is no hardware depth texture: the exe never uses INTZ / RAWZ / DF24). DS2Fix finds that texture
//                   among the render-target textures the game creates (d3d9hook's CreateTexture listener): a
//                   single-channel float target the size of the frame. Its encoding is not assumed: once per texture,
//                   a 64x64 copy is read back and its values decide (view depth in world units if any is above 1.5,
//                   else post-projection z/w if the median is at least 0.75, else view depth / far). The read-back
//                   is queued and read a frame or more later (event query), never waited for. Near / far
//                   come from the renderer (+0x60 / +0x64), the FOV from the camera projection the renderer holds
//                   for the frame (+0x110, see ReadView), every frame, so FOV changes and cutscenes apply at once.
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
// Motion blur: the D3D9 renderer sets up MotionBlur/CameraBlur materials but never renders them. With the depth buffer
// found (above) a camera motion blur would be possible; not built. (The radial blur that comes with camera shakes is
// the shake manager's own post effect; camera.cpp scales it with [Camera] Shake.)
//
// Accessibility ([Vision], accvisuallogic.h; all off by default):
//   Colour-blind  Daltonization for protanopia, deuteranopia or tritanopia (shaders/colorfilter.hlsl, one 3x3 matrix
//   filter        in linear light): before the HUD on the post chain's target like sharpening (3D scene only), or
//                 with ColorBlindHud at Present on the back buffer (HUD, menus and the title screen too).
//   Flash         A temporal limit on how fast parts of the 3D picture may brighten, before the HUD (so the HUD and
//   reduction     menus opening are never dimmed). The frame is copied at a quarter size, reduced to 32x18 tile lumas
//                 (flash_tiles.hlsl); each tile's adapted level (two small ping-pong textures, flash_adapt.hlsl) drops
//                 at once and rises with a time constant; the frame is multiplied (blend, no copy) by allowed / luma
//                 where a tile got brighter than its adapted level plus a margin (flash_apply.hlsl, bilinear between
//                 tiles). A quarter-size copy, two draws on 32x18 targets and one full-screen multiply. A gap of
//                 0.25 s without it (menus, loading) starts the levels over from the current picture.
//   Centre dot    A small dot at the screen centre (helps with motion sickness), shaders/dot.hlsl on a small quad,
//                 last before the HUD; only in gameplay (fixes::gamestate::InGameplay: not in menus, cutscenes, NPC
//                 dialogue or loading) and not in photo mode.

#include "fixes/postfx.h"
#include "fixes/pausestill.h"

#include <windows.h>
#include <d3d9.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "d3d9hook.h"
#include "diag/perf.h"
#include "fixes/fov.h"
#include "fixes/gamestate.h"
#include "fixes/framelimiter.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "accvisuallogic.h"
#include "anisologic.h"
#include "picturelogic.h"
#include "renderscalelogic.h"
#include "bloomlogic.h"
#include "gfxmetrics.h"
#include "perflogic.h"
#include "patches.h"
#include "projmath.h"
#include "testinput.h"
#include "timing.h"
#include "fixes/displaymode.h"

#include "fixes/shaders/ao_blur_ps.h"
#include "fixes/shaders/ao_ps.h"
#include "fixes/shaders/bloom_add_ps.h"
#include "fixes/shaders/colorfilter_ps.h"
#include "fixes/shaders/dot_ps.h"
#include "fixes/shaders/flash_adapt_ps.h"
#include "fixes/shaders/flash_apply_ps.h"
#include "fixes/shaders/flash_tiles_ps.h"
#include "fixes/shaders/fsr_easu_ps.h"
#include "fixes/shaders/fsr_rcas_ps.h"
#include "fixes/shaders/fullscreen_vs.h"
#include "fixes/shaders/photo_ps.h"
#include "fixes/shaders/sharpen_ps.h"
#include "fixes/shaders/smaa_blend_ps.h"
#include "fixes/shaders/smaa_blend_vs.h"
#include "fixes/shaders/smaa_edge_ps.h"
#include "fixes/shaders/smaa_edge_vs.h"
#include "fixes/shaders/smaa_weight_ps.h"
#include "fixes/shaders/smaa_weight_vs.h"
#include "fixes/shaders/smaa/AreaTex.h"
#include "fixes/shaders/smaa/SearchTex.h"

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
std::atomic<float> g_ao{0.0f};     // DS2Fix ambient occlusion strength 0..1
std::atomic<int> g_gameSsao{0};    // [Graphics] GameSSAO: 0 = the game's option, 1 = on, 2 = off
// [Vision] (accessibility)
std::atomic<int> g_cvd{0};                  // accvisual::Cvd
std::atomic<float> g_cvdStrength{1.0f};     // 0..1
std::atomic<bool> g_cvdHud{false};          // at Present (HUD and menus too) instead of before the HUD
std::atomic<uint32_t> g_cvdRuns{0}, g_cvdHudRuns{0};
std::atomic<float> g_flash{0.0f};           // flash reduction strength 0..1
std::atomic<uint32_t> g_flashRuns{0};
std::atomic<bool> g_dot{false};
std::atomic<float> g_dotSize{3.0f};         // radius in pixels at 1080p
std::atomic<float> g_dotOpacity{1.0f};      // 0..1
std::atomic<uint32_t> g_dotRuns{0};
// Gameplay picture options (picturelogic.h): SMAA and brightness / contrast / saturation, before the HUD.
std::atomic<bool> g_smaa{false};
std::atomic<uint32_t> g_smaaRuns{0};
std::atomic<bool> g_smaaFailed{false};
std::atomic<float> g_adjB{1.0f}, g_adjC{1.0f}, g_adjS{1.0f};
std::atomic<uint32_t> g_gradeRuns{0};
std::atomic<int> g_aniso{0};  // [Graphics] Anisotropy as set (d3d9hook applies it)
picturelogic::Adjust GameplayAdjust() {
    constexpr auto r = std::memory_order_relaxed;
    return {g_adjB.load(r), g_adjC.load(r), g_adjS.load(r)};
}

// Hook counters for GetTestState (render thread writes, any thread reads; a relaxed add per hook per frame).
std::atomic<uint32_t> g_dofHits{0}, g_clutHits{0}, g_clutOn{0}, g_godRayHits{0}, g_godRayOn{0}, g_hazeHits{0},
    g_hazeOn{0}, g_bloomHits{0}, g_sharpenRuns{0}, g_grainDraws{0};
std::atomic<float> g_gameMaxBlur{0}, g_gameBloom{0}, g_gameBlurStart{0}, g_gameBlurRange{0};

// Bloom above 1x (bloomlogic.h): the soft limit's pass runs, and whether it failed (then the plain scale for the
// session). g_bloomExtra / g_bloomGame: render thread, set by OnBloom for the pass's quad that follows.
std::atomic<bool> g_bloomAddFailed{false};
std::atomic<uint32_t> g_bloomAddRuns{0};
float g_bloomExtra = 0, g_bloomGame = 0;

// Self-test overrides (SetTestFocus / SetTestDistortion).
std::atomic<bool> g_testFocus{false}, g_testDistortion{false};
std::atomic<uint32_t> g_focusForced{0}, g_distortionFilled{0};
std::atomic<int> g_distortionFormat{0};
constexpr float kTestBlurStart = 0.0f, kTestBlurRange = 1.0f;
float g_savedBlurStart = 0, g_savedBlurRange = 0;  // render thread: the game's focus while ours is written
float g_wroteStart = 0, g_wroteRange = 0;          // render thread: the focus we wrote
bool g_focusWritten = false;

// Photo mode (SetPhoto): look and grain. Written by photo mode (Present thread, checks), read at Present.
std::mutex g_photoMx;
PhotoLook g_photo;
std::atomic<bool> g_photoActive{false};  // g_photo.active, for the render thread (centre dot)
std::atomic<uint32_t> g_photoRuns{0};

std::atomic<uint32_t> g_ssaoHits{0}, g_ssaoGameOn{0}, g_ssaoOn{0}, g_aoRuns{0};
using SetParam_t = void(__fastcall*)(void* material, void* handle, const float* value);
SetParam_t g_setParam = nullptr;
std::atomic<uint32_t> g_godRayFaded{0};
SafetyHookMid g_godRayLightHook;
SafetyHookMid g_dofHook, g_clutHook, g_godRaysHook, g_distortionHook, g_distortionClearHook, g_bloomHook,
    g_bloomDrawnHook, g_ssaoPassHook, g_ssaoAmbientHook;
SafetyHookInline g_chainHook;

// ---- engine hooks (render thread)

// At 0x140769677: xmm1 = MaxBlur, stored into BlurParams.z a few instructions later; rdi = renderer. The next
// instructions read BlurStart / BlurRange from [rdi+0x624] / [rdi+0x628] (the game rewrites them every frame).
void OnDofBlur(safetyhook::Context& ctx) {
    g_dofHits.fetch_add(1, std::memory_order_relaxed);
    g_gameMaxBlur.store(ctx.xmm1.f32[0], std::memory_order_relaxed);
    auto* focus = reinterpret_cast<float*>(ctx.rdi + 0x624);
    bool ours = g_focusWritten && focus[0] == g_wroteStart && focus[1] == g_wroteRange;
    if (!ours) {  // what the game wrote this frame
        g_savedBlurStart = focus[0];
        g_savedBlurRange = focus[1];
    }
    g_gameBlurStart.store(g_savedBlurStart, std::memory_order_relaxed);
    g_gameBlurRange.store(g_savedBlurRange, std::memory_order_relaxed);
    if (g_testFocus.load(std::memory_order_relaxed)) {
        // Self-test: blur everything in view, so the strength below shows in any scene.
        focus[0] = g_wroteStart = kTestBlurStart;
        focus[1] = g_wroteRange = kTestBlurRange;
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
// God-ray pass, after the sun's screen point is projected (rsi = renderer, rbp = the pass's frame).
std::atomic<bool> g_raysFixOn{true};  // dev sw=rays
void OnGodRayLight(safetyhook::Context& ctx) {
    if (!g_setParam || !g_raysFixOn.load(std::memory_order_relaxed)) return;
    auto* r = reinterpret_cast<uint8_t*>(ctx.rsi);
    const auto* p = reinterpret_cast<const float*>(ctx.rbp + patches::kGodRayWorldPoint);
    projmath::ClipXYW c = projmath::ProjectRow(p, reinterpret_cast<const float*>(r + patches::kRendererViewProj));
    float fade = projmath::GodRayFade(c.x, c.y, c.w);
    if (fade >= 1.0f) return;
    float params[4];
    std::memcpy(params, r + patches::kRendererRayParams, sizeof params);
    params[3] *= fade;
    g_setParam(*reinterpret_cast<void**>(r + patches::kRendererRayMaterial),
               *reinterpret_cast<void**>(r + patches::kRendererRayParamsHandle), params);
    if (g_godRayFaded.fetch_add(1, std::memory_order_relaxed) == 0)
        logger::Info("PostFX: god rays faded (sun {} the view, strength {:.2f}); logged once", c.w > 0 ? "far outside" : "beside or behind",
                     fade);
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

// Game SSAO: bit 4 of the renderer flags, at the two places the scene pass reads it (`shr eax, 4`, eax = flags).
uintptr_t ForceSsao(uintptr_t flags) {
    int mode = g_gameSsao.load(std::memory_order_relaxed);
    if (mode == 1) flags |= 0x10;
    else if (mode == 2) flags &= ~uintptr_t{0x10};
    return flags;
}
// At 0x14076B8C0, before the call of the game's SSAO pass.
void OnSsaoPass(safetyhook::Context& ctx) {
    g_ssaoHits.fetch_add(1, std::memory_order_relaxed);
    if (ctx.rax & 0x10) g_ssaoGameOn.fetch_add(1, std::memory_order_relaxed);
    ctx.rax = ForceSsao(ctx.rax);
    if (ctx.rax & 0x10) g_ssaoOn.fetch_add(1, std::memory_order_relaxed);
}
// At 0x14076B9C9, where the ambient pass is told whether to use the SSAO texture.
void OnSsaoAmbient(safetyhook::Context& ctx) { ctx.rax = ForceSsao(ctx.rax); }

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
// At 0x14077AA1D, after `movss xmm0, [rsi+0x38]`: xmm0 = bloom scale for this frame. Above 1x with the soft limit
// the game keeps its scale and OnBloomDrawn adds the rest (bloomlogic::SplitBloom).
void OnBloom(safetyhook::Context& ctx) {
    g_bloomHits.fetch_add(1, std::memory_order_relaxed);
    float game = ctx.xmm0.f32[0];
    g_gameBloom.store(game, std::memory_order_relaxed);
    bool limit = g_bloomDrawnHook && !g_bloomAddFailed.load(std::memory_order_relaxed);
    bloomlogic::Split split = bloomlogic::SplitBloom(g_bloom.load(std::memory_order_relaxed), limit);
    g_bloomExtra = split.extra;
    g_bloomGame = game;
    if (split.gameMul != 1.0f) ctx.xmm0.f32[0] *= split.gameMul;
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
    d3d9hook::OwnDrawScope own_;  // first: our SetTexture / SetSamplerState calls are not the game's (anisotropic filtering)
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

thread_local bool t_ownTexture = false;  // DS2Fix is creating a texture on this thread: not one of the game's

// CreateTexture for DS2Fix's own render targets (kept out of the depth buffer search and its log).
HRESULT CreateOwnTexture(IDirect3DDevice9* dev, UINT w, UINT h, DWORD usage, D3DFORMAT format, IDirect3DTexture9** out) {
    t_ownTexture = true;
    HRESULT hr = dev->CreateTexture(w, h, 1, usage, format, D3DPOOL_DEFAULT, out, nullptr);
    t_ownTexture = false;
    return hr;
}

}  // namespace
long CreateOwnRenderTexture(IDirect3DDevice9* dev, unsigned w, unsigned h, int format, IDirect3DTexture9** out) {
    return CreateOwnTexture(dev, w, h, D3DUSAGE_RENDERTARGET, static_cast<D3DFORMAT>(format), out);
}
namespace {

// ---- bloom above 1x

IDirect3DPixelShader9* g_bloomPS = nullptr;  // not a pool resource: survives Reset
bool g_bloomLogged = false;

// Draws the extra bloom (shaders/bloom_add.hlsl) into the HDR final pass's target with a screen blend
// (bloomlogic::Screen: dst + extra * (1 - dst)), from its bloom texture (sampler 1). True if drawn or nothing to draw (no bloom texture bound); false if it can't work (then the plain scale).
bool AddBloom(IDirect3DDevice9* dev, float extra, float game) {
    IDirect3DBaseTexture9* bloom = nullptr;
    if (FAILED(dev->GetTexture(1, &bloom))) return false;
    if (!bloom) return true;
    IDirect3DSurface9* rt = nullptr;
    D3DSURFACE_DESC rd{};
    bool ok = bloom->GetType() == D3DRTYPE_TEXTURE && SUCCEEDED(dev->GetRenderTarget(0, &rt)) && rt &&
              SUCCEEDED(rt->GetDesc(&rd));
    if (ok && !g_bloomPS && FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(kBloomAddPS), &g_bloomPS))) {
        g_bloomPS = nullptr;
        ok = false;
    }
    if (ok) {
        // The game's own pass: its sRGB read / write (the extra goes into the same space as its bloom) and its UV
        // constant (c47, logged once: the quad here covers the whole target with UV 0..1).
        DWORD srgbWrite = FALSE, srgbRead = FALSE;
        dev->GetRenderState(D3DRS_SRGBWRITEENABLE, &srgbWrite);
        dev->GetSamplerState(1, D3DSAMP_SRGBTEXTURE, &srgbRead);
        float uv[4] = {};
        dev->GetPixelShaderConstantF(47, uv, 1);
        SavedState saved(dev, g_chainState);
        ok = saved.ok();
        if (ok) {
            CommonStates(dev, rt);
            dev->SetRenderState(D3DRS_SRGBWRITEENABLE, srgbWrite);
            dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_INVDESTCOLOR);
            dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
            dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
            dev->SetPixelShader(g_bloomPS);
            dev->SetTexture(0, bloom);
            dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
            dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
            dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
            dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
            dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
            dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, srgbRead);
            float cap = bloomlogic::Cap(extra);
            float c[8] = {game, extra, cap, extra / cap, bloomlogic::kWhiteCap, 1.0f / bloomlogic::kWhiteCap, 0, 0};
            dev->SetPixelShaderConstantF(0, c, 2);
            InScene(dev, [&] {
                DrawQuad(dev, static_cast<float>(rd.Width), static_cast<float>(rd.Height), 0xFFFFFFFF, 0, 0, 1, 1);
            });
            g_bloomAddRuns.fetch_add(1, std::memory_order_relaxed);
            if (!g_bloomLogged) {
                g_bloomLogged = true;
                D3DSURFACE_DESC bd{};
                static_cast<IDirect3DTexture9*>(bloom)->GetLevelDesc(0, &bd);
                logger::Info("PostFX: bloom above 1x through the soft limit (x{:.2f} extra, game scale {:.3f}): target "
                             "{}x{} format {} sRGB write {}, bloom texture {}x{} format {}, game UV constant ({:.3f}, "
                             "{:.3f}, {:.3f}, {:.3f})", extra, game, rd.Width, rd.Height, static_cast<int>(rd.Format),
                             srgbWrite, bd.Width, bd.Height, static_cast<int>(bd.Format), uv[0], uv[1], uv[2], uv[3]);
            }
        }
    }
    if (rt) rt->Release();
    bloom->Release();
    return ok;
}

// At 0x14077ADA2, right after the HDR final pass drew its quad (render thread): the extra bloom above 1x.
void OnBloomDrawn(safetyhook::Context&) {
    float extra = g_bloomExtra, game = g_bloomGame;
    g_bloomExtra = 0;
    if (!(extra > 0.0f) || !(game > 0.0f)) return;
    IDirect3DDevice9* dev = g_device.load();
    if (!dev) return;
    if (!AddBloom(dev, extra, game) && !g_bloomAddFailed.exchange(true))
        logger::Write("PostFX: the bloom soft limit pass could not run; bloom above 1x is the plain scale");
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
        if (FAILED(CreateOwnTexture(dev, desc.Width, desc.Height, D3DUSAGE_RENDERTARGET, desc.Format, &g_copy))) {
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

// ---- photo mode filters (Present thread, own copy texture: the sharpen copy can be in use on the render thread)
IDirect3DPixelShader9* g_photoPS = nullptr;  // survives Reset
IDirect3DTexture9* g_photoCopy = nullptr;    // default pool: released before Reset
UINT g_photoW = 0, g_photoH = 0;
D3DFORMAT g_photoFormat = D3DFMT_UNKNOWN;
bool g_photoFailed = false;

void ReleasePhotoCopy() {
    if (g_photoCopy) g_photoCopy->Release();
    g_photoCopy = nullptr;
    g_photoW = g_photoH = 0;
}

// The looks: colour matrix (under the player's saturation), contrast, lifted blacks, split toning, posterize, clarity.
struct LookDef {
    const char* name;
    float tint[3];                    // per channel gain (warm / cold)
    float sat;                        // saturation (0 = black and white)
    bool sepia;
    float contrast, lift;
    float shadow[3], high[3], split;  // split toning: tints added in the shadows / highlights, amount
    float levels, posterize;          // posterize levels and blend
    float clarity;
};
constexpr LookDef kLooks[kPhotoFilterCount] = {
    {"none", {1, 1, 1}, 1.0f, false, 1.0f, 0.0f, {}, {}, 0, 0, 0, 0},
    {"black and white", {1, 1, 1}, 0.0f, false, 1.05f, 0.0f, {}, {}, 0, 0, 0, 0},
    {"sepia", {1, 1, 1}, 1.0f, true, 1.0f, 0.0f, {}, {}, 0, 0, 0, 0},
    {"warm", {1.08f, 1.0f, 0.86f}, 1.05f, false, 1.0f, 0.0f, {}, {}, 0, 0, 0, 0},
    {"cold", {0.88f, 0.98f, 1.1f}, 0.95f, false, 1.0f, 0.0f, {}, {}, 0, 0, 0, 0},
    {"noir", {1, 1, 1}, 0.0f, false, 1.7f, 0.0f, {}, {}, 0, 0, 0, 0.3f},
    {"vivid", {1, 1, 1}, 1.5f, false, 1.12f, 0.0f, {}, {}, 0, 0, 0, 0.15f},
    {"faded film", {1.03f, 1.0f, 0.94f}, 0.7f, false, 0.88f, 0.08f, {}, {}, 0, 0, 0, 0},
    {"teal and orange", {1, 1, 1}, 1.1f, false, 1.08f, 0.0f, {-0.05f, 0.02f, 0.07f}, {0.09f, 0.03f, -0.07f}, 1.0f, 0, 0,
     0},
    {"cel", {1, 1, 1}, 1.15f, false, 1.05f, 0.0f, {}, {}, 0, 6.0f, 0.6f, 0},
    {"clarity", {1, 1, 1}, 1.05f, false, 1.04f, 0.0f, {}, {}, 0, 0, 0, 0.9f},
};

// Constants c0..c7 of photo.hlsl for `look` at w x h.
void PhotoConstants(const PhotoLook& look, float w, float h, float (&c)[8][4]) {
    const LookDef& d = kLooks[std::clamp(look.filter, 0, kPhotoFilterCount - 1)];
    const float lum[3] = {0.2126f, 0.7152f, 0.0722f};
    float m[3][3];
    if (d.sepia) {
        const float s[3][3] = {{0.393f, 0.769f, 0.189f}, {0.349f, 0.686f, 0.168f}, {0.272f, 0.534f, 0.131f}};
        std::memcpy(m, s, sizeof m);
    } else {
        for (int r = 0; r < 3; ++r)
            for (int k = 0; k < 3; ++k) m[r][k] = (1.0f - d.sat) * lum[k] + (r == k ? d.sat : 0.0f);
    }
    // The player's saturation applied to the look's output (S * m), then the look's per channel gain.
    float us = std::clamp(look.saturation, 0.0f, 2.0f);
    std::memset(c, 0, sizeof c);
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 3; ++k) {
            float v = 0;
            for (int j = 0; j < 3; ++j) v += ((1.0f - us) * lum[j] + (r == j ? us : 0.0f)) * m[j][k];
            c[r][k] = v * d.tint[r];
        }
    c[3][0] = d.contrast * std::clamp(look.contrast, 0.25f, 2.0f);
    c[3][1] = 0.45f;  // contrast pivot
    c[3][2] = d.lift;
    c[3][3] = std::clamp(look.brightness, 0.25f, 2.0f);
    for (int k = 0; k < 3; ++k) {
        c[4][k] = d.shadow[k];
        c[5][k] = d.high[k];
    }
    c[4][3] = d.split;
    c[5][3] = d.levels;
    c[6][0] = d.clarity;
    c[6][1] = std::clamp(look.vignette, 0.0f, 1.0f);
    c[6][2] = 1.0f / std::max(1.0f, w);
    c[6][3] = 1.0f / std::max(1.0f, h);
    c[7][0] = d.posterize;
}

bool LookChangesPicture(const PhotoLook& l) {
    return l.filter > 0 || l.vignette > 0.0f || l.brightness != 1.0f || l.contrast != 1.0f || l.saturation != 1.0f;
}

void PhotoFilter(IDirect3DDevice9* dev, IDirect3DSurface9* target, const PhotoLook& look) {
    D3DSURFACE_DESC desc;
    if (FAILED(target->GetDesc(&desc)) || !SharpenableFormat(desc.Format)) return;
    if (!g_photoPS && FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(kPhotoPS), &g_photoPS))) {
        g_photoFailed = true;
        logger::Write("PostFX: photo filter shader could not be created, photo filters disabled");
        return;
    }
    if (!g_photoCopy || g_photoW != desc.Width || g_photoH != desc.Height || g_photoFormat != desc.Format) {
        ReleasePhotoCopy();
        if (FAILED(CreateOwnTexture(dev, desc.Width, desc.Height, D3DUSAGE_RENDERTARGET, desc.Format, &g_photoCopy))) {
            g_photoCopy = nullptr;
            g_photoFailed = true;
            logger::Write("PostFX: photo filter texture could not be created, photo filters disabled");
            return;
        }
        g_photoW = desc.Width;
        g_photoH = desc.Height;
        g_photoFormat = desc.Format;
    }
    IDirect3DSurface9* copySurf = nullptr;
    if (FAILED(g_photoCopy->GetSurfaceLevel(0, &copySurf))) return;
    HRESULT hr = dev->StretchRect(target, nullptr, copySurf, nullptr, D3DTEXF_NONE);
    copySurf->Release();
    if (FAILED(hr)) return;
    SavedState saved(dev, g_state);
    if (!saved.ok()) return;
    CommonStates(dev, target);
    dev->SetPixelShader(g_photoPS);
    dev->SetTexture(0, g_photoCopy);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
    float c[8][4];
    PhotoConstants(look, static_cast<float>(desc.Width), static_cast<float>(desc.Height), c);
    dev->SetPixelShaderConstantF(0, &c[0][0], 8);
    InScene(dev, [&] {
        DrawQuad(dev, static_cast<float>(desc.Width), static_cast<float>(desc.Height), 0xFFFFFFFF, 0, 0, 1, 1);
    });
    g_photoRuns.fetch_add(1, std::memory_order_relaxed);
}

// ---- ambient occlusion: the engine's depth buffer

// Render-target textures that could be the depth buffer (single / dual channel float), as the game creates them. We hold
// a reference to each so a pointer can't dangle; all are released before Reset (the engine recreates them after it),
// and one the engine let go of (only our reference left) is dropped at the next post chain.
struct DepthCandidate {
    IDirect3DTexture9* tex;
    UINT w, h;
    D3DFORMAT format;
};
constexpr size_t kMaxCandidates = 16;
std::mutex g_candMutex;
std::vector<DepthCandidate> g_cand;
std::atomic<uint32_t> g_rtCreated{0};  // render-target textures the game created (any format)

bool DepthFormat(D3DFORMAT f) { return f == D3DFMT_R32F || f == D3DFMT_G32R32F || f == D3DFMT_R16F || f == D3DFMT_G16R16F; }
int DepthFormatRank(D3DFORMAT f) {  // lower = more likely the depth buffer
    return f == D3DFMT_R32F ? 0 : f == D3DFMT_G32R32F ? 1 : f == D3DFMT_R16F ? 2 : 3;
}

// d3d9hook listener: any thread, for every render-target texture the game creates.
void OnRenderTargetTexture(IDirect3DTexture9* tex, unsigned w, unsigned h, unsigned long usage, int fmt, int) {
    auto format = static_cast<D3DFORMAT>(fmt);
    if (t_ownTexture) return;
    g_rtCreated.fetch_add(1, std::memory_order_relaxed);
    bool screen = w >= 640 && h >= 360;  // screen-sized: logged (shadow maps and small views are not)
    if (screen || usage & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL)) logger::Verbose("PostFX: game render target texture {}x{} format {} usage {:#x}", w, h, static_cast<int>(format), usage);
    if (!screen || !DepthFormat(format)) return;
    std::lock_guard lock(g_candMutex);
    if (g_cand.size() >= kMaxCandidates) return;
    tex->AddRef();
    g_cand.push_back({tex, w, h, format});
}

void ReleaseCandidates() {
    std::lock_guard lock(g_candMutex);
    for (auto& c : g_cand) c.tex->Release();
    g_cand.clear();
}

// Render thread. The depth buffer for a frame of w x h: the best-ranked live candidate of that size.
IDirect3DTexture9* g_depth = nullptr;  // points into g_cand (no reference of its own)
D3DFORMAT g_depthFormat = D3DFMT_UNKNOWN;
UINT g_depthW = 0, g_depthH = 0;
bool g_loggedNoDepth = false;

IDirect3DTexture9* FindDepth(UINT w, UINT h) {
    std::lock_guard lock(g_candMutex);
    // Drop textures only we still hold (the engine released them: recreated without a Reset).
    for (size_t i = 0; i < g_cand.size();) {
        ULONG refs = g_cand[i].tex->AddRef();
        g_cand[i].tex->Release();
        if (refs <= 2) {
            if (g_cand[i].tex == g_depth) g_depth = nullptr;
            g_cand[i].tex->Release();
            g_cand.erase(g_cand.begin() + static_cast<std::ptrdiff_t>(i));
        } else {
            ++i;
        }
    }
    const DepthCandidate* best = nullptr;
    for (auto& c : g_cand)
        if (c.w == w && c.h == h && (!best || DepthFormatRank(c.format) < DepthFormatRank(best->format))) best = &c;
    if (!best) return nullptr;
    g_depthFormat = best->format;
    g_depthW = best->w;
    g_depthH = best->h;
    return best->tex;
}

// Depth encoding (see the top of the file): -1 = not known yet.
enum DepthMode { kModeUnknown = -1, kModeView = 0, kModeZw = 1, kModeViewOverFar = 2 };
std::atomic<int> g_depthMode{kModeUnknown};
IDirect3DTexture9* g_modeFor = nullptr;  // the texture g_depthMode was decided for
std::atomic<float> g_depthMin{0}, g_depthMedian{0}, g_depthMax{0};
// Raw depth at or above which a pixel is sky / nothing drawn (the cleared value, when the probe saw one: a single value
// filling a good part of the frame), and the near end of the scene (raw, the 5th percentile: one object right in front
// of the camera doesn't count). Updated by every probe.
std::atomic<float> g_skyCut{1e30f}, g_nearRaw{0};
std::atomic<int> g_clearPct{0};
// The probe runs until the encoding is known (every 0.5 s), then every 10 s while AO is on (sky cut, near depth). Its
// read-back is asynchronous (perflogic::ProbeSchedule): the copy is queued with an event query behind it and read on
// a later frame, so the CPU doesn't wait for the GPU (that wait was a 40-75 ms frame every 10 s).
perflogic::ProbeSchedule g_probeSched;
int g_probes = 0;
IDirect3DSurface9* g_probeRt = nullptr;   // default pool: released before Reset
IDirect3DSurface9* g_probeSys = nullptr;  // system memory
IDirect3DQuery9* g_probeQuery = nullptr;  // event after the queued copy (nullptr: not supported, read at once)
bool g_probeQueryFailed = false;
D3DFORMAT g_probeFormat = D3DFMT_UNKNOWN;
constexpr UINT kProbeSize = 64;

void ReleaseProbe() {
    if (g_probeRt) g_probeRt->Release();
    if (g_probeSys) g_probeSys->Release();
    if (g_probeQuery) g_probeQuery->Release();
    g_probeRt = g_probeSys = nullptr;
    g_probeQuery = nullptr;
}

float HalfToFloat(uint16_t h) {
    uint32_t sign = (h & 0x8000u) << 16, exp = (h >> 10) & 0x1F, man = h & 0x3FF, bits;
    if (exp == 0) {
        float v = std::ldexp(static_cast<float>(man), -24);
        return sign ? -v : v;
    }
    if (exp == 31) bits = sign | 0x7F800000u | (man << 13);
    else bits = sign | ((exp + 112) << 23) | (man << 13);
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

bool g_probeFull = false;  // StretchRect can't shrink this target: read the whole surface back instead
bool g_loggedProbe = false;

// Queues the copy of a 64x64 sample of the depth buffer (a shrunk copy, or the whole surface where the driver can't
// shrink a float target) into system memory, with an event query behind it. False if nothing was queued.
bool IssueProbe(IDirect3DDevice9* dev, IDirect3DTexture9* depth) {
    if (g_probeFormat != g_depthFormat) ReleaseProbe();
    g_probeFormat = g_depthFormat;
    UINT size = g_probeFull ? 0 : kProbeSize;
    UINT pw = g_probeFull ? g_depthW : kProbeSize, ph = g_probeFull ? g_depthH : kProbeSize;
    IDirect3DSurface9* src = nullptr;
    if (FAILED(depth->GetSurfaceLevel(0, &src))) return false;
    HRESULT hr = S_OK;
    if (!g_probeSys && FAILED(hr = dev->CreateOffscreenPlainSurface(pw, ph, g_depthFormat, D3DPOOL_SYSTEMMEM, &g_probeSys, nullptr))) {
        g_probeSys = nullptr;
    } else if (size) {
        if (!g_probeRt && FAILED(hr = dev->CreateRenderTarget(size, size, g_depthFormat, D3DMULTISAMPLE_NONE, 0, FALSE, &g_probeRt, nullptr)))
            g_probeRt = nullptr;
        if (SUCCEEDED(hr)) hr = dev->StretchRect(src, nullptr, g_probeRt, nullptr, D3DTEXF_POINT);
        if (SUCCEEDED(hr)) hr = dev->GetRenderTargetData(g_probeRt, g_probeSys);
        if (FAILED(hr)) {  // next time: the whole surface
            logger::Info("PostFX: shrinking the depth buffer for its check failed ({:#x}), reading it back whole instead",
                         static_cast<uint32_t>(hr));
            ReleaseProbe();
            g_probeFull = true;
        }
    } else {
        hr = dev->GetRenderTargetData(src, g_probeSys);
    }
    src->Release();
    if (FAILED(hr) || !g_probeSys) {
        if (!g_loggedProbe && g_probeFull) {
            g_loggedProbe = true;
            logger::Info("PostFX: the depth buffer can't be read back ({:#x})", static_cast<uint32_t>(hr));
        }
        return false;
    }
    if (!g_probeQuery && !g_probeQueryFailed && FAILED(dev->CreateQuery(D3DQUERYTYPE_EVENT, &g_probeQuery))) {
        g_probeQuery = nullptr;
        g_probeQueryFailed = true;
        logger::Info("PostFX: no event queries: the depth buffer check waits for the GPU");
    }
    if (g_probeQuery) g_probeQuery->Issue(D3DISSUE_END);
    return true;
}

// The queued copy is done (its event query reports it; without one: always, the read waits).
bool ProbeReady() {
    if (!g_probeQuery) return true;
    return g_probeQuery->GetData(nullptr, 0, 0) != S_FALSE;  // S_OK done; an error (device lost): read / drop now
}

// Reads the queued copy and decides the encoding. False while the frame has no 3D scene in it yet (too few distinct
// values), so it is tried again later.
bool ReadProbe() {
    if (!g_probeSys) return false;
    UINT pw = g_probeFull ? g_depthW : kProbeSize, ph = g_probeFull ? g_depthH : kProbeSize;
    D3DLOCKED_RECT r;
    if (FAILED(g_probeSys->LockRect(&r, nullptr, D3DLOCK_READONLY))) return false;
    std::vector<float> v;
    v.reserve(kProbeSize * kProbeSize);
    UINT stepX = std::max(1u, pw / kProbeSize), stepY = std::max(1u, ph / kProbeSize);
    for (UINT sy = 0; sy < kProbeSize && sy * stepY < ph; ++sy) {
        auto row = static_cast<const uint8_t*>(r.pBits) + sy * stepY * r.Pitch;
        for (UINT sx = 0; sx < kProbeSize && sx * stepX < pw; ++sx) {
            UINT x = sx * stepX;
            float f;
            switch (g_depthFormat) {
                case D3DFMT_R32F: std::memcpy(&f, row + x * 4, 4); break;
                case D3DFMT_G32R32F: std::memcpy(&f, row + x * 8, 4); break;
                case D3DFMT_R16F: f = HalfToFloat(*reinterpret_cast<const uint16_t*>(row + x * 2)); break;
                default: f = HalfToFloat(*reinterpret_cast<const uint16_t*>(row + x * 4)); break;
            }
            if (std::isfinite(f)) v.push_back(f);
        }
    }
    g_probeSys->UnlockRect();
    if (g_probeFull) ReleaseProbe();  // a full-size system copy is too big to keep
    if (v.size() < 64) return false;
    std::sort(v.begin(), v.end());
    // Leave out the cleared value (sky / nothing drawn): the largest one.
    float top = v.back();
    std::vector<float> scene;
    for (float f : v)
        if (f != top) scene.push_back(f);
    size_t topCount = v.size() - scene.size();
    if (scene.size() < v.size() / 8) return false;  // mostly empty: a menu or loading screen
    size_t distinct = 1;
    for (size_t i = 1; i < scene.size() && distinct < 16; ++i) distinct += scene[i] != scene[i - 1];
    if (distinct < 16) return false;
    float mn = scene.front(), med = scene[scene.size() / 2], mx = scene.back();
    // Keep the encoding decided first; a later probe (another scene) only updates the sky cut and near depth.
    int mode = g_depthMode.load() != kModeUnknown ? g_depthMode.load() : mx > 1.5f ? kModeView : med >= 0.75f ? kModeZw : kModeViewOverFar;
    // One exact value on 2 % of the frame or more is the clear (or sky pinned to one depth): exclude it and everything
    // past the scene's farthest depth. Otherwise only the far plane itself.
    bool cleared = topCount * 50 >= v.size();
    float cut = cleared ? mx + (top - mx) * 0.5f : mode == kModeView ? 1e30f : 0.99999f;
    bool first = g_depthMode.load() == kModeUnknown;
    g_skyCut = cut;
    g_nearRaw = scene[scene.size() / 20];
    g_clearPct = static_cast<int>(100 * topCount / v.size());
    g_depthMin = mn;
    g_depthMedian = med;
    g_depthMax = mx;
    g_depthMode = mode;
    if (first)
        logger::Info("PostFX: depth buffer {}x{} format {}: values {:.4g} / {:.4g} / {:.4g} (min / median / max, top value {:.4g} on {}% "
                     "of the frame{}) -> {}",
                     g_depthW, g_depthH, static_cast<int>(g_depthFormat), mn, med, mx, top, g_clearPct.load(),
                     cleared ? ": cleared / sky, excluded" : "", mode == kModeView ? "view depth" : mode == kModeZw ? "post-projection z/w" : "view depth / far");
    return true;
}

// Near, far and the FOV of the view being post-processed (renderer fields, see the top of the file), with fallbacks.
enum FovSource { kFovDefault = 0, kFovProjection = 1, kFovCamera = 2 };
struct ViewParams {
    float nearZ, farZ, tanX, tanY;
    bool fromRenderer;  // near / far read from the renderer
    int fovSource;      // FovSource: where tanX / tanY come from
};
// The FOV is this frame's: the camera projection the renderer holds (renderer+0x110, a View field written by
// View::SetProjection from World::GetProjection every frame, so with DS2Fix's FOV scale as it is right now, and
// the cutscene camera's own FOV in cutscenes); the post chain itself puts that matrix back on the device when it
// ends. If it doesn't look like a perspective matrix, the vertical FOV the game got from World::GetFOV last
// (fixes/fov.cpp) with the frame's aspect ratio; only before the game has a camera, the engine's default 45 degrees.
// Nothing is kept from earlier frames: the FOV can change at any time (F2 menu, camera zooms, cutscenes).
// (The renderer's two angles at +0x358 / +0x35C are not a square-pixel pair, session 7c: tan 1.428 x 0.364 on a 16:9
// frame drawn at 70 degrees vertical. A wrong FOV squashes the rebuilt geometry (normals, distances) and the radius.)
ViewParams ReadView(const void* renderer, UINT w, UINT h) {
    const float aspect = static_cast<float>(w) / static_cast<float>(std::max(1u, h));
    ViewParams v{10.0f, 100000.0f, 0, 0, false, kFovDefault};
    projmath::HalfTan t{};
    if (renderer) {
        const auto* base = static_cast<const uint8_t*>(renderer);
        float m[16];
        std::memcpy(m, base + 0x110, sizeof m);
        t = projmath::FromProjection(m);
        if (t.ok) v.fovSource = kFovProjection;
        float n = *reinterpret_cast<const float*>(base + 0x60), fa = *reinterpret_cast<const float*>(base + 0x64);
        if (n > 0.001f && n < 1000.0f && fa > n * 10.0f && fa < 1e8f) {
            v.nearZ = n;
            v.farZ = fa;
            v.fromRenderer = true;
        }
    }
    if (!t.ok) {
        t = projmath::FromVerticalFov(fixes::fov::RenderedFov(), aspect);
        if (t.ok) v.fovSource = kFovCamera;
    }
    if (!t.ok) t = projmath::FromVerticalFov(45.0f, aspect);
    v.tanX = t.x;
    v.tanY = t.y;
    return v;
}

IDirect3DVertexShader9* g_fullscreenVS = nullptr;  // not pool resources: survive Reset
IDirect3DPixelShader9* g_aoPS = nullptr;
IDirect3DPixelShader9* g_aoBlurPS = nullptr;
IDirect3DTexture9* g_aoTex = nullptr;  // default pool: released before Reset
UINT g_aoW = 0, g_aoH = 0;
bool g_aoFailed = false;
uint32_t g_lastAoPresent = ~0u;
bool g_loggedAo = false;
std::atomic<bool> g_aoViewFromRenderer{false};
std::atomic<int> g_aoFovSource{-1};               // FovSource of the last AO frame, -1 = none yet
std::atomic<float> g_aoTanX{0}, g_aoTanY{0};      // tan(fov/2) across / up, last AO frame
float g_loggedFovY = 0;                           // vertical FOV (degrees) last logged
int g_loggedFovSource = -1;
double g_loggedFovAt = 0;

IDirect3DTexture9* g_aoFrame = nullptr;  // copy of the frame the composite reads (default pool: released before Reset)
D3DFORMAT g_aoFrameFormat = D3DFMT_UNKNOWN;

void ReleaseAoTex() {
    if (g_aoTex) g_aoTex->Release();
    if (g_aoFrame) g_aoFrame->Release();
    g_aoTex = g_aoFrame = nullptr;
    g_aoW = g_aoH = 0;
}

bool CreateAoShaders(IDirect3DDevice9* dev) {
    D3DCAPS9 caps{};
    if (FAILED(dev->GetDeviceCaps(&caps)) || caps.PixelShaderVersion < D3DPS_VERSION(3, 0) ||
        caps.VertexShaderVersion < D3DVS_VERSION(3, 0) || caps.MaxPixelShader30InstructionSlots < 1024) {
        logger::Write("PostFX: the GPU doesn't run shader model 3 shaders of this size, ambient occlusion disabled");
        return false;
    }
    if (FAILED(dev->CreateVertexShader(reinterpret_cast<const DWORD*>(kFullscreenVS), &g_fullscreenVS)) ||
        FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(kAoPS), &g_aoPS)) ||
        FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(kAoBlurPS), &g_aoBlurPS))) {
        logger::Write("PostFX: ambient occlusion shaders could not be created, ambient occlusion disabled");
        return false;
    }
    return true;
}

void DrawClipQuad(IDirect3DDevice9* dev) {
    struct V {
        float x, y, z, u, v;
    };
    V q[4] = {{-1, 1, 0, 0, 0}, {1, 1, 0, 1, 0}, {-1, -1, 0, 0, 1}, {1, -1, 0, 1, 1}};
    dev->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1);
    dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(V));
}

void PointSampler(IDirect3DDevice9* dev, DWORD stage) {
    dev->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    dev->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    dev->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    dev->SetSamplerState(stage, D3DSAMP_MAXMIPLEVEL, 0);
    dev->SetSamplerState(stage, D3DSAMP_SRGBTEXTURE, FALSE);
}

// Darkens `target` (the post chain's output) by the occlusion computed from `depth`.
bool AmbientOcclusion(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& desc, IDirect3DTexture9* depth,
                      const void* renderer, float strength) {
    if (!g_fullscreenVS && !CreateAoShaders(dev)) {
        g_aoFailed = true;
        return false;
    }
    if (!g_aoTex || g_aoW != desc.Width || g_aoH != desc.Height || g_aoFrameFormat != desc.Format) {
        ReleaseAoTex();
        if (FAILED(CreateOwnTexture(dev, desc.Width, desc.Height, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, &g_aoTex)) ||
            FAILED(CreateOwnTexture(dev, desc.Width, desc.Height, D3DUSAGE_RENDERTARGET, desc.Format, &g_aoFrame))) {
            ReleaseAoTex();
            return false;
        }
        g_aoW = desc.Width;
        g_aoH = desc.Height;
        g_aoFrameFormat = desc.Format;
    }
    // The composite reads the frame (to spare bright pixels), so it works from a copy.
    {
        IDirect3DSurface9* frameSurf = nullptr;
        if (FAILED(g_aoFrame->GetSurfaceLevel(0, &frameSurf))) return false;
        HRESULT hr = dev->StretchRect(target, nullptr, frameSurf, nullptr, D3DTEXF_NONE);
        frameSurf->Release();
        if (FAILED(hr)) return false;
    }
    IDirect3DSurface9* aoSurf = nullptr;
    if (FAILED(g_aoTex->GetSurfaceLevel(0, &aoSurf))) return false;

    ViewParams view = ReadView(renderer, desc.Width, desc.Height);
    g_aoViewFromRenderer = view.fromRenderer;
    g_aoFovSource = view.fovSource;
    g_aoTanX = view.tanX;
    g_aoTanY = view.tanY;
    {
        // Logged when the source changes, and when the FOV moved by a degree or more (at most every 2 s: camera zooms
        // blend it every frame).
        float fovY = projmath::FovDeg(view.tanY);
        double now = timing::Seconds();
        if (view.fovSource != g_loggedFovSource || (std::fabs(fovY - g_loggedFovY) >= 1.0f && now - g_loggedFovAt >= 2.0)) {
            static const char* kSources[] = {"the engine's default (no camera yet)", "the frame's projection", "the game camera's FOV"};
            logger::Info("PostFX: ambient occlusion view: near {:.3g}, far {:.4g}{}, FOV {:.1f} x {:.1f} deg (tan(fov/2) {:.3f} x {:.3f}) from {}",
                         view.nearZ, view.farZ, view.fromRenderer ? "" : " (renderer values not plausible: defaults)",
                         projmath::FovDeg(view.tanX), fovY, view.tanX, view.tanY, kSources[view.fovSource]);
            g_loggedFovSource = view.fovSource;
            g_loggedFovY = fovY;
            g_loggedFovAt = now;
        }
    }
    float w = static_cast<float>(desc.Width), h = static_cast<float>(desc.Height);
    float lin[4];
    switch (g_depthMode.load()) {
        case kModeView: lin[0] = 1, lin[1] = 0, lin[2] = 0, lin[3] = 1; break;
        case kModeZw: {
            float q = view.farZ / (view.farZ - view.nearZ);
            lin[0] = 0, lin[1] = view.nearZ * q, lin[2] = -1, lin[3] = q;
            break;
        }
        default: lin[0] = view.farZ, lin[1] = 0, lin[2] = 0, lin[3] = 1; break;
    }
    // Radius 5 % of the view depth (about 1/28 of the frame height on screen at a 70 degree FOV, at most 1/12):
    // independent of the depth's absolute scale, which the linearisation only knows as well as near / far. The
    // occlusion (ao.hlsl) is the share of the hemisphere blocked, cosine-weighted: samples less than 9 degrees above
    // the surface count for nothing (flat and gently curved ground stays open), x2 so a 90 degree crease reaches
    // about 0.4, at most 0.7 (never black).
    // Faded out from 12x to 24x the near end of the scene (distant scenery is fogged and flat on screen; a room or a
    // cliff face a few times farther than the ground in front keeps it all). The first version faded towards the
    // farthest depth in the frame, which in a closed scene is the wall right behind the character: nothing showed.
    constexpr float kRadiusFraction = 0.05f, kGain = 2.0f, kAngleBias = 0.15f, kMaxOcclusion = 0.7f;
    auto linear = [&](float d) { return (lin[0] * d + lin[1]) / std::max(lin[2] * d + lin[3], 1e-6f); };
    float skyCut = g_skyCut.load(), nearRaw = g_nearRaw.load();
    float zNear = linear(nearRaw);
    float fadeStart = zNear > 0 && std::isfinite(zNear) ? zNear * 12.0f : 1e30f;
    float screen[4] = {1.0f / w, 1.0f / h, w, h};
    float proj[4] = {view.tanX, view.tanY, 0, 0};
    float fade[4] = {skyCut, fadeStart, fadeStart * 2.0f, h / 12.0f};
    float params[4] = {kRadiusFraction, kGain, kAngleBias, kMaxOcclusion};
    // Composite: strength, and the brightness (0..1) where the occlusion fades out and is gone (flames, lamps, glow).
    float composite[4] = {std::clamp(strength, 0.0f, 1.0f), 0.45f, 0.8f, 0};
    float offset[4] = {-1.0f / w, 1.0f / h, 0, 0};
    {
        SavedState saved(dev, g_chainState);
        if (!saved.ok()) {
            aoSurf->Release();
            return false;
        }
        // Pass 1: occlusion into g_aoTex.
        CommonStates(dev, aoSurf);
        dev->SetVertexShader(g_fullscreenVS);
        dev->SetVertexShaderConstantF(0, offset, 1);
        dev->SetPixelShader(g_aoPS);
        dev->SetTexture(0, depth);
        PointSampler(dev, 0);
        dev->SetPixelShaderConstantF(0, screen, 1);
        dev->SetPixelShaderConstantF(1, proj, 1);
        dev->SetPixelShaderConstantF(2, lin, 1);
        dev->SetPixelShaderConstantF(3, fade, 1);
        dev->SetPixelShaderConstantF(4, params, 1);
        InScene(dev, [&] { DrawClipQuad(dev); });
        // Pass 2: blurred, applied to the frame copy (sparing bright pixels), written over the frame.
        CommonStates(dev, target);
        dev->SetVertexShader(g_fullscreenVS);
        dev->SetVertexShaderConstantF(0, offset, 1);
        dev->SetPixelShader(g_aoBlurPS);
        dev->SetTexture(0, g_aoTex);
        dev->SetTexture(1, depth);
        dev->SetTexture(2, g_aoFrame);
        PointSampler(dev, 0);
        PointSampler(dev, 1);
        PointSampler(dev, 2);
        dev->SetPixelShaderConstantF(3, composite, 1);
        InScene(dev, [&] { DrawClipQuad(dev); });
    }
    aoSurf->Release();
    g_aoRuns.fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedAo) {
        g_loggedAo = true;
        logger::Info("PostFX: ambient occlusion running before the HUD ({}x{})", desc.Width, desc.Height);
    }
    return true;
}

// Post chain, render thread: finds the depth buffer, decides its encoding, and runs the occlusion on `rt`.
void RunAo(IDirect3DDevice9* dev, IDirect3DSurface9* rt, const D3DSURFACE_DESC& rd, const void* renderer, uint32_t presents) {
    float strength = g_ao.load(std::memory_order_relaxed);
    if (strength <= 0.0f || g_aoFailed || presents == g_lastAoPresent) return;
    IDirect3DTexture9* depth = FindDepth(rd.Width, rd.Height);
    g_depth = depth;
    if (!depth) {
        if (!g_loggedNoDepth) {
            g_loggedNoDepth = true;
            std::lock_guard lock(g_candMutex);
            logger::Info("PostFX: no depth buffer texture of {}x{} among the {} float render targets the game created ({} render "
                         "targets in all): ambient occlusion can't run",
                         rd.Width, rd.Height, g_cand.size(), g_rtCreated.load());
        }
        return;
    }
    if (g_modeFor != depth) {
        g_modeFor = depth;
        g_depthMode = kModeUnknown;
        g_probes = 0;
        g_probeSched.Restart();
    }
    // Known: the sky cut and near depth are refreshed now and then (new scene) without holding up the frame's AO.
    // Unknown: no AO until a probe decides the encoding.
    bool known = g_depthMode.load() != kModeUnknown;
    bool pending = g_probeSched.pending;
    switch (g_probeSched.Next(timing::Seconds(), known, pending && ProbeReady())) {
        case perflogic::ProbeSchedule::Step::Issue:
            if (!IssueProbe(dev, depth)) {
                g_probeSched.Drop();
                break;
            }
            if (g_probeQuery) break;  // read on a later frame
            g_probeSched.Drop();      // no event queries: read now (waits for the GPU)
            [[fallthrough]];
        case perflogic::ProbeSchedule::Step::Read:
            if (!ReadProbe() && !known && ++g_probes == 20)
                logger::Write("PostFX: the depth buffer has no usable scene depth yet (still trying)");
            break;
        case perflogic::ProbeSchedule::Step::None: break;
    }
    if (g_depthMode.load() == kModeUnknown) return;
    if (AmbientOcclusion(dev, rt, rd, depth, renderer, strength)) g_lastAoPresent = presents;
}

// ---- accessibility ([Vision], accvisuallogic.h)

// A DS2Fix copy of a render target (default pool: released before Reset).
struct CopyTex {
    IDirect3DTexture9* tex = nullptr;
    UINT w = 0, h = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN;
    void Release() {
        if (tex) tex->Release();
        tex = nullptr;
        w = h = 0;
    }
};

// Copies `target` into `c` at w x h (created or re-created to match). False if it can't.
bool CopyOf(IDirect3DDevice9* dev, IDirect3DSurface9* target, D3DFORMAT format, CopyTex& c, UINT w, UINT h,
            D3DTEXTUREFILTERTYPE filter) {
    if (!c.tex || c.w != w || c.h != h || c.format != format) {
        c.Release();
        if (FAILED(CreateOwnTexture(dev, w, h, D3DUSAGE_RENDERTARGET, format, &c.tex))) {
            c.tex = nullptr;
            return false;
        }
        c.w = w;
        c.h = h;
        c.format = format;
    }
    IDirect3DSurface9* surf = nullptr;
    if (FAILED(c.tex->GetSurfaceLevel(0, &surf))) return false;
    HRESULT hr = dev->StretchRect(target, nullptr, surf, nullptr, filter);
    if (FAILED(hr) && filter != D3DTEXF_NONE) hr = dev->StretchRect(target, nullptr, surf, nullptr, D3DTEXF_NONE);
    surf->Release();
    return SUCCEEDED(hr);
}

// The shader `code` in `out` (created once; shaders survive Reset). False if it can't be created.
bool MakePS(IDirect3DDevice9* dev, const BYTE* code, IDirect3DPixelShader9*& out) {
    if (out) return true;
    if (FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(code), &out))) out = nullptr;
    return out != nullptr;
}

// Colour-blind filter: copy the target, draw it back through the daltonize matrix.
IDirect3DPixelShader9* g_colorPS = nullptr;
std::atomic<bool> g_colorFailed{false};
CopyTex g_colorCopy;     // render thread (before the HUD)
CopyTex g_colorHudCopy;  // Present thread (HUD included)
bool g_loggedColor = false, g_loggedColorHud = false;

bool ColorFilterOn() {
    return g_cvd.load(std::memory_order_relaxed) != 0 && g_cvdStrength.load(std::memory_order_relaxed) > 0.0f &&
           !g_colorFailed.load(std::memory_order_relaxed);
}

bool ColorFilter(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& d, bool beforeHud) {
    if (!SharpenableFormat(d.Format)) return false;
    if (!MakePS(dev, kColorFilterPS, g_colorPS)) {
        g_colorFailed = true;
        logger::Write("PostFX: colour-blind filter shader could not be created, filter disabled");
        return false;
    }
    CopyTex& copy = beforeHud ? g_colorCopy : g_colorHudCopy;
    if (!CopyOf(dev, target, d.Format, copy, d.Width, d.Height, D3DTEXF_NONE)) return false;
    auto type = static_cast<accvisual::Cvd>(g_cvd.load(std::memory_order_relaxed));
    accvisual::Mat3 m = accvisual::Daltonize(type, g_cvdStrength.load(std::memory_order_relaxed));
    {
        SavedState saved(dev, beforeHud ? g_chainState : g_state);
        if (!saved.ok()) return false;
        CommonStates(dev, target);
        dev->SetPixelShader(g_colorPS);
        dev->SetTexture(0, copy.tex);
        PointSampler(dev, 0);
        float c[3][4] = {{m[0][0], m[0][1], m[0][2], 0}, {m[1][0], m[1][1], m[1][2], 0}, {m[2][0], m[2][1], m[2][2], 0}};
        dev->SetPixelShaderConstantF(0, &c[0][0], 3);
        InScene(dev, [&] {
            DrawQuad(dev, static_cast<float>(d.Width), static_cast<float>(d.Height), 0xFFFFFFFF, 0, 0, 1, 1);
        });
    }
    (beforeHud ? g_cvdRuns : g_cvdHudRuns).fetch_add(1, std::memory_order_relaxed);
    bool& logged = beforeHud ? g_loggedColor : g_loggedColorHud;
    if (!logged) {
        logged = true;
        logger::Info("PostFX: colour-blind filter ({}) running {} ({}x{})", static_cast<int>(type),
                     beforeHud ? "before the HUD" : "at Present, HUD included", d.Width, d.Height);
    }
    return true;
}

// Flash reduction (render thread, before the HUD).
IDirect3DPixelShader9* g_flashTilesPS = nullptr;
IDirect3DPixelShader9* g_flashApplyPS = nullptr;
IDirect3DPixelShader9* g_flashAdaptPS = nullptr;
std::atomic<bool> g_flashFailed{false};
CopyTex g_flashSmall;                           // the frame at a quarter size
IDirect3DTexture9* g_flashLuma = nullptr;       // this frame's tile lumas
IDirect3DTexture9* g_flashLevel[2] = {};        // adapted levels, ping-pong
int g_flashCur = 0;                             // g_flashLevel[g_flashCur] = the levels so far
double g_flashLast = -1;                        // when the limiter last ran (s), -1 = start over
bool g_loggedFlash = false;

void ReleaseFlash() {
    g_flashSmall.Release();
    for (IDirect3DTexture9** t : {&g_flashLuma, &g_flashLevel[0], &g_flashLevel[1]}) {
        if (*t) (*t)->Release();
        *t = nullptr;
    }
    g_flashLast = -1;
}

// The tile textures: 16-bit float (the slow rise needs more than 8 bits at high frame rates), else 8-bit.
D3DFORMAT g_flashFormat = D3DFMT_UNKNOWN;
bool CreateFlashTiles(IDirect3DDevice9* dev) {
    if (g_flashLuma) return true;
    for (D3DFORMAT f : {D3DFMT_A16B16G16R16F, D3DFMT_A8R8G8B8}) {
        bool ok = true;
        for (IDirect3DTexture9** t : {&g_flashLuma, &g_flashLevel[0], &g_flashLevel[1]})
            ok = ok && SUCCEEDED(CreateOwnTexture(dev, accvisual::kTilesX, accvisual::kTilesY, D3DUSAGE_RENDERTARGET, f, t));
        if (ok) {
            g_flashFormat = f;
            for (IDirect3DTexture9* t : g_flashLevel) {  // defined contents (the first frame starts over anyway)
                IDirect3DSurface9* s = nullptr;
                if (SUCCEEDED(t->GetSurfaceLevel(0, &s))) {
                    dev->ColorFill(s, nullptr, D3DCOLOR_ARGB(255, 0, 0, 0));
                    s->Release();
                }
            }
            return true;
        }
        ReleaseFlash();
    }
    return false;
}

void LinearSampler(IDirect3DDevice9* dev, DWORD stage) {
    PointSampler(dev, stage);
    dev->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    dev->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
}

bool FlashOn() { return g_flash.load(std::memory_order_relaxed) > 0.0f && !g_flashFailed.load(std::memory_order_relaxed); }

bool FlashLimit(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& d) {
    if (!SharpenableFormat(d.Format)) return false;
    if (!MakePS(dev, kFlashTilesPS, g_flashTilesPS) || !MakePS(dev, kFlashApplyPS, g_flashApplyPS) ||
        !MakePS(dev, kFlashAdaptPS, g_flashAdaptPS) || !CreateFlashTiles(dev)) {
        g_flashFailed = true;
        logger::Write("PostFX: flash reduction shaders or textures could not be created, flash reduction disabled");
        return false;
    }
    if (!CopyOf(dev, target, d.Format, g_flashSmall, std::max(1u, d.Width / 4), std::max(1u, d.Height / 4), D3DTEXF_LINEAR))
        return false;
    double now = timing::Seconds();
    double dt = now - g_flashLast;
    bool restart = g_flashLast < 0 || dt <= 0 || dt > accvisual::kFlashResetGap;
    g_flashLast = now;
    accvisual::Flash f = accvisual::FlashFor(g_flash.load(std::memory_order_relaxed));
    float rate = restart ? 1.0f : accvisual::AdaptRate(static_cast<float>(dt), f.tau);
    IDirect3DTexture9* level = g_flashLevel[g_flashCur];
    IDirect3DTexture9* next = g_flashLevel[g_flashCur ^ 1];
    IDirect3DSurface9 *lumaSurf = nullptr, *nextSurf = nullptr;
    bool ok = SUCCEEDED(g_flashLuma->GetSurfaceLevel(0, &lumaSurf)) && SUCCEEDED(next->GetSurfaceLevel(0, &nextSurf));
    if (ok) {
        SavedState saved(dev, g_chainState);
        ok = saved.ok();
        if (ok) {
            constexpr float tw = accvisual::kTilesX, th = accvisual::kTilesY;
            // 1. Tile lumas from the quarter-size copy.
            CommonStates(dev, lumaSurf);
            dev->SetPixelShader(g_flashTilesPS);
            dev->SetTexture(0, g_flashSmall.tex);
            LinearSampler(dev, 0);
            float tile[4] = {1.0f / tw, 1.0f / th, 0, 0};
            dev->SetPixelShaderConstantF(0, tile, 1);
            InScene(dev, [&] { DrawQuad(dev, tw, th, 0xFFFFFFFF, 0, 0, 1, 1); });
            // 2. The frame times the allowed / luma scale (not when starting over: no levels yet).
            if (!restart) {
                CommonStates(dev, target);
                dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
                dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ZERO);
                dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR);
                dev->SetPixelShader(g_flashApplyPS);
                dev->SetTexture(0, g_flashLuma);
                dev->SetTexture(1, level);
                LinearSampler(dev, 0);
                LinearSampler(dev, 1);
                float rise[4] = {f.rise, 0, 0, 0};
                dev->SetPixelShaderConstantF(0, rise, 1);
                InScene(dev, [&] {
                    DrawQuad(dev, static_cast<float>(d.Width), static_cast<float>(d.Height), 0xFFFFFFFF, 0, 0, 1, 1);
                });
            }
            // 3. The adapted levels for the next frame.
            CommonStates(dev, nextSurf);
            dev->SetPixelShader(g_flashAdaptPS);
            dev->SetTexture(0, g_flashLuma);
            dev->SetTexture(1, level);
            PointSampler(dev, 0);
            PointSampler(dev, 1);
            float r[4] = {rate, 0, 0, 0};
            dev->SetPixelShaderConstantF(0, r, 1);
            InScene(dev, [&] { DrawQuad(dev, tw, th, 0xFFFFFFFF, 0, 0, 1, 1); });
        }
    }
    if (lumaSurf) lumaSurf->Release();
    if (nextSurf) nextSurf->Release();
    if (!ok) return false;
    g_flashCur ^= 1;
    g_flashRuns.fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedFlash) {
        g_loggedFlash = true;
        logger::Info("PostFX: flash reduction running before the HUD ({}x{}, {}x{} tiles, format {})", d.Width, d.Height,
                     accvisual::kTilesX, accvisual::kTilesY, static_cast<int>(g_flashFormat));
    }
    return true;
}

// Centre dot (render thread, last before the HUD).
IDirect3DPixelShader9* g_dotPS = nullptr;
std::atomic<bool> g_dotFailed{false};
bool g_loggedDot = false;

bool DotOn() {
    return g_dot.load(std::memory_order_relaxed) && !g_dotFailed.load(std::memory_order_relaxed) &&
           fixes::gamestate::InGameplay() && !g_photoActive.load(std::memory_order_relaxed);
}

void CenterDot(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& d) {
    if (!MakePS(dev, kDotPS, g_dotPS)) {
        g_dotFailed = true;
        logger::Write("PostFX: centre dot shader could not be created, centre dot disabled");
        return;
    }
    float w = static_cast<float>(d.Width), h = static_cast<float>(d.Height);
    float r = accvisual::DotRadius(g_dotSize.load(std::memory_order_relaxed), h);
    float rim = accvisual::DotRim(r);
    float ext = std::ceil(r + rim + 1.0f);  // half the quad: the dot, its rim and the anti-aliased edge
    float cx = w * 0.5f, cy = h * 0.5f;
    {
        SavedState saved(dev, g_chainState);
        if (!saved.ok()) return;
        CommonStates(dev, target);
        dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        dev->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);  // premultiplied
        dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        dev->SetPixelShader(g_dotPS);
        float c[4] = {r, rim, std::clamp(g_dotOpacity.load(std::memory_order_relaxed), 0.0f, 1.0f), 0};
        dev->SetPixelShaderConstantF(0, c, 1);
        // Pre-transformed corners (pixel centres at whole coordinates, hence -0.5); the texture coordinates are the
        // offsets from the dot's centre, so each pixel gets its centre's distance.
        float x0 = cx - ext, y0 = cy - ext, x1 = cx + ext, y1 = cy + ext;
        Vertex v[4] = {{x0 - 0.5f, y0 - 0.5f, 0, 1, 0xFFFFFFFF, -ext, -ext},
                       {x1 - 0.5f, y0 - 0.5f, 0, 1, 0xFFFFFFFF, ext, -ext},
                       {x0 - 0.5f, y1 - 0.5f, 0, 1, 0xFFFFFFFF, -ext, ext},
                       {x1 - 0.5f, y1 - 0.5f, 0, 1, 0xFFFFFFFF, ext, ext}};
        InScene(dev, [&] {
            dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
            dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(Vertex));
        });
    }
    g_dotRuns.fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedDot) {
        g_loggedDot = true;
        logger::Info("PostFX: centre dot drawn (radius {:.1f} px, {}x{})", r, d.Width, d.Height);
    }
}

// ---- SMAA 1x ([PostFX] Antialiasing = SMAA; shaders/smaa.hlsl, the reference passes): render thread, before the HUD,
// on the post chain's output (after the game's tonemap and its own post AA). Three passes: luma edges from a copy of the
// picture into an edges target, blending weights (with the reference area / search textures) into a weights target,
// then the copy blended with its neighbours by those weights back into the picture. All in gamma space (as the
// picture is stored; the reference's luma edge detection wants gamma values).
IDirect3DVertexShader9* g_smaaVS[3] = {};  // edges, weights, blend (not pool resources: survive Reset)
IDirect3DPixelShader9* g_smaaPS[3] = {};
IDirect3DTexture9* g_smaaArea = nullptr;    // managed pool: survives Reset
IDirect3DTexture9* g_smaaSearch = nullptr;
IDirect3DTexture9* g_smaaEdges = nullptr;   // default pool: released before Reset
IDirect3DTexture9* g_smaaWeights = nullptr;
UINT g_smaaW = 0, g_smaaH = 0;
CopyTex g_smaaCopy;
uint32_t g_lastSmaaPresent = ~0u;
bool g_loggedSmaa = false;

void ReleaseSmaaTargets() {
    if (g_smaaEdges) g_smaaEdges->Release();
    if (g_smaaWeights) g_smaaWeights->Release();
    g_smaaEdges = g_smaaWeights = nullptr;
    g_smaaW = g_smaaH = 0;
    g_smaaCopy.Release();
}

// The area (A8L8: R in L, G in A, read as .ra) and search (L8) textures from the reference headers.
bool MakeSmaaTexture(IDirect3DDevice9* dev, UINT w, UINT h, D3DFORMAT f, const unsigned char* bytes, UINT pitch,
                     IDirect3DTexture9** out) {
    if (FAILED(dev->CreateTexture(w, h, 1, 0, f, D3DPOOL_MANAGED, out, nullptr))) return false;
    D3DLOCKED_RECT r;
    if (FAILED((*out)->LockRect(0, &r, nullptr, 0))) {
        (*out)->Release();
        *out = nullptr;
        return false;
    }
    for (UINT y = 0; y < h; ++y) std::memcpy(static_cast<uint8_t*>(r.pBits) + y * r.Pitch, bytes + y * pitch, pitch);
    (*out)->UnlockRect(0);
    return true;
}

bool SmaaSetup(IDirect3DDevice9* dev) {
    if (g_smaaPS[2]) return true;
    D3DCAPS9 caps{};
    if (FAILED(dev->GetDeviceCaps(&caps)) || caps.PixelShaderVersion < D3DPS_VERSION(3, 0) ||
        caps.VertexShaderVersion < D3DVS_VERSION(3, 0) || caps.MaxPixelShader30InstructionSlots < 512) {
        logger::Write("PostFX: the GPU doesn't run shader model 3 shaders of this size, SMAA disabled");
        return false;
    }
    const BYTE* vs[3] = {kSmaaEdgeVS, kSmaaWeightVS, kSmaaBlendVS};
    const BYTE* ps[3] = {kSmaaEdgePS, kSmaaWeightPS, kSmaaBlendPS};
    for (int i = 0; i < 3; ++i)
        if ((!g_smaaVS[i] && FAILED(dev->CreateVertexShader(reinterpret_cast<const DWORD*>(vs[i]), &g_smaaVS[i]))) ||
            (!g_smaaPS[i] && FAILED(dev->CreatePixelShader(reinterpret_cast<const DWORD*>(ps[i]), &g_smaaPS[i])))) {
            logger::Write("PostFX: SMAA shaders could not be created, SMAA disabled");
            return false;
        }
    if ((!g_smaaArea && !MakeSmaaTexture(dev, AREATEX_WIDTH, AREATEX_HEIGHT, D3DFMT_A8L8, areaTexBytes, AREATEX_PITCH, &g_smaaArea)) ||
        (!g_smaaSearch && !MakeSmaaTexture(dev, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, D3DFMT_L8, searchTexBytes, SEARCHTEX_PITCH, &g_smaaSearch))) {
        logger::Write("PostFX: SMAA lookup textures could not be created, SMAA disabled");
        if (g_smaaPS[2]) g_smaaPS[2]->Release();
        g_smaaPS[2] = nullptr;
        return false;
    }
    return true;
}

// Self-test grab (RequestSmaaGrab): the picture before (the pass's own copy) and after the pass, middle crop.
std::atomic<bool> g_smaaGrabWanted{false};
std::mutex g_smaaGrabMx;
SmaaGrab g_smaaGrab;
bool g_smaaGrabReady = false;

bool ReadCrop(IDirect3DDevice9* dev, IDirect3DSurface9* src, const D3DSURFACE_DESC& d, std::vector<uint8_t>& rgb, int& cw, int& ch) {
    IDirect3DSurface9* sys = nullptr;
    if (FAILED(dev->CreateOffscreenPlainSurface(d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr))) return false;
    bool ok = false;
    D3DLOCKED_RECT r;
    if (SUCCEEDED(dev->GetRenderTargetData(src, sys)) && SUCCEEDED(sys->LockRect(&r, nullptr, D3DLOCK_READONLY))) {
        int w = static_cast<int>(d.Width), h = static_cast<int>(d.Height), cs = std::min({512, w, h});
        gfxmetrics::Image img = gfxmetrics::CropBgra(static_cast<const uint8_t*>(r.pBits), r.Pitch, w, h, (w - cs) / 2, (h - cs) / 2, cs, cs);
        sys->UnlockRect();
        rgb = std::move(img.rgb), cw = img.w, ch = img.h;
        ok = true;
    }
    sys->Release();
    return ok;
}

void SmaaGrabNow(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& d) {
    if (d.Format != D3DFMT_A8R8G8B8 && d.Format != D3DFMT_X8R8G8B8) return;
    IDirect3DSurface9* copy = nullptr;
    if (FAILED(g_smaaCopy.tex->GetSurfaceLevel(0, &copy))) return;
    SmaaGrab g;
    int w2 = 0, h2 = 0;
    bool ok = ReadCrop(dev, copy, d, g.before, g.w, g.h) && ReadCrop(dev, target, d, g.after, w2, h2);
    copy->Release();
    if (!ok) return;
    std::lock_guard lock(g_smaaGrabMx);
    g_smaaGrab = std::move(g);
    g_smaaGrabReady = true;
}

bool Smaa(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& d) {
    if (!SharpenableFormat(d.Format) || d.MultiSampleType != D3DMULTISAMPLE_NONE) return false;
    if (!SmaaSetup(dev)) {
        g_smaaFailed = true;
        return false;
    }
    if (!g_smaaEdges || g_smaaW != d.Width || g_smaaH != d.Height) {
        ReleaseSmaaTargets();
        if (FAILED(CreateOwnTexture(dev, d.Width, d.Height, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, &g_smaaEdges)) ||
            FAILED(CreateOwnTexture(dev, d.Width, d.Height, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, &g_smaaWeights))) {
            ReleaseSmaaTargets();
            logger::Info("PostFX: SMAA targets {}x{} could not be created", d.Width, d.Height);
            return false;
        }
        g_smaaW = d.Width;
        g_smaaH = d.Height;
    }
    if (!CopyOf(dev, target, d.Format, g_smaaCopy, d.Width, d.Height, D3DTEXF_NONE)) return false;
    IDirect3DSurface9* edges = nullptr;
    IDirect3DSurface9* weights = nullptr;
    if (FAILED(g_smaaEdges->GetSurfaceLevel(0, &edges)) || FAILED(g_smaaWeights->GetSurfaceLevel(0, &weights))) {
        if (edges) edges->Release();
        return false;
    }
    float w = static_cast<float>(d.Width), h = static_cast<float>(d.Height);
    float half[4] = {-1.0f / w, 1.0f / h, 0, 0};
    float metrics[4] = {1.0f / w, 1.0f / h, w, h};
    bool ok = false;
    {
        SavedState saved(dev, g_chainState);
        if (saved.ok()) {
            auto pass = [&](int i, IDirect3DSurface9* to, bool clear) {
                CommonStates(dev, to);
                dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
                if (clear) dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
                dev->SetVertexShader(g_smaaVS[i]);
                dev->SetPixelShader(g_smaaPS[i]);
                dev->SetVertexShaderConstantF(0, half, 1);
                dev->SetVertexShaderConstantF(1, metrics, 1);
                dev->SetPixelShaderConstantF(1, metrics, 1);
            };
            InScene(dev, [&] {
                // 1: edges (the picture's luma; discards where there is none, so the target is cleared first).
                pass(0, edges, true);
                dev->SetTexture(0, g_smaaCopy.tex);
                LinearSampler(dev, 0);
                DrawClipQuad(dev);
                // 2: blending weights.
                pass(1, weights, true);
                dev->SetTexture(0, g_smaaEdges);
                dev->SetTexture(1, g_smaaArea);
                dev->SetTexture(2, g_smaaSearch);
                LinearSampler(dev, 0);
                LinearSampler(dev, 1);
                PointSampler(dev, 2);
                DrawClipQuad(dev);
                // 3: the picture blended with its neighbours, back into the target (RGB only, as the game left alpha).
                pass(2, target, false);
                dev->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN | D3DCOLORWRITEENABLE_BLUE);
                dev->SetTexture(0, g_smaaCopy.tex);
                dev->SetTexture(1, g_smaaWeights);
                dev->SetTexture(2, nullptr);
                LinearSampler(dev, 0);
                LinearSampler(dev, 1);
                DrawClipQuad(dev);
            });
            ok = true;
        }
    }
    edges->Release();
    weights->Release();
    if (!ok) return false;
    if (g_smaaGrabWanted.exchange(false)) SmaaGrabNow(dev, target, d);
    g_smaaRuns.fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedSmaa) {
        g_loggedSmaa = true;
        logger::Info("PostFX: SMAA 1x on the 3D picture before the HUD ({}x{}, format {})", d.Width, d.Height, static_cast<int>(d.Format));
    }
    return true;
}

// ---- gameplay brightness / contrast / saturation (picturelogic.h): the photo grade with no look, before the HUD.
CopyTex g_gradeCopy;  // render thread
uint32_t g_lastGradePresent = ~0u;
bool g_loggedGrade = false;

bool GradeOn() { return picturelogic::Changes(GameplayAdjust()) && !g_photoActive.load(std::memory_order_relaxed); }

bool Grade(IDirect3DDevice9* dev, IDirect3DSurface9* target, const D3DSURFACE_DESC& d) {
    if (!SharpenableFormat(d.Format) || g_photoFailed) return false;
    if (!MakePS(dev, kPhotoPS, g_photoPS)) {
        g_photoFailed = true;
        logger::Write("PostFX: photo filter shader could not be created, picture adjustments disabled");
        return false;
    }
    if (!CopyOf(dev, target, d.Format, g_gradeCopy, d.Width, d.Height, D3DTEXF_NONE)) return false;
    picturelogic::Adjust a = GameplayAdjust();
    PhotoLook look;
    look.active = true;
    look.brightness = a.brightness;
    look.contrast = a.contrast;
    look.saturation = a.saturation;
    float c[8][4];
    PhotoConstants(look, static_cast<float>(d.Width), static_cast<float>(d.Height), c);
    {
        SavedState saved(dev, g_chainState);
        if (!saved.ok()) return false;
        CommonStates(dev, target);
        dev->SetPixelShader(g_photoPS);
        dev->SetTexture(0, g_gradeCopy.tex);
        PointSampler(dev, 0);
        dev->SetPixelShaderConstantF(0, &c[0][0], 8);
        InScene(dev, [&] {
            DrawQuad(dev, static_cast<float>(d.Width), static_cast<float>(d.Height), 0xFFFFFFFF, 0, 0, 1, 1);
        });
    }
    g_gradeRuns.fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedGrade) {
        g_loggedGrade = true;
        logger::Info("PostFX: picture adjust before the HUD (brightness {:.2f}, contrast {:.2f}, saturation {:.2f})",
                     a.brightness, a.contrast, a.saturation);
    }
    return true;
}

// ---- render scale ([Graphics] RenderScale / Upscaler, renderscalelogic.h; the D3D9 side is d3d9hook's): the game drew
// its 3D picture into a scene-sized proxy; it is upscaled onto the back buffer here, before the HUD. FSR 1: EASU from
// the proxy into a full-size texture, then RCAS from there into the back buffer (shaders/fsr_*.hlsl). Bilinear: one
// StretchRect.
IDirect3DVertexShader9* g_fsrVS = nullptr;  // not pool resources: survive Reset
IDirect3DPixelShader9* g_easuPS = nullptr;
IDirect3DPixelShader9* g_rcasPS = nullptr;
CopyTex g_fsrMid;                           // render thread, default pool
std::atomic<bool> g_fsrFailed{false};
std::atomic<int> g_upscaler{0};             // renderscale::Upscaler
std::atomic<uint32_t> g_upscaleRuns{0}, g_fsrRuns{0};
bool g_loggedUpscale = false;

bool FsrSetup(IDirect3DDevice9* dev) {
    if (g_rcasPS) return true;
    D3DCAPS9 caps{};
    if (FAILED(dev->GetDeviceCaps(&caps)) || caps.PixelShaderVersion < D3DPS_VERSION(3, 0) ||
        caps.VertexShaderVersion < D3DVS_VERSION(3, 0) || caps.MaxPixelShader30InstructionSlots < 512) {
        logger::Write("PostFX: the GPU doesn't run shader model 3 shaders of this size, render scale upscales bilinear");
        return false;
    }
    if ((!g_fsrVS && FAILED(dev->CreateVertexShader(reinterpret_cast<const DWORD*>(kFullscreenVS), &g_fsrVS))) ||
        !MakePS(dev, kFsrEasuPS, g_easuPS) || !MakePS(dev, kFsrRcasPS, g_rcasPS)) {
        logger::Write("PostFX: FSR shaders could not be created, render scale upscales bilinear");
        return false;
    }
    return true;
}

// The proxy's picture (pd) onto the back buffer (bd), which is bound afterwards. rcas: FSR's sharpening ran (DS2Fix's
// own sharpen is then left out). False if nothing was drawn (d3d9hook's bilinear fallback runs at the end of the view).
bool Upscale(IDirect3DDevice9* dev, IDirect3DTexture9* proxy, const D3DSURFACE_DESC& pd, IDirect3DSurface9* back,
             const D3DSURFACE_DESC& bd, float sharpen, bool& rcas) {
    rcas = false;
    d3d9hook::OwnDrawScope own;  // binding the back buffer here is ours (not redirected to the proxy)
    bool fsr = static_cast<renderscale::Upscaler>(g_upscaler.load(std::memory_order_relaxed)) == renderscale::Upscaler::Fsr &&
               !g_fsrFailed.load(std::memory_order_relaxed);
    if (fsr && !FsrSetup(dev)) g_fsrFailed = true, fsr = false;
    if (fsr && !g_fsrMid.tex) {
        if (FAILED(CreateOwnTexture(dev, bd.Width, bd.Height, D3DUSAGE_RENDERTARGET, bd.Format, &g_fsrMid.tex))) {
            g_fsrMid.tex = nullptr;
            fsr = false;
        } else {
            g_fsrMid.w = bd.Width, g_fsrMid.h = bd.Height, g_fsrMid.format = bd.Format;
        }
    }
    if (fsr && (g_fsrMid.w != bd.Width || g_fsrMid.h != bd.Height || g_fsrMid.format != bd.Format)) {
        g_fsrMid.Release();
        return Upscale(dev, proxy, pd, back, bd, sharpen, rcas);
    }
    IDirect3DSurface9* proxySurf = nullptr;
    if (FAILED(proxy->GetSurfaceLevel(0, &proxySurf))) return false;
    bool ok = false;
    if (fsr) {
        IDirect3DSurface9* mid = nullptr;
        if (SUCCEEDED(g_fsrMid.tex->GetSurfaceLevel(0, &mid))) {
            SavedState saved(dev, g_chainState);
            if (saved.ok()) {
                float bw = static_cast<float>(bd.Width), bh = static_cast<float>(bd.Height);
                float offset[4] = {-1.0f / bw, 1.0f / bh, 0, 0};
                renderscale::EasuCon k = renderscale::EasuConstants({pd.Width, pd.Height}, {bd.Width, bd.Height});
                float amount = renderscale::RcasAmount(renderscale::RcasStops(sharpen));
                float rc[4] = {1.0f / bw, 1.0f / bh, amount, 0};
                InScene(dev, [&] {
                    CommonStates(dev, mid);
                    dev->SetVertexShader(g_fsrVS);
                    dev->SetVertexShaderConstantF(0, offset, 1);
                    dev->SetPixelShader(g_easuPS);
                    dev->SetPixelShaderConstantF(0, k.c[0], 2);
                    dev->SetTexture(0, proxy);
                    PointSampler(dev, 0);
                    DrawClipQuad(dev);
                    CommonStates(dev, back);
                    dev->SetVertexShader(g_fsrVS);
                    dev->SetVertexShaderConstantF(0, offset, 1);
                    dev->SetPixelShader(g_rcasPS);
                    dev->SetPixelShaderConstantF(0, rc, 1);
                    dev->SetTexture(0, g_fsrMid.tex);
                    PointSampler(dev, 0);
                    DrawClipQuad(dev);
                    dev->SetTexture(0, nullptr);
                });
                ok = rcas = true;
                g_fsrRuns.fetch_add(1, std::memory_order_relaxed);
            }
            mid->Release();
        }
    }
    if (!ok) ok = SUCCEEDED(dev->StretchRect(proxySurf, nullptr, back, nullptr, D3DTEXF_LINEAR));
    proxySurf->Release();
    if (!ok) return false;
    dev->SetRenderTarget(0, back);  // the HUD draws on the back buffer
    g_upscaleRuns.fetch_add(1, std::memory_order_relaxed);
    if (!g_loggedUpscale) {
        g_loggedUpscale = true;
        logger::Info("PostFX: render scale: the {}x{} picture upscaled to {}x{} with {} before the HUD", pd.Width, pd.Height,
                     bd.Width, bd.Height, rcas ? "FSR 1 (EASU + RCAS)" : "bilinear filtering");
    }
    return true;
}

// The accessibility passes that run before the HUD (post chain, render thread), on the full-size target `rt`.
bool AccessBeforeHudWanted() {
    return FlashOn() || (ColorFilterOn() && !g_cvdHud.load(std::memory_order_relaxed)) || DotOn();
}
void AccessBeforeHud(IDirect3DDevice9* dev, IDirect3DSurface9* rt, const D3DSURFACE_DESC& rd) {
    if (FlashOn()) FlashLimit(dev, rt, rd);
    if (ColorFilterOn() && !g_cvdHud.load(std::memory_order_relaxed)) ColorFilter(dev, rt, rd, true);
    if (DotOn()) CenterDot(dev, rt, rd);
}
uint32_t g_lastAccessPresent = ~0u;  // render thread: g_presents when the passes above last ran

// The post chain (0x14076BD74, render thread; really the whole view render, see pausestill.h): run it, then sharpen
// the render target it leaves bound. At most once per presented frame: the render thread may run a frame ahead of
// Present, so "this frame" is "since the Present count last changed".
void RunChain(void* renderer) {
    // The view render inside a render-scale scope (d3d9hook): below 100 % the game draws its picture into a
    // scene-sized proxy, upscaled below (or by the scope's bilinear fallback).
    d3d9hook::ViewScope view(g_device.load());
    {
        diag::perf::GpuScope gpu(g_device.load(), diag::perf::kGpuView);
        g_chainHook.call(renderer);
    }
    IDirect3DTexture9* proxy = view.Proxy();
    float s = g_sharpen.load(std::memory_order_relaxed);
    bool ao = g_ao.load(std::memory_order_relaxed) > 0.0f && !g_aoFailed;
    bool access = AccessBeforeHudWanted();
    bool smaa = g_smaa.load(std::memory_order_relaxed) && !g_smaaFailed.load(std::memory_order_relaxed);
    bool grade = GradeOn();
    if (!proxy && (s <= 0.0f || g_sharpenFailed) && !ao && !access && !smaa && !grade) return;
    IDirect3DDevice9* dev = g_device.load();
    uint32_t presents = g_presents.load(std::memory_order_relaxed);
    if (!dev) return;
    bool sharpen = s > 0.0f && !g_sharpenFailed && presents != g_lastChainPresent;
    ao = ao && presents != g_lastAoPresent;
    access = access && presents != g_lastAccessPresent;
    smaa = smaa && presents != g_lastSmaaPresent;
    grade = grade && presents != g_lastGradePresent;
    if (!proxy && !sharpen && !ao && !access && !smaa && !grade) return;

    IDirect3DSurface9* rt = nullptr;
    IDirect3DSurface9* back = nullptr;
    bool done = false;
    if (SUCCEEDED(dev->GetRenderTarget(0, &rt)) && rt && SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) {
        D3DSURFACE_DESC rd, bd;
        // Only a full-size target (or the render scale's proxy): smaller ones are render-to-texture views
        // (reflections, previews).
        bool ok = SUCCEEDED(rt->GetDesc(&rd)) && SUCCEEDED(back->GetDesc(&bd));
        IDirect3DSurface9* proxySurf = nullptr;
        D3DSURFACE_DESC pd{};
        if (ok && proxy && SUCCEEDED(proxy->GetSurfaceLevel(0, &proxySurf)) && SUCCEEDED(proxySurf->GetDesc(&pd))) {
            // The game's picture is in the proxy (scene size): AO and SMAA there, before the upscale (cheaper, and
            // the depth buffer has the scene's size); the rest on the upscaled picture.
            diag::perf::CpuScope cpu(diag::perf::kOurRender);
            if (ao) {
                diag::perf::GpuScope gpu(dev, diag::perf::kGpuAo);
                RunAo(dev, proxySurf, pd, renderer, presents);
            }
            if (smaa) {
                diag::perf::GpuScope gpu(dev, diag::perf::kGpuSmaa);
                Smaa(dev, proxySurf, pd);
                g_lastSmaaPresent = presents;
            }
            bool rcas = false;
            {
                diag::perf::GpuScope gpu(dev, diag::perf::kGpuUpscale);
                if (Upscale(dev, proxy, pd, back, bd, s, rcas)) view.Resolved();
            }
            if (rcas && sharpen) done = true, sharpen = false;  // FSR's RCAS sharpened at the Sharpen strength
            if (rt) rt->Release();
            rt = back;
            rt->AddRef();
            rd = bd;
            ao = smaa = false;
        }
        if (proxySurf) proxySurf->Release();
        if (ok && rd.Width == bd.Width && rd.Height == bd.Height) {
            diag::perf::CpuScope cpu(diag::perf::kOurRender);
            if (ao) {
                diag::perf::GpuScope gpu(dev, diag::perf::kGpuAo);
                RunAo(dev, rt, rd, renderer, presents);  // first: sharpening works on the shaded picture
            }
            if (smaa) {  // before sharpening: sharpen the smoothed edges, not the jaggies
                diag::perf::GpuScope gpu(dev, diag::perf::kGpuSmaa);
                Smaa(dev, rt, rd);
                g_lastSmaaPresent = presents;
            }
            if (sharpen) {
                diag::perf::GpuScope gpu(dev, diag::perf::kGpuSharpen);
                done = Sharpen(dev, rt, s, true);
            }
            if (grade) {
                diag::perf::GpuScope gpu(dev, diag::perf::kGpuGrade);
                Grade(dev, rt, rd);
                g_lastGradePresent = presents;
            }
            if (access) {  // last: on the finished picture
                AccessBeforeHud(dev, rt, rd);
                g_lastAccessPresent = presents;
            }
        } else if (ok && !g_loggedSkip) {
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

// Detour: the pause menu's still picture (pausestill) may stand in for the whole view render.
void __fastcall PostChainDetour(void* renderer) {
    IDirect3DDevice9* dev = g_device.load();
    if (fixes::pausestill::BeforeView(dev)) return;
    RunChain(renderer);
    fixes::pausestill::AfterView(dev);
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

// still: keep the current pattern (photo mode: the frozen picture stays the same, screenshots show what is on screen).
void DrawGrain(IDirect3DDevice9* dev, IDirect3DSurface9* back, float strength, bool still) {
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
        if (int64_t period = timing::Period(timing::Seconds(), kGrainHz); period != g_grainPeriod && !still) {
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

// Test sessions: a render scale cost line every 10 s (frames, frame time, the GPU time of the game's view render and of
// the upscale), for measuring the scales against each other.
double g_rsPerfAt = -1;
uint32_t g_rsPerfFrames = 0;
double g_rsPerfView = 0, g_rsPerfUp = 0;
uint64_t g_rsPerfViewN = 0, g_rsPerfUpN = 0;
void RenderScalePerf() {
    double now = timing::Seconds();
    double v = 0, u = 0;
    uint64_t vn = 0, un = 0;
    diag::perf::GpuTotal(diag::perf::kGpuView, v, vn);
    diag::perf::GpuTotal(diag::perf::kGpuUpscale, u, un);
    uint32_t frames = g_presents.load(std::memory_order_relaxed);
    if (g_rsPerfAt >= 0 && now - g_rsPerfAt >= 10.0) {
        uint32_t n = frames - g_rsPerfFrames;
        auto st = d3d9hook::GetRenderScaleState();
        logger::Info("RenderScale: perf {:.1f} s at {}% ({}x{}, {}): {} frames, {:.2f} ms per frame; GPU view render {:.3f} ms "
                     "({} frames), upscale {:.3f} ms ({} frames); outside the view render: {} full-size target binds, {} size "
                     "constants (total)",
                     now - g_rsPerfAt, st.applied, st.applied < 100 ? st.sceneW : 0, st.applied < 100 ? st.sceneH : 0,
                     g_upscaler.load() == 0 ? "FSR" : "bilinear", n, n ? (now - g_rsPerfAt) * 1000.0 / n : 0.0,
                     vn > g_rsPerfViewN ? (v - g_rsPerfView) / (vn - g_rsPerfViewN) : 0.0, vn - g_rsPerfViewN,
                     un > g_rsPerfUpN ? (u - g_rsPerfUp) / (un - g_rsPerfUpN) : 0.0, un - g_rsPerfUpN, st.twinBinds,
                     st.dimsPatched);
        g_rsPerfAt = -1;
    }
    if (g_rsPerfAt < 0) {
        g_rsPerfAt = now, g_rsPerfFrames = frames;
        g_rsPerfView = v, g_rsPerfViewN = vn, g_rsPerfUp = u, g_rsPerfUpN = un;
    }
}

void OnPresent(IDirect3DDevice9* dev) {
    if (!dev) return;
    g_device = dev;
    g_presents.fetch_add(1, std::memory_order_relaxed);
    if (testinput::Active()) RenderScalePerf();

    float sharpen = g_sharpen.load(std::memory_order_relaxed);
    float grain = g_grain.load(std::memory_order_relaxed);
    // Present fallback for sharpening only if the before-HUD path hasn't worked in the first 30 frames with sharpening
    // on (once it has worked, frames without a 3D scene, e.g. menus, are left alone).
    g_sharpenOnFrames = sharpen > 0.0f ? g_sharpenOnFrames + 1 : 0;
    bool sharpenHere = sharpen > 0.0f && !g_sharpenFailed && !g_chainWorks && g_sharpenOnFrames > 30;
    PhotoLook look;
    {
        std::lock_guard lock(g_photoMx);
        look = g_photo;
    }
    if (look.active && look.grain >= 0.0f) grain = look.grain;
    if (look.active) {  // the gameplay adjustments (not drawn in photo mode) under the photo look's own
        picturelogic::Adjust a = picturelogic::Combine(GameplayAdjust(), {look.brightness, look.contrast, look.saturation});
        look.brightness = a.brightness, look.contrast = a.contrast, look.saturation = a.saturation;
    }
    bool grainHere = grain > 0.0f && !g_grainFailed;
    bool photoHere = look.active && LookChangesPicture(look) && !g_photoFailed;
    bool colorHere = ColorFilterOn() && g_cvdHud.load(std::memory_order_relaxed);
    if (!sharpenHere && !grainHere && !photoHere && !colorHere) return;
    if (g_stateFailed) return;

    IDirect3DSurface9* back = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) || !back) return;
    if (sharpenHere) {
        diag::perf::GpuScope gpu(dev, diag::perf::kGpuSharpen);
        Sharpen(dev, back, sharpen, false);
    }
    if (photoHere) PhotoFilter(dev, back, look);
    if (colorHere) {
        D3DSURFACE_DESC bd;
        if (SUCCEEDED(back->GetDesc(&bd))) ColorFilter(dev, back, bd, false);
    }
    if (grainHere) {
        diag::perf::GpuScope gpu(dev, diag::perf::kGpuGrain);
        DrawGrain(dev, back, grain, look.active);
    }
    back->Release();
}

void OnBeforeReset() {
    if (g_state) g_state->Release();
    g_state = nullptr;
    if (g_chainState) g_chainState->Release();
    g_chainState = nullptr;
    ReleaseCopy();
    ReleasePhotoCopy();
    ReleaseSmaaTargets();
    g_fsrMid.Release();
    g_gradeCopy.Release();
    g_colorCopy.Release();
    g_colorHudCopy.Release();
    ReleaseFlash();
    ReleaseAoTex();
    ReleaseProbe();
    g_probeSched.Drop();  // a copy queued into the released surfaces is gone with them
    ReleaseCandidates();  // the engine recreates its targets after the Reset (and the listener collects them again)
    g_depth = nullptr;
    g_modeFor = nullptr;
    g_depthMode = kModeUnknown;
}

// ---- setup

std::atomic<int> g_scaleAsked{100};
std::atomic<double> g_scaleAskedAt{0};

void LoadSettings() {
    g_dof = std::clamp(config::GetFloat(kSection, L"DepthOfField", 1.0f), 0.0f, 2.0f);
    g_bloom = std::clamp(config::GetFloat(kSection, L"Bloom", 1.0f), 0.0f, 3.0f);
    g_grain = std::clamp(config::GetFloat(kSection, L"FilmGrain", 0.0f), 0.0f, 100.0f) / 100.0f;
    g_sharpen = std::clamp(config::GetFloat(kSection, L"Sharpen", 0.0f), 0.0f, 100.0f) / 100.0f;
    g_clut = config::GetBool(kSection, L"ColorGrading", true);
    g_godRays = config::GetBool(kSection, L"GodRays", true);
    g_heatHaze = config::GetBool(kSection, L"HeatHaze", true);
    g_ao = std::clamp(config::GetFloat(kSection, L"AmbientOcclusion", 0.0f), 0.0f, 100.0f) / 100.0f;
    std::wstring ssao = config::GetString(L"Graphics", L"GameSSAO");
    g_gameSsao = _wcsicmp(ssao.c_str(), L"On") == 0 ? 1 : _wcsicmp(ssao.c_str(), L"Off") == 0 ? 2 : 0;
    constexpr const wchar_t* kVision = L"Vision";
    static const wchar_t* const kCvdNames[accvisual::kCvdCount] = {L"Off", L"Protanopia", L"Deuteranopia", L"Tritanopia"};
    std::wstring cvd = config::GetString(kVision, L"ColorBlind");
    int type = 0;
    for (int i = 0; i < accvisual::kCvdCount; ++i)
        if (_wcsicmp(cvd.c_str(), kCvdNames[i]) == 0) type = i;
    g_cvd = type;
    g_cvdStrength = std::clamp(config::GetFloat(kVision, L"ColorBlindStrength", 100.0f), 0.0f, 100.0f) / 100.0f;
    g_cvdHud = config::GetBool(kVision, L"ColorBlindHud", false);
    g_flash = kFlashAvailable ? std::clamp(config::GetFloat(kVision, L"FlashReduction", 0.0f), 0.0f, 100.0f) / 100.0f
                              : 0.0f;  // being designed: [Vision] FlashReduction is ignored
    g_dot = config::GetBool(kVision, L"CenterDot", false);
    g_dotSize = std::clamp(config::GetFloat(kVision, L"CenterDotSize", 3.0f), accvisual::kDotMin, accvisual::kDotMax);
    g_dotOpacity = std::clamp(config::GetFloat(kVision, L"CenterDotOpacity", 100.0f), 10.0f, 100.0f) / 100.0f;
    g_smaa = picturelogic::ParseAa(config::GetString(kSection, L"Antialiasing").c_str()) == picturelogic::Aa::Smaa;
    g_adjB = picturelogic::ClampAdjust(config::GetFloat(kSection, L"Brightness", 1.0f));
    g_adjC = picturelogic::ClampAdjust(config::GetFloat(kSection, L"Contrast", 1.0f));
    g_adjS = picturelogic::ClampAdjust(config::GetFloat(kSection, L"Saturation", 1.0f));
    g_aniso = anisologic::Parse(config::GetString(L"Graphics", L"Anisotropy").c_str());
    d3d9hook::SetAnisotropy(g_aniso.load());
    g_upscaler = static_cast<int>(renderscale::ParseUpscaler(config::GetString(L"Graphics", L"Upscaler").c_str()));
    int pct = renderscale::ClampPct(config::GetFloat(L"Graphics", L"RenderScale", 100.0f));
    d3d9hook::SetRenderScale(pct);
    // A new scale applies when the game makes its screen targets again: ScaleTick asks for that once the slider rests.
    if (g_scaleAsked.exchange(pct) != pct) g_scaleAskedAt = timing::Seconds();
}

// Making the targets again stops the game for a moment, and a slider passes many values: only the one it is left on applies,
// 0.6 s after the last change and not while the mouse still holds it.
void ScaleTick() {
    const int pct = g_scaleAsked;
    if (pct == d3d9hook::RenderScaleApplied() || !d3d9hook::GetPresentState().valid) return;
    if (input::KeyDown(VK_LBUTTON)) g_scaleAskedAt = std::max(g_scaleAskedAt.load(), timing::Seconds() - 0.4);
    if (timing::Seconds() - g_scaleAskedAt < 0.6) return;
    g_scaleAskedAt = timing::Seconds() + 5;  // asked once; again only if the reset never came
    displaymode::RequestDeviceReset("render scale");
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
    t.bloomLimit = g_bloomDrawnHook && !g_bloomAddFailed.load(r);
    t.bloomAddRuns = g_bloomAddRuns.load(r);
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
    t.ao = g_ao.load(r);
    t.gameSsao = g_gameSsao.load(r);
    t.ssaoHooked = static_cast<bool>(g_ssaoPassHook) && static_cast<bool>(g_ssaoAmbientHook);
    t.ssaoHits = g_ssaoHits.load(r);
    t.ssaoGameOn = g_ssaoGameOn.load(r);
    t.ssaoOn = g_ssaoOn.load(r);
    t.aoRuns = g_aoRuns.load(r);
    t.aoFailed = g_aoFailed;
    {
        std::lock_guard lock(g_candMutex);
        t.depthCandidates = static_cast<int>(g_cand.size());
    }
    t.renderTargetsCreated = g_rtCreated.load(r);
    t.depthFound = g_depth != nullptr;
    t.depthFormat = static_cast<int>(g_depthFormat);
    t.depthMode = g_depthMode.load(r);
    t.depthMin = g_depthMin.load(r);
    t.depthMedian = g_depthMedian.load(r);
    t.depthMax = g_depthMax.load(r);
    t.depthSkyCut = g_skyCut.load(r);
    t.depthClearPct = g_clearPct.load(r);
    t.aoViewFromRenderer = g_aoViewFromRenderer.load(r);
    t.aoFovSource = g_aoFovSource.load(r);
    t.aoTanX = g_aoTanX.load(r);
    t.aoTanY = g_aoTanY.load(r);
    t.colorBlind = g_cvd.load(r);
    t.colorBlindStrength = g_cvdStrength.load(r);
    t.colorBlindHud = g_cvdHud.load(r);
    t.colorRuns = g_cvdRuns.load(r);
    t.colorHudRuns = g_cvdHudRuns.load(r);
    t.flashReduction = g_flash.load(r);
    t.flashRuns = g_flashRuns.load(r);
    t.centerDot = g_dot.load(r);
    t.dotRuns = g_dotRuns.load(r);
    t.smaa = g_smaa.load(r);
    t.smaaFailed = g_smaaFailed.load(r);
    t.smaaRuns = g_smaaRuns.load(r);
    t.brightness = g_adjB.load(r);
    t.contrast = g_adjC.load(r);
    t.saturation = g_adjS.load(r);
    t.gradeRuns = g_gradeRuns.load(r);
    t.anisotropy = g_aniso.load(r);
    return t;
}

void SetTestFocus(bool on) { g_testFocus = on; }

void RequestSmaaGrab() {
    {
        std::lock_guard lock(g_smaaGrabMx);
        g_smaaGrabReady = false;
    }
    g_smaaGrabWanted = true;
}
bool TakeSmaaGrab(SmaaGrab& out) {
    std::lock_guard lock(g_smaaGrabMx);
    if (!g_smaaGrabReady) return false;
    out = g_smaaGrab;
    return true;
}


const char* PhotoFilterName(int filter) { return kLooks[std::clamp(filter, 0, kPhotoFilterCount - 1)].name; }

void SetPhoto(const PhotoLook& look) {
    PhotoLook l = look;
    l.filter = std::clamp(l.filter, 0, kPhotoFilterCount - 1);
    l.vignette = std::clamp(l.vignette, 0.0f, 1.0f);
    if (l.grain >= 0.0f) l.grain = std::min(l.grain, 1.0f);
    std::lock_guard lock(g_photoMx);
    g_photo = l;
    g_photoActive = l.active;
}

PhotoState GetPhotoState() { return {g_photoRuns.load(std::memory_order_relaxed)}; }

void SetTestDistortion(bool on) {
    // Without the fill hook the bit alone would composite an empty buffer: nothing to see, so don't force it.
    g_testDistortion = on && static_cast<bool>(g_distortionClearHook);
}

void InstallEarly() { d3d9hook::SetRenderTargetTextureListener(&OnRenderTargetTexture); }

void SetTestRaysFix(bool on) { g_raysFixOn = on; }

void Install() {
    framelimiter::AddTickListener(&ScaleTick);
    // Always hooked (pass-through at the defaults) so the menu can change everything live.
    LoadSettings();
    if (!kFlashAvailable)
        logger::Info("PostFX: flash reduction not installed: being designed, disabled for now ([Vision] FlashReduction "
                     "in DS2Fix.ini is ignored)");
    std::string ok, missing;
    auto add = [&](bool hooked, const char* name) {
        std::string& list = hooked ? ok : missing;
        if (!list.empty()) list += ", ";
        list += name;
    };
    add(Hook(g_dofHook, patches::kPostDofBlur, OnDofBlur), "depth of field");
    add(Hook(g_clutHook, patches::kPostClut, OnClut), "colour grading");
    add(Hook(g_godRaysHook, patches::kPostGodRays, OnGodRays), "god rays");
    if (uintptr_t at = memory::Resolve(patches::kPostGodRayLight)) {
        uintptr_t call = at + patches::kGodRayParamsSetCall;
        if (*reinterpret_cast<const uint8_t*>(call) == 0xE8) g_setParam = reinterpret_cast<SetParam_t>(memory::RelTarget(call, 1, 5));
    }
    add(g_setParam && Hook(g_godRayLightHook, patches::kPostGodRayLight, OnGodRayLight), "god rays sun-position fix");
    add(Hook(g_distortionHook, patches::kPostDistortion, OnDistortion), "heat haze");
    add(Hook(g_distortionClearHook, patches::kPostDistortionClear, OnDistortionClear), "heat haze test fill");
    add(Hook(g_bloomHook, patches::kPostBloom, OnBloom), "bloom");
    add(Hook(g_bloomDrawnHook, patches::kPostBloomDrawn, OnBloomDrawn), "bloom soft limit");
    bool ssaoPass = Hook(g_ssaoPassHook, patches::kPostSsaoPass, OnSsaoPass);
    bool ssaoAmbient = Hook(g_ssaoAmbientHook, patches::kPostSsaoAmbient, OnSsaoAmbient);
    if (ssaoPass != ssaoAmbient) {  // half an override would compute SSAO the ambient pass ignores (or the reverse)
        g_ssaoPassHook = {};
        g_ssaoAmbientHook = {};
    }
    add(ssaoPass && ssaoAmbient, "game SSAO");

    bool chain = false;
    if (uintptr_t at = memory::Resolve(patches::kPostChain)) {
        hooks::Inline(g_chainHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&PostChainDetour));
        chain = static_cast<bool>(g_chainHook);
        if (!chain) logger::Info("PostFX: failed to hook {} at {:#x}", patches::kPostChain.name, at);
    }
    add(chain, "sharpen and ambient occlusion before HUD");
    if (!chain) logger::Write("PostFX: sharpening will run at Present (HUD included), ambient occlusion not at all");

    d3d9hook::AddListener(&OnPresent, &OnBeforeReset);
    add(true, "film grain");
    logger::Info("PostFX: hooked {}{}{}", ok, missing.empty() ? "" : "; NOT found (unchanged): ", missing);
}
}  // namespace fixes::postfx
