// Draw distance multiplier.
//
// The game has no draw distance option. In the engine, world meshes (MeshVisual / StaticMeshVisual, both built on
// the reflected `Visual` class) and characters (SkinMeshVisual) decide pop-in in three places, all scaled here by
// one multiplier `[Graphics] DrawDistance`:
//
// 1. Fade distances. Visual has FadeStartDistance (+0x18), FadeEndDistance (+0x1C), NearFadeStartDistance (+0x20)
//    and NearFadeEndDistance (+0x24). Each frame the fade update (0x14093ED10 for mesh visuals, plus the
//    SkinMeshVisual draw 0x140905008 and another visual draw 0x14092EE5C) multiplies all four by the engine cvar
//    `Renderer/FadeDistanceModifier` (a float, default 1.0, read through the static pointer 0x141C3C870). Past
//    FadeEnd the object is invisible, so FadeEnd is the per-object draw distance. Near fade hides an object when
//    the camera is closer than NearFadeStart; level designers pair it with a far fade to cross-fade a detailed
//    mesh into a cheaper one, so scaling near and far together (what the cvar does) moves those LOD swaps out
//    without overlapping the two versions. DS2Fix points the cvar pointer at its own float = original * multiplier.
//
// 2. Cull distance. Visual::CullDistance (+0x90; the StaticObject property at +0xF0 is pushed to its visuals
//    through Visual vtbl[0x138]). In the per-frame visibility update (0x14093D958, interface vtbl at Visual+0xA0,
//    slot 0x48) the camera distance stored at Visual+0x15C is compared against it:
//        movss xmm0, [rbx+0xBC]     ; distance      (rbx = Visual+0xA0)
//        comiss xmm0, [rbx-0x10]    ; > CullDistance -> culled flag (bit 22 of +0x38)
//    A mid hook on the comiss divides the distance by the multiplier (= culling at CullDistance * multiplier).
//
// 3. Character LOD. SkinMeshVisual picks its mesh LOD in 0x1408DCDF4: lod = number of Object3D LODDistances
//    entries <= camera distance (then clamped by LODMax / the LOD count). A mid hook on the sqrt call that
//    produces that distance divides the squared distance by multiplier^2.
//
// 4. Character near fade (photo mode only). The SkinMeshVisual draw (0x140905008) fades a character out as the camera
//    comes within its NearFadeStart..NearFadeEnd (Visual+0x20 / +0x24, x the cvar): below 1 it is drawn translucent
//    (dark and flat in the deferred lighting), then not at all. While photo mode asks for it, a mid hook on
//    `comiss xmm0, xmm11` (xmm0 = NearFadeStart) reads it as 0, which takes the game's own far-fade-only path.
//
// Everything is read each frame, so changes apply live. At 1.0 the hooks pass values through unchanged.

#include "fixes/drawdistance.h"

