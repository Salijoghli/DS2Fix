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
// DS2Fix creates one MapTileIcon (not added to the world or the map's lists, so the game never touches it),
// gives it the primary quest marker texture ("icon_quest", from the ui_core/maptileicon_primaryobjective
// template) and a red tint, and draws it right after the game's icons (mid hook after the +0x70 list; rdi =
// map, esi = shown level, xmm10 = dt, [rsp+0x30] = MapParams). On the minimap a waypoint out of range is moved
// to the minimap's edge in its direction (computed with the view-projection matrix), so it acts as a compass.

#include "fixes/waypoint.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::waypoint {
namespace {
// Map object (DSMapManager) fields.
constexpr int kMapIsMinimap = 0x10;   // byte: 0 = full map
constexpr int kMapViewProj = 0x120;   // float[16], row-major, row vectors (p * M)
constexpr int kMapIconPass = 0x160;   // int: 1 while icons are drawn in screen space
constexpr int kParamsFloorHeight = 0x2C;  // MapParams: z per level
// MapTileIcon fields (from its constructor 0x14096909C and draw code).
constexpr int kTileLevel = 0x98;      // int
constexpr int kTilePos = 0xD0;        // float x, y, z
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
constexpr float kIconSize = 48.0f;    // MapTileIcon default, same as the quest markers
constexpr float kMinimapEdge = 0.95f;  // minimap: out-of-range marker sits on the ring, like the quest marker (beyond ~1 it is cut off)

using NameCtor_t = uint64_t*(__fastcall*)(uint64_t* out, const char* s, bool flag);
using CreateTile_t = void**(__fastcall*)(void** out, const uint64_t* className);
using IconFn_t = void(__fastcall*)(void* icon);
using IconDraw_t = void(__fastcall*)(void* icon, float dt, void* map);

NameCtor_t g_nameCtor = nullptr;
CreateTile_t g_createTile = nullptr;
SafetyHookMid g_drawHook;

std::atomic<bool> g_active{false};
std::atomic<void*> g_map{nullptr};
std::atomic<float> g_x{0}, g_y{0};

void* g_tile = nullptr;  // our MapTileIcon (one reference held for the session)
bool g_failed = false;   // creating or drawing it failed: waypoint drawing is off
bool g_loggedFull = false, g_loggedMini = false;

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

bool DrawSafe(void* tile, void* map, float x, float y, int level, float dt) {
    __try {
        auto pos = &At<float>(tile, kTilePos);
        pos[0] = x;
        pos[1] = y;
        pos[2] = 0;  // the quad drawer uses the level's height instead
        At<int>(tile, kTileLevel) = level;
        const float* rgb = kTints[g_tint.load(std::memory_order_relaxed)].rgb;
        for (int i = 0; i < 3; ++i) At<float>(tile, kTileTint + 4 * i) = rgb[i];
        reinterpret_cast<IconDraw_t>(Vfn(tile, kVtDraw))(tile, dt, map);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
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

// Right after the game drew the map's icons (both full map and minimap).
void OnIconsDrawn(safetyhook::Context& ctx) {
    if (!g_active.load(std::memory_order_relaxed) || g_failed) return;
    void* map = reinterpret_cast<void*>(ctx.rdi);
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
    float x = g_x.load(std::memory_order_relaxed), y = g_y.load(std::memory_order_relaxed);
    float z = static_cast<float>(level) * At<float>(params, kParamsFloorHeight);
    if (!full && !ClampToMinimap(&At<float>(map, kMapViewProj), z, x, y)) return;

    if (!g_tile) {
        void* tile = nullptr;
        if (!CreateTileSafe(tile) || !tile) {
            g_failed = true;
            logger::Write("Waypoint: could not create the map marker, waypoint display is off");
            return;
        }
        g_tile = tile;
        logger::Info("Waypoint: marker created (texture {})", At<void*>(tile, kTileMaterial) ? "loaded" : "MISSING");
    }
    if (!At<void*>(g_tile, kTileMaterial)) return;  // the quad drawer needs a material
    if (!DrawSafe(g_tile, map, x, y, level, ctx.xmm10.f32[0])) {
        g_failed = true;
        logger::Write("Waypoint: drawing the marker failed, waypoint display is off");
        return;
    }
    bool& logged = full ? g_loggedFull : g_loggedMini;
    if (!logged) {
        logged = true;
        logger::Info("Waypoint: drawn on the {}", full ? "full map" : "minimap");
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

bool Get(void*& map, float& x, float& y) {
    if (!g_active) return false;
    map = g_map;
    x = g_x;
    y = g_y;
    return true;
}

void Reload() {
    std::wstring c = config::GetString(L"Waypoint", L"Color");
    int pick = 0;
    for (int i = 0; i < static_cast<int>(std::size(kTints)); ++i)
        if (_wcsicmp(c.c_str(), kTints[i].name) == 0) pick = i;
    g_tint = pick;
}

void Install() {
    Reload();
    uintptr_t draw = memory::Resolve(patches::kWaypointDraw), create = memory::Resolve(patches::kMapTileCreate);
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
    logger::Write("Waypoint: installed (right click on the world map places a marker, shown on the map and minimap)");
}
}  // namespace fixes::waypoint
