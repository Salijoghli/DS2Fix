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
// Navigation bar prompts (Space Toggle Overworld Map, Tab Toggle Quest Display, Enter Fast Travel, Esc Back) are
// clickable (navbar.cpp: the press is hidden from the game, the release sends the key). A press that starts on one
// (navbar::PointerOnPrompt) is left to it here, like a press on the quest list: no glide, select, double-click fast
// travel or waypoint, an ongoing glide keeps going, and the view center is held until release, so nothing the game
// does with the button (its own drag of the map) moves the map either. Before, a press on a prompt still stopped a
// glide, counted as the second click of a double click (fast travel to the last clicked point) and let the map
// move under it.
//
// The map legend (bottom right: Death, Primary Quest, ... Fast Travel) gets a "Waypoint" row after Secondary Quest.
// The legend is static content of _root.m_PageMC.m_MapPreview (ChronicleMenu_Quest sprite 102): unnamed text fields
// at depths 1..7, 10, 11 ($UI.Chronicle.Quest.Map.Death ... $UI.FastTravel; $MenuFontSmall 18 px, #cccccc, right
// aligned, scaled 86.4 %, 2 px drop shadow) and ONE clip at depth 8 (sprite 89 at (1158.5, 446): shape 88, a
// 27 x 209 px strip of the ui_Master_ink_frame texture sheet) showing all nine icons. DS2Fix reaches them with
// getInstanceAtDepth (SWF depth - 16384) and, in m_MapPreview:
//   - ds2WpLabel: a text field with Fast Travel's size, scale, text format, font embedding and filters, in Key's
//     old place; Key .. Fast Travel labels move down one row spacing (the legend's average);
//   - ds2WpIcon: a copy of the icon strip moved so its primary quest circle (the gold quest marker art the waypoint
//     is drawn with) sits on the new row, masked (ds2WpMask) to that one icon and tinted with the waypoint colour
//     (colour transform multipliers = the marker's MulColor; the marker multiplies its gold texture the same way).
//     The tint is re-applied whenever the colour setting changes;
//   - ds2LegendLow: a copy of the strip one row down, masked (ds2LowMask) to Key .. Fast Travel; the original strip
//     is masked (ds2TopMask) to Death .. Secondary Quest.
// duplicateMovieClip does not keep the source's position here (the first version's copy reported (0, 0) and its
// icon never showed), so the copies are positioned explicitly from the strip's _x/_y.
// The row is (re)built whenever the map movie is drawn without it (a new map screen), from the draw listener. The
// dark column behind the icons is the screen's background right of the map, it already runs past the new row.
//
// Quest list (Tab on the map screen): ChronicleMenu_Quest's UpdateQuestDisplayState sets _root.g_QuestMenuVisible
// and shows _root.m_PageMC's m_ActiveQuestsButton, m_CompletedQuestsButton, m_PrimaryList (quests) or
// m_SecondaryList (a quest's steps, after clicking a quest) and m_Info (its description). While it is open, a press
// whose point lies inside the stage bounds (getBounds(_root), a few pixels of margin) of one of those clips that is
// _visible belongs to the panel: DS2Fix starts no glide, select, double-click fast travel or waypoint for it, and
// holds the map's view center where it was until the button is released, so the game's own mouse drag of the map
// doesn't move it either. The click itself still reaches the movie (the list selects / opens the quest). The wheel
// over the panel moves the list's selection (selectedIndex, as the arrow keys do; the game never passes the wheel
// to Scaleform, see menuscroll.cpp) instead of zooming.
//
// Test (developer): an empty file DS2Fix_mapquesttest in the game folder (deleted at start). Once the world map is
// open (O, map tab) the DLL opens the quest list, moves the pointer onto the first list entry and clicks it, drags
// on the panel, turns the wheel over it, then clicks the map beside the panel as a control, logging the view center
// before and after each ("MapQuestTest: ..."), and ends with "MapQuestTest: PASS" or "MapQuestTest: FAIL ...".

#include "fixes/worldmap.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/navbar.h"
#include "fixes/waypoint.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "mapiconlogic.h"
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

SafetyHookMid g_zoomHook, g_centerHook, g_iconSizeHook;
std::atomic<float> g_scale{1.0f};
std::atomic<float> g_pendX{0}, g_pendY{0};  // key pan not yet applied to the map (world units)
std::atomic<bool> g_glide{false};           // gliding the center to a clicked point
std::atomic<float> g_targetX{0}, g_targetY{0};
std::atomic<float> g_view[4] = {};          // last visible world rect (min x, min y, max x, max y)
std::atomic<void*> g_mapMovie{nullptr};     // the map screen movie root (ChronicleMenu_Quest)
std::atomic<void*> g_mapObject{nullptr};    // the map object last seen rendering the full map
std::atomic<void*> g_anyMapObject{nullptr};  // the map object last seen rendering (full map or minimap)
std::atomic<float> g_iconScale{0};          // full map: the icon scale drawn (MapParams +0x30, resolution scaled)
std::atomic<float> g_gameIconScale{0};      // full map: MapParams IconScreenSizeScale last frame (the game's)
std::atomic<int> g_viewportW{0};            // full map: the viewport width (pixels) last frame
std::atomic<int> g_viewportH{0};            // full map: the viewport height (pixels) last frame
std::atomic<bool> g_iconSizeOn{false};      // the quad drawer hook scales the full map's icons
std::atomic<float> g_refWidth{0};           // full map: MapParams ViewWidth (+0x50) last frame
std::atomic<float> g_gameZoom{0};           // full map: MapParams Zoom * ZoomMultiplier (+0x14 * +0x18) last frame
bool g_travel = false;                      // game thread: press Enter once the glide has arrived
ULONGLONG g_travelAt = 0;                   // game thread: when the double click happened
ULONGLONG g_arrivedAt = 0;                  // game thread: when the glide arrived (0 = still moving)
ULONGLONG g_enterUpAt = 0;                  // game thread: release Enter then (0 = not held)
std::atomic<ULONGLONG> g_lastFullmapTick{0};
std::atomic<DWORD> g_gameThread{0};
std::atomic<bool> g_lockCenter{false};      // a press on the quest list is held: the view center stays put
std::atomic<float> g_lockX{0}, g_lockY{0};  // where it stays

