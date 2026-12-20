#include "fixes/envvolume.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <format>
#include <string>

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
std::atomic<uintptr_t> g_ps{0};  // local test tools: the ambient draw's pixel shader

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

// Diagnostic (dev envlog=<n>): every ambient volume drawn this frame, camera inside or not; the set is logged when it
// changes from one frame to the next (n lines at most). Render thread.
std::atomic<int> g_logLeft{0};
constexpr int kMaxAll = 48;
Box g_allBoxes[kMaxAll], g_prevAll[kMaxAll];
int g_allN = 0, g_prevAllN = 0;
float g_allCam[3] = {};
uint64_t g_logFrame = 0;

void NoteAll(const float* cam, const float* centre, const float* size) {
    if (size[0] < 100.0f || size[1] < 100.0f || size[2] < 100.0f) return;  // boxes only (other cube-map draws: no)
    for (int i = 0; i < g_allN; ++i)
        if (g_allBoxes[i].centre[0] == centre[0] && g_allBoxes[i].centre[1] == centre[1] &&
            g_allBoxes[i].centre[2] == centre[2])
            return;
    if (g_allN >= kMaxAll) return;
    Box& b = g_allBoxes[g_allN++];
    for (int i = 0; i < 3; ++i) b.centre[i] = centre[i], b.size[i] = size[i], g_allCam[i] = cam[i];
}

bool Has(const Box* set, int n, const Box& b) {
    for (int i = 0; i < n; ++i)
        if (set[i].centre[0] == b.centre[0] && set[i].centre[1] == b.centre[1] && set[i].centre[2] == b.centre[2])
            return true;
    return false;
}

std::string BoxText(const Box& b) {
    return std::format("{:.0f},{:.0f},{:.0f} ({:.0f}x{:.0f}x{:.0f})", b.centre[0], b.centre[1], b.centre[2], b.size[0],
                       b.size[1], b.size[2]);
}

void LogChanges() {
    ++g_logFrame;
    if (g_logLeft.load(std::memory_order_relaxed) > 0) {
        bool same = g_allN == g_prevAllN;
        for (int i = 0; same && i < g_allN; ++i) same = Has(g_prevAll, g_prevAllN, g_allBoxes[i]);
        if (!same) {
            std::string gone, added, all;
            for (int i = 0; i < g_prevAllN; ++i)
                if (!Has(g_allBoxes, g_allN, g_prevAll[i])) gone += (gone.empty() ? "" : "; ") + BoxText(g_prevAll[i]);
            for (int i = 0; i < g_allN; ++i) {
                if (!Has(g_prevAll, g_prevAllN, g_allBoxes[i])) added += (added.empty() ? "" : "; ") + BoxText(g_allBoxes[i]);
                all += (all.empty() ? "" : "; ") + BoxText(g_allBoxes[i]);
            }
            g_logLeft.fetch_sub(1, std::memory_order_relaxed);
            logger::Info("EnvVolume: frame {} ambient volumes drawn changed: {} now (camera at {:.0f},{:.0f},{:.0f}); new: {}; "
                         "gone: {}; drawn: {}", g_logFrame, g_allN, g_allCam[0], g_allCam[1], g_allCam[2],
                         added.empty() ? "none" : added, gone.empty() ? "none" : gone, all.empty() ? "none" : all);
        }
    }
    for (int i = 0; i < g_allN; ++i) g_prevAll[i] = g_allBoxes[i];
    g_prevAllN = g_allN;
    g_allN = 0;
}

// ---- volumes without cube maps (envvolumelogic.h SkipVolumeWithoutCubes)
std::atomic<bool> g_cubelessOn{true};
std::atomic<unsigned> g_cubelessSkipped{0};
IDirect3DPixelShader9* g_volumePs = nullptr;  // render thread: the volume shader (identity only, never used)
int g_mode = 0;                               // render thread: what Before changed (1 stencil func, 2 draw left out)
DWORD g_savedWrite = 0, g_savedStencil = 0;
float g_cubelessLast[3] = {NAN, NAN, NAN};
int g_cubelessLogged = 0;

IDirect3DPixelShader9* CurrentPs(IDirect3DDevice9* dev) {
    IDirect3DPixelShader9* ps = nullptr;
    if (FAILED(dev->GetPixelShader(&ps)) || !ps) return nullptr;
    ps->Release();  // identity only
    return ps;
}

