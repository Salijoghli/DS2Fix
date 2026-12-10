// Shadow map resolution, and the sun cascade shadow camera fix for wide FOVs (below).
//
// How the D3D9 renderer sizes its dynamic shadow maps (all in one function, 0x1407639F0, run when the renderer
// starts and again when the in-game Shadow quality option changes; edx = that option, 0..3):
//   base = config "Renderer/ShadowMapRes" (nothing sets it, so the built-in default "1024")
//   base = min(base, cap)          cap (+0xD38) = 8192 if the first DXGI adapter reports > 2 GB of dedicated VRAM,
//                                  else 512 (set at 0x1407601D1; also 512 if no device exists yet)
//   size = base * {0.5, 1, 2, 4}[quality]   -> 4096 at the highest quality on a normal PC
//   size = clamp(size, 256, D3DCAPS9.MaxTextureWidth/Height)
// It then stores size (+0xD3A), 2*size (+0xD3C) and size/2 (+0xD3E) and creates: a D16 depth-stencil of 2*size
// (the 2x2 atlas of the four sun cascade tiles, viewports at 0x1407642E0), a pool of 16 R16F shadow maps of size
// and 16 of size/2 (spot lights), and 4+4 R16F cube maps of size/2 and size/4 (point lights). Everything that
// depends on the size (cascade viewports, the PCF tap offsets = 1/size at 0x14076AF97, the shadow-size shader
// constant, the half-texel offset) reads those three fields, so changing `size` right after it is computed keeps
// all of it consistent.
//
// We hook the instruction that compares the new size with the current one (`cmp cx, [rdi+0xD3A]`) and replace cx.
// The size must stay a power of two and 2*size must fit the device's max texture size (the atlas).
//
// Sun cascade shadow camera distance (always on, a fix). The cascade fit (0x140821400, once per cascade per frame) wraps
// a sphere round the cascade's slice of the view (built from the view's FOV, aspect and split distances), puts the
// shadow camera a fixed 20000 units (0x1416B4AE4 = 40000, times 0.5) toward the sun from the sphere's centre
// (0x140821852..0x14082191E), fits the depth range to the slice's corners and clamps the near plane at 0 (0x140821BCB).
// Width and height (2 x radius) always cover the slice; the depth range only does while the radius stays under 20000.
// At the game's 45 deg FOV the last cascade (7796..20000) has a radius of about 17300; at FOV x1.7 (70 deg) about
// 42000, so up to 22000 units of that slice lie on the sun side of the shadow camera, outside its depth range, and
// are shaded wrongly: far cliffs lose their shadow (and areas can turn black behind the near plane's straight edge),
// and which parts depends on where the camera looks. We move the shadow camera back along the light direction
// just far enough that the slice's nearest corner is 500 units in front of it (the corners are on the fit's stack);
// the depth range then follows the slice as it does at the game's FOV, and nothing changes while the slice fits
// (game FOV, cutscenes, and the near cascades at any FOV).
//
// Zone types round the camera (graphics self-test probe, no fix). Each frame the zone update (0x1409BB778) combines
// the types of the zones round the camera (0x1409BBEAC: zone vtable +8, which reads the zone environment's +0x102;
// the first zone's type, 2 as soon as one of another type is there too) and gives it to the view (+0x14, 0x1409BBE25).
// At the Tree of Death entrance the whole sun shadow goes off exactly while the camera is also inside one type-2 zone
// (2026-12-10). Forcing the view's value, the manager's value, or that zone's environment type to 1 did not stop it:
// the switch comes from the zone's membership itself, not from the type (docs/development.md).
//
// Sun cascade near plane (graphics self-test probe only; measured 2026-12-10, no fix). After placing the shadow camera
// the fit transforms the slice's corners into light space and sets the depth range to them: near = the nearest
// corner's depth - 18 units (0.00045 of the 40000-unit depth scale at 0x1416B4298), clamped at 0, stored at
// light+0xDC (0x140821C1E); far = the farthest corner (+0xE0); 0x140821244 turns both into the projection. Casters on
// the sun side of the slice's nearest corner looked like they would be clipped (a suspect for shadows vanishing at
// some view angles), so the self-test can pull the near plane back to the shadow camera for one frame and compare:
// at the reported Weeping Crag spot the picture did not change at any angle (docs/development.md), so the game keeps
// its own near plane. The probe also empties the depth range (no caster: the frame without sun shadows).

