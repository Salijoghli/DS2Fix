// Map waypoint: a red marker the player places with a right click on the world map (input in worldmap.cpp). It
// shows on the full map and on the minimap, drawn by the game's own map icon code so it looks like the quest
// markers (it is the primary quest marker's circle, tinted red).
//
// How the game draws map icons (v1.0 Steam exe):
//   The map object (DSMapManager, shared by full map and minimap) renders both through one view function
//   (0x140918B38). It sets up the camera, stores the view-projection matrix at +0x120, draws the map tiles
//   (layers 0/1 in world space), then switches to the icon pass (+0x160 = 1, identity matrices) and draws icon
//   layers and the list at +0x70 by calling each icon's vtbl[0x248](icon, dt, map). Icons are MapTileIcon
//   objects (MapTileIconObjective etc. derive from it); vtbl[0x248] animates the icon and calls the map's quad
//   drawer (0x140919E94), which projects the icon position (+0xD0, z replaced by level +0x98 * params FloorHeight)
//   with +0x120 and draws a quad of fixed pixel size (+0x110/+0x114) with its material (+0x188), tinted by
//   +0x170 * +0x190 (RGBA).
//   The game builds its own fixed icons (player indicator, crosshair) the same way DS2Fix does: create a
//   MapTileIcon by class name (0x1405E45C0) and draw it with vtbl[0x248] from the map's draw code.
//
// The minimap is different: its picture is that render, shown by the HudMinimap flash control through a circular
// mask. Quest markers (gold primary, blue secondary), Dust, Death's crow and the other "indicator" icons (map
// layer 3 and the +0x70 list) are NOT drawn into the minimap picture (MapParams +0x12 RenderTextureIndicators is
// off for the minimap, on for the full map). They are drawn in a second, HUD-space pass on top of the picture:
//   HudMinimap draw (0x140289688) pushes a canvas transform to the minimap centre (MapOffset, scaled) and calls
//   the map's HUD icon pass (0x140919730) with the scaled MapRadius and RadiusOffset (HudMinimap +0x1C4/+0x1A0).
//   That pass computes ring radius = MapRadius / 2 + RadiusOffset (pixels) and the minimap view matrix (map
//   rotation, centre), then draws each indicator icon with vtbl[0x250](icon, dt, map, canvas, &matrix, radius).
//   The base MapTileIcon vtbl[0x250] (0x14096928c) maps the icon's world position to pixels (half the view width
//   = the ring radius), and if it is farther than the radius, puts it ON the ring in its direction (and passes
//   an "outside" flag to vtbl[0x288], which objective icons use for their halo). In range it draws it at its
//   place inside the circle. Objective icons first move their position along the path to the target
//   (0x14038dbd4, MapParams ConstrainWaypointsToRadius); a plain MapTileIcon just uses its position.
//   (Min/MaxOutsiderRadius in the exe are combat AI properties, unrelated.)
//
// DS2Fix creates one MapTileIcon (not added to the world or the map's lists, so the game never touches it),
// gives it the primary quest marker texture ("icon_quest", from the ui_core/maptileicon_primaryobjective
// template) and a tint, and draws it like the game draws its markers:
//   - full map: right after the game's icons in the map render (mid hook after the +0x70 list; rdi = map,
//     esi = shown level, xmm10 = dt, [rsp+0x30] = MapParams), with vtbl[0x248];
//   - minimap: in the HUD icon pass right after the +0x70 list (rbx = map, rsi = canvas, xmm8 = dt, xmm6 = ring
//     radius, [rsp+0x30] = view matrix, r12d = level), with vtbl[0x250], so out of range it sits on the ring like
//     the gold quest marker (no halo: that is drawn by MapTileIconObjective's own vtbl[0x288]).
//   If the HUD pass hook is missing or fails, or it hasn't run for a while although the minimap is rendered, the
//   minimap falls back to drawing into the minimap picture (only visible in range; clamped to kMinimapEdge).
//
// Colour: both passes use the icon's MulColor (+0x170, the tint) * fade colour (+0x190) as a float vertex colour
// that multiplies the texture. The full map quad drawer additionally multiplies it by the map's NonVisitedMulColor
// (DSMapManager +0x20, a MapManager property) unless the tile's Visited flag is set (MapTile +0xF4 bit 2; bit 1 is
// Revealed, 8 TransientTile, 0x10 Overworld); the HUD pass (vtbl[0x288], 0x140969de0) never does. The marker was
// created without flags, so on the world map its colour was dimmed by NonVisitedMulColor and differed from the
// minimap. It is now Revealed and Visited, so both show tint * texture, the same as the legend icon (colour
// transform multipliers = tint on the same gold quest art).

