// World map: zoom with the mouse wheel, pan with the movement keys.
//
// The game's map object (shared by minimap and full map) computes its view each frame in a function at
// 0x140918B38 (v1.0 Steam exe). It fetches the active MapParams (MinimapParams or FullmapParams from the
// level's MapInfo) and does:
//
//     xmm6 = params->ZoomMultiplier (+0x18) * params->Zoom (+0x14)
//     xmm7 = params->ViewWidth (+0x50)                 <-- zoom hook: scale xmm6
//     xmm9 = ViewWidth * xmm6                           // world-space width the map shows
//     ...
//     center = this->vtbl[0x110]()                      <-- pan hook: offset the returned center (x, y)
//
// Byte +0x10 of the map object is 0 when it renders the full map; both hooks act only then, so the minimap is
// untouched. The pan resets each time the map is opened (it starts centered as usual); the zoom is kept for the
// session.

#include "fixes/worldmap.h"

#include <windows.h>
#include <algorithm>
#include <atomic>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::worldmap {
namespace {
constexpr float kMinScale = 0.25f;
constexpr float kMaxScale = 6.0f;
constexpr float kWheelStep = 1.15f;  // zoom factor per wheel notch
constexpr float kPanSpeed = 0.2f;    // visible map widths per second
constexpr float kPanLimit = 3.0f;    // max pan, in default map widths

SafetyHookMid g_zoomHook, g_panHook;
std::atomic<float> g_scale{1.0f};
std::atomic<float> g_panX{0}, g_panY{0};
std::atomic<float> g_baseWidth{0};  // world width the full map shows at scale 1
std::atomic<ULONGLONG> g_lastFullmapTick{0};

bool FullMap(const safetyhook::Context& ctx) { return reinterpret_cast<const uint8_t*>(ctx.rdi)[0x10] == 0; }

void OnMapZoom(safetyhook::Context& ctx) {
    if (!FullMap(ctx)) return;
    g_lastFullmapTick.store(GetTickCount64(), std::memory_order_relaxed);
    auto params = reinterpret_cast<const float*>(ctx.rax);
    g_baseWidth.store(params[0x50 / 4] * ctx.xmm6.f32[0], std::memory_order_relaxed);
    ctx.xmm6.f32[0] *= g_scale.load(std::memory_order_relaxed);
}

void OnMapCenter(safetyhook::Context& ctx) {
    if (!FullMap(ctx)) return;
    auto center = reinterpret_cast<float*>(ctx.rax);
    center[0] += g_panX.load(std::memory_order_relaxed);
    center[1] += g_panY.load(std::memory_order_relaxed);
}

bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

bool PanKey(USHORT vk) {
    return vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D' || vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT ||
           vk == VK_RIGHT;
}

// Window thread: while the map is open, the pan keys only pan (the map screen would otherwise use them to move
// between its panels). Only presses are hidden: releases always reach the game, so nothing can stay held.
void OnKey(RAWKEYBOARD& k) {
    if ((k.Flags & RI_KEY_BREAK) || !PanKey(k.VKey) || !IsOpen()) return;
    k.VKey = 0xFF;
    k.MakeCode = 0;
}

// Game thread, every frame.
void OnTick() {
    static ULONGLONG last = 0;
    static long lastWheel = 0;
    static bool wasOpen = false;
    ULONGLONG now = GetTickCount64();
    float dt = last ? std::min((now - last) / 1000.0f, 0.1f) : 0;
    last = now;
    long wheel = input::WheelTotal();
    long dw = wheel - lastWheel;
    bool open = IsOpen() && !input::Blocked();
    if (!open) {
        lastWheel = wheel;
        if (wasOpen) {
            logger::Info("WorldMap: closed (zoom {:.2f}, pan {:.0f}, {:.0f}, map width {:.0f})", g_scale.load(), g_panX.load(),
                         g_panY.load(), g_baseWidth.load());
            g_panX = g_panY = 0;  // next opening starts centered
        }
        wasOpen = false;
        return;
    }
    if (!wasOpen) logger::Write("WorldMap: opened");
    wasOpen = true;
    if (dw <= -120 || dw >= 120) {  // scroll up = zoom in
        lastWheel = wheel - dw % 120;
        float s = g_scale;
        for (long k = dw / 120; k != 0; k += k > 0 ? -1 : 1) s = k > 0 ? s / kWheelStep : s * kWheelStep;
        g_scale = std::clamp(s, kMinScale, kMaxScale);
    }
    float x = 0, y = 0;
    if (Down('W') || Down(VK_UP)) y += 1;
    if (Down('S') || Down(VK_DOWN)) y -= 1;
    if (Down('D') || Down(VK_RIGHT)) x += 1;
    if (Down('A') || Down(VK_LEFT)) x -= 1;
    float base = g_baseWidth;
    if ((x != 0 || y != 0) && base > 0) {
        float step = base * g_scale * kPanSpeed * dt, limit = base * kPanLimit;
        g_panX = std::clamp(g_panX + x * step, -limit, limit);
        g_panY = std::clamp(g_panY + y * step, -limit, limit);
    }
}
}  // namespace

bool IsOpen() { return GetTickCount64() - g_lastFullmapTick.load(std::memory_order_relaxed) < 250; }

void Install() {
    uintptr_t zoom = memory::Resolve(patches::kWorldMapZoom), center = memory::Resolve(patches::kWorldMapCenter);
    if (!zoom || !center) {
        logger::Write("WorldMap: NOT applied");
        return;
    }
    g_zoomHook = safetyhook::create_mid(reinterpret_cast<void*>(zoom), OnMapZoom);
    g_panHook = safetyhook::create_mid(reinterpret_cast<void*>(center), OnMapCenter);
    if (!g_zoomHook || !g_panHook) {
        logger::Write("WorldMap: failed to create hooks");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    input::AddKeyFilter(OnKey);
    logger::Write("WorldMap: installed (mouse wheel zoom, movement keys pan)");
}
}  // namespace fixes::worldmap