#include "fixes/shadows.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "config.h"
#include "diag/perf.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "shadowlogic.h"

namespace fixes::shadows {
namespace {
SafetyHookMid g_hook, g_sunAnglesHook, g_sunFitHook, g_fitDoneHook, g_eyeHook, g_nearHook, g_setupHook, g_zoneStartHook,
    g_zoneCombineHook, g_zoneViewHook;

// Sun probes (GetSunState). Written by the game / render thread, read by the self-test; a torn read only blurs one
// sample, so plain atomics per value are enough.
std::atomic<uint32_t> g_sunSetups{0}, g_sunFits{0};
std::atomic<float> g_sunA1{0}, g_sunA2{0};
std::atomic<float> g_sunRows[9];

void (*g_markReached)(uintptr_t sun) = nullptr;  // set below (the setup entry ring)
void OnSunAngles(SafetyHookContext& ctx) {
    const uintptr_t sun = ctx.rdi;
    g_sunA1.store(*reinterpret_cast<const float*>(sun + 0x1C), std::memory_order_relaxed);
    g_sunA2.store(*reinterpret_cast<const float*>(sun + 0x20), std::memory_order_relaxed);
    g_sunSetups.fetch_add(1, std::memory_order_relaxed);
    if (g_markReached) g_markReached(sun);
}

void OnSunCascadeFit(SafetyHookContext& ctx) {
    const auto* m = reinterpret_cast<const float*>(ctx.rcx + 0x40);
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) g_sunRows[r * 3 + c].store(m[r * 4 + c], std::memory_order_relaxed);
    g_sunFits.fetch_add(1, std::memory_order_relaxed);
}
constexpr float kEyeMargin = 500.0f;  // nearest slice corner at least this far in front of the shadow camera
std::atomic<bool> g_testGameEye{false};
std::atomic<uint32_t> g_eyeMoves{0};
std::atomic<float> g_eyeExtraMax{0};

// At the store of the shadow camera position: xmm3 / xmm2 / xmm9 = x / y / z, rdi = cascade light (+0x60: the light
// direction the camera was pulled back along), rbp+0x70 + 16 * i = the slice's 8 corners in world space (the fit
// transformed them in place). Moves the camera back only as far as the slice's nearest corner needs.
void OnCascadeEye(SafetyHookContext& ctx) {
    diag::perf::CpuScope perfScope(diag::perf::kOurRender);
    if (g_testGameEye.load(std::memory_order_relaxed)) return;
    const auto* dir = reinterpret_cast<const float*>(ctx.rdi + 0x60);
    const float eye[3] = {ctx.xmm3.f32[0], ctx.xmm2.f32[0], ctx.xmm9.f32[0]};
    float minZ = 1e30f;
    for (int i = 0; i < 8; ++i) {
        const auto* c = reinterpret_cast<const float*>(ctx.rbp + 0x70 + i * 0x10);
        minZ = std::min(minZ, (c[0] - eye[0]) * dir[0] + (c[1] - eye[1]) * dir[1] + (c[2] - eye[2]) * dir[2]);
    }
    const float extra = kEyeMargin - minZ;
    if (!(extra > 0.0f) || extra > 1e6f) return;
    ctx.xmm3.f32[0] -= dir[0] * extra;
    ctx.xmm2.f32[0] -= dir[1] * extra;
    ctx.xmm9.f32[0] -= dir[2] * extra;
    g_eyeMoves.fetch_add(1, std::memory_order_relaxed);
    if (extra > g_eyeExtraMax.load(std::memory_order_relaxed)) g_eyeExtraMax.store(extra, std::memory_order_relaxed);
}

// ---- sun shadow setup entry (self-test probe)
std::atomic<uint32_t> g_setupEntries{0}, g_offDisabled{0}, g_offIntensity{0}, g_offView{0};
std::atomic<int> g_lastEnabled{0}, g_lastShadows{0}, g_lastViewFlag{0};
std::atomic<float> g_lastIntensity{0};
// The last 16 entries (which sun light, its flags, whether it got the view's sun slot), for the self-test's per-frame log.
struct SetupEntry {
    std::atomic<uint32_t> seq{0};
    std::atomic<uintptr_t> sun{0}, view{0};
    std::atomic<int> en{0}, sh{0}, reached{0};
    std::atomic<float> in{0};
};
SetupEntry g_entries[16];
void OnSunSetup(SafetyHookContext& ctx) {
    const uintptr_t sun = ctx.rcx, view = ctx.rdx;
    const uint32_t seq = g_setupEntries.fetch_add(1, std::memory_order_relaxed) + 1;
    SetupEntry& e = g_entries[seq % 16];
    e.sun.store(sun, std::memory_order_relaxed);
    e.view.store(view, std::memory_order_relaxed);
    e.en.store(*reinterpret_cast<const uint8_t*>(sun + 0x18), std::memory_order_relaxed);
    e.sh.store(*reinterpret_cast<const uint8_t*>(sun + 0x19), std::memory_order_relaxed);
    e.in.store(*reinterpret_cast<const float*>(sun + 0x24), std::memory_order_relaxed);
    e.reached.store(0, std::memory_order_relaxed);
    e.seq.store(seq, std::memory_order_release);
    const int en = *reinterpret_cast<const uint8_t*>(sun + 0x18), sh = *reinterpret_cast<const uint8_t*>(sun + 0x19);
    const float in = *reinterpret_cast<const float*>(sun + 0x24);
    const int vf = view ? *reinterpret_cast<const int*>(view + 0x14) : 0;
    g_lastEnabled.store(en, std::memory_order_relaxed);
    g_lastShadows.store(sh, std::memory_order_relaxed);
    g_lastIntensity.store(in, std::memory_order_relaxed);
    g_lastViewFlag.store(vf, std::memory_order_relaxed);
    if (!en) g_offDisabled.fetch_add(1, std::memory_order_relaxed);
    else if (!(in > 0.01f)) g_offIntensity.fetch_add(1, std::memory_order_relaxed);
    else if (!vf) g_offView.fetch_add(1, std::memory_order_relaxed);
}

void MarkReached(uintptr_t sun) {
    const uint32_t last = g_setupEntries.load(std::memory_order_relaxed);
    for (uint32_t k = 0; k < 4 && k < last; ++k) {
        SetupEntry& e = g_entries[(last - k) % 16];
        if (e.sun.load(std::memory_order_relaxed) == sun) {
            e.reached.store(1, std::memory_order_relaxed);
            return;
        }
    }
}

// ---- zone types round the camera (graphics self-test probe; render thread: the zone update)
unsigned g_zoneMask = 0;  // zone types seen since the combine started (render thread only)
std::atomic<uint32_t> g_zoneFrames{0};
std::atomic<int> g_zoneLastCombined{-1};
std::atomic<unsigned> g_zoneLastMask{0};
void OnZoneCombineStart(SafetyHookContext&) { g_zoneMask = 0; }
void OnZoneCombine(SafetyHookContext& ctx) {
    const uintptr_t zone = ctx.r8;
    if (!zone) return;
    // The zone's type, as the combine itself asks it (vtable +8, a getter).
    auto getType = *reinterpret_cast<int (**)(uintptr_t)>(*reinterpret_cast<const uintptr_t*>(zone) + 8);
    const int t = getType(zone);
    if (t >= 0 && t < 8) g_zoneMask |= 1u << t;
    // Self-test diagnosis: the zones seen and their environment (vtable +0x40), first few of each kind.
    static std::atomic<int> logged{0};
    static uintptr_t seenZones[64] = {};
    for (auto& z : seenZones) {
        if (z == zone) return;
        if (!z) {
            z = zone;
            break;
        }
    }
    if (t != 1 && logged.fetch_add(1) < 8) {
        auto getEnv = *reinterpret_cast<uintptr_t (**)(uintptr_t)>(*reinterpret_cast<const uintptr_t*>(zone) + 0x40);
        const uintptr_t env = getEnv(zone);
        const uintptr_t mgrVt = *reinterpret_cast<const uintptr_t*>(ctx.rcx);
        const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        std::string bytes;
        if (env)
            for (int o = 0xF0; o < 0x120; ++o) bytes += std::to_string(*reinterpret_cast<const uint8_t*>(env + o)) + " ";
        logger::Info("Shadows: zone {:#x} type {} vtable {:#x} env {:#x} (vtable {:#x}) env+0xf0..0x11f: {}env+0x108 {:#x}; manager "
                     "vtable {:#x} (+0x28 -> {:#x})",
                     zone & 0xFFFFFFF, t, *reinterpret_cast<const uintptr_t*>(zone) - base + 0x140000000, env & 0xFFFFFFF,
                     env ? *reinterpret_cast<const uintptr_t*>(env) - base + 0x140000000 : 0, bytes,
                     env ? *reinterpret_cast<const uint32_t*>(env + 0x108) : 0, mgrVt - base + 0x140000000,
                     *reinterpret_cast<const uintptr_t*>(mgrVt + 0x28) - base + 0x140000000);
    }
}
void OnZoneToView(SafetyHookContext& ctx) {
    const int combined = static_cast<int>(ctx.rax & 0xFFFFFFFF);
    g_zoneFrames.fetch_add(1, std::memory_order_relaxed);
    g_zoneLastCombined.store(combined, std::memory_order_relaxed);
    g_zoneLastMask.store(g_zoneMask, std::memory_order_relaxed);
}

// ---- near plane
constexpr float kNearPullAll = 1e30f;  // back to the shadow camera
std::atomic<bool> g_testPull{false}, g_testNoCasters{false};
std::atomic<float> g_testNearPull{kNearPullAll};
std::atomic<uint32_t> g_nearPulls{0};
std::atomic<float> g_nearPullMax{0};
// The game's near plane per cascade light (the fit-done probe reads it); 8 slots, keyed by the light's address.
struct GameNear {
    std::atomic<uintptr_t> light{0};
    std::atomic<float> value{0};
};
GameNear g_gameNear[8];

void RememberGameNear(uintptr_t light, float v) {
    for (auto& g : g_gameNear) {
        uintptr_t cur = g.light.load(std::memory_order_relaxed);
        if (cur == light || (cur == 0 && g.light.compare_exchange_strong(cur, light))) {
            g.value.store(v, std::memory_order_relaxed);
            return;
        }
    }
}
float GameNearOf(uintptr_t light, float fallback) {
    for (auto& g : g_gameNear)
        if (g.light.load(std::memory_order_relaxed) == light) return g.value.load(std::memory_order_relaxed);
    return fallback;
}

// At the store of the near plane (`movss [rdi+0xDC], xmm0`, rdi = cascade light, xmm0 = the game's near plane).
void OnCascadeNear(SafetyHookContext& ctx) {
    diag::perf::CpuScope perfScope(diag::perf::kOurRender);
    const float game = ctx.xmm0.f32[0];
    RememberGameNear(ctx.rdi, game);
    if (g_testNoCasters.load(std::memory_order_relaxed)) {  // xmm9 = the far plane (stored just before)
        ctx.xmm0.f32[0] = ctx.xmm9.f32[0];
        return;
    }
    if (!g_testPull.load(std::memory_order_relaxed)) return;
    const float n = shadowlogic::PulledNear(game, g_testNearPull.load(std::memory_order_relaxed));
    if (n == game) return;
    ctx.xmm0.f32[0] = n;
    g_nearPulls.fetch_add(1, std::memory_order_relaxed);
    if (game - n > g_nearPullMax.load(std::memory_order_relaxed)) g_nearPullMax.store(game - n, std::memory_order_relaxed);
}

// Fit results per cascade, copied after each fit; published as a whole set once the last cascade is done.
std::mutex g_fitMutex;
FitSnapshot g_fitWork{}, g_fitDone{};

void OnSunCascadeFitDone(SafetyHookContext& ctx) {
    diag::perf::CpuScope perfScope(diag::perf::kOurRender);
    const uintptr_t light = *reinterpret_cast<const uintptr_t*>(ctx.rsi);
    const uintptr_t view = ctx.r14;
    const int index = static_cast<int>(ctx.r15 & 0xFFFFFFFF);
    const int count = *reinterpret_cast<const int*>(ctx.rbx + 0x2A0);
    if (!light || !view || index < 0 || index >= 4) return;
    auto f = [](uintptr_t a, int off) { return *reinterpret_cast<const float*>(a + off); };
    CascadeFit& c = g_fitWork.c[index];
    c.splitNear = f(light, 0x2D0);
    c.splitFar = f(light, 0x2D4);
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 3; ++k) c.rows[r][k] = f(light, 0x40 + r * 0x10 + k * 4);
    for (int k = 0; k < 3; ++k) c.eye[k] = f(light, 0x70 + k * 4);
    c.nearZ = f(light, 0xDC);
    c.gameNearZ = GameNearOf(light, c.nearZ);
    c.farZ = f(light, 0xE0);
    c.width = f(light, 0xF0);
    c.height = f(light, 0xF8);
    if (index + 1 < std::min(count, 4)) return;
    for (int r = 0; r < 4; ++r)
        for (int k = 0; k < 3; ++k) g_fitWork.cam[r][k] = f(view, 0x30 + r * 0x10 + k * 4);
    const float p00 = f(view, 0xB0), p11 = f(view, 0xC4);
    g_fitWork.tanX = p00 != 0 ? 1.0f / p00 : 0;
    g_fitWork.tanY = p11 != 0 ? 1.0f / p11 : 0;
    g_fitWork.count = std::min(count, 4);
    std::lock_guard lock(g_fitMutex);
    g_fitWork.serial = g_fitDone.serial + 1;
    g_fitDone = g_fitWork;
}

