#include "fixes/envvolume.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <cmath>
#include <cstdint>

#include <safetyhook.hpp>

#include "d3d9hook.h"
#include "envvolumelogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::envvolume {
namespace {
std::atomic<bool> g_on{true};
std::atomic<unsigned> g_applied{0};
float g_lastCentre[3] = {NAN, NAN, NAN};  // render thread: the last volume logged
int g_logged = 0;

bool IsCube(unsigned stage) {
    IDirect3DBaseTexture9* t = d3d9hook::BoundTexture(stage);
    return t && t->GetType() == D3DRTYPE_CUBETEXTURE;
}

// The ambient volumes drawn this frame with the camera inside (render thread; taken at Present by the darkening
// detector, diag/darken.cpp).
Box g_frameBoxes[kMaxFrameBoxes];
int g_frameBoxN = 0;
unsigned g_frameEngaged = 0;

void NoteBox(const float* centre, const float* size) {
    for (int i = 0; i < g_frameBoxN; ++i)
        if (g_frameBoxes[i].centre[0] == centre[0] && g_frameBoxes[i].centre[1] == centre[1] &&
            g_frameBoxes[i].centre[2] == centre[2])
            return;
    if (g_frameBoxN >= kMaxFrameBoxes) return;
    Box& b = g_frameBoxes[g_frameBoxN++];
    for (int i = 0; i < 3; ++i) b.centre[i] = centre[i], b.size[i] = size[i];
}

bool Before(IDirect3DDevice9* dev) {
    if (!IsCube(3) || !IsCube(4)) return false;
    DWORD stencil = 0, func = 0, write = 0, blend = 0;
    if (FAILED(dev->GetRenderState(D3DRS_STENCILENABLE, &stencil)) || FAILED(dev->GetRenderState(D3DRS_STENCILFUNC, &func)) ||
        FAILED(dev->GetRenderState(D3DRS_COLORWRITEENABLE, &write)) || FAILED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend)))
        return false;  // a pure device: states not readable
    if (!envvolumelogic::IsVolumeAmbientDraw(stencil != 0, func, write, blend != 0, true)) return false;
    const float* cam = d3d9hook::PsConstant(envvolumelogic::kRegCamera);
    const float* centre = d3d9hook::PsConstant(envvolumelogic::kRegCentre);
    const float* size = d3d9hook::PsConstant(envvolumelogic::kRegSize);
    if (!envvolumelogic::Plausible(cam, centre, size) || !envvolumelogic::CameraInside(cam, centre, size)) return false;
    NoteBox(centre, size);
    if (!g_on.load(std::memory_order_relaxed)) return false;
    // The stencil test passes everywhere instead of being switched off: the draw's ZERO ops still run, so the box's
    // marks are cleared as in the game. With the test off (0.7.2) they stayed, and the next volume's ambient was also
    // drawn over this box's part of the scene: hard-edged lighter / darker patches (story intro caves, Z0_CF_Rm02).
    dev->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    ++g_frameEngaged;
    g_applied.fetch_add(1, std::memory_order_relaxed);
    if (g_logged < 20 && (centre[0] != g_lastCentre[0] || centre[1] != g_lastCentre[1] || centre[2] != g_lastCentre[2])) {
        ++g_logged;
        for (int i = 0; i < 3; ++i) g_lastCentre[i] = centre[i];
        logger::Info("EnvVolume: camera inside the ambient volume at {:.0f},{:.0f},{:.0f} (size {:.0f}x{:.0f}x{:.0f}): drawn "
                     "with the stencil test passing everywhere", centre[0], centre[1], centre[2], size[0], size[1], size[2]);
    }
    return true;
}

void After(IDirect3DDevice9* dev) { dev->SetRenderState(D3DRS_STENCILFUNC, envvolumelogic::kCmpNotEqual); }

// ---- zones behind a doorway (envvolumelogic.h SkipDoorwayZone)
std::atomic<bool> g_doorOn{false};
std::atomic<unsigned> g_doorSkipped{0};
SafetyHookMid g_doorHook;
int g_doorLogged = 0;  // render thread (the zone update)

void OnDoorway(SafetyHookContext& ctx) {
    const uintptr_t zone = ctx.r8;
    if (!zone || !g_doorOn.load(std::memory_order_relaxed)) return;
    int combined = -1, type = -1;
    __try {
        combined = *reinterpret_cast<const int*>(ctx.rbx + 0x18);
        using Type_t = int(__fastcall*)(uintptr_t);
        type = reinterpret_cast<Type_t>(*reinterpret_cast<const uintptr_t*>(*reinterpret_cast<const uintptr_t*>(zone) + 8))(zone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (!envvolumelogic::SkipDoorwayZone(type, combined)) return;
    ctx.r8 = 0;  // the game's own "no zone behind it" branch
    g_doorSkipped.fetch_add(1, std::memory_order_relaxed);
    if (g_doorLogged < 5) {
        ++g_doorLogged;
        logger::Info("EnvVolume: a type-{} zone seen through a doorway left out of a type-{} view's lighting", type, combined);
    }
}
}  // namespace

void InstallEarly() {
    d3d9hook::SetDrawFilter(&Before, &After);
    logger::Write("EnvVolume: ambient volume fix ready (the camera inside an area's ambient volume: its stencil test "
                  "passes everywhere)");
}
void Install() {
    if (uintptr_t a = memory::Resolve(patches::kZoneDoorway))
        g_doorHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnDoorway);
    logger::Write(g_doorHook ? "EnvVolume: zones seen through a doorway keep their lighting to themselves"
                             : "EnvVolume: doorway zone fix NOT applied (the lighting can switch as the camera turns at a doorway)");
}
bool DoorEnabled() { return g_doorOn.load(); }
void SetDoorEnabled(bool on) {
    g_doorOn = on;
    logger::Info("EnvVolume: zones seen through a doorway {} (F2 Testing)",
                 on ? "left out of the view's lighting" : "combined into it (the game's)");
}
unsigned DoorSkipped() { return g_doorSkipped.load(); }
bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    g_on = on;
    logger::Info("EnvVolume: ambient volume fix {} (F2 Testing)", on ? "on" : "off");
}
unsigned Applied() { return g_applied.load(); }

int TakeFrameBoxes(Box* out, int max, unsigned& engaged) {
    int n = g_frameBoxN < max ? g_frameBoxN : max;
    for (int i = 0; i < n; ++i) out[i] = g_frameBoxes[i];
    engaged = g_frameEngaged;
    g_frameBoxN = 0;
    g_frameEngaged = 0;
    return n;
}
}  // namespace fixes::envvolume
