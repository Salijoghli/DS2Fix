// World map zoom.
//
// The game's map object (shared by minimap and full map) computes its view each frame in a function at
// 0x140918B38 (v1.0 Steam exe). It fetches the active MapParams (MinimapParams or FullmapParams from the
// level's MapInfo) and does:
//
//     xmm6 = params->ZoomMultiplier (+0x18) * params->Zoom (+0x14)
//     xmm7 = params->ViewWidth (+0x50)                 <-- we hook here
//     xmm9 = ViewWidth * xmm6                           // world-space width the map shows
//
// Byte +0x10 of the map object is 0 when it renders the full map. We scale xmm6 only in that case, so a
// larger factor shows more of the world (zoomed out) and the minimap is untouched.

#include "fixes/worldmap.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::worldmap {
namespace {
constexpr const wchar_t* kSection = L"WorldMap";
constexpr float kMinScale = 0.25f;
constexpr float kMaxScale = 6.0f;

SafetyHookMid g_hook;
std::atomic<float> g_scale{1.0f};
std::atomic<ULONGLONG> g_lastFullmapTick{0};
int g_keyOut = VK_NEXT, g_keyIn = VK_PRIOR, g_keyReset = VK_HOME;
float g_default = 1.0f;
bool g_remember = true;

void OnMapView(safetyhook::Context& ctx) {
    auto mapObject = reinterpret_cast<const uint8_t*>(ctx.rdi);
    if (mapObject[0x10] != 0) return;  // minimap
    g_lastFullmapTick.store(GetTickCount64(), std::memory_order_relaxed);
    ctx.xmm6.f32[0] *= g_scale.load(std::memory_order_relaxed);
}

bool MapIsOpen() { return GetTickCount64() - g_lastFullmapTick.load(std::memory_order_relaxed) < 250; }

bool GameHasFocus() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}

void InputThread() {
    ULONGLONG lastChange = 0;
    bool dirty = false;
    for (;;) {
        Sleep(16);
        if (MapIsOpen() && GameHasFocus()) {
            float s = g_scale.load();
            float before = s;
            if (GetAsyncKeyState(g_keyOut) & 0x8000) s *= 1.025f;
            if (GetAsyncKeyState(g_keyIn) & 0x8000) s /= 1.025f;
            if (GetAsyncKeyState(g_keyReset) & 0x8000) s = g_default;
            s = std::clamp(s, kMinScale, kMaxScale);
            if (s != before) {
                g_scale.store(s);
                lastChange = GetTickCount64();
                dirty = true;
            }
        }
        if (dirty && g_remember && GetTickCount64() - lastChange > 1000) {
            config::SetFloat(kSection, L"Scale", g_scale.load());
            logger::Info("World map scale saved: {:.3f}", g_scale.load());
            dirty = false;
        }
    }
}
void LoadSettings() {
    g_default = config::GetFloat(kSection, L"DefaultScale", 1.0f);
    g_remember = config::GetBool(kSection, L"RememberScale", true);
    g_scale = std::clamp(config::GetFloat(kSection, L"Scale", g_default), kMinScale, kMaxScale);
    g_keyOut = config::GetKey(kSection, L"ZoomOutKey", VK_NEXT);
    g_keyIn = config::GetKey(kSection, L"ZoomInKey", VK_PRIOR);
    g_keyReset = config::GetKey(kSection, L"ResetKey", VK_HOME);
}
}  // namespace

void Reload() { LoadSettings(); }

void Install() {
    if (!config::GetBool(kSection, L"Enabled", true)) {
        logger::Info("WorldMap: disabled in ini");
        return;
    }
    LoadSettings();

    // movss xmm6,[rax+18] ; mulss xmm6,[rax+14] ; <hook> movss xmm7,[rax+50] ; movaps xmm9,xmm7
    uintptr_t addr = memory::Resolve(patches::kWorldMapZoom);
    if (!addr) {
        logger::Info("WorldMap: fix NOT applied");
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(addr), OnMapView);
    if (!g_hook) {
        logger::Info("WorldMap: failed to create hook at {:#x}", addr);
        return;
    }
    logger::Info("WorldMap: hooked at {:#x}, scale {:.3f}", addr, g_scale.load());
    std::thread(InputThread).detach();
}
}  // namespace fixes::worldmap