// Legend row (game thread).
constexpr const char* kPreview = "_root.m_PageMC.m_MapPreview";
// Legend labels top to bottom (SWF depths): Death, Primary Quest, Secondary Quest, Key, Chest, Open Door, Locked
// Door, Dust, Fast Travel. The Waypoint row goes in after Secondary Quest.
constexpr int kLegendDepths[] = {1, 2, 3, 4, 5, 6, 7, 10, 11};
constexpr int kLegendRows = 9, kRowPrimary = 1, kRowSecondary = 2, kRowFirstMoved = 3;
constexpr int kDepthIcons = 8;                     // the icon strip (sprite 89)
constexpr double kIconLeft = -4, kIconRight = 23;  // its shape's bounds (shape 88) around its origin
constexpr double kIconTop = -53, kIconBottom = 156;
constexpr double kSwfRowGap = 22.875;              // average legend row spacing
constexpr const char* kLegendLabel = "Waypoint";  // the game has no string for it (no such $UI key)
void* g_legendRoot = nullptr;  // movie the row state below belongs to
bool g_legendFailed = false;   // building the row failed in g_legendRoot: not retried there
bool g_legendOff = false;      // exception: legend row off for the session
int g_legendTint = -1;         // waypoint colour applied to the icon
int g_loggedLegendTint = -1;  // colour last logged

bool FullMap(const safetyhook::Context& ctx) { return reinterpret_cast<const uint8_t*>(ctx.rdi)[0x10] == 0; }

void OnMapZoom(safetyhook::Context& ctx) {
    g_anyMapObject.store(reinterpret_cast<void*>(ctx.rdi), std::memory_order_relaxed);
    if (!FullMap(ctx)) return;
    g_lastFullmapTick.store(GetTickCount64(), std::memory_order_relaxed);
    ctx.xmm6.f32[0] *= g_scale.load(std::memory_order_relaxed);
    // For the map icon size (mapiconlogic.h): rax = MapParams (IconScreenSizeScale +0x30, ViewWidth +0x50, Zoom
    // +0x14, ZoomMultiplier +0x18), edx = the viewport width in pixels (ecx its height), all just used by the game
    // for this view.
    if (ctx.rax) {
        auto params = reinterpret_cast<const uint8_t*>(ctx.rax);
        auto f = [params](int off) { return *reinterpret_cast<const float*>(params + off); };
        g_gameIconScale.store(f(0x30), std::memory_order_relaxed);
        float vpH = static_cast<float>(static_cast<uint32_t>(ctx.rcx));
        g_iconScale.store(g_iconSizeOn.load(std::memory_order_relaxed) ? mapiconlogic::ScaledIconScale(f(0x30), vpH)
                                                                       : f(0x30),
                          std::memory_order_relaxed);
        g_refWidth.store(f(0x50), std::memory_order_relaxed);
        g_gameZoom.store(f(0x14) * f(0x18), std::memory_order_relaxed);
    }
    g_viewportW.store(static_cast<int>(static_cast<uint32_t>(ctx.rdx)), std::memory_order_relaxed);
    g_viewportH.store(static_cast<int>(static_cast<uint32_t>(ctx.rcx)), std::memory_order_relaxed);
}

// Map icon size (mapiconlogic.h): the quad drawer draws icons a fixed number of pixels across (size * scale^2 / 2),
// so they shrink on screen at 1440p / 4K. On the full map DS2Fix scales the IconScreenSizeScale it just loaded
// (xmm6) by sqrt(viewport height / 1080, at least 1): every icon drawn there (the game's, the collectibles, the
// waypoint) keeps its 1080p share of the screen. Read each draw, so a resolution change applies at once. The
// minimap's picture is left alone (rsi +0x10 != 0).
void OnIconSize(safetyhook::Context& ctx) {
    auto map = reinterpret_cast<const uint8_t*>(ctx.rsi);
    if (!map || map[0x10] != 0) return;
    auto stack = reinterpret_cast<const int32_t*>(ctx.rsp);
    int top = stack[0x30 / 4], bottom = stack[0x58 / 4];
    float k = mapiconlogic::ResolutionFactor(static_cast<float>(bottom - top));
    if (k != 1.0f) ctx.xmm6.f32[0] *= std::sqrt(k);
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
    if (g_lockCenter) {  // a press on the quest list: neither the game's drag nor anything else moves the map
        g_pendX = g_pendY = 0;
        cx = g_lockX;
        cy = g_lockY;
    }
    cx += g_pendX.exchange(0);
    cy += g_pendY.exchange(0);
    if (g_glide && !g_lockCenter) {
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

// ---- Quest list panel ----

constexpr const char* kPage = "_root.m_PageMC.";
// The panel's parts, in the order they're checked (the two lists are never visible together).
constexpr const char* kPanelClips[] = {"m_PrimaryList", "m_SecondaryList", "m_Info", "m_ActiveQuestsButton",
                                       "m_CompletedQuestsButton"};
constexpr double kPanelMargin = 6;  // stage pixels around each part that still count as the panel
bool g_panelLogged = false;         // game thread: panel bounds logged since the map opened
bool g_panelClickLogged = false;    // game thread: "click left to the quest list" logged (once a session)
bool g_panelWheelLogged = false;    // game thread: wheel over the list logged (once a session)

struct Rect {
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool Inside(double x, double y, double m) const { return x >= x0 - m && x <= x1 + m && y >= y0 - m && y <= y1 + m; }
};

// A clip's bounds in stage pixels (clip.getBounds(_root)), through the temporary _root.ds2Bounds.
bool StageBounds(void* root, const std::string& clip, Rect& r) {
    gfx::Value target, b;
    bool ok = gfx::GetValue(root, "_root", target) && (target.type & 0x8F) >= 8 &&
              gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &target, 1, b) && (b.type & 0x8F) >= 8 &&
              gfx::SetValue(root, "_root.ds2Bounds", b);
    gfx::ReleaseValue(b);
    gfx::ReleaseValue(target);
    ok = ok && gfx::GetNumber(root, "_root.ds2Bounds.xMin", r.x0) && gfx::GetNumber(root, "_root.ds2Bounds.yMin", r.y0) &&
         gfx::GetNumber(root, "_root.ds2Bounds.xMax", r.x1) && gfx::GetNumber(root, "_root.ds2Bounds.yMax", r.y1);
    return ok && std::isfinite(r.x0) && std::isfinite(r.y0) && std::isfinite(r.x1) && std::isfinite(r.y1) &&
           r.x1 > r.x0 && r.y1 > r.y0;
}

bool Visible(void* root, const std::string& clip) {
    double v = 0;
    return gfx::GetNumber(root, (clip + "._visible").c_str(), v) && v != 0;
}

bool QuestListOpen(void* root) {
    double v = 0;
    return root && gfx::GetNumber(root, "_root.g_QuestMenuVisible", v) && v != 0;
}

// True if the quest list is open and stage point (x, y) is on one of its visible parts. Game thread.
bool OverQuestPanel(void* root, double x, double y) {
    if (!QuestListOpen(root)) return false;
    bool over = false, log = !g_panelLogged;
    std::string parts;
    for (auto name : kPanelClips) {
        std::string clip = std::string(kPage) + name;
        Rect r;
        if (!Visible(root, clip) || !StageBounds(root, clip, r)) continue;
        if (r.Inside(x, y, kPanelMargin)) over = true;
        if (log) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%s%s (%.0f, %.0f)-(%.0f, %.0f)", parts.empty() ? "" : ", ", name, r.x0,
                          r.y0, r.x1, r.y1);
            parts += buf;
        } else if (over) {
            break;
        }
    }
    if (log) {
        g_panelLogged = true;
        logger::Info("WorldMap: quest list open; panel parts (stage px): {}", parts.empty() ? "none found" : parts);
    }
    return over;
}

