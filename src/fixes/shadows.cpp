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

// Still lights after a device reset (always on, a fix; a bug of the game). A spot or point light that doesn't move, with
// nothing moving in its range, gets its shadow map drawn once; the map is kept and only used from then on (the shadow pass
// 0x1407645E4; entry +0x38, see patches.h). A device reset (a resolution change, Fullscreen, a lost device) makes every map
// again, empty, but leaves that mark: such a light was fully shadowed, so gone, until the area was loaded again (measured at
// the Tree of Death's portal: the two lights whose maps the frame didn't draw added nothing after the reset, all others
// the same as before). After a reset the marks are cleared before the next shadow pass, so each map is drawn once more.

#include "fixes/shadows.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <format>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "d3d9hook.h"
#include "diag/perf.h"
#include "inlinehook.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "testinput.h"
#include "shadowlogic.h"

namespace fixes::shadows {
namespace {
SafetyHookMid g_hook, g_sunAnglesHook, g_sunFitHook, g_fitDoneHook, g_eyeHook, g_nearHook, g_setupHook, g_zoneStartHook,
    g_zoneCombineHook, g_zoneViewHook, g_objAddHook, g_portalClipHook, g_occBuildHook, g_itemHook;
SafetyHookInline g_occTestHook, g_visTestHook, g_objTestHook;

// Sun probes (GetSunState). Written by the game / render thread, read by the self-test; a torn read only blurs one
// sample, so plain atomics per value are enough.
std::atomic<uint32_t> g_sunSetups{0}, g_sunFits{0};
std::atomic<float> g_sunA1{0}, g_sunA2{0};
std::atomic<float> g_sunRows[9];

// ---- still lights after a device reset
SafetyHookMid g_entriesHook;
std::atomic<bool> g_resetSeen{false};
std::atomic<uint32_t> g_resets{0}, g_redraws{0};
std::atomic<int> g_redrawLights{0};
void OnReset() {
    g_resets.fetch_add(1, std::memory_order_relaxed);
    g_resetSeen.store(true, std::memory_order_release);
}
// The map's nodes (MSVC std::map: +0 left, +8 parent, +0x10 right, +0x19 the head), as the shadow pass walks them.
int ClearMarks(uint8_t* node, int depth) {
    if (!node || node[0x19] || depth > 64) return 0;
    auto& mark = *reinterpret_cast<uint64_t*>(node + 0x60);
    const int had = mark != 0;
    mark = 0;
    return had + ClearMarks(*reinterpret_cast<uint8_t**>(node), depth + 1) +
           ClearMarks(*reinterpret_cast<uint8_t**>(node + 0x10), depth + 1);
}
void OnShadowEntries(SafetyHookContext& ctx) {
    if (!g_resetSeen.load(std::memory_order_relaxed) || !g_resetSeen.exchange(false, std::memory_order_acquire)) return;
    auto* head = *reinterpret_cast<uint8_t**>(ctx.r12);
    const int n = ClearMarks(*reinterpret_cast<uint8_t**>(head + 8), 0);
    g_redrawLights.store(n, std::memory_order_relaxed);
    g_redraws.fetch_add(1, std::memory_order_relaxed);
    logger::Info("Shadows: device reset: {} still light(s) get their shadow map drawn again", n);
}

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
// Diagnostic (dev envlog=<n>): the zones combined in one view update, in order (the camera's own first, then those
// reached through doorways in view); logged when the list changes, n lines at most. Render thread.
std::atomic<int> g_zoneLogLeft{0};
struct ZoneSeen {
    uintptr_t zone;
    int type;
};
ZoneSeen g_zonesNow[32], g_zonesPrev[32];
int g_zonesNowN = 0, g_zonesPrevN = 0;
uint32_t g_zoneLogUpdate = 0;

void LogItemChanges();
// Zone list (local test tools, test sessions): built during the update (render thread), published at the hand-over to the view.
constexpr int kZoneListCap = 16;
std::atomic<bool> g_zoneListOn{false};
ZoneEntry g_zoneBuild[kZoneListCap];
int g_zoneBuildN = 0;
std::mutex g_zoneListMx;
ZoneEntry g_zoneList[kZoneListCap];
int g_zoneListN = -1;
uint32_t g_zoneListUpdate = 0;
uintptr_t g_zoneListView = 0;
uintptr_t g_zoneListMgr = 0;  // the zone manager (rdi at the hand-over)
int g_zoneListCombined = -1;

void OnZoneCombineStart(SafetyHookContext&) {
    LogItemChanges();
    g_zoneMask = 0;
    g_zonesNowN = 0;
    g_zoneBuildN = 0;
}
void OnZoneCombine(SafetyHookContext& ctx) {
    const uintptr_t zone = ctx.r8;
    if (!zone) return;
    // The zone's type, as the combine itself asks it (vtable +8, a getter).
    auto getType = *reinterpret_cast<int (**)(uintptr_t)>(*reinterpret_cast<const uintptr_t*>(zone) + 8);
    const int t = getType(zone);
    if (t >= 0 && t < 8) g_zoneMask |= 1u << t;
    if (g_zonesNowN < 32) g_zonesNow[g_zonesNowN++] = {zone, t};
    if (g_zoneListOn.load(std::memory_order_relaxed) && g_zoneBuildN < kZoneListCap) {
        ZoneEntry& e = g_zoneBuild[g_zoneBuildN++];
        e.zone = zone;
        e.type = t;
        auto getEnv = *reinterpret_cast<uintptr_t (**)(uintptr_t)>(*reinterpret_cast<const uintptr_t*>(zone) + 0x40);
        e.env = getEnv(zone);
        e.envType = e.env ? *reinterpret_cast<const uint8_t*>(e.env + 0x102) : -1;
        e.lightMask = e.env ? *reinterpret_cast<const uint32_t*>(e.env + 0x108) : 0;
    }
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
// Objects added to the view in one update (test only, with the zone list above).
struct ObjSeen {
    uintptr_t obj, vt;
    float box[8];
};
ObjSeen g_objNow[512], g_objPrev[512];
int g_objNowN = 0, g_objPrevN = 0;
void OnObjectAdd(SafetyHookContext& ctx) {
    if (g_zoneLogLeft.load(std::memory_order_relaxed) <= 0 || g_objNowN >= 512) return;
    ObjSeen& o = g_objNow[g_objNowN++];
    o.obj = ctx.rdi;
    o.vt = *reinterpret_cast<const uintptr_t*>(ctx.rdi) - reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)) + 0x140000000;
    for (int i = 0; i < 8; ++i) o.box[i] = *reinterpret_cast<const float*>(ctx.rsp + 0x30 + i * 4);
}
// Test only (dev objin=all | none | x,y,z/...): zone objects (lights, ambient volumes) passed as in view.
std::atomic<int> g_objForce{0};
float g_objForceMin[16][3];
int g_objForceN = 0;
std::atomic<uint32_t> g_objForced{0};
uintptr_t g_objCombineRet = 0;  // the zone combine's call (0x1409bbfea)
bool OnZoneObjectFrustumTest(uintptr_t frustum, const float* box) {
    const bool in = g_objTestHook.call<bool>(frustum, box);
    if (in || reinterpret_cast<uintptr_t>(_ReturnAddress()) != g_objCombineRet) return in;
    const int f = g_objForce.load(std::memory_order_relaxed);
    bool force = f == 1;
    for (int i = 0; f == 2 && !force && i < g_objForceN; ++i)
        force = std::fabs(box[0] - g_objForceMin[i][0]) < 2 && std::fabs(box[1] - g_objForceMin[i][1]) < 2 &&
                std::fabs(box[2] - g_objForceMin[i][2]) < 2;
    if (force) g_objForced.fetch_add(1, std::memory_order_relaxed);
    return force;
}
std::atomic<bool> g_portalClip{true};
uintptr_t g_portalClipSkip = 0;
void OnPortalClip(SafetyHookContext& ctx) {
    if (!g_portalClip.load(std::memory_order_relaxed)) ctx.rip = g_portalClipSkip;
}
bool HasObj(const ObjSeen* set, int n, uintptr_t o) {
    for (int i = 0; i < n; ++i)
        if (set[i].obj == o) return true;
    return false;
}
std::string ObjText(const ObjSeen& o) {
    return std::format("{:x} (vt {:#x}) [{:.0f},{:.0f},{:.0f} .. {:.0f},{:.0f},{:.0f}]", o.obj & 0xFFFFFFF, o.vt, o.box[0], o.box[1],
                       o.box[2], o.box[4], o.box[5], o.box[6]);
}
void LogObjChanges() {
    if (g_zoneLogLeft.load(std::memory_order_relaxed) > 0 && g_objPrevN) {
        std::string gone, added;
        int ng = 0, na = 0;
        for (int i = 0; i < g_objPrevN; ++i)
            if (!HasObj(g_objNow, g_objNowN, g_objPrev[i].obj) && ng++ < 6) gone += (gone.empty() ? "" : "; ") + ObjText(g_objPrev[i]);
        for (int i = 0; i < g_objNowN; ++i)
            if (!HasObj(g_objPrev, g_objPrevN, g_objNow[i].obj) && na++ < 6) added += (added.empty() ? "" : "; ") + ObjText(g_objNow[i]);
        if (ng || na) {
            g_zoneLogLeft.fetch_sub(1, std::memory_order_relaxed);
            logger::Info("Shadows: view update {} objects added to the view: {} (was {}); new {}: {}; gone {}: {}", g_zoneLogUpdate,
                         g_objNowN, g_objPrevN, na, added.empty() ? "none" : added, ng, gone.empty() ? "none" : gone);
        }
    }
    for (int i = 0; i < g_objNowN; ++i) g_objPrev[i] = g_objNow[i];
    g_objPrevN = g_objNowN;
    g_objNowN = 0;
}

// ---- world occluders (diagnostic: dev envlog=<n> logs changes, sw=occluders=0 turns their culling off)
// Volumes built in this update (render thread) and the boxes they hid (job threads, lock-free slots).
struct OccSeen {
    uintptr_t item;
    float pos[3], rot[3], size[2], eye[3];
    int planes;
};
OccSeen g_occNow[32], g_occPrev[32];
int g_occNowN = 0, g_occPrevN = 0;
struct OccCull {
    uintptr_t box, vol, ret;
};
OccCull g_cullNow[1024], g_cullPrev[1024];
std::atomic<int> g_cullNowN{0};
int g_cullPrevN = 0;
std::atomic<bool> g_occluders{true};
std::atomic<uint32_t> g_occHidden{0};
uintptr_t g_occVisualRet = 0;  // return address of the visual frustum test's call (0x1409bae18)

void OnOccluderBuilt(SafetyHookContext& ctx) {
    if (g_zoneLogLeft.load(std::memory_order_relaxed) <= 0 || g_occNowN >= 32) return;
    OccSeen& o = g_occNow[g_occNowN++];
    const uintptr_t item = *reinterpret_cast<const uintptr_t*>(ctx.rbx);
    o.item = item;
    for (int i = 0; i < 3; ++i) {
        o.pos[i] = *reinterpret_cast<const float*>(item + 0x20 + i * 4);
        o.rot[i] = *reinterpret_cast<const float*>(item + 0x30 + i * 4);
        o.eye[i] = *reinterpret_cast<const float*>(ctx.rbp - 0x30 + i * 4);
    }
    o.size[0] = *reinterpret_cast<const float*>(item + 0x40);
    o.size[1] = *reinterpret_cast<const float*>(item + 0x44);
    o.planes = ctx.rax ? *reinterpret_cast<const int*>(ctx.rax + 0x18) : -1;
}
bool OnOccluderTest(uintptr_t vol, const float* box) {
    const bool hidden = g_occTestHook.call<bool>(vol, box);
    if (!hidden) return false;
    g_occHidden.fetch_add(1, std::memory_order_relaxed);
    if (g_zoneLogLeft.load(std::memory_order_relaxed) > 0) {
        const int i = g_cullNowN.fetch_add(1, std::memory_order_relaxed);
        if (i < 1024) g_cullNow[i] = {reinterpret_cast<uintptr_t>(box), vol, reinterpret_cast<uintptr_t>(_ReturnAddress())};
    }
    return g_occluders.load(std::memory_order_relaxed);
}
bool HasCull(const OccCull* set, int n, uintptr_t box) {
    for (int i = 0; i < n; ++i)
        if (set[i].box == box) return true;
    return false;
}
std::string CullText(const OccCull& c) {
    // A visual's box is its own (visual +0xC0, live); a zone object's is a stack copy (min / max only, not readable later).
    if (c.ret != g_occVisualRet) return std::format("zone object (volume {:x})", c.vol & 0xFFFFFFF);
    const float* b = reinterpret_cast<const float*>(c.box);
    const uintptr_t visual = c.box - 0xC0;
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    return std::format("visual {:x} (vtable {:#x}) [{:.0f},{:.0f},{:.0f} .. {:.0f},{:.0f},{:.0f}] by volume {:x}", visual & 0xFFFFFFF,
                       *reinterpret_cast<const uintptr_t*>(visual) - base + 0x140000000, b[0], b[1], b[2], b[4], b[5], b[6],
                       c.vol & 0xFFFFFFF);
}
// Visuals the frustum test leaves out (diagnostic, dev envlog): per test the box, the result and the plane that rejects it.
struct VisTest {
    uintptr_t box;
    bool in;
    int plane, planes;
    float p[4];
};
VisTest g_visNow[8192];
std::atomic<int> g_visNowN{0};
uintptr_t g_visPrev[4096];
int g_visPrevN = 0;
uintptr_t g_visJobRet1 = 0, g_visJobRet2 = 0;  // the per-visual job's two calls (0x1409bb05c, 0x1409bb082)

// Test only (dev visin=all | none | x,y,z/x,y,z...): visuals passed as in view: all, or those whose box min is one of the
// points (within 2 units).
std::atomic<int> g_visForce{0};  // 0 none, 1 all, 2 the list
float g_visForceMin[16][3];
int g_visForceN = 0;
std::atomic<uint32_t> g_visForced{0};
bool Forced(const float* box) {
    const int f = g_visForce.load(std::memory_order_relaxed);
    if (f == 1) return true;
    if (f != 2) return false;
    for (int i = 0; i < g_visForceN; ++i)
        if (std::fabs(box[0] - g_visForceMin[i][0]) < 2 && std::fabs(box[1] - g_visForceMin[i][1]) < 2 &&
            std::fabs(box[2] - g_visForceMin[i][2]) < 2)
            return true;
    return false;
}
float g_planesNow[32][8];
int g_planesNowN = 0;
bool OnVisualFrustumTest(uintptr_t frustum, const float* box, bool useOcc) {
    bool in = g_visTestHook.call<bool>(frustum, box, useOcc);
    const uintptr_t ret = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (ret != g_visJobRet1 && ret != g_visJobRet2) return in;
    if (!in && Forced(box)) {
        g_visForced.fetch_add(1, std::memory_order_relaxed);
        in = true;
    }
    if (g_zoneLogLeft.load(std::memory_order_relaxed) <= 0) return in;
    const int i = g_visNowN.fetch_add(1, std::memory_order_relaxed);
    if (i >= 8192) return in;
    VisTest& v = g_visNow[i];
    v.box = reinterpret_cast<uintptr_t>(box);
    v.in = in;
    v.plane = -1;
    v.planes = *reinterpret_cast<const int*>(frustum + 0x18);
    if (!in && *reinterpret_cast<const uint8_t*>(frustum + 0x31)) {
        const float* pl = *reinterpret_cast<float* const*>(frustum + 0x10);
        for (int k = 0; k < v.planes && v.plane < 0; ++k) {
            const float* q = pl + k * 8;
            bool allOut = true;
            for (int c = 0; c < 8 && allOut; ++c) {
                const float x = box[(c & 1) ? 4 : 0], y = box[(c & 2) ? 5 : 1], z = box[(c & 4) ? 6 : 2];
                if (q[4] - (q[0] * x + q[1] * y + q[2] * z) <= 0.0f) allOut = false;
            }
            if (allOut) {
                v.plane = k;
                v.p[0] = q[0], v.p[1] = q[1], v.p[2] = q[2], v.p[3] = q[4];
                if (k < 6 && v.planes >= 6 && g_planesNowN == 0) {  // the view frustum's own planes, once per update (racy, test only)
                    for (int j = 0; j < 6; ++j)
                        for (int c = 0; c < 8; ++c) g_planesNow[j][c] = pl[j * 8 + c];
                    g_planesNowN = 6;
                }
            }
        }
    }
    return in;
}
// A visual left out last update may be gone (streamed out): copy its vtable and box under SEH.
bool ReadVisual(uintptr_t box, uintptr_t& vt, float* b) {
    __try {
        vt = *reinterpret_cast<const uintptr_t*>(box - 0xC0);
        for (int i = 0; i < 8; ++i) b[i] = reinterpret_cast<const float*>(box)[i];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
std::string VisText(uintptr_t box) {
    uintptr_t vt = 0;
    float b[8];
    if (!ReadVisual(box, vt, b)) return std::format("{:x} (gone)", (box - 0xC0) & 0xFFFFFFF);
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    return std::format("{:x} (vt {:#x}) [{:.0f},{:.0f},{:.0f} .. {:.0f},{:.0f},{:.0f}]", (box - 0xC0) & 0xFFFFFFF, vt - base + 0x140000000,
                       b[0], b[1], b[2], b[4], b[5], b[6]);
}
void LogVisualChanges() {
    const int n = std::min(g_visNowN.load(std::memory_order_relaxed), 8192);
    g_visNowN.store(0, std::memory_order_relaxed);
    if (g_zoneLogLeft.load(std::memory_order_relaxed) <= 0) {
        g_visPrevN = 0;
        return;
    }
    // Out = every test of that box this update failed.
    static uintptr_t out[4096];
    static int outIdx[4096], order[8192];
    int no = 0;
    for (int i = 0; i < n; ++i) order[i] = i;
    std::sort(order, order + n, [](int a, int b) { return g_visNow[a].box < g_visNow[b].box; });
    for (int i = 0; i < n;) {
        int j = i;
        bool passed = false;
        for (; j < n && g_visNow[order[j]].box == g_visNow[order[i]].box; ++j) passed |= g_visNow[order[j]].in;
        if (!passed && no < 4096) outIdx[no] = order[i], out[no++] = g_visNow[order[i]].box;
        i = j;
    }
    std::string added, back;
    int na = 0, nb = 0;
    for (int k = 0; k < no; ++k)
        if (g_visPrevN && !std::binary_search(g_visPrev, g_visPrev + g_visPrevN, out[k]) && na++ < 12) {
            const VisTest& v = g_visNow[outIdx[k]];
            added += std::format("{}{} plane {}/{} ({:.3f},{:.3f},{:.3f} d {:.0f})", added.empty() ? "" : "; ", VisText(out[k]), v.plane,
                                 v.planes, v.p[0], v.p[1], v.p[2], v.p[3]);
        }
    for (int k = 0; k < g_visPrevN; ++k)
        if (!std::binary_search(out, out + no, g_visPrev[k]) && nb++ < 12) back += (back.empty() ? "" : "; ") + VisText(g_visPrev[k]);
    if (na && g_planesNowN) {
        std::string pl;
        for (int j = 0; j < g_planesNowN; ++j)
            pl += std::format("{}({:.4f},{:.4f},{:.4f} d {:.1f})", j ? " " : "", g_planesNow[j][0], g_planesNow[j][1], g_planesNow[j][2],
                              g_planesNow[j][4]);
        logger::Info("Shadows: view update {} view frustum planes: {}", g_zoneLogUpdate, pl);
    }
    g_planesNowN = 0;
    if (na || nb) {
        g_zoneLogLeft.fetch_sub(1, std::memory_order_relaxed);
        logger::Info("Shadows: view update {} visuals out of the frustum: {} of {} tests; out {}: {}; in again {}: {}", g_zoneLogUpdate, no,
                     n, na, added.empty() ? "none" : added, nb, back.empty() ? "none" : back);
    }
    for (int k = 0; k < no; ++k) g_visPrev[k] = out[k];
    g_visPrevN = no;
}
// The frame list's items as processed (diagnostic, dev envlog): status per mesh visual, changes logged per update.
struct ItemSeen {
    uintptr_t iface;
    uint32_t flags, vflags;
};
ItemSeen g_itemsNow[16384];
int g_itemsNowN = 0;
std::vector<std::pair<uintptr_t, int>> g_itemsPrev;  // iface -> status, sorted
uintptr_t g_meshVt = 0;
void OnFrameListItem(SafetyHookContext& ctx) {
    if (g_zoneLogLeft.load(std::memory_order_relaxed) <= 0 || g_itemsNowN >= 16384) return;
    const uintptr_t it = ctx.rdi;
    // Only mesh visuals have their object 0xA0 before the item; other items can end there (2026-12-13: an access
    // violation reading it - 0xA0 at Vulgrim with envlog on), so the reads are guarded.
    uint32_t flags = 0, vflags = 0;
    __try {
        if (*reinterpret_cast<const uintptr_t*>(it - 0xA0) != g_meshVt) return;  // mesh visuals only
        flags = *reinterpret_cast<const uint32_t*>(it + 0x70);
        vflags = *reinterpret_cast<const uint32_t*>(it - 0x68);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    g_itemsNow[g_itemsNowN++] = {it, flags, vflags};
}
int ItemStatus(const ItemSeen& s) { return (s.flags & 0x20) ? 2 : (s.flags & 4) ? 0 : 1; }  // 0 main, 1 not in view, 2 skipped
void LogItemChanges() {
    if (g_zoneLogLeft.load(std::memory_order_relaxed) <= 0) {
        g_itemsNowN = 0;
        g_itemsPrev.clear();
        return;
    }
    std::vector<std::pair<uintptr_t, int>> now;
    now.reserve(g_itemsNowN);
    std::vector<uint32_t> fl;
    for (int i = 0; i < g_itemsNowN; ++i) now.push_back({g_itemsNow[i].iface, ItemStatus(g_itemsNow[i]) | (i << 2)});
    std::sort(now.begin(), now.end());
    // A visual can be listed twice (two zones): keep the best status (main < not in view < skipped).
    std::vector<std::pair<uintptr_t, int>> uniq;
    for (auto& e : now)
        if (!uniq.empty() && uniq.back().first == e.first) {
            if ((e.second & 3) < (uniq.back().second & 3)) uniq.back().second = e.second;
        } else
            uniq.push_back(e);
    if (!g_itemsPrev.empty()) {
        static const char* kSt[] = {"main", "out of view", "skipped", "absent"};
        std::string ch;
        int n = 0;
        size_t i = 0, j = 0;
        auto add = [&](uintptr_t iface, int was, int is, int idx) {
            if (was == 0 || is == 0) {  // only changes into / out of the main passes
                if (n++ >= 12) return;
                uint32_t f = 0, vf = 0;
                if (idx >= 0) f = g_itemsNow[idx].flags, vf = g_itemsNow[idx].vflags;
                ch += std::format("{}{} {} -> {} (+0x70 {:#x}, +0x38 {:#x})", ch.empty() ? "" : "; ", VisText(iface + 0x20), kSt[was], kSt[is], f, vf);
            }
        };
        while (i < g_itemsPrev.size() || j < uniq.size()) {
            if (j == uniq.size() || (i < g_itemsPrev.size() && g_itemsPrev[i].first < uniq[j].first)) {
                add(g_itemsPrev[i].first, g_itemsPrev[i].second & 3, 3, -1);
                ++i;
            } else if (i == g_itemsPrev.size() || uniq[j].first < g_itemsPrev[i].first) {
                add(uniq[j].first, 3, uniq[j].second & 3, uniq[j].second >> 2);
                ++j;
            } else {
                if ((g_itemsPrev[i].second & 3) != (uniq[j].second & 3)) add(uniq[j].first, g_itemsPrev[i].second & 3, uniq[j].second & 3, uniq[j].second >> 2);
                ++i, ++j;
            }
        }
        if (n) {
            g_zoneLogLeft.fetch_sub(1, std::memory_order_relaxed);
            logger::Info("Shadows: view update {} mesh visuals in the main passes changed ({} listed): {}", g_zoneLogUpdate, uniq.size(), ch);
        }
    }
    g_itemsPrev.swap(uniq);
    g_itemsNowN = 0;
}
void LogOccluderChanges() {
    const bool log = g_zoneLogLeft.load(std::memory_order_relaxed) > 0;
    int n = std::min(g_cullNowN.load(std::memory_order_relaxed), 1024);
    // De-duplicate (a visual is tested once per zone that holds it).
    int m = 0;
    for (int i = 0; i < n; ++i)
        if (!HasCull(g_cullNow, m, g_cullNow[i].box)) g_cullNow[m++] = g_cullNow[i];
    n = m;
    if (log) {
        bool same = g_occNowN == g_occPrevN;
        for (int i = 0; same && i < g_occNowN; ++i) same = g_occNow[i].item == g_occPrev[i].item;
        if (!same) {
            g_zoneLogLeft.fetch_sub(1, std::memory_order_relaxed);
            std::string list;
            for (int i = 0; i < g_occNowN; ++i) {
                const OccSeen& o = g_occNow[i];
                list += std::format("{}{:x} at {:.0f},{:.0f},{:.0f} rot {:.1f},{:.1f},{:.1f} size {:.0f}x{:.0f} planes {} (eye {:.0f},{:.0f},{:.0f})",
                                    i ? "; " : "", o.item & 0xFFFFFFF, o.pos[0], o.pos[1], o.pos[2], o.rot[0], o.rot[1], o.rot[2],
                                    o.size[0], o.size[1], o.planes, o.eye[0], o.eye[1], o.eye[2]);
            }
            logger::Info("Shadows: view update {} occluders in view changed: {} [{}]", g_zoneLogUpdate, g_occNowN,
                         list.empty() ? "none" : list);
        }
        std::string gone, added;
        int ng = 0, na = 0;
        for (int i = 0; i < g_cullPrevN; ++i)
            if (!HasCull(g_cullNow, n, g_cullPrev[i].box) && ng++ < 8) gone += (gone.empty() ? "" : "; ") + CullText(g_cullPrev[i]);
        for (int i = 0; i < n; ++i)
            if (!HasCull(g_cullPrev, g_cullPrevN, g_cullNow[i].box) && na++ < 8) added += (added.empty() ? "" : "; ") + CullText(g_cullNow[i]);
        if (ng || na) {
            g_zoneLogLeft.fetch_sub(1, std::memory_order_relaxed);
            logger::Info("Shadows: view update {} hidden by occluders: {} (was {}); new {}: {}; back {}: {}", g_zoneLogUpdate, n,
                         g_cullPrevN, na, added.empty() ? "none" : added, ng, gone.empty() ? "none" : gone);
        }
    }
    for (int i = 0; i < n; ++i) g_cullPrev[i] = g_cullNow[i];
    g_cullPrevN = n;
    g_cullNowN.store(0, std::memory_order_relaxed);
    for (int i = 0; i < g_occNowN; ++i) g_occPrev[i] = g_occNow[i];
    g_occPrevN = g_occNowN;
    g_occNowN = 0;
}

void LogZoneChanges(int combined) {
    ++g_zoneLogUpdate;
    bool same = g_zonesNowN == g_zonesPrevN;
    for (int i = 0; same && i < g_zonesNowN; ++i) same = g_zonesNow[i].zone == g_zonesPrev[i].zone;
    if (!same && g_zoneLogLeft.load(std::memory_order_relaxed) > 0) {
        g_zoneLogLeft.fetch_sub(1, std::memory_order_relaxed);
        std::string list;
        for (int i = 0; i < g_zonesNowN; ++i)
            list += std::format("{}{:x}/{}", i ? " " : "", g_zonesNow[i].zone & 0xFFFFFFF, g_zonesNow[i].type);
        logger::Info("Shadows: view update {} zones combined changed: {} zone(s) [{}], view type {}", g_zoneLogUpdate,
                     g_zonesNowN, list, combined);
    }
    for (int i = 0; i < g_zonesNowN; ++i) g_zonesPrev[i] = g_zonesNow[i];
    g_zonesPrevN = g_zonesNowN;
}
void OnZoneToView(SafetyHookContext& ctx) {
    const int combined = static_cast<int>(ctx.rax & 0xFFFFFFFF);
    LogZoneChanges(combined);
    LogObjChanges();
    LogOccluderChanges();
    LogVisualChanges();
    g_zoneFrames.fetch_add(1, std::memory_order_relaxed);
    g_zoneLastCombined.store(combined, std::memory_order_relaxed);
    g_zoneLastMask.store(g_zoneMask, std::memory_order_relaxed);
    if (g_zoneListOn.load(std::memory_order_relaxed)) {
        std::lock_guard lk(g_zoneListMx);
        std::copy(g_zoneBuild, g_zoneBuild + g_zoneBuildN, g_zoneList);
        g_zoneListN = g_zoneBuildN;
        g_zoneListUpdate = g_zoneFrames.load(std::memory_order_relaxed);
        g_zoneListView = ctx.r14;
        g_zoneListMgr = ctx.rdi;
        g_zoneListCombined = combined;
    }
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
        if (uintptr_t a = memory::Resolve(patches::kZoneObjectAdd))
            g_objAddHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnObjectAdd);
        if (testinput::Active()) {  // visibility diagnostics (dev visin / objin / sw=occluders / envlog): test sessions only
            if (uintptr_t a = memory::Resolve(patches::kOccluderBuilt))
                g_occBuildHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnOccluderBuilt);
            if (uintptr_t a = memory::Resolve(patches::kOccluderTest)) {
                g_occVisualRet = a - 0x38;  // 0x1409bae18, right after the visual test's call (the function before it)
                hooks::Inline(g_occTestHook, reinterpret_cast<void*>(a), reinterpret_cast<void*>(&OnOccluderTest));
            }
            if (uintptr_t a = memory::Resolve(patches::kVisualFrustumTest)) {
                g_visJobRet1 = a + 0x3E4;  // 0x1409bb05c
                g_visJobRet2 = a + 0x40A;  // 0x1409bb082
                hooks::Inline(g_visTestHook, reinterpret_cast<void*>(a), reinterpret_cast<void*>(&OnVisualFrustumTest));
            }
            if (uintptr_t a = memory::Resolve(patches::kZoneObjectFrustumTest)) {
                g_objCombineRet = a + 0x1542;  // 0x1409bbfea
                hooks::Inline(g_objTestHook, reinterpret_cast<void*>(a), reinterpret_cast<void*>(&OnZoneObjectFrustumTest));
            }
            g_meshVt = memory::ModuleBase() + 0x1647C48 - 0x0;  // MeshVisual vtable (0x141647c48), diagnostic only
            if (uintptr_t a = memory::Resolve(patches::kFrameListItem))
                g_itemHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnFrameListItem);
        }
        if (uintptr_t a = memory::Resolve(patches::kZonePortalClip)) {
            g_portalClipSkip = a + patches::kZonePortalClip.skipOffset;
            g_portalClipHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnPortalClip);
        }
        logger::Write(g_zoneStartHook && g_zoneCombineHook && g_zoneViewHook
                          ? "Shadows: zone type probe hooked (graphics self-test)"
                          : "Shadows: zone type probe NOT hooked (graphics self-test only)");
    }
    if (uintptr_t a = memory::Resolve(patches::kSunCascadeNear)) g_nearHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnCascadeNear);
    logger::Write(g_nearHook ? "Shadows: sun cascade near plane probe hooked (graphics self-test)"
                             : "Shadows: sun cascade near plane probe NOT hooked (graphics self-test only)");
    if (uintptr_t a = memory::Resolve(patches::kShadowEntries)) g_entriesHook = safetyhook::create_mid(reinterpret_cast<void*>(a), OnShadowEntries);
    if (g_entriesHook) d3d9hook::AddListener(nullptr, &OnReset);
    logger::Write(g_entriesHook ? "Shadows: still lights get their shadow map drawn again after a device reset"
                                : "Shadows: still lights NOT hooked: some lights go out after a resolution change (as in the game)");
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

