// Shadow map resolution.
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

#include "fixes/shadows.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::shadows {
namespace {
SafetyHookMid g_hook, g_sunAnglesHook, g_sunFitHook, g_fitDoneHook;

// Sun probes (GetSunState). Written by the game / render thread, read by the self-test; a torn read only blurs one
// sample, so plain atomics per value are enough.
std::atomic<uint32_t> g_sunSetups{0}, g_sunFits{0};
std::atomic<float> g_sunA1{0}, g_sunA2{0};
std::atomic<float> g_sunRows[9];

void OnSunAngles(SafetyHookContext& ctx) {
    const uintptr_t sun = ctx.rdi;
    g_sunA1.store(*reinterpret_cast<const float*>(sun + 0x1C), std::memory_order_relaxed);
    g_sunA2.store(*reinterpret_cast<const float*>(sun + 0x20), std::memory_order_relaxed);
    g_sunSetups.fetch_add(1, std::memory_order_relaxed);
}

void OnSunCascadeFit(SafetyHookContext& ctx) {
    const auto* m = reinterpret_cast<const float*>(ctx.rcx + 0x40);
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) g_sunRows[r * 3 + c].store(m[r * 4 + c], std::memory_order_relaxed);
    g_sunFits.fetch_add(1, std::memory_order_relaxed);
}
// Fit results per cascade, copied after each fit; published as a whole set once the last cascade is done.
std::mutex g_fitMutex;
FitSnapshot g_fitWork{}, g_fitDone{};

void OnSunCascadeFitDone(SafetyHookContext& ctx) {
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
    if (v.empty() || _wcsicmp(v.c_str(), L"4096") == 0) return 4096;
    if (_wcsicmp(v.c_str(), L"Game") == 0) return 0;
    if (_wcsicmp(v.c_str(), L"2048") == 0) return 2048;
    if (_wcsicmp(v.c_str(), L"8192") == 0) return 8192;
    logger::Write("Shadows: [Shadows] Resolution is not valid (Game, 2048, 4096 or 8192), using 4096");
    return 4096;
}

void DoInstall() {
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

bool GetFitSnapshot(FitSnapshot& out) {
    std::lock_guard lock(g_fitMutex);
    out = g_fitDone;
    return g_fitDone.serial != 0;
}

TestState GetTestState() {
    return {static_cast<bool>(g_hook), g_size, g_computed.load(), g_gameSize.load(), g_usedSize.load(), g_maxTex.load()};
}
}  // namespace fixes::shadows