// The visible list (quests, or a quest's steps) as a path ending in .m_Menu (its CLIK ScrollingList).
std::string QuestMenu(void* root) {
    bool steps = Visible(root, std::string(kPage) + "m_SecondaryList");
    return std::string(kPage) + (steps ? "m_SecondaryList" : "m_PrimaryList") + ".m_Menu";
}

// The visible list's selection moves `notches` rows (positive = up), as the arrow keys move it.
void StepQuestList(void* root, long notches) {
    std::string menu = QuestMenu(root);
    double sel = 0, len = 0;
    if (!gfx::GetNumber(root, (menu + ".selectedIndex").c_str(), sel) ||
        !gfx::GetNumber(root, (menu + ".dataProvider.length").c_str(), len) || len < 1)
        return;
    double to = std::clamp(sel - notches, 0.0, len - 1);
    if (to != sel) gfx::SetNumber(root, (menu + ".selectedIndex").c_str(), to);
    if (!g_panelWheelLogged) {
        g_panelWheelLogged = true;
        double now = -1;
        gfx::GetNumber(root, (menu + ".selectedIndex").c_str(), now);
        logger::Info("WorldMap: wheel over the quest list moves its selection, not the zoom ({}: {:.0f} -> {:.0f}, read "
                     "back {:.0f}, {:.0f} rows)",
                     menu.substr(std::strlen(kPage)), sel, to, now, len);
    }
}

// Starts holding the view center for a press on the quest list.
void LockCenter() {
    if (auto obj = reinterpret_cast<const uint8_t*>(g_mapObject.load())) {
        g_lockX = *reinterpret_cast<const float*>(obj + 0x1C0);
        g_lockY = *reinterpret_cast<const float*>(obj + 0x1C4);
        g_lockCenter = true;
    }
}

void LogPanelClick(const char* button, double x, double y) {
    if (g_panelClickLogged) return;
    g_panelClickLogged = true;
    logger::Info("WorldMap: {} click at ({:.0f}, {:.0f}) is on the quest list: left to the list (no pan, select, "
                 "fast travel or waypoint; the map holds still until release)",
                 button, x, y);
}

