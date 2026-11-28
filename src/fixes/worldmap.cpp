// World map: zoom with the mouse wheel, pan with the movement keys, click to move the selection there.
//
// The game's map object (shared by minimap and full map) computes its view each frame in a function at
// 0x140918B38 (v1.0 Steam exe). It fetches the active MapParams (MinimapParams or FullmapParams from the
// level's MapInfo) and does:
//
//     xmm6 = params->ZoomMultiplier (+0x18) * params->Zoom (+0x14)
//     xmm7 = params->ViewWidth (+0x50)                 <-- zoom hook: scale xmm6
//     xmm9 = ViewWidth * xmm6                           // world-space width the map shows
//     ...
//     center = this->vtbl[0x110]()                      <-- center hook (returns a copy of +0x1C0)
//     ...
//     +0x17C..+0x188 = visible world rect (min x, min y, max x, max y), y up on screen
//
// The view center (+0x1C0 x, +0x1C4 y) is what a mouse drag moves; the selection rectangle sits in the middle of
// the screen, so whatever is under the center is selected (its name shows, you can fast travel there). Panning
// and clicking therefore move that center: the keys shift it, a click glides it to the clicked point. A double
// click also fast travels there: once the point is under the rectangle, DS2Fix presses Enter (the game's own fast
// travel key; it does nothing where there is no fast travel point).
//
// Byte +0x10 of the map object is 0 when it renders the full map; the hooks act only then, so the minimap is
// untouched. The zoom is kept for the session.
//
// A right click on the map places a waypoint there (a red quest-style marker, see waypoint.cpp); a right click
// elsewhere moves it, a right click on the marker removes it.
//
// The map legend (bottom right: Death, Primary Quest, ... Fast Travel) gets a "Waypoint" row under Fast Travel. The
// legend is static content of _root.m_PageMC.m_MapPreview (ChronicleMenu_Quest sprite 102): unnamed text fields at
// depths 1..7, 10, 11 ($UI.Chronicle.Quest.Map.Death ... $UI.FastTravel; $MenuFontSmall 18 px, #cccccc, right
// aligned, scaled 86.4 %, 2 px drop shadow) and ONE clip at depth 8 showing all nine icons as a single strip of the
// QuestScreen texture sheet. DS2Fix reaches them with getInstanceAtDepth and adds, in m_MapPreview:
//   - ds2WpLabel: a text field with Fast Travel's size, scale, text format, font embedding and filters, one row
//     spacing (the legend's average) below it;
//   - ds2WpIcon: a duplicate of the icon strip moved down so its primary quest circle (the same gold marker the
//     waypoint is drawn with) sits on the new row, masked (ds2WpMask) to that one icon and tinted with the waypoint
//     colour's tint, like the marker on the map. The tint is re-applied whenever the colour setting changes.
// The row is (re)built whenever the map movie is drawn without it (a new map screen), from the draw listener. The
// dark column behind the icons is the screen's background right of the map, it already runs past the new row.

