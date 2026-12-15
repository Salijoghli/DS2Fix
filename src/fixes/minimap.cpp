// Minimap markers at any aspect ratio (#20, vanilla: "the icons on the minimap are placed off to the right" on 21:9
// and 32:9 screens).
//
// How the game draws them (v1.0 Steam exe; more in waypoint.cpp): the minimap picture is a clip of the hudcanvas movie
// (_root.hudminimap), drawn with the movie: the 1280x720 stage shown whole and centred in the window (ShowAll). The
// markers (quest markers, Dust, Death's crow, doors, DS2Fix's waypoint) are drawn by the engine on top of it: HudMinimap's
// draw (0x140289688) translates the canvas by +0x1C8 / +0x1CC and calls the map's HUD icon pass (0x140919730) with
// +0x1C4 (MapRadius) and +0x1A0 (RadiusOffset); the pass centres the ring at +0x1C4 / 2 from there, ring radius
// +0x1C4 / 2 + +0x1A0, and puts every marker inside it (out of range: on it). Those four values are computed once by
// HudMinimap's init (0x1402893C8) from the MapOffset / MapRadius / RadiusOffset properties for a stage scaled to the
// window's width and centred vertically (minimaplogic.h has the formulas). That equals ShowAll up to 16:9; wider, the
// movie is scaled to the height and centred sideways, so the markers' circle was 4/3 too large and ~250 px right of
// the minimap at 2560x1080 (32:9: twice the size).
//
// The fix: an inline hook on HudMinimap's draw puts the values for the stage as the movie shows it (ShowAll in the
// window size the init used, HudMinimap vtbl[0x348]) into the four fields for the call and puts the game's values back
// right after, so the init / deinit pair (0x140289624 divides +0x1A0 by the width again) keeps working on its own
// numbers. It only writes when the result differs from the game's by more than half a pixel: at 16:9 and on narrower
// screens (16:10, 4:3) the game's numbers are used untouched, the draw is the game's own. One more case: the game
// keeps its init's values over a live resolution change (Options > Video), so after one its markers sit where they sat
// at the size it started at; the fix places them for the new size, which at 16:9 and narrower is exactly what the game
// gives when started fresh at that size (minimaplogic::FreshGame, unit tested). The waypoint (waypoint.cpp)
// is drawn in the same pass and follows.
//
// Movable minimap ([HUDLayout] MinimapX / MinimapY / MinimapScale, minimapmovelogic.h): fixes/hud.cpp moves the clip
// by a hudcanvas stage transform and passes it here (SetMove); the stage circle goes through the same transform before
// it is mapped to pixels (minimaplogic::Correct), so the markers follow the clip at any place, scale and aspect ratio.
// With the minimap moved the result differs from the game's numbers at every screen shape, so the draw always uses
// DS2Fix's placement then; at the game's place (identity) nothing changes.
//
// Probe support (minimaptest.cpp): while sampling, a mid hook in the base MapTileIcon HUD draw (vtbl[0x250],
// 0x14096928C) reads each marker's place on screen (the canvas' top matrix times its offset from the centre).

#include "fixes/minimap.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <string>
#include <mutex>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "fixes/framelimiter.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::minimap {
namespace {
namespace ml = minimaplogic;

constexpr int kRadiusOffset = 0x1A0, kMapRadius = 0x1A4, kOffX = 0x1A8, kOffY = 0x1AC, kRadius = 0x1C4, kX = 0x1C8,
              kY = 0x1CC;
constexpr int kVtSize = 0x348;  // HudMinimap vtbl: (this, float out[2]) -> the window size its init uses

SafetyHookInline g_drawHook;
SafetyHookMid g_iconHook;
std::atomic<bool> g_on{true};
std::atomic<bool> g_sampling{false};
std::atomic<uint64_t> g_draws{0}, g_corrected{0};
std::atomic<DWORD> g_collectThread{0};  // the thread inside a sampled minimap draw (0 = none)

std::mutex g_moveMutex;
double g_moveK = 1, g_moveX = 0, g_moveY = 0;  // SetMove (g_moveMutex)

std::mutex g_sampleMutex;
Sample g_last;      // last finished sample (g_sampleMutex)
Sample g_building;  // the draw being sampled (only the drawing thread, while g_collectThread is it)

int g_loggedW = 0, g_loggedH = 0;  // drawing thread only
double g_loggedK = 1, g_loggedX = 0, g_loggedY = 0;
bool g_loggedBad = false;

template <class T>
T& At(void* p, int off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off);
}