void SetZoneLog(int lines) { g_zoneLogLeft = lines; }
void SetTestPortalClip(bool on) {
    g_portalClip = on;
    logger::Info("Shadows: doorway frustum clip {} (test)", on ? "on (the game's)" : "OFF");
}
int ParseMins(const std::string& arg, float (*mins)[3]) {
    int n = 0;
    size_t at = 0;
    while (at <= arg.size() && n < 16) {
        size_t slash = arg.find('/', at);
        std::string part = arg.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
        float x, y, z;
        if (std::sscanf(part.c_str(), "%f,%f,%f", &x, &y, &z) == 3) mins[n][0] = x, mins[n][1] = y, mins[n++][2] = z;
        if (slash == std::string::npos) break;
        at = slash + 1;
    }
    return n;
}
std::string SetTestObjectsIn(const std::string& arg) {
    if (arg == "all") g_objForce = 1;
    else if (arg.empty() || arg == "none" || arg == "0") g_objForce = 0;
    else g_objForce = 0, g_objForceN = ParseMins(arg, g_objForceMin), g_objForce = 2;
    const std::string msg = std::format("zone objects forced into view: {} (list {}, forced so far {})",
                                        g_objForce == 1 ? "all" : g_objForce == 2 ? "list" : "none", g_objForceN, g_objForced.load());
    logger::Info("Shadows: {} (test)", msg);
    return msg;
}
std::string SetTestVisualsIn(const std::string& arg) {
    if (arg == "all") {
        g_visForce = 1;
    } else if (arg.empty() || arg == "none" || arg == "0") {
        g_visForce = 0;
    } else {
        g_visForce = 0;
        g_visForceN = 0;
        size_t at = 0;
        while (at <= arg.size() && g_visForceN < 16) {
            size_t slash = arg.find('/', at);
            std::string part = arg.substr(at, slash == std::string::npos ? std::string::npos : slash - at);
            float x, y, z;
            if (std::sscanf(part.c_str(), "%f,%f,%f", &x, &y, &z) == 3)
                g_visForceMin[g_visForceN][0] = x, g_visForceMin[g_visForceN][1] = y, g_visForceMin[g_visForceN++][2] = z;
            if (slash == std::string::npos) break;
            at = slash + 1;
        }
        g_visForce = 2;
    }
    const std::string msg = std::format("visuals forced into view: {} (list {}, forced so far {})",
                                        g_visForce == 1 ? "all" : g_visForce == 2 ? "list" : "none", g_visForceN, g_visForced.load());
    logger::Info("Shadows: {} (test)", msg);
    return msg;
}
void SetTestOccluders(bool on) {
    g_occluders = on;
    logger::Info("Shadows: world occluders {} (test; boxes hidden so far {})", on ? "on (the game's)" : "OFF", g_occHidden.load());
}
void SetTestGameEye(bool on) { g_testGameEye.store(on); }
bool TestGameEye() { return g_testGameEye.load(); }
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
void SetZoneListRecording(bool on) { g_zoneListOn = on; }
uintptr_t LastZoneManager() {
    std::lock_guard lk(g_zoneListMx);
    return g_zoneListMgr;
}
int LastZoneList(ZoneEntry* out, int cap, uint32_t& update, uintptr_t& view, int& combined) {
    std::lock_guard lk(g_zoneListMx);
    int n = std::min(cap, std::max(g_zoneListN, 0));
    std::copy(g_zoneList, g_zoneList + n, out);
    update = g_zoneListUpdate;
    view = g_zoneListView;
    combined = g_zoneListCombined;
    return g_zoneListN;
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

StillLights GetStillLights() {
    return {static_cast<bool>(g_entriesHook), g_resets.load(), g_redraws.load(), g_resetSeen.load(), g_redrawLights.load()};
}

TestState GetTestState() {
    return {static_cast<bool>(g_hook), g_size, g_computed.load(), g_gameSize.load(), g_usedSize.load(), g_maxTex.load()};
}
}  // namespace fixes::shadows
