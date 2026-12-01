// Field of view.
//
// World::GetFOV(World*) (0x14011CB58) returns the active camera's vertical FOV in degrees; the render
// projection (World::GetProjection -> PerspectiveFovRH), the culling frustum and picking all read it, so
// changing it here keeps them consistent. The engine is Hor+ (vertical FOV, aspect handled), default 45 deg.
//
// We scale through the tangent, f' = 2*atan(tan(f/2) * k), instead of adding degrees: that keeps the zooms the
// designers built into camera states (combat, focus, zoom triggers) proportionally intact.
//
// Cinematic camera states are left alone, using the same IsA checks the engine does in World::GetNear:
// AttachObjectCameraState (scripted cinematics) and AnimCameraState (animated cutscene cameras).
//
// Near plane: World::GetNear (0x14011FEA8) is hooked too, as a pass-through unless photo mode sets a limit
// (SetNearLimit): then the near plane is at most that, so a free camera close to Death doesn't cut into him.

#include "fixes/fov.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "projmath.h"

namespace fixes::fov {
namespace {
constexpr const wchar_t* kSection = L"FOV";

SafetyHookInline g_hook, g_nearHook;
std::atomic<float> g_nearLimit{0.0f};  // 0: the game's near plane
std::atomic<float> g_lastNear{0.0f};
constexpr float kMinScale = 0.5f, kMaxScale = 2.5f;
std::atomic<float> g_scale{1.0f};  // written by the menus and the camera editor, read by the hook
void** g_attachObjClass = nullptr;  // address of the global holding the class meta pointer
void** g_animClass = nullptr;

std::atomic<bool> g_loggedFirst{false};
bool g_inCinematic = false;

// The last value handed to the game while a camera exists: what this frame's projection, culling and picking use.
std::atomic<float> g_lastCamera{0}, g_lastRendered{0};
std::atomic<bool> g_lastCinematic{false};
std::atomic<uint32_t> g_calls{0};

using GetClassFn = void*(__fastcall*)(void*);
using IsAFn = bool(__fastcall*)(void*, void*);

// Resolves `mov rdx, [rip+disp32]` at `insn` to the referenced global.
void** RipGlobal(uintptr_t insn) {
    int32_t disp = *reinterpret_cast<const int32_t*>(insn + 3);
    return reinterpret_cast<void**>(insn + 7 + disp);
}

bool IsCinematicImpl(uintptr_t world) {
    auto cam = *reinterpret_cast<uint8_t**>(world + 0x1D8);
    if (!cam) return false;
    void* state = *reinterpret_cast<void**>(cam + 0x180);
    if (!state) return false;
    auto getClass = reinterpret_cast<GetClassFn>((*reinterpret_cast<void***>(state))[1]);
    void* cls = getClass(state);
    if (!cls) return false;
    auto isA = reinterpret_cast<IsAFn>((*reinterpret_cast<void***>(cls))[4]);
    if (g_attachObjClass && *g_attachObjClass && isA(cls, *g_attachObjClass)) return true;
    if (g_animClass && *g_animClass && isA(cls, *g_animClass)) return true;
    return false;
}

float ScaledFov(void* world, float f, float scale) {
    if (scale == 1.0f) return f;  // game default
    // Log the first value once a camera exists (without one the engine returns a 20 deg fallback).
    if (!g_loggedFirst.load() && !g_loggedFirst.exchange(true))
        logger::Info("FOV: game camera FOV {:.1f} deg, scaling x{:.2f}", f, scale);

    // Cutscenes always keep their original framing.
    bool cine = IsCinematicImpl(reinterpret_cast<uintptr_t>(world));
    if (cine != g_inCinematic) {
        g_inCinematic = cine;
        logger::Write(cine ? "FOV: cinematic camera, FOV left unchanged" : "FOV: gameplay camera, scaling again");
    }
    g_lastCinematic.store(cine, std::memory_order_relaxed);
    if (cine) return f;
    return std::clamp(projmath::ScaleFov(f, scale), 1.0f, 150.0f);
}

float __fastcall GetFovDetour(void* world) {
    float f = g_hook.call<float>(world);
    const float scale = g_scale.load(std::memory_order_relaxed);
    const bool camera = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(world) + 0x1D8) != nullptr;
    if (!camera) return scale == 1.0f ? f : std::clamp(projmath::ScaleFov(f, scale), 1.0f, 150.0f);  // the 20 deg fallback
    if (scale == 1.0f) g_lastCinematic.store(false, std::memory_order_relaxed);  // not looked up when nothing is scaled
    float out = ScaledFov(world, f, scale);
    g_lastCamera.store(f, std::memory_order_relaxed);
    g_lastRendered.store(out, std::memory_order_relaxed);
    g_calls.fetch_add(1, std::memory_order_relaxed);
    return out;
}
float __fastcall GetNearDetour(void* world) {
    float n = g_nearHook.call<float>(world);
    float limit = g_nearLimit.load(std::memory_order_relaxed);
    if (limit > 0.0f && n > limit) n = limit;
    g_lastNear.store(n, std::memory_order_relaxed);
    return n;
}

void LoadSettings() {
    g_scale.store(std::clamp(config::GetFloat(kSection, L"Scale", 1.0f), kMinScale, kMaxScale));
}
}  // namespace