bool States(IDirect3DDevice9* dev, DWORD& stencil, DWORD& func, DWORD& write, DWORD& blend) {
    return SUCCEEDED(dev->GetRenderState(D3DRS_STENCILENABLE, &stencil)) && SUCCEEDED(dev->GetRenderState(D3DRS_STENCILFUNC, &func)) &&
           SUCCEEDED(dev->GetRenderState(D3DRS_COLORWRITEENABLE, &write)) && SUCCEEDED(dev->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend));
}

bool CubelessVolume(IDirect3DDevice9* dev) {
    if (!g_volumePs || !g_cubelessOn.load(std::memory_order_relaxed)) return false;
    const float* cam = d3d9hook::PsConstant(envvolumelogic::kRegCamera);
    const float* centre = d3d9hook::PsConstant(envvolumelogic::kRegCentre);
    const float* size = d3d9hook::PsConstant(envvolumelogic::kRegSize);
    if (!envvolumelogic::Plausible(cam, centre, size) || !(size[3] > 0.0f && size[3] < 1.0f)) return false;  // cheap first
    DWORD stencil = 0, func = 0, write = 0, blend = 0;
    if (!States(dev, stencil, func, write, blend)) return false;
    bool states = envvolumelogic::IsVolumeDraw(stencil != 0, func, write, blend != 0);
    if (!envvolumelogic::SkipVolumeWithoutCubes(states && CurrentPs(dev) == g_volumePs, true, true, false, false, states, cam,
                                                centre, size))
        return false;
    g_savedWrite = write, g_savedStencil = stencil;
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    g_mode = 2;
    g_cubelessSkipped.fetch_add(1, std::memory_order_relaxed);
    if (g_cubelessLogged < 10 &&
        (centre[0] != g_cubelessLast[0] || centre[1] != g_cubelessLast[1] || centre[2] != g_cubelessLast[2])) {
        ++g_cubelessLogged;
        for (int i = 0; i < 3; ++i) g_cubelessLast[i] = centre[i];
        logger::Info("EnvVolume: ambient volume at {:.0f},{:.0f},{:.0f} (size {:.0f}x{:.0f}x{:.0f}) has no cube maps: left out",
                     centre[0], centre[1], centre[2], size[0], size[1], size[2]);
    }
    return true;
}