int g_size = 0;  // 0 = keep the game's size
std::once_flag g_once;
std::atomic<int> g_computed{0}, g_gameSize{0}, g_usedSize{0}, g_maxTex{0};  // for GetTestState

uint16_t Read16(uintptr_t a) { return *reinterpret_cast<const uint16_t*>(a); }
uintptr_t ReadPtr(uintptr_t a) { return *reinterpret_cast<const uintptr_t*>(a); }

void OnSizeComputed(SafetyHookContext& ctx) {
    const uintptr_t renderer = ctx.rdi;
    const int gameSize = static_cast<uint16_t>(ctx.rcx);
    const int quality = static_cast<int>(ctx.r15 & 0xFFFFFFFF);
    const int vramCap = Read16(renderer + 0xD38);

    // The device caps (D3DCAPS9 at Graphics+0x20), read the way the game reads them; if the device isn't there,
    // assume 8192 (any D3D10-class GPU) so the atlas stays at most 8192.
    int maxTex = 8192;
    if (uintptr_t gfx = ReadPtr(renderer + 0x10); gfx && ReadPtr(gfx + 8))
        maxTex = std::min<int>(Read16(gfx + 0x78), Read16(gfx + 0x7C));

    int size = gameSize;
    if (g_size > 0) {
        size = g_size;
        while (size > 256 && size * 2 > maxTex) size /= 2;  // the sun atlas is 2x the size
        ctx.rcx = (ctx.rcx & ~uintptr_t{0xFFFF}) | static_cast<uint16_t>(size);
        *reinterpret_cast<uint16_t*>(ctx.rsp + 0x30) = static_cast<uint16_t>(size);  // the game's copy of cx
    }
    g_gameSize = gameSize;
    g_usedSize = size;
    g_maxTex = maxTex;
    g_computed.fetch_add(1);
    logger::Info("Shadows: game picked {} (quality {}, VRAM cap {}, max texture {}), using {}: sun cascades {} "
                 "(atlas {}), point lights {}{}",
                 gameSize, quality, vramCap, maxTex, size, size, size * 2, size / 2,
                 g_size > 0 && size != g_size ? " (limited by the GPU's max texture size)" : "");
}