// ---- guarded game reads (no C++ objects in these: SEH)
bool ReadFields(void* self, ml::Fields& f) {
    __try {
        f.radiusOffset = At<float>(self, kRadiusOffset);
        f.mapRadius = At<float>(self, kMapRadius);
        f.offX = At<float>(self, kOffX);
        f.offY = At<float>(self, kOffY);
        f.radius = At<float>(self, kRadius);
        f.x = At<float>(self, kX);
        f.y = At<float>(self, kY);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WindowSize(void* self, float (&wh)[2]) {
    __try {
        wh[0] = wh[1] = 0;
        auto fn = reinterpret_cast<void(__fastcall*)(void*, float*)>((*reinterpret_cast<void***>(self))[kVtSize / 8]);
        fn(self, wh);
        return wh[0] >= 64 && wh[1] >= 64 && wh[0] < 65536 && wh[1] < 65536;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The canvas' top matrix (its transform stack: data +0x10, count +0x18, 3x3 floats each); identity when empty.
bool TopMatrix(void* canvas, float (&m)[6]) {
    __try {
        int n = At<int32_t>(canvas, 0x18);
        if (n <= 0) {
            const float id[6] = {1, 0, 0, 0, 1, 0};
            std::memcpy(m, id, sizeof m);
            return true;
        }
        auto data = At<const float*>(canvas, 0x10);
        std::memcpy(m, data + 9 * (n - 1), sizeof m);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Write(void* self, const ml::Placement& p) {
    At<float>(self, kRadiusOffset) = p.radiusOffset;
    At<float>(self, kRadius) = p.radius;
    At<float>(self, kX) = p.x;
    At<float>(self, kY) = p.y;
}

void LogSize(int w, int h, bool fix, const ml::Placement& game, const ml::Placement& want, double mk, double mx, double my) {
    bool moved = !(mk == 1 && mx == 0 && my == 0);
    if (w == g_loggedW && h == g_loggedH && mk == g_loggedK && mx == g_loggedX && my == g_loggedY) return;
    g_loggedW = w, g_loggedH = h, g_loggedK = mk, g_loggedX = mx, g_loggedY = my;
    ml::Circle g = ml::PassCircle(game), n = ml::PassCircle(want);
    if (fix)
        logger::Info("Minimap: {}x{}: markers placed on the minimap (ring at {:.0f},{:.0f} r {:.0f} px; the game's at "
                     "{:.0f},{:.0f} r {:.0f}: {})",
                     w, h, n.x, n.y, n.r, g.x, g.y, g.r,
                     moved ? std::format("minimap moved: scale {:.0f}%, offset {:.1f},{:.1f} stage units", mk * 100, mx, my)
                     : ml::Wide(w, h) ? std::string("wider than 16:9")
                                      : std::string("made for the size the game started at (live resolution change)"));
    else
        logger::Info("Minimap: {}x{}: the game's marker placement is used (ring at {:.0f},{:.0f} r {:.0f} px)", w, h, g.x,
                     g.y, g.r);
}

void __fastcall DrawDetour(void* self, void* canvas) {
    g_draws.fetch_add(1, std::memory_order_relaxed);
    bool on = g_on.load(std::memory_order_relaxed), sampling = g_sampling.load(std::memory_order_relaxed);
    ml::Fields f;
    ml::Placement game, want;
    float wh[2] = {};
    bool fix = false, have = false;
    double mk = 1, mx = 0, my = 0;
    GetMove(mk, mx, my);
    if ((on || sampling) && self && ReadFields(self, f) && WindowSize(self, wh)) {
        have = true;
        game = ml::Of(f);
        if (ml::Correct(f, wh[0], wh[1], want, mk, mx, my)) {
            fix = ml::Differs(game, want);
            if (on) LogSize(static_cast<int>(wh[0]), static_cast<int>(wh[1]), fix, game, want, mk, mx, my);
        } else if (f.radius != 0 && !g_loggedBad) {  // radius 0: not initialised yet (the draw draws nothing then)
            g_loggedBad = true;
            logger::Info("Minimap: unexpected minimap values (MapRadius {}, radius {}), the game's placement is used",
                         f.mapRadius, f.radius);
        }
        fix = fix && on;
    }
    if (sampling && have) {
        g_building = Sample{};
        g_building.frame = framelimiter::Frame();
        g_building.w = static_cast<int>(wh[0]);
        g_building.h = static_cast<int>(wh[1]);
        g_building.corrected = fix;
        g_building.moveK = mk, g_building.moveX = mx, g_building.moveY = my;
        g_building.game = game;
        g_building.used = fix ? want : game;
        g_building.fields = f;
        if (canvas) TopMatrix(canvas, g_building.base);
        const float* b = g_building.base;
        ml::Circle c = ml::PassCircle(g_building.used);
        g_building.cx = b[0] * c.x + b[1] * c.y + b[2];
        g_building.cy = b[3] * c.x + b[4] * c.y + b[5];
        g_building.ring = c.r * b[0];
        g_collectThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    }
    if (fix) {
        Write(self, want);
        g_corrected.fetch_add(1, std::memory_order_relaxed);
    }
    g_drawHook.call<void>(self, canvas);
    if (fix) Write(self, game);
    if (sampling && have) {
        g_collectThread.store(0, std::memory_order_relaxed);
        std::lock_guard lock(g_sampleMutex);
        g_last = g_building;
    }
}

// Base MapTileIcon HUD draw, at the translate to the icon's place (probe only).
void OnIconPos(safetyhook::Context& ctx) {
    DWORD t = g_collectThread.load(std::memory_order_relaxed);
    if (!t || t != GetCurrentThreadId()) return;
    Sample& s = g_building;
    if (!s.map) s.map = reinterpret_cast<void*>(ctx.rsi);  // vtbl[0x250]'s map argument (r8 -> rsi)
    if (s.markers >= kMaxMarkers) {
        ++s.dropped;
        return;
    }
    float m[6];
    __try {
        std::memcpy(m, reinterpret_cast<const float*>(ctx.rcx), sizeof m);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    float x = ctx.xmm8.f32[0], y = ctx.xmm9.f32[0];
    Marker& k = s.m[s.markers++];
    k.x = m[0] * x + m[1] * y + m[2];
    k.y = m[3] * x + m[4] * y + m[5];
    k.outOfRange = (ctx.r15 & 0xFF) != 0;
}
}  // namespace

void SetMove(double k, double tx, double ty) {
    if (!(k > 0) || !std::isfinite(k) || !std::isfinite(tx) || !std::isfinite(ty)) k = 1, tx = ty = 0;
    std::lock_guard lock(g_moveMutex);
    g_moveK = k, g_moveX = tx, g_moveY = ty;
}

void GetMove(double& k, double& tx, double& ty) {
    std::lock_guard lock(g_moveMutex);
    k = g_moveK, tx = g_moveX, ty = g_moveY;
}

void SetMarkerFix(bool on) {
    if (g_on.exchange(on) != on) logger::Info("Minimap: marker placement fix {} (test probe)", on ? "on" : "off");
}
bool MarkerFix() { return g_on.load(); }

void SetSampling(bool on) {
    if (on && !g_iconHook) {
        if (uintptr_t at = memory::Resolve(patches::kMinimapIconPos))
            g_iconHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnIconPos);
        logger::Info("Minimap: marker place reader {}", g_iconHook ? "installed (probe)" : "NOT installed (probe: circle only)");
    }
    g_sampling = on;
}

bool LastSample(Sample& out) {
    std::lock_guard lock(g_sampleMutex);
    if (!g_last.frame) return false;
    out = g_last;
    return true;
}

uint64_t Draws() { return g_draws.load(); }
uint64_t CorrectedDraws() { return g_corrected.load(); }

void Install() {
    uintptr_t at = memory::Resolve(patches::kMinimapDraw);
    if (!at) {
        logger::Write("Minimap: marker placement NOT applied (HudMinimap draw not found)");
        return;
    }
    hooks::Inline(g_drawHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&DrawDetour));
    if (!g_drawHook) {
        logger::Write("Minimap: marker placement NOT applied (hook failed)");
        return;
    }
    logger::Write("Minimap: installed (markers placed on the minimap at any aspect ratio)");
}
}  // namespace fixes::minimap