bool Before(IDirect3DDevice9* dev) {
    IDirect3DBaseTexture9* t3 = d3d9hook::BoundTexture(3);
    IDirect3DBaseTexture9* t4 = d3d9hook::BoundTexture(4);
    if (!t3 || !t4) return false;
    D3DRESOURCETYPE r3 = t3->GetType(), r4 = t4->GetType();
    if (r3 == D3DRTYPE_TEXTURE && r4 == D3DRTYPE_TEXTURE) return CubelessVolume(dev);
    if (r3 != D3DRTYPE_CUBETEXTURE || r4 != D3DRTYPE_CUBETEXTURE) return false;
    DWORD stencil = 0, func = 0, write = 0, blend = 0;
    if (!States(dev, stencil, func, write, blend)) return false;  // a pure device: states not readable
    if (!envvolumelogic::IsVolumeAmbientDraw(stencil != 0, func, write, blend != 0, true)) return false;
    {
        IDirect3DPixelShader9* ps = nullptr;
        if (SUCCEEDED(dev->GetPixelShader(&ps)) && ps) {
            g_ps = reinterpret_cast<uintptr_t>(ps);
            ps->Release();
        }
    }
    const float* cam = d3d9hook::PsConstant(envvolumelogic::kRegCamera);
    const float* centre = d3d9hook::PsConstant(envvolumelogic::kRegCentre);
    const float* size = d3d9hook::PsConstant(envvolumelogic::kRegSize);
    if (!envvolumelogic::Plausible(cam, centre, size)) return false;
    g_volumePs = CurrentPs(dev);  // the volume shader, for the volumes without cube maps
    NoteAll(cam, centre, size);
    if (!envvolumelogic::CameraInside(cam, centre, size)) return false;
    NoteBox(centre, size);
    if (!g_on.load(std::memory_order_relaxed)) return false;
    // The stencil test passes everywhere instead of being switched off: the draw's ZERO ops still run, so the box's
    // marks are cleared as in the game. With the test off (0.7.2) they stayed, and the next volume's ambient was also
    // drawn over this box's part of the scene: hard-edged lighter / darker patches (story intro caves, Z0_CF_Rm02).
    dev->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
    g_mode = 1;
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

void After(IDirect3DDevice9* dev) {
    if (g_mode == 2) {
        dev->SetRenderState(D3DRS_COLORWRITEENABLE, g_savedWrite);
        dev->SetRenderState(D3DRS_STENCILENABLE, g_savedStencil);
    } else {
        dev->SetRenderState(D3DRS_STENCILFUNC, envvolumelogic::kCmpNotEqual);
    }
    g_mode = 0;
}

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
// ---- the volume round the camera drawn as its box (patches::kVolumeQuad)
// With the camera inside a volume's bounds and the box reaching the near plane, the game draws the volume as a screen
// quad instead of its box. That draw leaves the pixels right of x = 2500 without the volume's ambient at 2560 and at
// 3440 wide alike (Forge Lands Z1_OS_08_01: a straight-edged black strip / region at the right, #8; the edge stays at
// 2500 while the camera turns). eax = 0 at the `test eax, eax` takes the game's own box path: the box with its stencil
// marking, which the camera-inside rule above then draws with the stencil test passing everywhere.
std::atomic<bool> g_boxOn{true};
std::atomic<unsigned> g_boxForced{0};
SafetyHookMid g_quadHook;

// The game's own test after the `je` (0x140766FC3..): the quad only when the camera position ([renderer+0x18] +0x130)
// is inside the volume's bounds (light +0x1F0 min, +0x200 max); outside them it leaves the volume out. Only that quad
// case goes down the box path; rbx = renderer, rdi = the volume light.
bool CameraInBounds(uintptr_t renderer, uintptr_t light) {
    __try {
        auto view = *reinterpret_cast<const uintptr_t*>(renderer + 0x18);
        if (!view) return false;
        const float* cam = reinterpret_cast<const float*>(view + 0x130);
        const float* lo = reinterpret_cast<const float*>(light + 0x1F0);
        const float* hi = reinterpret_cast<const float*>(light + 0x200);
        for (int i = 0; i < 3; ++i)
            if (!(cam[i] >= lo[i] && cam[i] <= hi[i])) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnVolumeQuad(SafetyHookContext& ctx) {
    if ((ctx.rax & 0xFFFFFFFFu) == 0 || !g_boxOn.load(std::memory_order_relaxed)) return;
    if (!CameraInBounds(ctx.rbx, ctx.rdi)) return;  // the game leaves it out: as before
    ctx.rax = 0;
    if (g_boxForced.fetch_add(1, std::memory_order_relaxed) == 0)
        logger::Info("EnvVolume: an ambient volume round the camera drawn as its box (not the game's screen quad)");
}

void Install() {
    if (uintptr_t a = memory::Resolve(patches::kVolumeQuad))
        g_quadHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnVolumeQuad);
    logger::Write(g_quadHook ? "EnvVolume: ambient volumes round the camera are drawn as boxes (no dark strip at the right)"
                             : "EnvVolume: volume quad fix NOT applied (a dark strip can show at the right edge)");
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
unsigned long long LastShader() { return g_ps.load(); }
bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    g_on = on;
    logger::Info("EnvVolume: ambient volume fix {} (F2 Testing)", on ? "on" : "off");
}
unsigned Applied() { return g_applied.load(); }
bool CubelessEnabled() { return g_cubelessOn.load(); }
void SetCubelessEnabled(bool on) {
    g_cubelessOn = on;
    logger::Info("EnvVolume: ambient volumes without cube maps {} (F2 Testing)", on ? "left out" : "drawn (the game's)");
}
unsigned CubelessSkipped() { return g_cubelessSkipped.load(); }
bool BoxEnabled() { return g_boxOn.load(); }
void SetBoxEnabled(bool on) {
    g_boxOn = on;
    logger::Info("EnvVolume: ambient volume round the camera drawn as {} (dev switch)", on ? "its box" : "the game's screen quad");
}
unsigned BoxForced() { return g_boxForced.load(); }

void SetLogVolumes(int lines) { g_logLeft = lines; }

int TakeFrameBoxes(Box* out, int max, unsigned& engaged) {
    LogChanges();
    int n = g_frameBoxN < max ? g_frameBoxN : max;
    for (int i = 0; i < n; ++i) out[i] = g_frameBoxes[i];
    engaged = g_frameEngaged;
    g_frameBoxN = 0;
    g_frameEngaged = 0;
    return n;
}
}  // namespace fixes::envvolume