void Reload() { LoadSettings(); }

float Scale() { return g_scale.load(std::memory_order_relaxed); }

void SetScaleLive(float scale) { g_scale.store(std::clamp(scale, kMinScale, kMaxScale), std::memory_order_relaxed); }

bool IsCinematicCamera(uintptr_t world) { return world && IsCinematicImpl(world); }

void SetNearLimit(float limit) { g_nearLimit.store(limit > 0.0f ? limit : 0.0f, std::memory_order_relaxed); }

float RenderedNear() { return g_lastNear.load(std::memory_order_relaxed); }

bool NearHooked() { return static_cast<bool>(g_nearHook); }

float RenderedFov() { return g_lastRendered.load(std::memory_order_relaxed); }

State GetState() {
    return {static_cast<bool>(g_hook), g_scale.load(std::memory_order_relaxed),g_lastCamera.load(std::memory_order_relaxed), g_lastRendered.load(std::memory_order_relaxed),
            g_lastCinematic.load(std::memory_order_relaxed), g_calls.load(std::memory_order_relaxed)};
}

void Install() {
    // Always hooked (pass-through at Scale = 1.0) so the menu can change the FOV live.
    LoadSettings();
    uintptr_t at = memory::Resolve(patches::kWorldGetFov);
    if (!at) {
        logger::Write("FOV: NOT applied");
        return;
    }
    if (uintptr_t r = memory::Resolve(patches::kAttachObjectCamClassRef)) g_attachObjClass = RipGlobal(r);
    if (uintptr_t r = memory::Resolve(patches::kAnimCamClassRef)) g_animClass = RipGlobal(r);
    if (!g_attachObjClass || !g_animClass)
        logger::Write("FOV: cinematic camera classes not found, cutscenes will be scaled too");

    if (uintptr_t n = memory::Resolve(patches::kWorldGetNear)) {  // after the class refs above (they are inside it)
        g_nearHook = safetyhook::create_inline(reinterpret_cast<void*>(n), reinterpret_cast<void*>(&GetNearDetour));
        if (!g_nearHook) logger::Info("FOV: failed to hook the near plane at {:#x}", n);
    } else {
        logger::Write("FOV: near plane getter not found, photo mode close-ups keep the game's near plane");
    }

    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&GetFovDetour));
    if (!g_hook) {
        logger::Info("FOV: failed to hook {:#x}", at);
        return;
    }
    logger::Info("FOV: hooked at {:#x}, scale x{:.2f}, cutscenes unchanged", at, g_scale.load());
}
}  // namespace fixes::fov