#include "fixes/waypoint.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::waypoint {
namespace {
// Map object (DSMapManager) fields.
constexpr int kMapIsMinimap = 0x10;   // byte: 0 = full map
constexpr int kMapViewProj = 0x120;   // float[16], row-major, row vectors (p * M)
constexpr int kMapIconPass = 0x160;   // int: 1 while icons are drawn in screen space
constexpr int kMapNonVisitedMul = 0x20;  // float RGBA: full map icon colour multiplier for tiles not Visited
constexpr int kParamsFloorHeight = 0x2C;  // MapParams: z per level
// MapTileIcon fields (from its constructor 0x14096909C and draw code).
constexpr int kTileLevel = 0x98;      // int
constexpr int kTilePos = 0xD0;        // float x, y, z
constexpr int kTileFlags = 0xF4;      // byte: 1 Revealed, 2 Visited, 8 TransientTile, 0x10 Overworld
constexpr uint8_t kTileRevealed = 1, kTileVisited = 2;
constexpr int kTilePackage = 0x100;   // Name: texture package ("ui_core")
constexpr int kTileTexture = 0x108;   // Name (64-bit hash), in package +0x100 ("ui_core")
constexpr int kTileSize = 0x110;      // float w, h (current), +0x118 base size it's reset to each frame
constexpr int kTilePulse = 0x128;     // bytes: size pulse on/off
constexpr int kTileBlinkRate = 0x140; // float: 0 = no blinking
constexpr int kTileTint = 0x170;      // float RGBA
constexpr int kTileMaterial = 0x188;  // material, null if the texture didn't load
constexpr int kTileColor = 0x190;     // float RGBA (fade-in animation target)
constexpr int kTileFadeTime = 0x1C0;  // float: fade-in clock (done once past the map's fade time)
constexpr int kTileFadeDone = 0x1D0;  // byte: fade-out callback
constexpr int kVtDraw = 0x248;        // (icon, float dt, map)
constexpr int kVtDrawHud = 0x250;     // (icon, float dt, map, canvas, const Matrix* view, float ringRadius)
constexpr int kVtLoadTexture = 0x298; // (icon): material from package +0x100, texture +0x108

constexpr const char* kTextureName = "icon_quest";  // the primary (gold) quest marker
// Colours: tints multiplied with the gold quest circle (roughly r 0.9, g 0.7, b 0.2), so values go above 1,
// especially blue. [Waypoint] Color picks one.
struct Tint {
    const wchar_t* name;
    float rgb[3];
};
constexpr Tint kTints[] = {
    {L"Red", {1.8f, 0.42f, 0.38f}},  {L"Orange", {1.6f, 0.9f, 0.3f}},  {L"Yellow", {1.3f, 1.4f, 0.5f}},
    {L"Green", {0.4f, 1.5f, 0.6f}},  {L"Cyan", {0.3f, 1.4f, 4.0f}},    {L"Blue", {0.35f, 0.7f, 4.5f}},
    {L"Purple", {1.3f, 0.4f, 4.0f}}, {L"Pink", {1.8f, 0.6f, 3.0f}},    {L"White", {1.3f, 1.5f, 4.5f}},
};
std::atomic<int> g_tint{0};  // index into kTints
constexpr float kIconSize = kMarkerSize;  // MapTileIcon default, same as the quest markers
// Fallback only (HUD pass unavailable): out-of-range marker drawn into the minimap picture at this normalized
// radius. Edge-clamped markers in the picture were never seen in game, so this is a last resort.
constexpr float kMinimapEdge = 0.82f;
// The fallback is used once the minimap has rendered this many times AND this long without a HUD pass draw (a count
// alone is only 0.125 s at 240 fps; time alone would trip on the first render after a long pause).
constexpr int kHudStaleRenders = 30;
constexpr double kHudStaleSeconds = 0.5;

using NameCtor_t = uint64_t*(__fastcall*)(uint64_t* out, const char* s, bool flag);
using CreateTile_t = void**(__fastcall*)(void** out, const uint64_t* className);
using IconFn_t = void(__fastcall*)(void* icon);
using IconDraw_t = void(__fastcall*)(void* icon, float dt, void* map);
using IconDrawHud_t = void(__fastcall*)(void* icon, float dt, void* map, void* canvas, const void* view, float radius);

NameCtor_t g_nameCtor = nullptr;
CreateTile_t g_createTile = nullptr;
SafetyHookMid g_drawHook;
SafetyHookMid g_hudHook;

std::atomic<bool> g_active{false};
std::atomic<void*> g_map{nullptr};
std::atomic<float> g_x{0}, g_y{0};

std::vector<IconPassListener> g_iconListeners;  // other modules drawing their own icons on the full map
std::atomic<unsigned long long> g_lastFullPass{0};  // GetTickCount64 of the last full-map icon pass with map data

void* g_tile = nullptr;  // our MapTileIcon (one reference held for the session)
bool g_failed = false;   // creating or drawing it failed: waypoint drawing is off
bool g_loggedFull = false, g_loggedMini = false, g_loggedFallback = false, g_loggedBadRadius = false;
int g_loggedFullTint = -1, g_loggedMiniTint = -1;  // colour last logged per view
bool g_hudFailed = false;   // the HUD pass draw failed: the minimap uses the fallback
int g_rendersSinceHud = 0;  // minimap renders since the HUD pass last drew the marker
double g_lastHudDraw = 0;   // timing::Seconds() of that draw

template <class T>
T& At(void* p, int off) {
    return *reinterpret_cast<T*>(static_cast<uint8_t*>(p) + off);
}
void* Vfn(void* obj, int off) { return (*reinterpret_cast<void***>(obj))[off / 8]; }

bool InModule(const void* p) {
    auto base = memory::ModuleBase();
    auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto a = reinterpret_cast<uintptr_t>(p);
    return a >= base && a < base + nt->OptionalHeader.SizeOfImage;
}

// Creates the marker icon. Plain data only (SEH below).
void* CreateTileRaw() {
    static uint64_t className = 0, texture = 0;
    if (!className) g_nameCtor(&className, "MapTileIcon", false);
    if (!texture) g_nameCtor(&texture, kTextureName, false);
    void* tile = nullptr;
    g_createTile(&tile, &className);  // returns a new reference (or null)
    if (!tile) return nullptr;
    void** vt = *reinterpret_cast<void***>(tile);
    if (!InModule(vt) || !InModule(vt[kVtDraw / 8]) || !InModule(vt[kVtLoadTexture / 8])) return nullptr;
    At<uint64_t>(tile, kTileTexture) = texture;
    for (int i = 0; i < 2; ++i) At<float>(tile, kTileSize + 4 * i) = At<float>(tile, kTileSize + 8 + 4 * i) = kIconSize;
    At<uint16_t>(tile, kTilePulse) = 0;
    At<float>(tile, kTileBlinkRate) = 0;
    for (int i = 0; i < 4; ++i) {
        At<float>(tile, kTileTint + 4 * i) = 1.0f;  // set per draw from the chosen colour
        At<float>(tile, kTileColor + 4 * i) = 1.0f;
    }
    At<float>(tile, kTileFadeTime) = 1e9f;  // no fade-in
    // Visited: the full map doesn't multiply the colour by the map's NonVisitedMulColor (the minimap HUD pass never
    // does), so both show the same colour.
    At<uint8_t>(tile, kTileFlags) |= kTileRevealed | kTileVisited;
    At<uint8_t>(tile, kTileFadeDone) = 0;
    reinterpret_cast<IconFn_t>(Vfn(tile, kVtLoadTexture))(tile);
    return tile;
}

// A MapTileIcon showing `texture` from `package`, `size` pixels square. Plain data only (SEH in CreateIcon).
void* CreateIconRaw(const char* package, const char* texture, float size) {
    uint64_t className = 0, pkg = 0, tex = 0;
    g_nameCtor(&className, "MapTileIcon", false);
    g_nameCtor(&pkg, package, false);
    g_nameCtor(&tex, texture, false);
    void* tile = nullptr;
    g_createTile(&tile, &className);
    if (!tile) return nullptr;
    void** vt = *reinterpret_cast<void***>(tile);
    if (!InModule(vt) || !InModule(vt[kVtDraw / 8]) || !InModule(vt[kVtLoadTexture / 8])) return nullptr;
    At<uint64_t>(tile, kTilePackage) = pkg;
    At<uint64_t>(tile, kTileTexture) = tex;
    for (int i = 0; i < 2; ++i) At<float>(tile, kTileSize + 4 * i) = At<float>(tile, kTileSize + 8 + 4 * i) = size;
    At<uint16_t>(tile, kTilePulse) = 0;
    At<float>(tile, kTileBlinkRate) = 0;
    for (int i = 0; i < 4; ++i) {
        At<float>(tile, kTileTint + 4 * i) = 1.0f;
        At<float>(tile, kTileColor + 4 * i) = 1.0f;
    }
    At<float>(tile, kTileFadeTime) = 1e9f;
    At<uint8_t>(tile, kTileFlags) |= kTileRevealed | kTileVisited;
    At<uint8_t>(tile, kTileFadeDone) = 0;
    reinterpret_cast<IconFn_t>(Vfn(tile, kVtLoadTexture))(tile);
    return tile;
}

bool CreateTileSafe(void*& tile) {
    __try {
        tile = CreateTileRaw();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void PlaceTile(void* tile, float x, float y, int level) {
    auto pos = &At<float>(tile, kTilePos);
    pos[0] = x;
    pos[1] = y;
    pos[2] = 0;  // the quad drawer uses the level's height instead; the HUD pass only uses x, y
    At<int>(tile, kTileLevel) = level;
    const float* rgb = kTints[g_tint.load(std::memory_order_relaxed)].rgb;
    for (int i = 0; i < 3; ++i) At<float>(tile, kTileTint + 4 * i) = rgb[i];
}

// The colour a draw used, read back from the tile (and the map / canvas multiplier), for the log. Plain data only.
struct DrawColor {
    float tint[4], fade[4], extra[4];
    int flags;
    bool extraValid;
};

bool ReadFullColorSafe(void* tile, void* map, DrawColor& c) {
    __try {
        for (int i = 0; i < 4; ++i) {
            c.tint[i] = At<float>(tile, kTileTint + 4 * i);
            c.fade[i] = At<float>(tile, kTileColor + 4 * i);
            c.extra[i] = At<float>(map, kMapNonVisitedMul + 4 * i);
        }
        c.flags = At<uint8_t>(tile, kTileFlags);
        c.extraValid = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The HUD canvas's colour stack (+0x20 entries of 32 bytes: colour, multiplier; count +0x28): the top multiplier.
bool ReadHudColorSafe(void* tile, void* canvas, DrawColor& c) {
    __try {
        for (int i = 0; i < 4; ++i) {
            c.tint[i] = At<float>(tile, kTileTint + 4 * i);
            c.fade[i] = At<float>(tile, kTileColor + 4 * i);
        }
        c.flags = At<uint8_t>(tile, kTileFlags);
        int n = At<int>(canvas, 0x28);
        auto entries = At<uint8_t*>(canvas, 0x20);
        c.extraValid = n > 0 && n < 256 && entries;
        for (int i = 0; i < 4; ++i) c.extra[i] = c.extraValid ? At<float>(entries + (n - 1) * 32, 0x10 + 4 * i) : 1.0f;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string TintName() {
    std::string n;
    for (const wchar_t* w = kTints[g_tint.load(std::memory_order_relaxed)].name; *w; ++w) n += static_cast<char>(*w);
    return n;
}

void LogColor(const char* view, const DrawColor& c, const char* extraName, bool extraApplies) {
    float out[3];
    for (int i = 0; i < 3; ++i) out[i] = c.tint[i] * c.fade[i] * (extraApplies ? c.extra[i] : 1.0f);
    logger::Info("Waypoint: {} colour {}: tint {:.2f} {:.2f} {:.2f} {:.2f} x fade {:.2f} {:.2f} {:.2f} {:.2f}, "
                 "flags 0x{:02X}; {} {:.2f} {:.2f} {:.2f} {:.2f} ({}) -> texture x {:.2f} {:.2f} {:.2f}",
                 view, TintName(), c.tint[0], c.tint[1], c.tint[2], c.tint[3], c.fade[0], c.fade[1], c.fade[2],
                 c.fade[3], c.flags, extraName, c.extra[0], c.extra[1], c.extra[2], c.extra[3],
                 extraApplies ? "applied" : "not applied", out[0], out[1], out[2]);
}

bool DrawSafe(void* tile, void* map, float x, float y, int level, float dt) {
    __try {
        PlaceTile(tile, x, y, level);
        reinterpret_cast<IconDraw_t>(Vfn(tile, kVtDraw))(tile, dt, map);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool DrawHudSafe(void* tile, void* map, void* canvas, const void* view, float radius, float x, float y, int level,
                 float dt) {
    __try {
        PlaceTile(tile, x, y, level);
        reinterpret_cast<IconDrawHud_t>(Vfn(tile, kVtDrawHud))(tile, dt, map, canvas, view, radius);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Creates the marker on first use. False if it can't be drawn now (if creation failed, waypoint display is off).
bool EnsureTile() {
    if (!g_tile) {
        void* tile = nullptr;
        if (!CreateTileSafe(tile) || !tile) {
            g_failed = true;
            logger::Write("Waypoint: could not create the map marker, waypoint display is off");
            return false;
        }
        g_tile = tile;
        logger::Info("Waypoint: marker created (texture {})", At<void*>(tile, kTileMaterial) ? "loaded" : "MISSING");
    }
    return At<void*>(g_tile, kTileMaterial) != nullptr;  // the quad drawers need a material
}

// Minimap: if (x, y) projects outside the minimap circle, moves it to the edge in the same direction. Returns
// false if the point can't be placed (degenerate matrix).
bool ClampToMinimap(const float* m, float z, float& x, float& y) {
    float cx = x * m[0] + y * m[4] + z * m[8] + m[12];
    float cy = x * m[1] + y * m[5] + z * m[9] + m[13];
    float cw = x * m[3] + y * m[7] + z * m[11] + m[15];
    float u, v;
    if (cw > 1e-6f) {
        u = cx / cw;
        v = cy / cw;
        if (u * u + v * v <= kMinimapEdge * kMinimapEdge) return true;
    } else {  // behind the camera (only possible with a tilted minimap): just keep the direction
        u = cx;
        v = cy;
    }
    float r = std::sqrt(u * u + v * v);
    if (r < 1e-6f) return false;
    u *= kMinimapEdge / r;
    v *= kMinimapEdge / r;
    // Solve p * M = (u, v) * w for p = (x, y, z, 1) with z fixed: two linear equations in x and y.
    float a = m[0] - u * m[3], b = m[4] - u * m[7], e = u * (z * m[11] + m[15]) - (z * m[8] + m[12]);
    float c = m[1] - v * m[3], d = m[5] - v * m[7], f = v * (z * m[11] + m[15]) - (z * m[9] + m[13]);
    float det = a * d - b * c;
    if (std::abs(det) < 1e-12f) return false;
    x = (e * d - b * f) / det;
    y = (a * f - e * c) / det;
    return std::isfinite(x) && std::isfinite(y);
}

bool CallListenersSafe(IconPassListener fn, void* map, int level, float dt) {
    __try {
        fn(map, level, dt);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Right after the game drew the map's icons (both full map and minimap).
void OnIconsDrawn(safetyhook::Context& ctx) {
    void* map = reinterpret_cast<void*>(ctx.rdi);
    if (At<uint8_t>(map, kMapIsMinimap) == 0 && At<int>(map, kMapIconPass) == 1)
        g_lastFullPass.store(GetTickCount64(), std::memory_order_relaxed);
    if (!g_iconListeners.empty() && At<uint8_t>(map, kMapIsMinimap) == 0 && At<int>(map, kMapIconPass) == 1) {
        for (auto& fn : g_iconListeners) {
            if (fn && !CallListenersSafe(fn, map, static_cast<int>(ctx.rsi), ctx.xmm10.f32[0])) {
                fn = nullptr;
                logger::Write("Waypoint: exception in a map icon listener; that listener is off");
            }
        }
    }
    if (!g_active.load(std::memory_order_relaxed) || g_failed) return;
    bool full = At<uint8_t>(map, kMapIsMinimap) == 0;
    if (map != g_map.load(std::memory_order_relaxed)) {
        if (full) {  // the map object is per area: the full map showing another one means a new area
            Clear();
            logger::Write("Waypoint: cleared (new area)");
        } else if (!g_loggedMini) {  // should not happen (one map object draws both); don't guess, just skip
            g_loggedMini = true;
            logger::Write("Waypoint: the minimap uses a different map object, not drawn there");
        }
        return;
    }
    if (At<int>(map, kMapIconPass) != 1) return;  // no map data for this view: icons weren't drawn
    auto params = *reinterpret_cast<uint8_t**>(ctx.rsp + 0x30);
    if (!params) return;
    int level = static_cast<int>(ctx.rsi);
    if (!full) {
        // The minimap marker is drawn by the HUD pass (OnHudIcons) as long as that runs.
        if (g_hudHook && !g_hudFailed &&
            (++g_rendersSinceHud <= kHudStaleRenders || timing::Seconds() - g_lastHudDraw < kHudStaleSeconds))
            return;
        if (!g_loggedFallback) {
            g_loggedFallback = true;
            logger::Write("Waypoint: minimap HUD pass not available, marker drawn inside the minimap picture instead");
        }
    }
    float x = g_x.load(std::memory_order_relaxed), y = g_y.load(std::memory_order_relaxed);
    float z = static_cast<float>(level) * At<float>(params, kParamsFloorHeight);
    if (!full && !ClampToMinimap(&At<float>(map, kMapViewProj), z, x, y)) return;

    if (!EnsureTile()) return;
    if (!DrawSafe(g_tile, map, x, y, level, ctx.xmm10.f32[0])) {
        g_failed = true;
        logger::Write("Waypoint: drawing the marker failed, waypoint display is off");
        return;
    }
    if (full && !g_loggedFull) {
        g_loggedFull = true;
        logger::Info("Waypoint: drawn on the full map");
    }
    int tint = g_tint.load(std::memory_order_relaxed);
    int& logged = full ? g_loggedFullTint : g_loggedMiniTint;
    if (logged != tint) {
        logged = tint;
        DrawColor c{};
        if (ReadFullColorSafe(g_tile, map, c))
            LogColor(full ? "full map" : "minimap picture (fallback)", c, "map NonVisitedMulColor",
                     !(c.flags & kTileVisited));
    }
}

// The map's HUD icon pass for the minimap, right after the game drew its indicator icons (quest markers etc.).
void OnHudIcons(safetyhook::Context& ctx) {
    if (!g_active.load(std::memory_order_relaxed) || g_failed || g_hudFailed) return;
    void* map = reinterpret_cast<void*>(ctx.rbx);
    if (map != g_map.load(std::memory_order_relaxed)) return;  // another area's map: the full map clears it
    void* canvas = reinterpret_cast<void*>(ctx.rsi);
    float radius = ctx.xmm6.f32[0];
    if (!canvas || !(radius > 4.0f && radius < 4096.0f)) {
        if (!g_loggedBadRadius) {
            g_loggedBadRadius = true;
            logger::Info("Waypoint: unexpected minimap HUD pass state (ring radius {}), not drawn there", radius);
        }
        return;
    }
    if (!EnsureTile()) return;
    float x = g_x.load(std::memory_order_relaxed), y = g_y.load(std::memory_order_relaxed);
    if (!DrawHudSafe(g_tile, map, canvas, reinterpret_cast<const void*>(ctx.rsp + 0x30), radius, x, y,
                     static_cast<int>(ctx.r12), ctx.xmm8.f32[0])) {
        g_hudFailed = true;
        logger::Write("Waypoint: drawing on the minimap HUD failed, falling back to the minimap picture");
        return;
    }
    g_rendersSinceHud = 0;
    g_lastHudDraw = timing::Seconds();
    if (!g_loggedMini) {
        g_loggedMini = true;
        logger::Info("Waypoint: drawn on the minimap (HUD pass, ring radius {:.1f} px)", radius);
    }
    int tint = g_tint.load(std::memory_order_relaxed);
    if (g_loggedMiniTint != tint) {
        g_loggedMiniTint = tint;
        DrawColor c{};
        if (ReadHudColorSafe(g_tile, canvas, c))
            LogColor("minimap HUD", c, c.extraValid ? "canvas multiplier" : "canvas multiplier (unread)", true);
    }
}
}  // namespace

void Set(void* map, float x, float y) {
    g_x = x;
    g_y = y;
    g_map = map;
    g_active = true;
}

void Clear() { g_active = false; }
unsigned long long LastFullIconPass() { return g_lastFullPass.load(std::memory_order_relaxed); }

bool Get(void*& map, float& x, float& y) {
    if (!g_active) return false;
    map = g_map;
    x = g_x;
    y = g_y;
    return true;
}

int TintIndex() { return g_tint.load(std::memory_order_relaxed); }

void TintRgb(float rgb[3]) {
    const float* t = kTints[TintIndex()].rgb;
    for (int i = 0; i < 3; ++i) rgb[i] = t[i];
}

void Reload() {
    std::wstring c = config::GetString(L"Waypoint", L"Color");
    int pick = 0;
    for (int i = 0; i < static_cast<int>(std::size(kTints)); ++i)
        if (_wcsicmp(c.c_str(), kTints[i].name) == 0) pick = i;
    g_tint = pick;
}

void AddIconPassListener(IconPassListener fn) {
    if (fn) g_iconListeners.push_back(fn);
}

void* CreateIcon(const char* package, const char* texture, float size) {
    if (!g_nameCtor || !g_createTile) return nullptr;
    __try {
        return CreateIconRaw(package, texture, size);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool IconLoaded(void* icon) {
    if (!icon) return false;
    __try {
        return At<void*>(icon, kTileMaterial) != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool DrawIcon(void* icon, void* map, float x, float y, int level, const float rgba[4], float dt, float size) {
    if (!icon || !map) return false;
    __try {
        if (size > 0)  // current and base size (the draw resets the current one to the base each frame)
            for (int i = 0; i < 2; ++i) At<float>(icon, kTileSize + 4 * i) = At<float>(icon, kTileSize + 8 + 4 * i) = size;
        auto pos = &At<float>(icon, kTilePos);
        pos[0] = x;
        pos[1] = y;
        pos[2] = 0;
        At<int>(icon, kTileLevel) = level;
        for (int i = 0; i < 4; ++i) At<float>(icon, kTileTint + 4 * i) = rgba[i];
        reinterpret_cast<IconDraw_t>(Vfn(icon, kVtDraw))(icon, dt, map);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Install() {
    Reload();
    uintptr_t draw = memory::Resolve(patches::kWaypointDraw), create = memory::Resolve(patches::kMapTileCreate);
    uintptr_t hud = memory::Resolve(patches::kWaypointHud);
    if (!draw || !create) {
        logger::Write("Waypoint: NOT applied");
        return;
    }
    g_nameCtor = reinterpret_cast<NameCtor_t>(memory::RelTarget(create + 0x11, 1, 5));
    g_createTile = reinterpret_cast<CreateTile_t>(memory::RelTarget(create + 0x2E, 1, 5));
    g_drawHook = safetyhook::create_mid(reinterpret_cast<void*>(draw), OnIconsDrawn);
    if (!g_drawHook) {
        logger::Write("Waypoint: failed to create hook");
        return;
    }
    if (hud) g_hudHook = safetyhook::create_mid(reinterpret_cast<void*>(hud), OnHudIcons);
    if (!g_hudHook) logger::Write("Waypoint: minimap HUD pass hook NOT applied, minimap uses the fallback");
    logger::Write("Waypoint: installed (right click on the world map places a marker, shown on the map and minimap)");
}
}  // namespace fixes::waypoint