int ReadSetting() {
    std::wstring v = config::GetString(L"Shadows", L"Resolution");
    if (v.empty() || _wcsicmp(v.c_str(), L"Game") == 0) return 0;
    if (_wcsicmp(v.c_str(), L"4096") == 0) return 4096;
    if (_wcsicmp(v.c_str(), L"2048") == 0) return 2048;
    if (_wcsicmp(v.c_str(), L"8192") == 0) return 8192;
    logger::Write("Shadows: [Shadows] Resolution is not valid (Game, 2048, 4096 or 8192), using Game");
    return 0;
}

void DoInstall() {
    // The cascade fix first: it doesn't depend on the resolution hook.
    if (uintptr_t a = memory::Resolve(patches::kSunCascadeEye)) g_eyeHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnCascadeEye);
    logger::Write(g_eyeHook ? "Shadows: sun cascade shadow camera kept behind the whole view slice (wide FOV)"
                            : "Shadows: sun cascade fix NOT applied (wide FOV can lose far shadows)");
    {
        uintptr_t a1 = memory::Resolve(patches::kZoneCombineStart), a2 = memory::Resolve(patches::kZoneCombine),
                  a3 = memory::Resolve(patches::kZoneToView);
        if (a1 && a2 && a3) {
            g_zoneStartHook = safetyhook::create_mid(reinterpret_cast<void*>(a1), OnZoneCombineStart);
            g_zoneCombineHook = safetyhook::create_mid(reinterpret_cast<void*>(a2), OnZoneCombine);
            g_zoneViewHook = safetyhook::create_mid(reinterpret_cast<void*>(a3), OnZoneToView);
        }
        logger::Write(g_zoneStartHook && g_zoneCombineHook && g_zoneViewHook
                          ? "Shadows: zone type probe hooked (graphics self-test)"
                          : "Shadows: zone type probe NOT hooked (graphics self-test only)");
    }
    if (uintptr_t a = memory::Resolve(patches::kSunCascadeNear)) g_nearHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnCascadeNear);
    logger::Write(g_nearHook ? "Shadows: sun cascade near plane probe hooked (graphics self-test)"
                             : "Shadows: sun cascade near plane probe NOT hooked (graphics self-test only)");
    g_size = ReadSetting();
    uintptr_t at = memory::Resolve(patches::kShadowSize);
    if (!at) {
        logger::Write("Shadows: NOT applied (shadow map setup not found), game resolution unchanged");
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnSizeComputed);
    if (!g_hook) {
        logger::Info("Shadows: failed to hook {:#x}, game resolution unchanged", at);
        return;
    }
    logger::Info("Shadows: hooked at {:#x}, resolution {}", at, g_size ? std::to_string(g_size) : std::string("game"));
    // Read-only probes for the graphics self-test (sun direction during a camera orbit).
    if (uintptr_t a = memory::Resolve(patches::kSunAngles)) g_sunAnglesHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnSunAngles);
    if (uintptr_t a = memory::Resolve(patches::kSunCascadeFit)) g_sunFitHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnSunCascadeFit);
    g_markReached = &MarkReached;
    if (uintptr_t a = memory::Resolve(patches::kSunSetup)) g_setupHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnSunSetup);
    if (uintptr_t a = memory::Resolve(patches::kSunCascadeFitDone)) g_fitDoneHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnSunCascadeFitDone);
}
}  // namespace