#include <windows.h>
#include <algorithm>
#include <atomic>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::drawdistance {
namespace {
constexpr const wchar_t* kSection = L"Graphics";
constexpr float kMin = 0.5f, kMax = 3.0f;

SafetyHookMid g_cullHook, g_lodHook, g_nearFadeHook;
std::atomic<bool> g_nearFadeOff{false};
std::atomic<uint32_t> g_nearFadeSkipped{0};
std::atomic<float> g_nearFadeMax{0.0f};
std::atomic<float> g_scale{1.0f};
std::atomic<uint32_t> g_cullHits{0}, g_lodHits{0};  // for GetTestState

float** g_fadeSlot = nullptr;   // the engine's static `float* FadeDistanceModifier` pointer
float* g_fadeOrig = nullptr;    // what it pointed to (the cvar storage)
float g_fadeBase = 1.0f;        // the cvar value when DS2Fix took over
float g_fade = 1.0f;            // our replacement value (base * scale), what the slot points to now

bool InModule(uintptr_t p) {
    uintptr_t base = memory::ModuleBase();
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    return p >= base && p < base + nt->OptionalHeader.SizeOfImage;
}

void OnCullCompare(safetyhook::Context& ctx) {
    g_cullHits.fetch_add(1, std::memory_order_relaxed);
    float s = g_scale.load(std::memory_order_relaxed);
    if (s != 1.0f) ctx.xmm0.f32[0] /= s;  // distance / s > cull  <=>  distance > cull * s
}

void OnLodDistance(safetyhook::Context& ctx) {
    g_lodHits.fetch_add(1, std::memory_order_relaxed);
    float s = g_scale.load(std::memory_order_relaxed);
    if (s != 1.0f) ctx.xmm0.f32[0] /= s * s;  // squared distance, before sqrtf
}

void OnSkinNearFade(safetyhook::Context& ctx) {
    if (!g_nearFadeOff.load(std::memory_order_relaxed)) return;
    float start = ctx.xmm0.f32[0];
    if (!(start > 0.0f)) return;
    g_nearFadeSkipped.fetch_add(1, std::memory_order_relaxed);
    if (start > g_nearFadeMax.load(std::memory_order_relaxed)) g_nearFadeMax.store(start, std::memory_order_relaxed);
    ctx.xmm0.f32[0] = 0.0f;
}

void ApplyFade() {
    if (!g_fadeSlot) return;
    g_fade = g_fadeBase * g_scale.load(std::memory_order_relaxed);
    *g_fadeSlot = &g_fade;  // aligned pointer store, atomic on x64
}

std::atomic<float> g_testScale{0};  // SetTestScale

void LoadSettings() {
    float test = g_testScale.load();
    g_scale.store(test > 0 ? test : std::clamp(config::GetFloat(kSection, L"DrawDistance", 1.0f), kMin, kMax),
                  std::memory_order_relaxed);
}

// Reads the cvar pointer and value behind `mov rax,[rip+X]` at `insn`. SEH only, no C++ objects in here.
bool ReadFadeSlot(uintptr_t insn, float*** slot, float** orig, float* value) {
    __try {
        *slot = reinterpret_cast<float**>(memory::RelTarget(insn, 3, 7));
        *orig = **slot;
        *value = *orig ? **orig : 0.0f;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void InstallFadeModifier() {
    uintptr_t at = memory::Resolve(patches::kFadeModifierRef);
    if (!at) {
        logger::Write("DrawDistance: fade modifier reference not found, fade distances unchanged");
        return;
    }
    float** slot = nullptr;
    float* orig = nullptr;
    float v = 0.0f;
    if (!ReadFadeSlot(at, &slot, &orig, &v)) {
        logger::Write("DrawDistance: fade modifier unreadable, fade distances unchanged");
        return;
    }
    if (!InModule(reinterpret_cast<uintptr_t>(slot)) || !InModule(reinterpret_cast<uintptr_t>(orig)) ||
        !(v > 0.0f && v < 100.0f)) {
        logger::Info("DrawDistance: unexpected fade modifier (slot {:#x}, value {}), fade distances unchanged",
                     reinterpret_cast<uintptr_t>(slot), v);
        return;
    }
    g_fadeSlot = slot;
    g_fadeOrig = orig;
    g_fadeBase = v;
    ApplyFade();
    logger::Info("DrawDistance: Renderer/FadeDistanceModifier at {:#x} (game value {:.2f}) now x{:.2f}",
                 reinterpret_cast<uintptr_t>(g_fadeOrig), g_fadeBase, g_scale.load());
}
// SEH only: reads through the engine's pointer.
float ReadFadeSeen() {
    __try {
        return g_fadeSlot && *g_fadeSlot ? **g_fadeSlot : 0.0f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.0f;
    }
}
}  // namespace

TestState GetTestState() {
    TestState t{};
    t.scale = g_scale.load();
    t.fadeHooked = g_fadeSlot != nullptr;
    t.fadeSeen = ReadFadeSeen();
    t.fadeBase = g_fadeBase;
    t.cullHooked = static_cast<bool>(g_cullHook);
    t.lodHooked = static_cast<bool>(g_lodHook);
    t.cullHits = g_cullHits.load(std::memory_order_relaxed);
    t.lodHits = g_lodHits.load(std::memory_order_relaxed);
    return t;
}

void SetCharacterNearFadeOff(bool off) {
    if (off && !g_nearFadeOff.load()) g_nearFadeMax.store(0.0f);
    g_nearFadeOff.store(off);
}

NearFadeState GetNearFadeState() {
    NearFadeState s;
    s.hooked = static_cast<bool>(g_nearFadeHook);
    s.suppressed = g_nearFadeSkipped.load(std::memory_order_relaxed);
    s.maxStart = g_nearFadeMax.load(std::memory_order_relaxed);
    return s;
}

void SetTestScale(float scale) {
    g_testScale = scale;
    LoadSettings();
    ApplyFade();
}
float TestScale() { return g_testScale.load(); }

void Reload() {
    LoadSettings();
    ApplyFade();
    logger::Info("DrawDistance: x{:.2f}", g_scale.load());
}

void Install() {
    // Always installed (pass-through at 1.0) so the menu can change it live.
    LoadSettings();
    InstallFadeModifier();

    if (uintptr_t at = memory::Resolve(patches::kVisualCullCompare)) {
        g_cullHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnCullCompare);
        if (g_cullHook)
            logger::Info("DrawDistance: cull distance hooked at {:#x}", at);
        else
            logger::Info("DrawDistance: failed to hook cull distance at {:#x}", at);
    } else {
        logger::Write("DrawDistance: cull distance check not found, cull distances unchanged");
    }

    if (uintptr_t at = memory::Resolve(patches::kSkinLodDistance)) {
        g_lodHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnLodDistance);
        if (g_lodHook)
            logger::Info("DrawDistance: character LOD distance hooked at {:#x}", at);
        else
            logger::Info("DrawDistance: failed to hook character LOD distance at {:#x}", at);
    } else {
        logger::Write("DrawDistance: character LOD selection not found, LOD distances unchanged");
    }

    if (uintptr_t at = memory::Resolve(patches::kSkinNearFade)) {
        g_nearFadeHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnSkinNearFade);
        if (!g_nearFadeHook) logger::Info("DrawDistance: failed to hook the character near fade at {:#x}", at);
    } else {
        logger::Write("DrawDistance: character near fade not found, photo mode can't keep characters unfaded");
    }
    logger::Info("DrawDistance: x{:.2f}", g_scale.load());
}
}  // namespace fixes::drawdistance
