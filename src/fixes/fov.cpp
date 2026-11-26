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

namespace fixes::fov {
namespace {
constexpr const wchar_t* kSection = L"FOV";
constexpr float kDegToRad = 3.14159265358979f / 180.0f;

SafetyHookInline g_hook;
float g_scale = 1.0f;
bool g_skipCutscenes = true;
void** g_attachObjClass = nullptr;  // address of the global holding the class meta pointer
void** g_animClass = nullptr;

std::atomic<bool> g_loggedFirst{false};
bool g_inCinematic = false;

using GetClassFn = void*(__fastcall*)(void*);
using IsAFn = bool(__fastcall*)(void*, void*);

// Resolves `mov rdx, [rip+disp32]` at `insn` to the referenced global.
void** RipGlobal(uintptr_t insn) {
    int32_t disp = *reinterpret_cast<const int32_t*>(insn + 3);
    return reinterpret_cast<void**>(insn + 7 + disp);
}

bool IsCinematic(uintptr_t world) {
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

float __fastcall GetFovDetour(void* world) {
    float f = g_hook.call<float>(world);
    if (g_scale == 1.0f) return f;  // game default
    // Log the first value once a camera exists (without one the engine returns a 20 deg fallback).
    if (!g_loggedFirst.load() && *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(world) + 0x1D8) &&
        !g_loggedFirst.exchange(true))
        logger::Info("FOV: game camera FOV {:.1f} deg, scaling x{:.2f}", f, g_scale);

    if (g_skipCutscenes) {
        bool cine = IsCinematic(reinterpret_cast<uintptr_t>(world));
        if (cine != g_inCinematic) {
            g_inCinematic = cine;
            logger::Write(cine ? "FOV: cinematic camera, FOV left unchanged" : "FOV: gameplay camera, scaling again");
        }
        if (cine) return f;
    }
    float t = std::tan(f * 0.5f * kDegToRad) * g_scale;
    return std::clamp(2.0f * std::atan(t) / kDegToRad, 1.0f, 150.0f);
}
void LoadSettings() {
    g_scale = std::clamp(config::GetFloat(kSection, L"Scale", 1.0f), 0.5f, 2.5f);
    g_skipCutscenes = config::GetBool(kSection, L"SkipCutscenes", true);
}
}  // namespace

void Reload() { LoadSettings(); }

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
    if (g_skipCutscenes && (!g_attachObjClass || !g_animClass))
        logger::Write("FOV: cinematic camera classes not found, cutscenes will be scaled too");

    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&GetFovDetour));
    if (!g_hook) {
        logger::Info("FOV: failed to hook {:#x}", at);
        return;
    }
    logger::Info("FOV: hooked at {:#x}, scale x{:.2f}{}", at, g_scale, std::string(g_skipCutscenes ? ", cutscenes unchanged" : ""));
}
}  // namespace fixes::fov