void LogPromptClick(const char* button, double x, double y) {
    static bool logged[2] = {};
    bool& l = logged[button[0] == 'r' ? 1 : 0];
    if (l) return;
    l = true;
    logger::Info("WorldMap: {} press at ({:.0f}, {:.0f}) is on a navigation bar prompt: left to the prompt (no pan, "
                 "select, fast travel or waypoint; the map holds still until release)",
                 button, x, y);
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
    static bool onPanel = false;  // the press started on the quest list or a navigation bar prompt
    void* movie = g_mapMovie;
    bool down = input::KeyDown(VK_LBUTTON);  // not clicks in other apps
    double mx = 0, my = 0;
    bool have = movie && gfx::GetNumber(movie, "_root._xmouse", mx) && gfx::GetNumber(movie, "_root._ymouse", my);
    if (down && !wasDown) {
        downX = mx;
        downY = my;
        downAt = GetTickCount64();
        if (navbar::PointerOnPrompt()) {  // the prompt's click: leave the map alone
            onPanel = true;
            LockCenter();
            LogPromptClick("left", mx, my);
        } else {
            g_glide = false;  // a new press (maybe a drag) takes over
            g_travel = false;
            onPanel = have && OverQuestPanel(movie, mx, my);
            if (onPanel) {
                LockCenter();
                LogPanelClick("left", mx, my);
            }
        }
    } else if (!down && wasDown) {
        g_lockCenter = false;
    }
    if (!down && wasDown && have && !onPanel) {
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
    static bool onPanel = false;  // the press started on the quest list
    void* movie = g_mapMovie;
    bool down = input::KeyDown(VK_RBUTTON);
    double mx = 0, my = 0;
    bool have = movie && gfx::GetNumber(movie, "_root._xmouse", mx) && gfx::GetNumber(movie, "_root._ymouse", my);
    if (down && !wasDown) {
        downX = mx;
        downY = my;
        downAt = GetTickCount64();
        if (navbar::PointerOnPrompt()) {
            onPanel = true;
            LogPromptClick("right", mx, my);
        } else {
            onPanel = have && OverQuestPanel(movie, mx, my);
            if (onPanel) LogPanelClick("right", mx, my);
        }
    } else if (!down && wasDown && have && !onPanel) {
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

// Draws a filled rectangle (m_MapPreview coordinates) into the empty clip m_MapPreview.<clip>, for use as a mask.
void FillRect(void* root, const std::string& clip, double x0, double y0, double x1, double y1) {
    gfx::Value fill[2] = {gfx::Value::Number(0xFFFFFF), gfx::Value::Number(100)};
    gfx::Invoke(root, (clip + ".beginFill").c_str(), fill, 2);
    double pts[5][2] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
    for (int i = 0; i < 5; ++i) {
        gfx::Value xy[2] = {gfx::Value::Number(pts[i][0]), gfx::Value::Number(pts[i][1])};
        gfx::Invoke(root, (clip + (i == 0 ? ".moveTo" : ".lineTo")).c_str(), xy, 2);
    }
    gfx::Invoke(root, (clip + ".endFill").c_str(), nullptr, 0);
}

bool SetMask(void* root, const char* clip, const char* mask) {
    gfx::Value m;
    bool ok = gfx::GetValue(root, Pv(mask).c_str(), m) && (m.type & 0x8F) >= 8 &&
              gfx::Invoke(root, (Pv(clip) + ".setMask").c_str(), &m, 1);
    gfx::ReleaseValue(m);
    return ok;
}

void ClearMask(void* root, const char* clip) {
    gfx::Value none;
    none.type = 1;  // null
    gfx::Invoke(root, (Pv(clip) + ".setMask").c_str(), &none, 1);
}

void RemoveClip(void* root, const char* clip) {
    gfx::Invoke(root, (Pv(clip) + ".removeMovieClip").c_str(), nullptr, 0);
}

// Undoes a partly built row (the labels are only moved once everything else worked).
void RemoveLegendRow(void* root) {
    ClearMask(root, "ds2IconStrip");
    for (auto c : {"ds2WpIcon", "ds2LegendLow", "ds2WpMask", "ds2LowMask", "ds2TopMask"}) RemoveClip(root, c);
    gfx::Invoke(root, Pv("ds2WpLabel.removeTextField").c_str(), nullptr, 0);
}

bool BuildLegendRow(void* root) {
    // Legend labels top to bottom, and the icon strip.
    double y[kLegendRows];
    for (int i = 0; i < kLegendRows; ++i) {
        char var[16];
        std::snprintf(var, sizeof(var), "ds2Lbl%d", i);
        if (!RefAtDepth(root, kLegendDepths[i], var) || !Num(root, Pv(var) + "._y", y[i])) {
            logger::Info("WorldMap: legend label {} (SWF depth {}) not found, no waypoint row", i, kLegendDepths[i]);
            return false;
        }
    }
    if (!RefAtDepth(root, kDepthIcons, "ds2IconStrip")) {
        logger::Write("WorldMap: legend icons not found, no waypoint row");
        return false;
    }
    const std::string ft = Pv("ds2Lbl8");  // Fast Travel: the model for the new label
    double ftX = 0, ftW = 0, ftH = 0, ftScale = 0;
    if (!Num(root, ft + "._x", ftX) || !Num(root, ft + "._width", ftW) || !Num(root, ft + "._height", ftH) ||
        !Num(root, ft + "._xscale", ftScale) || ftW <= 0 || ftH <= 0 || ftScale <= 0) {
        logger::Write("WorldMap: legend Fast Travel text not readable, no waypoint row");
        return false;
    }
    double s = ftScale / 100;
    double gap = (y[kLegendRows - 1] - y[0]) / (kLegendRows - 1);
    if (!(gap > 10 && gap < 40)) gap = kSwfRowGap;
    double c = ftH / 2;              // a row's centre below its label's _y (the top of the field's box)
    double wpY = y[kRowFirstMoved];  // the Waypoint row takes Key's place; Key and the rows below move down
    double sx = 0, sy = 0;
    if (!Num(root, Pv("ds2IconStrip._x"), sx) || !Num(root, Pv("ds2IconStrip._y"), sy) || !std::isfinite(sx) ||
        !std::isfinite(sy)) {
        logger::Write("WorldMap: legend icon position not readable, no waypoint row");
        return false;
    }

    double depth = 0;
    gfx::Value d;
    if (gfx::InvokeResult(root, Pv("getNextHighestDepth").c_str(), nullptr, 0, d)) d.Num(depth);
    gfx::ReleaseValue(d);
    if (!(depth > 0 && depth < 1048000)) depth = 1000;

    // Icons: copies of the strip. The copy made by duplicateMovieClip came out at (0, 0) in game (not at the
    // strip's place), so every copy is placed explicitly.
    //   ds2WpIcon: moved so its primary quest circle (the marker's art) is on the Waypoint row;
    //   ds2LegendLow: one row down, shows Key .. Fast Travel in their new places;
    //   the original strip keeps Death .. Secondary Quest.
    double wpDy = wpY - y[kRowPrimary];
    gfx::Value dup[2] = {gfx::Value::String("ds2WpIcon"), gfx::Value::Number(depth)};
    gfx::Invoke(root, Pv("ds2IconStrip.duplicateMovieClip").c_str(), dup, 2);
    dup[0] = gfx::Value::String("ds2LegendLow");
    dup[1] = gfx::Value::Number(depth + 1);
    gfx::Invoke(root, Pv("ds2IconStrip.duplicateMovieClip").c_str(), dup, 2);
    double copyX = 0, copyY = 0, lowY = 0;
    if (!Num(root, Pv("ds2WpIcon._x"), copyX) || !Num(root, Pv("ds2LegendLow._y"), lowY)) {
        logger::Write("WorldMap: could not copy the legend icons, no waypoint row");
        RemoveLegendRow(root);
        return false;
    }
    Num(root, Pv("ds2WpIcon._y"), copyY);
    gfx::SetNumber(root, Pv("ds2WpIcon._x").c_str(), sx);
    gfx::SetNumber(root, Pv("ds2WpIcon._y").c_str(), sy + wpDy);
    gfx::SetNumber(root, Pv("ds2LegendLow._x").c_str(), sx);
    gfx::SetNumber(root, Pv("ds2LegendLow._y").c_str(), sy + gap);
    double wx = 0, wy = 0;
    Num(root, Pv("ds2WpIcon._x"), wx);
    Num(root, Pv("ds2WpIcon._y"), wy);
    Num(root, Pv("ds2LegendLow._y"), lowY);

    // Masks (m_MapPreview coordinates), split halfway between rows.
    double x0 = sx + kIconLeft - 6, x1 = sx + kIconRight + 11;
    double split = (y[kRowSecondary] + y[kRowFirstMoved]) / 2 + c;          // Secondary Quest | Key (old places)
    double wpTop = std::max(split, wpY + c - (y[kRowPrimary] - y[0]) / 2);  // not into the Death icon above
    double wpBottom = wpY + c + gap / 2;
    double lowTop = std::max(wpBottom, split + gap);
    double top = sy + kIconTop - 10, bottom = sy + kIconBottom + gap + 10;
    const struct {
        const char* mask;
        const char* clip;
        double y0, y1;
    } masks[] = {{"ds2WpMask", "ds2WpIcon", wpTop, wpBottom},
                 {"ds2LowMask", "ds2LegendLow", lowTop, bottom},
                 {"ds2TopMask", "ds2IconStrip", top, split}};
    for (int i = 0; i < 3; ++i) {
        gfx::Value mk[2] = {gfx::Value::String(masks[i].mask), gfx::Value::Number(depth + 2 + i)};
        gfx::Invoke(root, Pv("createEmptyMovieClip").c_str(), mk, 2);
        FillRect(root, Pv(masks[i].mask), x0, masks[i].y0, x1, masks[i].y1);
        if (!SetMask(root, masks[i].clip, masks[i].mask)) {  // a copy would show the whole strip: give up
            logger::Info("WorldMap: could not mask the legend icons ({}), no waypoint row", masks[i].clip);
            RemoveLegendRow(root);
            return false;
        }
    }

    // Label: Fast Travel's field on the Waypoint row. _x/_y of the game's fields are their box's top left (Fast
    // Travel reads x 914.0; its SWF origin is 915.75 and its box starts 2 px * scale left of that), and a created
    // field's box starts at its _x/_y, so the same values put the text in the same place.
    gfx::Value tf[6] = {gfx::Value::String("ds2WpLabel"), gfx::Value::Number(depth + 5), gfx::Value::Number(0),
                        gfx::Value::Number(0), gfx::Value::Number(ftW / s), gfx::Value::Number(ftH / s)};
    gfx::Invoke(root, Pv("createTextField").c_str(), tf, 6);
    std::string label = Pv("ds2WpLabel");
    double probe = 0;
    if (!Num(root, label + "._x", probe)) {
        logger::Write("WorldMap: could not create the legend label, no waypoint row");
        RemoveLegendRow(root);
        return false;
    }
    gfx::SetNumber(root, (label + "._xscale").c_str(), ftScale);
    gfx::SetNumber(root, (label + "._yscale").c_str(), ftScale);
    gfx::SetNumber(root, (label + "._x").c_str(), ftX);
    gfx::SetNumber(root, (label + "._y").c_str(), wpY);
    gfx::SetValue(root, (label + ".selectable").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (label + ".multiline").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (label + ".wordWrap").c_str(), gfx::Value::Bool(false));
    gfx::SetValue(root, (label + ".html").c_str(), gfx::Value::Bool(false));
    double embed = 1;
    Num(root, ft + ".embedFonts", embed);
    gfx::SetValue(root, (label + ".embedFonts").c_str(), gfx::Value::Bool(embed != 0));
    gfx::Value fmt;
    bool haveFmt =
        gfx::InvokeResult(root, (ft + ".getTextFormat").c_str(), nullptr, 0, fmt) && (fmt.type & 0x8F) >= 8;
    if (haveFmt) gfx::Invoke(root, (label + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::SetString(root, (label + ".text").c_str(), kLegendLabel);
    if (haveFmt) gfx::Invoke(root, (label + ".setTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    gfx::Value filters;
    if (gfx::GetValue(root, (ft + ".filters").c_str(), filters) && (filters.type & 0x8F) >= 8)
        gfx::SetValue(root, (label + ".filters").c_str(), filters);
    gfx::ReleaseValue(filters);

    // Key .. Fast Travel labels one row down (their icons are in ds2LegendLow).
    for (int i = kRowFirstMoved; i < kLegendRows; ++i) {
        char path[32];
        std::snprintf(path, sizeof(path), "ds2Lbl%d._y", i);
        gfx::SetNumber(root, Pv(path).c_str(), y[i] + gap);
    }

    double lx = 0, ly = 0, ftY = 0, keyY = 0;
    Num(root, label + "._x", lx);
    Num(root, label + "._y", ly);
    Num(root, ft + "._y", ftY);
    Num(root, Pv("ds2Lbl3._y"), keyY);
    logger::Info("WorldMap: legend waypoint row added after Secondary Quest (row spacing {:.2f}, scale {:.1f} %; "
                 "label at ({:.1f}, {:.1f}), Fast Travel x {:.1f}, format {}, embedded {}; Key moved {:.1f} -> {:.1f}, "
                 "Fast Travel {:.1f} -> {:.1f})",
                 gap, ftScale, lx, ly, ftX, haveFmt ? "copied" : "MISSING", embed != 0, y[kRowFirstMoved], keyY,
                 y[kLegendRows - 1], ftY);
    logger::Info("WorldMap: legend icons: strip at ({:.1f}, {:.1f}); waypoint copy created at ({:.1f}, {:.1f}), "
                 "placed at ({:.1f}, {:.1f}) (moved {:.1f}), mask y {:.1f}..{:.1f}; lower rows copy at y {:.1f}, mask "
                 "y {:.1f}..{:.1f}; strip mask y {:.1f}..{:.1f}; mask x {:.1f}..{:.1f}; depths {:.0f}..{:.0f}",
                 sx, sy, copyX, copyY, wx, wy, wpDy, wpTop, wpBottom, lowY, lowTop, bottom, top, split, x0, x1, depth,
                 depth + 5);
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
    if (!ok || tint != g_loggedLegendTint) {  // once per colour (and every failure)
        g_loggedLegendTint = ok ? tint : -1;
        float rgb[3];
        waypoint::TintRgb(rgb);
        logger::Info("WorldMap: legend waypoint icon tint {} (multipliers {:.2f} {:.2f} {:.2f}, as the map marker)",
                     ok ? "applied" : "FAILED (icon left gold)", rgb[0], rgb[1], rgb[2]);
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

// ---- Test (flag file DS2Fix_mapquesttest) ----
// Game thread, from OnTick while the map is open. Drives the pointer with relative mouse moves, steering on
// _root._xmouse / _ymouse (the stage pixels per sent unit are measured from each move, as menuscroll's test does).
enum class TestStep { Off, Start, ListOpen, Aim, Press, Release, Drag, Check, Wheel, WheelCheck, Done };
enum class TestCase { Click, Drag, Wheel, Control };
struct QuestTest {
    TestStep step = TestStep::Off;
    TestCase what = TestCase::Click;
    ULONGLONG at = 0;  // next action not before this tick
    double tx = 0, ty = 0;
    int moves = 0, dragMoves = 0;
    double lastX = 0, lastY = 0, gainX = 1, gainY = 1;
    long sentX = 0, sentY = 0;
    bool moved = false;
    float cx0 = 0, cy0 = 0, scale0 = 1;
    long wheel0 = 0;
    double sel0 = 0;
    bool openedList = false;
    int failures = 0;
    std::string summary;
};
QuestTest g_qt;

const char* CaseName(TestCase c) {
    switch (c) {
        case TestCase::Click: return "click on a list entry";
        case TestCase::Drag: return "drag on the list";
        case TestCase::Wheel: return "wheel over the list";
        default: return "control click on the map";
    }
}

void SendMouse(DWORD flags, long dx = 0, long dy = 0, DWORD data = 0) {
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.mouseData = data;
    in.mi.dwFlags = flags;
    input::Send(in);
}

bool Center(float& x, float& y) {
    auto obj = reinterpret_cast<const uint8_t*>(g_mapObject.load());
    if (!obj) return false;
    x = *reinterpret_cast<const float*>(obj + 0x1C0);
    y = *reinterpret_cast<const float*>(obj + 0x1C4);
    return true;
}

void TestResult(bool ok, const std::string& line) {
    logger::Info("MapQuestTest: {} -> {}", line, ok ? "ok" : "FAIL");
    if (!ok) ++g_qt.failures;
    g_qt.summary += std::string(g_qt.summary.empty() ? "" : "; ") + CaseName(g_qt.what) + (ok ? " ok" : " FAIL");
}

void TestFinish(void* movie, const char* why) {
    if (why) {
        ++g_qt.failures;
        g_qt.summary += std::string(g_qt.summary.empty() ? "" : "; ") + why;
    }
    if (movie && g_qt.openedList) {  // leave the screen as it was
        gfx::Value off = gfx::Value::Bool(false);
        gfx::Invoke(movie, "_root.ShowSubMenu", &off, 1);
        gfx::Invoke(movie, "_root.UpdateQuestDisplayState", &off, 1);
    }
    logger::Info("MapQuestTest: {} ({})", g_qt.failures ? "FAIL" : "PASS", g_qt.summary);
    g_qt.step = TestStep::Done;
}

// Stage point of the first entry of the visible list (or the list's middle).
bool EntryPoint(void* movie, double& x, double& y) {
    std::string menu = QuestMenu(movie), list = menu.substr(0, menu.size() - std::strlen(".m_Menu"));
    Rect r;
    if (!(Visible(movie, list + ".m_Renderer1") && StageBounds(movie, list + ".m_Renderer1", r)) &&
        !StageBounds(movie, list, r))
        return false;
    x = (r.x0 + r.x1) / 2;
    y = (r.y0 + r.y1) / 2;
    return true;
}

void Aim(double x, double y, TestCase what) {
    g_qt.tx = x;
    g_qt.ty = y;
    g_qt.what = what;
    g_qt.moves = 0;
    g_qt.moved = false;
    g_qt.step = TestStep::Aim;
}

// Picks the next case once one is done.
void NextCase(void* movie, ULONGLONG now) {
    g_qt.at = now + 300;
    double x = 0, y = 0;
    switch (g_qt.what) {
        case TestCase::Click:  // the click opened the quest's steps: drag on that list
            if (!EntryPoint(movie, x, y)) return TestFinish(movie, "no list entry for the drag");
            return Aim(x, y, TestCase::Drag);
        case TestCase::Drag:  // the pointer is still on the list
            g_qt.what = TestCase::Wheel;
            g_qt.step = TestStep::Wheel;
            return;
        case TestCase::Wheel: {  // a map point off the panel and off the screen's controls
            const double pts[][2] = {{900, 250}, {640, 360}, {900, 500}, {450, 450}, {1000, 200}, {300, 300}};
            for (auto& p : pts)
                if (OnMapArea(p[0], p[1]) && !OverQuestPanel(movie, p[0], p[1])) return Aim(p[0], p[1], TestCase::Control);
            logger::Write("MapQuestTest: no map point beside the panel, control click skipped");
            return TestFinish(movie, nullptr);
        }
        default: return TestFinish(movie, nullptr);
    }
}

void TestTick(ULONGLONG now) {
    if (g_qt.step == TestStep::Off || g_qt.step == TestStep::Done || now < g_qt.at) return;
    void* movie = g_mapMovie;
    float cx = 0, cy = 0, width = g_view[2] - g_view[0];
    if (!movie || !Center(cx, cy) || !(width > 0)) return;
    double mx = 0, my = 0;
    bool have = gfx::GetNumber(movie, "_root._xmouse", mx) && gfx::GetNumber(movie, "_root._ymouse", my);
    switch (g_qt.step) {
        case TestStep::Start:  // the map just opened: open the quest list (what Tab does)
            if (!QuestListOpen(movie)) {
                gfx::Value on = gfx::Value::Bool(true);
                gfx::Invoke(movie, "_root.UpdateQuestDisplayState", &on, 1);
                g_qt.openedList = true;
            }
            g_qt.step = TestStep::ListOpen;
            g_qt.at = now + 1000;
            return;
        case TestStep::ListOpen: {
            double x = 0, y = 0;
            if (!QuestListOpen(movie)) return TestFinish(movie, "quest list did not open");
            if (!EntryPoint(movie, x, y)) return TestFinish(movie, "no quest list entry found");
            if (!OverQuestPanel(movie, x, y)) return TestFinish(movie, "entry not inside the panel bounds");
            logger::Info("MapQuestTest: quest list open, first entry at ({:.0f}, {:.0f}); view center ({:.1f}, {:.1f}), "
                         "view width {:.1f}",
                         x, y, cx, cy, width);
            return Aim(x, y, TestCase::Click);
        }
        case TestStep::Aim: {
            if (!have) return;
            if (std::abs(mx - g_qt.tx) <= 3 && std::abs(my - g_qt.ty) <= 3) {
                g_qt.step = TestStep::Press;
                g_qt.at = now + 150;
                return;
            }
            if (g_qt.moves >= 60) return TestFinish(movie, "pointer never reached the target");
            if (g_qt.moved) {  // what the last move did
                double ox = mx - g_qt.lastX, oy = my - g_qt.lastY;
                if (std::abs(ox) > 1 && std::abs(g_qt.sentX) > 2) g_qt.gainX = std::clamp(g_qt.sentX / ox, 0.1, 20.0);
                if (std::abs(oy) > 1 && std::abs(g_qt.sentY) > 2) g_qt.gainY = std::clamp(g_qt.sentY / oy, 0.1, 20.0);
            }
            g_qt.sentX = static_cast<long>(std::clamp((g_qt.tx - mx) * g_qt.gainX, -300.0, 300.0));
            g_qt.sentY = static_cast<long>(std::clamp((g_qt.ty - my) * g_qt.gainY, -300.0, 300.0));
            if (g_qt.sentX == 0 && g_qt.sentY == 0) g_qt.sentX = g_qt.tx > mx ? 1 : -1;
            g_qt.lastX = mx;
            g_qt.lastY = my;
            g_qt.moved = true;
            ++g_qt.moves;
            g_qt.at = now + 60;
            SendMouse(MOUSEEVENTF_MOVE, g_qt.sentX, g_qt.sentY);
            return;
        }
        case TestStep::Press:
            g_qt.cx0 = cx;
            g_qt.cy0 = cy;
            logger::Info("MapQuestTest: {} at ({:.0f}, {:.0f}) (on the panel: {}): center before ({:.1f}, {:.1f})",
                         CaseName(g_qt.what), mx, my, OverQuestPanel(movie, mx, my) ? "yes" : "no", cx, cy);
            SendMouse(MOUSEEVENTF_LEFTDOWN);
            g_qt.dragMoves = 0;
            g_qt.step = g_qt.what == TestCase::Drag ? TestStep::Drag : TestStep::Release;
            g_qt.at = now + (g_qt.what == TestCase::Drag ? 100 : 80);
            return;
        case TestStep::Drag:  // about 60 stage pixels to the right in 6 steps, button held
            if (g_qt.dragMoves++ < 6) {
                SendMouse(MOUSEEVENTF_MOVE, static_cast<long>(10 * g_qt.gainX), 0);
                g_qt.at = now + 50;
                return;
            }
            g_qt.step = TestStep::Release;
            return;
        case TestStep::Release:
            SendMouse(MOUSEEVENTF_LEFTUP);
            g_qt.step = TestStep::Check;
            g_qt.at = now + 900;
            return;
        case TestStep::Check: {
            double d = std::hypot(cx - g_qt.cx0, cy - g_qt.cy0);
            char line[192];
            std::snprintf(line, sizeof(line), "%s: center after (%.1f, %.1f), moved %.2f (view width %.1f), glide %s",
                          CaseName(g_qt.what), cx, cy, d, width, g_glide ? "on" : "off");
            if (g_qt.what == TestCase::Control)
                TestResult(d > width * 0.01, std::string(line) + " [must move]");
            else
                TestResult(d <= width * 0.002 && !g_glide, std::string(line) + " [must stay]");
            return NextCase(movie, now);
        }
        case TestStep::Wheel: {
            g_qt.cx0 = cx;
            g_qt.cy0 = cy;
            g_qt.scale0 = g_scale;
            g_qt.wheel0 = input::WheelTotal();
            g_qt.sel0 = -1;
            gfx::GetNumber(movie, (QuestMenu(movie) + ".selectedIndex").c_str(), g_qt.sel0);
            SendMouse(MOUSEEVENTF_WHEEL, 0, 0, static_cast<DWORD>(-WHEEL_DELTA));  // one notch down
            g_qt.step = TestStep::WheelCheck;
            g_qt.at = now + 600;
            return;
        }
        case TestStep::WheelCheck: {
            double sel = -1;
            gfx::GetNumber(movie, (QuestMenu(movie) + ".selectedIndex").c_str(), sel);
            long seen = input::WheelTotal() - g_qt.wheel0;
            float scale = g_scale;
            double d = std::hypot(cx - g_qt.cx0, cy - g_qt.cy0);
            char line[192];
            std::snprintf(line, sizeof(line),
                          "wheel over the list (wheel seen %ld): zoom %.3f -> %.3f, selection %.0f -> %.0f, center moved "
                          "%.2f",
                          seen, g_qt.scale0, scale, g_qt.sel0, sel, d);
            TestResult(seen != 0 && scale == g_qt.scale0 && d <= width * 0.002, std::string(line) + " [zoom must stay]");
            return NextCase(movie, now);
        }
        default: return;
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

// ---- Log: what the map shows (game thread)
// What the game's map object holds for the full map: its area name (+0x50 Name), the map region the view draws
// (+0x110, see collectibles.cpp) and that region's tile count (region +0x28: room meshes and icons), and the view
// (center +0x1C0, visible rect +0x17C). False if no full map was seen.
struct MapState {
    char area[64];
    bool region;
    int tiles;
    float cx, cy, w, h;
};
bool MapStateRaw(MapState& st) {
    st = {};
    st.tiles = -1;
    auto obj = static_cast<const uint8_t*>(g_mapObject.load(std::memory_order_relaxed));
    if (!obj) return false;
    __try {
        if (*reinterpret_cast<const uint64_t*>(obj + 0x50))
            if (const char* s = itemhelp::NameString(obj + 0x50)) strncpy_s(st.area, s, _TRUNCATE);
        auto region = *reinterpret_cast<const uint8_t* const*>(obj + 0x110);
        st.region = region != nullptr;
        if (region) st.tiles = *reinterpret_cast<const int*>(region + 0x28);
        st.cx = *reinterpret_cast<const float*>(obj + 0x1C0);
        st.cy = *reinterpret_cast<const float*>(obj + 0x1C4);
        auto v = reinterpret_cast<const float*>(obj + 0x17C);
        st.w = v[2] - v[0];
        st.h = v[3] - v[1];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game drew the full map's icons with map data for the view in the last half second.
bool GameMapShown(ULONGLONG now) {
    ULONGLONG t = waypoint::LastFullIconPass();
    return t && now - t < 500;
}

// One line on what the map screen shows: logged a second after it opens, and again when the game's map appears
// later in the same open (a map that opened empty, e.g. right after a load while the area's map was not set up).
std::string MapStateText(ULONGLONG now) {
    MapState st;
    if (!MapStateRaw(st)) return "map object not readable";
    char buf[512];
    std::snprintf(buf, sizeof(buf),
                  "area %s, map region %s (%d tiles), game's map icons %s; view %.0f x %.0f world units around "
                  "(%.0f, %.0f), zoom %.2f; icon scale %.2f (game's %.2f), viewport %d x %d px (quest marker %.0f px, "
                  "%.0f world units); "
                  "map ViewWidth %.0f, game zoom %.2f",
                  st.area[0] ? st.area : "(none)", st.region ? "set" : "NONE", st.tiles,
                  GameMapShown(now) ? "drawn" : "NOT drawn (no map data for this view)", st.w, st.h, st.cx, st.cy,
                  g_scale.load(), g_iconScale.load(), g_gameIconScale.load(), g_viewportW.load(), g_viewportH.load(),
                  mapiconlogic::IconPixels(waypoint::kMarkerSize, g_iconScale.load()),
                  waypoint::kMarkerSize * IconUnitWorld(), g_refWidth.load(), g_gameZoom.load());
    return buf;
}

// Game thread, every frame.
void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    static timing::DeltaTimer timer;
    static long lastWheel = 0;
    static bool wasOpen = false;
    // Log state: when the map opened, whether its state line is still due / the game's map is still missing, and
    // a wheel zoom not logged yet (logged once the wheel rests: start zoom, notches, last turn).
    static ULONGLONG openedAt = 0, wheelAt = 0;
    static bool stateDue = false, mapMissing = false;
    static float wheelFrom = 0;
    static long wheelNotches = 0;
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
            if (wheelNotches)
                logger::Info("WorldMap: zoom {:.2f} -> {:.2f} (wheel, {:+} notches, + = in)", wheelFrom,
                             g_scale.load(), wheelNotches);
            logger::Info("WorldMap: closed (zoom {:.2f}){}", g_scale.load(),
                         mapMissing ? "; the game showed no map the whole time it was open" : "");
            wheelNotches = 0;
            stateDue = mapMissing = false;
            if (g_qt.step != TestStep::Off && g_qt.step != TestStep::Start && g_qt.step != TestStep::Done)
                TestFinish(nullptr, "map closed during the test");
            g_pendX = g_pendY = 0;
            g_glide = false;
            g_travel = false;
            g_lockCenter = false;
        }
        g_panelLogged = false;
        wasOpen = false;
        return;
    }
    if (!wasOpen) {
        logger::Info("WorldMap: opened (zoom {:.2f})", g_scale.load());
        if (g_qt.step == TestStep::Start) g_qt.at = now + 1500;  // let the screen settle
        openedAt = now;
        stateDue = true;
        mapMissing = false;
        wheelNotches = 0;
    }
    wasOpen = true;
    if (stateDue && now - openedAt >= 1000) {
        stateDue = false;
        mapMissing = !GameMapShown(now);
        logger::Info("WorldMap: {}: {}", mapMissing ? "the game shows NO map here" : "map shown",
                     MapStateText(now));
    } else if (mapMissing && GameMapShown(now)) {
        mapMissing = false;
        logger::Info("WorldMap: the game's map appeared {:.1f} s after opening: {}", (now - openedAt) / 1000.0,
                     MapStateText(now));
    }
    if (wheelNotches && now - wheelAt >= 600) {
        logger::Info("WorldMap: zoom {:.2f} -> {:.2f} (wheel, {:+} notches, + = in); {}", wheelFrom, g_scale.load(),
                     wheelNotches, MapStateText(now));
        wheelNotches = 0;
    }
    if (dw <= -120 || dw >= 120) {  // scroll up = zoom in
        lastWheel = wheel - dw % 120;
        void* movie = g_mapMovie;
        double mx = 0, my = 0;
        if (movie && gfx::GetNumber(movie, "_root._xmouse", mx) && gfx::GetNumber(movie, "_root._ymouse", my) &&
            OverQuestPanel(movie, mx, my)) {
            StepQuestList(movie, dw / 120);
            dw = 0;  // no zoom
        }
        if (dw / 120 != 0) {
            if (!wheelNotches) wheelFrom = g_scale;
            wheelNotches += dw / 120;
            wheelAt = now;
        }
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
    TestTick(now);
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

bool ViewCenter(float& x, float& y) {
    auto obj = reinterpret_cast<const uint8_t*>(g_mapObject.load());
    if (!obj) return false;
    __try {
        x = *reinterpret_cast<const float*>(obj + 0x1C0);
        y = *reinterpret_cast<const float*>(obj + 0x1C4);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ClickMoving() { return g_glide || g_travel; }

void* MapMovie() { return g_mapMovie.load(std::memory_order_relaxed); }
void* MapObject() { return g_anyMapObject.load(std::memory_order_relaxed); }

float IconUnitWorld() {
    float v[4];
    if (!ViewRect(v)) return 0;
    return mapiconlogic::WorldPerUnit(v[2] - v[0], g_iconScale.load(std::memory_order_relaxed),
                                      static_cast<float>(g_viewportW.load(std::memory_order_relaxed)));
}

bool GameIconParams(float& refViewWidth, float& iconScale, float& viewportW) {
    refViewWidth = g_refWidth.load(std::memory_order_relaxed);
    iconScale = g_iconScale.load(std::memory_order_relaxed);
    viewportW = static_cast<float>(g_viewportW.load(std::memory_order_relaxed));
    return refViewWidth > 0 && iconScale > 0 && viewportW > 0;
}

bool ViewRect(float out[4]) {
    for (int i = 0; i < 4; ++i) out[i] = g_view[i].load(std::memory_order_relaxed);
    return out[2] > out[0] && out[3] > out[1];
}

void GlideTo(float x, float y) {
    g_targetX = x;
    g_targetY = y;
    g_travel = false;
    g_glide = true;
}

float Zoom() { return g_scale.load(std::memory_order_relaxed); }

void SetZoom(float scale) { g_scale = std::clamp(scale, kMinScale, kMaxScale); }

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_mapquesttest";
    if (GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileW(flag.c_str());  // one run
        g_qt.step = TestStep::Start;
        logger::Write("MapQuestTest: on (open the world map: the quest list click / drag / wheel check runs there)");
    }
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
    if (uintptr_t iconSize = memory::Resolve(patches::kMapIconSize)) {
        g_iconSizeHook = safetyhook::create_mid(reinterpret_cast<void*>(iconSize), OnIconSize);
        g_iconSizeOn = static_cast<bool>(g_iconSizeHook);
    }
    if (!g_iconSizeOn) logger::Write("WorldMap: icon size NOT applied (icons stay the game's pixel size)");
    framelimiter::AddTickListener(OnTick);
    input::AddKeyFilter(OnKey);
    gfx::AddInvokeFilter(OnInvoke);
    hud::AddDrawListener(OnDraw);
    logger::Write("WorldMap: installed (mouse wheel zoom, movement keys pan, click to select)");
}
}  // namespace fixes::worldmap