void Install() { std::call_once(g_once, DoInstall); }

SunState GetSunState() {
    SunState s{};
    s.hooked = g_sunAnglesHook && g_sunFitHook;
    s.setups = g_sunSetups.load(std::memory_order_relaxed);
    s.fits = g_sunFits.load(std::memory_order_relaxed);
    s.angle1 = g_sunA1.load(std::memory_order_relaxed);
    s.angle2 = g_sunA2.load(std::memory_order_relaxed);
    for (int i = 0; i < 9; ++i) s.rows[i / 3][i % 3] = g_sunRows[i].load(std::memory_order_relaxed);
    return s;
}

void SetTestGameEye(bool on) { g_testGameEye.store(on); }
bool CascadeEyeHooked() { return static_cast<bool>(g_eyeHook); }
EyeStats GetEyeStats() { return {g_eyeMoves.load(), g_eyeExtraMax.load()}; }

bool CascadeNearHooked() { return static_cast<bool>(g_nearHook); }
void SetTestNearPull(float units) { g_testNearPull.store(units > 0 ? units : kNearPullAll); }
void SetTestPullNear(bool on) { g_testPull.store(on); }
void SetTestNoCasters(bool on) { g_testNoCasters.store(on); }
SetupStats GetSetupStats() {
    return {g_setupEntries.load(), g_offDisabled.load(), g_offIntensity.load(), g_offView.load(), g_sunSetups.load(),
            g_sunFits.load(),     g_lastEnabled.load(), g_lastShadows.load(),  g_lastViewFlag.load(), g_lastIntensity.load()};
}
std::string SetupEntriesSince(uint32_t afterSeq) {
    std::string out;
    const uint32_t last = g_setupEntries.load(std::memory_order_acquire);
    for (uint32_t q = std::max(afterSeq + 1, last > 15 ? last - 15 : 1u); q <= last; ++q) {
        SetupEntry& e = g_entries[q % 16];
        if (e.seq.load(std::memory_order_acquire) != q) continue;
        char b[160];
        std::snprintf(b, sizeof b, "%s[sun %llx view %llx en %d sh %d in %.2f %s]", out.empty() ? "" : " ",
                      static_cast<unsigned long long>(e.sun.load() & 0xFFFFFF), static_cast<unsigned long long>(e.view.load() & 0xFFFFFF),
                      e.en.load(), e.sh.load(), e.in.load(), e.reached.load() ? "SLOT" : "no slot");
        out += b;
    }
    return out;
}
uintptr_t LastSetupView() {
    const uint32_t last = g_setupEntries.load(std::memory_order_acquire);
    return last ? g_entries[last % 16].view.load(std::memory_order_relaxed) : 0;
}
ZoneStats GetZoneStats() {
    return {g_zoneStartHook && g_zoneCombineHook && g_zoneViewHook, g_zoneFrames.load(), g_zoneLastCombined.load(), g_zoneLastMask.load()};
}
uintptr_t LastSetupSun() {
    const uint32_t last = g_setupEntries.load(std::memory_order_acquire);
    return last ? g_entries[last % 16].sun.load(std::memory_order_relaxed) : 0;
}
NearStats GetNearStats() { return {g_nearPulls.load(), g_nearPullMax.load()}; }

bool GetFitSnapshot(FitSnapshot& out) {
    std::lock_guard lock(g_fitMutex);
    out = g_fitDone;
    return g_fitDone.serial != 0;
}

TestState GetTestState() {
    return {static_cast<bool>(g_hook), g_size, g_computed.load(), g_gameSize.load(), g_usedSize.load(), g_maxTex.load()};
}
}  // namespace fixes::shadows