#include "fixes/worldmap.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/waypoint.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::worldmap {
namespace {
constexpr float kMinScale = 0.25f;
constexpr float kMaxScale = 6.0f;
constexpr float kWheelStep = 1.15f;  // zoom factor per wheel notch
constexpr float kPanSpeed = 0.35f;   // visible map widths per second
constexpr float kGlideRate = 24.0f;  // click glide speed, 1/s (exponential; the same feel at any frame rate)
constexpr float kStageW = 1280, kStageH = 720;  // the map screen movie's stage
constexpr double kWaypointHit = 20;  // right click this close to the waypoint (stage pixels) removes it

SafetyHookMid g_zoomHook, g_centerHook;
std::atomic<float> g_scale{1.0f};
std::atomic<float> g_pendX{0}, g_pendY{0};  // key pan not yet applied to the map (world units)
std::atomic<bool> g_glide{false};           // gliding the center to a clicked point
std::atomic<float> g_targetX{0}, g_targetY{0};
std::atomic<float> g_view[4] = {};          // last visible world rect (min x, min y, max x, max y)
std::atomic<void*> g_mapMovie{nullptr};     // the map screen movie root (ChronicleMenu_Quest)
std::atomic<void*> g_mapObject{nullptr};    // the map object last seen rendering the full map
bool g_travel = false;                      // game thread: press Enter once the glide has arrived
ULONGLONG g_travelAt = 0;                   // game thread: when the double click happened
ULONGLONG g_arrivedAt = 0;                  // game thread: when the glide arrived (0 = still moving)
ULONGLONG g_enterUpAt = 0;                  // game thread: release Enter then (0 = not held)
std::atomic<ULONGLONG> g_lastFullmapTick{0};
std::atomic<DWORD> g_gameThread{0};

// Legend row (game thread).
constexpr const char* kPreview = "_root.m_PageMC.m_MapPreview";
constexpr int kDepthDeath = 1, kDepthPrimary = 2, kDepthIcons = 8, kDepthFastTravel = 11;  // SWF depths
constexpr double kSwfDeathY = 400.3, kSwfPrimaryY = 423.15;  // from the SWF (m_MapPreview coordinates)
constexpr double kSwfRowGap = 22.875;                         // average legend row spacing
constexpr const char* kLegendLabel = "Waypoint";  // the game has no string for it (no such $UI key)
void* g_legendRoot = nullptr;  // movie the row state below belongs to
bool g_legendFailed = false;   // building the row failed in g_legendRoot: not retried there
bool g_legendOff = false;      // exception: legend row off for the session
int g_legendTint = -1;         // waypoint colour applied to the icon
bool g_loggedLegendTint = false;

bool FullMap(const safetyhook::Context& ctx) { return reinterpret_cast<const uint8_t*>(ctx.rdi)[0x10] == 0; }

void OnMapZoom(safetyhook::Context& ctx) {
    if (!FullMap(ctx)) return;
    g_lastFullmapTick.store(GetTickCount64(), std::memory_order_relaxed);
    ctx.xmm6.f32[0] *= g_scale.load(std::memory_order_relaxed);
}

void OnMapCenter(safetyhook::Context& ctx) {
    if (!FullMap(ctx)) return;
    static timing::DeltaTimer timer;
    float dt = timer.Step();
    auto obj = reinterpret_cast<uint8_t*>(ctx.rdi);
    g_mapObject.store(obj, std::memory_order_relaxed);
    auto& cx = *reinterpret_cast<float*>(obj + 0x1C0);
    auto& cy = *reinterpret_cast<float*>(obj + 0x1C4);
    auto view = reinterpret_cast<const float*>(obj + 0x17C);  // from the previous frame
    for (int i = 0; i < 4; ++i) g_view[i].store(view[i], std::memory_order_relaxed);
    cx += g_pendX.exchange(0);
    cy += g_pendY.exchange(0);
    if (g_glide) {
        float tx = g_targetX, ty = g_targetY, k = timing::SmoothFactor(kGlideRate, dt);
        cx += (tx - cx) * k;
        cy += (ty - cy) * k;
        float w = view[2] - view[0];
        if (std::abs(tx - cx) < w * 0.004f && std::abs(ty - cy) < w * 0.004f) {
            cx = tx;
            cy = ty;
            g_glide = false;
        }
    }
    auto center = reinterpret_cast<float*>(ctx.rax);  // this frame's copy
    center[0] = cx;
    center[1] = cy;
}

// The map screen movie: remembered from the game's calls into it, forgotten when it's destroyed.
bool OnInvoke(void* root, const char* path, const gfx::Value*, unsigned) {
    if (std::strncmp(path, "CallbackUpdateMap", 17) == 0 || std::strcmp(path, "SetMapFloorsVisible") == 0)
        g_mapMovie = root;
    else if (root == g_mapMovie && std::strcmp(path, "_root.onDestroy") == 0) {
        g_mapMovie = nullptr;
        g_legendRoot = nullptr;  // a later movie at the same address starts over
    }
    return false;
}

// Clicks on the map itself, not on the screen's own controls (stage pixels, 1280x720): the tab icons top left,
// the button bar, the legend and the floor list on the right. Everything else, edges included, is map.
bool OnMapArea(double x, double y) {
    if (x < 600 && y < 150) return false;                // title and tab icons
    if (y > 615) return false;                           // button bar
    if (x > 1000 && y > 390 && y < 630) return false;    // legend (with the Waypoint row)
    if (x > 1100 && y > 270 && y < 355) return false;    // floor list (dungeons)
    return true;
}

// Presses or releases Enter for the game (raw input sees it like a real key). It is held for a few frames: the
// game reads key state once per frame and misses a press and release that arrive together.
void SendEnter(bool up) {
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = 0x1C;  // Enter
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

// A click (press and release without dragging) glides the view center to the clicked point; a second click on the
// same spot soon after keeps that target and fast travels there.
void PollClick() {
    static bool wasDown = false;
    static double downX = 0, downY = 0, clickX = -100, clickY = -100;
    static ULONGLONG downAt = 0, clickAt = 0;
    void* movie = g_mapMovie;
    bool down = input::KeyDown(VK_LBUTTON);  // not clicks in other apps
    double mx = 0, my = 0;
    bool have = movie && gfx::GetNumber(movie, "_root._xmouse", mx) && gfx::GetNumber(movie, "_root._ymouse", my);
    if (down && !wasDown) {
        downX = mx;
        downY = my;
        downAt = GetTickCount64();
        g_glide = false;  // a new press (maybe a drag) takes over
        g_travel = false;
    } else if (!down && wasDown && have) {
        ULONGLONG now = GetTickCount64();
        bool click = std::abs(mx - downX) < 8 && std::abs(my - downY) < 8 && now - downAt < 400;
        bool second = click && now - clickAt < 500 && std::abs(mx - clickX) < 12 && std::abs(my - clickY) < 12;
        float nx = static_cast<float>(mx / kStageW), ny = static_cast<float>(my / kStageH);
        float x0 = g_view[0], y0 = g_view[1], x1 = g_view[2], y1 = g_view[3];
        if (second) {
            g_glide = true;  // same target as the first click: the map has moved under the pointer since
            g_travel = true;
            g_travelAt = now;
            g_arrivedAt = 0;
            clickAt = 0;
            logger::Write("WorldMap: double click -> fast travel there");
        } else if (click && OnMapArea(mx, my) && x1 > x0 && y1 > y0) {
            g_targetX = x0 + nx * (x1 - x0);
            g_targetY = y1 - ny * (y1 - y0);
            g_glide = true;
            clickAt = now;
            clickX = mx;
            clickY = my;
        }
    }
    wasDown = down;
}

// A right click (press and release without dragging) on the map places the waypoint at the clicked point, or
// moves it there; a right click on the waypoint removes it.
void PollRightClick() {
    static bool wasDown = false;
    static double downX = 0, downY = 0;
    static ULONGLONG downAt = 0;
    void* movie = g_mapMovie;
    bool down = input::KeyDown(VK_RBUTTON);
    double mx = 0, my = 0;
    bool have = movie && gfx::GetNumber(movie, "_root._xmouse", mx) && gfx::GetNumber(movie, "_root._ymouse", my);
    if (down && !wasDown) {
        downX = mx;
        downY = my;
        downAt = GetTickCount64();
    } else if (!down && wasDown && have) {
        bool click = std::abs(mx - downX) < 8 && std::abs(my - downY) < 8 && GetTickCount64() - downAt < 400;
        float x0 = g_view[0], y0 = g_view[1], x1 = g_view[2], y1 = g_view[3];
        void* map = g_mapObject;
        if (click && map && OnMapArea(mx, my) && x1 > x0 && y1 > y0) {
            void* wpMap = nullptr;
            float wx = 0, wy = 0;
            bool onMarker = false;
            if (waypoint::Get(wpMap, wx, wy) && wpMap == map) {
                double sx = (wx - x0) / (x1 - x0) * kStageW, sy = (y1 - wy) / (y1 - y0) * kStageH;
                onMarker = std::hypot(sx - mx, sy - my) < kWaypointHit;
            }
            if (onMarker) {
                waypoint::Clear();
                logger::Write("WorldMap: waypoint removed");
            } else {
                float x = x0 + static_cast<float>(mx / kStageW) * (x1 - x0);
                float y = y1 - static_cast<float>(my / kStageH) * (y1 - y0);
                waypoint::Set(map, x, y);
                logger::Info("WorldMap: waypoint set at ({:.0f}, {:.0f})", x, y);
            }
        }
    }
    wasDown = down;
}

// ---- Legend: "Waypoint" row ----

std::string Pv(const char* member) { return std::string(kPreview) + "." + member; }

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }

// Stores m_MapPreview's child at `depth` in m_MapPreview.<var> (a reference, so it can be used in paths).
bool RefAtDepth(void* root, int depth, const char* var) {
    // ActionScript sees timeline-placed objects at their SWF depth - 16384 (as in keybinds.cpp).
    gfx::Value d = gfx::Value::Number(depth - 16384), r;
    bool ok = gfx::InvokeResult(root, Pv("getInstanceAtDepth").c_str(), &d, 1, r) && (r.type & 0x8F) >= 8;
    if (ok) ok = gfx::SetValue(root, Pv(var).c_str(), r);
    gfx::ReleaseValue(r);
    return ok;
}

bool BuildLegendRow(void* root) {
    if (!RefAtDepth(root, kDepthFastTravel, "ds2FtText") || !RefAtDepth(root, kDepthIcons, "ds2IconStrip")) {
        logger::Write("WorldMap: legend clips not found, no waypoint row");
        return false;
    }
    double ftX = 0, ftY = 0, ftW = 0, ftH = 0, ftScale = 0;
    if (!Num(root, Pv("ds2FtText._x"), ftX) || !Num(root, Pv("ds2FtText._y"), ftY) ||
        !Num(root, Pv("ds2FtText._width"), ftW) || !Num(root, Pv("ds2FtText._height"), ftH) ||
        !Num(root, Pv("ds2FtText._xscale"), ftScale) || ftW <= 0 || ftH <= 0 || ftScale <= 0) {
        logger::Write("WorldMap: legend Fast Travel text not readable, no waypoint row");
        return false;
    }
    double s = ftScale / 100;
    double deathY = kSwfDeathY, primY = kSwfPrimaryY;
    if (RefAtDepth(root, kDepthDeath, "ds2DeathText")) Num(root, Pv("ds2DeathText._y"), deathY);
    if (RefAtDepth(root, kDepthPrimary, "ds2PrimText")) Num(root, Pv("ds2PrimText._y"), primY);
    double gap = (ftY - deathY) / 8;  // nine rows
    if (!(gap > 10 && gap < 40)) gap = kSwfRowGap;
    double rowY = ftY + gap;
    double center = ftH / 2 - 2 * s;  // text centre below _y (a field's box starts 2 px above its text)

    double depth = 0;
    gfx::Value d;
    if (gfx::InvokeResult(root, Pv("getNextHighestDepth").c_str(), nullptr, 0, d)) d.Num(depth);
    gfx::ReleaseValue(d);
    if (depth <= 0) depth = 1000;

    // Icon: the strip, moved so its primary quest circle is on the new row, masked to that circle.
    gfx::Value dup[2] = {gfx::Value::String("ds2WpIcon"), gfx::Value::Number(depth)};
    gfx::Invoke(root, Pv("ds2IconStrip.duplicateMovieClip").c_str(), dup, 2);
    double ix = 0, iy = 0;
    if (!Num(root, Pv("ds2WpIcon._x"), ix) || !Num(root, Pv("ds2WpIcon._y"), iy)) {
        logger::Write("WorldMap: could not copy the legend icons, no waypoint row");
        return false;
    }
    double dy = rowY - primY;
    gfx::SetNumber(root, Pv("ds2WpIcon._y").c_str(), iy + dy);
    gfx::Value mk[2] = {gfx::Value::String("ds2WpMask"), gfx::Value::Number(depth + 1)};
    gfx::Invoke(root, Pv("createEmptyMovieClip").c_str(), mk, 2);
    std::string mask = Pv("ds2WpMask");
    gfx::Value fill[2] = {gfx::Value::Number(0xFFFFFF), gfx::Value::Number(100)};
    gfx::Invoke(root, (mask + ".beginFill").c_str(), fill, 2);
    double x0 = ix - 10, x1 = ix + 34, y0 = rowY + center - gap / 2, y1 = rowY + center + gap / 2;
    double pts[5][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
    for (int i = 0; i < 5; ++i) {
        gfx::Value xy[2] = {gfx::Value::Number(pts[i][0]), gfx::Value::Number(pts[i][1])};
        gfx::Invoke(root, (mask + (i == 0 ? ".moveTo" : ".lineTo")).c_str(), xy, 2);
    }
    gfx::Invoke(root, (mask + ".endFill").c_str(), nullptr, 0);
    gfx::Value m;
    bool masked = gfx::GetValue(root, mask.c_str(), m) && gfx::Invoke(root, Pv("ds2WpIcon.setMask").c_str(), &m, 1);
    gfx::ReleaseValue(m);
    if (!masked) {  // the whole strip would show: give up rather than draw a second legend column
        logger::Write("WorldMap: could not mask the legend icon copy, no waypoint row");
        gfx::Invoke(root, Pv("ds2WpIcon.removeMovieClip").c_str(), nullptr, 0);
        gfx::Invoke(root, (mask + ".removeMovieClip").c_str(), nullptr, 0);
        return false;
    }

    // Label: Fast Travel's field, one row down.
    gfx::Value tf[6] = {gfx::Value::String("ds2WpLabel"), gfx::Value::Number(depth + 2), gfx::Value::Number(0),
                        gfx::Value::Number(0), gfx::Value::Number(ftW / s), gfx::Value::Number(ftH / s)};
    gfx::Invoke(root, Pv("createTextField").c_str(), tf, 6);
    std::string label = Pv("ds2WpLabel");
    double probe = 0;
    if (!Num(root, label + "._x", probe)) {
        logger::Write("WorldMap: could not create the legend label, no waypoint row");
        gfx::Invoke(root, Pv("ds2WpIcon.removeMovieClip").c_str(), nullptr, 0);
        gfx::Invoke(root, (mask + ".removeMovieClip").c_str(), nullptr, 0);
        return false;
    }
    gfx::SetNumber(root, (label + "._xscale").c_str(), ftScale);
    gfx::SetNumber(root, (label + "._yscale").c_str(), ftScale);
    gfx::SetNumber(root, (label + "._x").c_str(), ftX - 2 * s);  // a created field's box starts at its origin
    gfx::SetNumber(root, (label + "._y").c_str(), rowY - 2 * s);
    gfx::SetValue(root, (label + ".selectable").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (label + ".multiline").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (label + ".wordWrap").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (label + ".html").c_str(), gfx::Value::Bool(false));
    double embed = 1;
    Num(root, Pv("ds2FtText.embedFonts"), embed);
    gfx::SetValue(root, (label + ".embedFonts").c_str(), gfx::Value::Bool(embed != 0));
    gfx::Value fmt;
    bool haveFmt =
        gfx::InvokeResult(root, Pv("ds2FtText.getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8;
    if (haveFmt) gfx::Invoke(root, (label + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::SetString(root, (label + ".text").c_str(), kLegendLabel);
    if (haveFmt) gfx::Invoke(root, (label + ".setTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    gfx::Value filters;
    if (gfx::GetValue(root, Pv("ds2FtText.filters").c_str(), filters) && (filters.type & 0x8F) >= 8)
        gfx::SetValue(root, (label + ".filters").c_str(), filters);
    gfx::ReleaseValue(filters);

    double lx = 0, ly = 0, lw = 0, lh = 0;
    Num(root, label + "._x", lx);
    Num(root, label + "._y", ly);
    Num(root, label + "._width", lw);
    Num(root, label + "._height", lh);
    logger::Info("WorldMap: legend waypoint row added (Fast Travel text at ({:.1f}, {:.1f}) {:.1f} x {:.1f} scale "
                 "{:.1f} %; row spacing {:.2f}; label at ({:.1f}, {:.1f}) {:.1f} x {:.1f}, format {}, embedded {}; "
                 "icon strip copy at ({:.1f}, {:.1f}) moved {:.1f}; depths {:.0f}..{:.0f})",
                 ftX, ftY, ftW, ftH, ftScale, gap, lx, ly, lw, lh, haveFmt ? "copied" : "MISSING", embed != 0, ix,
                 iy, dy, depth, depth + 2);
    return true;
}

// Tints the icon copy with the waypoint colour (the tint the marker gets on the map) through its
// transform.colorTransform, edited in m_MapPreview.ds2WpTint.
bool ApplyLegendTint(void* root) {
    float rgb[3];
    waypoint::TintRgb(rgb);
    std::string ctPath = Pv("ds2WpIcon.transform.colorTransform"), tmp = Pv("ds2WpTint");
    gfx::Value ct;
    bool ok = gfx::GetValue(root, ctPath.c_str(), ct) && (ct.type & 0x8F) >= 8 && gfx::SetValue(root, tmp.c_str(), ct);
    gfx::ReleaseValue(ct);
    if (!ok) return false;
    const char* mult[3] = {".redMultiplier", ".greenMultiplier", ".blueMultiplier"};
    const char* off[4] = {".redOffset", ".greenOffset", ".blueOffset", ".alphaOffset"};
    for (int i = 0; i < 3; ++i) gfx::SetNumber(root, (tmp + mult[i]).c_str(), rgb[i]);
    gfx::SetNumber(root, (tmp + ".alphaMultiplier").c_str(), 1.0);
    for (auto o : off) gfx::SetNumber(root, (tmp + o).c_str(), 0.0);
    if (!gfx::GetValue(root, tmp.c_str(), ct)) return false;
    gfx::SetValue(root, ctPath.c_str(), ct);
    gfx::ReleaseValue(ct);
    double r = 0;
    return Num(root, ctPath + ".redMultiplier", r) && std::abs(r - rgb[0]) < 0.01;
}

void UpdateLegend(void* root) {
    if (root != g_legendRoot) {
        g_legendRoot = root;
        g_legendFailed = false;
        g_legendTint = -1;
    }
    if (g_legendFailed) return;
    double probe = 0;
    if (!Num(root, Pv("ds2WpLabel._x"), probe)) {
        if (!Num(root, Pv("_x"), probe)) return;  // the page (and its legend) isn't there yet
        if (!BuildLegendRow(root)) {
            g_legendFailed = true;
            return;
        }
        g_legendTint = -1;
    }
    int tint = waypoint::TintIndex();
    if (tint == g_legendTint) return;
    g_legendTint = tint;
    bool ok = ApplyLegendTint(root);
    if (!ok || !g_loggedLegendTint) {
        g_loggedLegendTint = ok;
        logger::Info("WorldMap: legend waypoint icon tint {}", ok ? "applied" : "FAILED (icon left gold)");
    }
}

bool UpdateLegendSafe(void* root) {
    __try {
        UpdateLegend(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Every UI movie draw (hud::AddDrawListener): the map movie's legend row.
void OnDraw(void* root) {
    if (g_legendOff || root != g_mapMovie.load(std::memory_order_relaxed) ||
        GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed))
        return;
    if (!UpdateLegendSafe(root)) {
        g_legendOff = true;
        logger::Write("WorldMap: exception in the legend waypoint row code; legend row off");
    }
}

bool PanKey(USHORT vk) {
    return vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D' || vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT ||
           vk == VK_RIGHT;
}

// Window thread: while the map is open, the pan keys only pan (the map screen would otherwise use them to move
// between its panels). Only presses are hidden: releases always reach the game, so nothing can stay held.
void OnKey(RAWKEYBOARD& k) {
    if ((k.Flags & RI_KEY_BREAK) || !PanKey(k.VKey) || !IsOpen()) return;
    k.VKey = 0xFF;
    k.MakeCode = 0;
}

// Game thread, every frame.
void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    static timing::DeltaTimer timer;
    static long lastWheel = 0;
    static bool wasOpen = false;
    ULONGLONG now = GetTickCount64();  // coarse: only for the 100 ms+ waits below
    float dt = timer.Step();
    long wheel = input::WheelTotal();
    long dw = wheel - lastWheel;
    if (g_enterUpAt && now >= g_enterUpAt) {  // before the open check: fast travel closes the map
        SendEnter(true);
        g_enterUpAt = 0;
    }
    bool open = IsOpen() && !input::Blocked();
    if (!open) {
        lastWheel = wheel;
        if (wasOpen) {
            logger::Info("WorldMap: closed (zoom {:.2f})", g_scale.load());
            g_pendX = g_pendY = 0;
            g_glide = false;
            g_travel = false;
        }
        wasOpen = false;
        return;
    }
    if (!wasOpen) logger::Write("WorldMap: opened");
    wasOpen = true;
    if (dw <= -120 || dw >= 120) {  // scroll up = zoom in
        lastWheel = wheel - dw % 120;
        float s = g_scale;
        for (long k = dw / 120; k != 0; k += k > 0 ? -1 : 1) s = k > 0 ? s / kWheelStep : s * kWheelStep;
        g_scale = std::clamp(s, kMinScale, kMaxScale);
    }
    float x = 0, y = 0;
    if (input::KeyDown('W') || input::KeyDown(VK_UP)) y += 1;
    if (input::KeyDown('S') || input::KeyDown(VK_DOWN)) y -= 1;
    if (input::KeyDown('D') || input::KeyDown(VK_RIGHT)) x += 1;
    if (input::KeyDown('A') || input::KeyDown(VK_LEFT)) x -= 1;
    float width = g_view[2] - g_view[0];
    if ((x != 0 || y != 0) && width > 0) {
        g_glide = false;
        g_travel = false;
        float step = width * kPanSpeed * dt;
        g_pendX = g_pendX + x * step;
        g_pendY = g_pendY + y * step;
    }
    PollClick();
    PollRightClick();
    // Arrived (or the game stopped the glide short, e.g. at the map's edge): give the game a moment to select the
    // point under the rectangle, then fast travel.
    if (g_travel && (!g_glide || now - g_travelAt > 1500)) {
        if (!g_arrivedAt) g_arrivedAt = now;
        if (now - g_arrivedAt >= 100) {
            g_travel = false;
            g_glide = false;
            SendEnter(false);
            g_enterUpAt = now + 100;
            logger::Write("WorldMap: pressing Enter (fast travel)");
        }
    }
}
}  // namespace

bool IsOpen() { return GetTickCount64() - g_lastFullmapTick.load(std::memory_order_relaxed) < 250; }

void Install() {
    uintptr_t zoom = memory::Resolve(patches::kWorldMapZoom), center = memory::Resolve(patches::kWorldMapCenter);
    if (!zoom || !center) {
        logger::Write("WorldMap: NOT applied");
        return;
    }
    g_zoomHook = safetyhook::create_mid(reinterpret_cast<void*>(zoom), OnMapZoom);
    g_centerHook = safetyhook::create_mid(reinterpret_cast<void*>(center), OnMapCenter);
    if (!g_zoomHook || !g_centerHook || !gfx::Install()) {
        logger::Write("WorldMap: failed to create hooks");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    input::AddKeyFilter(OnKey);
    gfx::AddInvokeFilter(OnInvoke);
    hud::AddDrawListener(OnDraw);
    logger::Write("WorldMap: installed (mouse wheel zoom, movement keys pan, click to select)");
}
}  // namespace fixes::worldmap
