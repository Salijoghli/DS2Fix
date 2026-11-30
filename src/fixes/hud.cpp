// HUD: hide all of it (always or with a toggle key) or hide individual elements.
//
// Whole HUD: the UIManager (static singleton, pointer resolved from its getter at 0x140124C24) has a hideUI
// byte at +0x08 and a refcount at +0x1D8; the game sets the flag for cutscenes (script setHideUI). Every UI
// control without IgnoreHideUI then stops drawing, and Flash clips get _visible = false. Menus, the quest
// popup and the death menu ignore it. We write the flag each frame as (game wants it hidden || we do), right
// before Hud::Update reads it, and give it back when we stop hiding.
//
// Elements: the Hud object stores each widget's ID (minimap +0x210, prompts +0x20C, ...). Widgets are found
// with UIElement::FindByID (vtable 0x238) and hidden with SetVisible(false) (vtable 0x68), the same path as
// the script setControlVisible. Done after Hud::Update each frame so the game can't re-show them in between.
//
// Layout: parts with their own SWF (health, souls, top-right icon) are UIFlashControls. Each frame the control's
// draw (0x140A0458C) gives its movie a viewport = the control's screen rectangle (position +0x114, size +0x11C *
// scale +0x130, in pixels), and the movie (stage 600x256 / 550x85 / 300x300, ShowAll) is drawn and clipped inside
// it. Moving the clip inside the movie cut it off at the box edge, so these parts are moved and scaled by moving and
// scaling the viewport itself (hook on MovieImpl::SetViewport). The other parts are clips of the full-screen
// hudcanvas movie (1280x720 stage) and are still moved with _x/_y/_xscale/_yscale.
//
// Soul Splitter prompt (_root.splitterprompt, a hudcanvas clip): not user-movable. It is pinned under the top-right
// gear icon (the ActiveGear control's box, as the SetViewport hook last drew it, moved or not), converted into
// hudcanvas stage units, and scales with that box. [HUD] HideSplitterPrompt forces it invisible and off screen
// every frame (dropping the SplitterPrompt_Show call alone did not hide it).
//
// Gun ammo pips (_root.gunPipsContainer, "IIIIIIIIII" left of the icon) and the gun overheat meter
// (_root.hudGunOverheat) are hudcanvas clips too, placed next to the gear icon but not part of its movie, so moving
// the ActiveGear box left them behind. They follow the box: shifted by the box's move and scaled with it about its
// top-left corner (box as the game draws it -> box as we draw it), which keeps their place relative to the icon.
//
// Always show ([HUD] AlwaysShowHealth / AlwaysShowPotions / AlwaysShowGilt): the parts the game fades out when nothing
// happens. Each is kept up through the game's own "show it" path, only in gameplay (gamestate::InGameplay: no menu,
// NPC dialogue, cutscene or loading screen) and only while the hide-UI flag is clear (the game's cutscene hide, our
// HideAll / toggle key); outside that the game's fade runs as usual. A DS2Fix Hide* option of the same part wins.
//   - Health, wrath and experience bars (HudHealth.swf, root timeline off / buildOn / on / buildOff). Their
//     controller (HudHealthWrathControl+0x1D0, update 0x14025977C) plays buildOn when something changed (byte +0x4C
//     "changed", cleared at the end of each update; health / wrath / combat ...) and the bars are off (+0x53 state:
//     0 off, 1 fading on, 2 on, 3 fading off, set by the movie's signalBar* calls), and restarts a 4.5 s timer (+0x68
//     from +0x78); when it runs out while on (+0x50 auto-hide, 1) it plays buildOff. We set +0x4C every HUD update.
//   - Potion slots (hudcanvas _root.gearmenu): the HudGear update tells the movie stayGearActive(+0x1A4 || +0x1A5),
//     +0x1A5 = the bars are on, so they follow the bars; otherwise the movie fades them out 0.1 s after the last
//     change (onGearUpdate). The kHudGearUpdate hook sets +0x1A4 (the input reason) before the game's update runs, so
//     its own gates still apply.
//   - Gilt counter (HudSouls.swf): the HudSouls control keeps the movie's forceShow on while its display timer
//     (+0x1E4, seconds) runs (setForceShow on change, InitialDisplayTime after a change); the movie fades out 5 s after
//     the last change unless forceShow. We keep that timer at 1 s or more.
// Not auto-hiding (nothing to do): the top-right gear icon (shown while gear, a secondary weapon or Ruin is there),
// the minimap (only scripted fadeOn / fadeOff); combo counter, wrath quick-select and item pop-ups are events.

#include "fixes/hud.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstring>
#include <format>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "hudpresetlogic.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "settings.h"

namespace fixes::hud {
namespace {
constexpr const wchar_t* kSection = L"HUD";

struct Element {
    const wchar_t* key;  // ini key
    const char* name;
    int idOffset;        // offset of the widget ID in the Hud object
    bool hide = false;
    bool reshow = false;  // was hidden, now shown again: SetVisible(true) once
};
std::atomic<bool> g_hideSplitter{false};  // [HUD] HideSplitterPrompt
Element g_elements[] = {
    {L"HideMinimap", "minimap", 0x210},
    {L"HideButtonPrompts", "button prompts", 0x20C},
    {L"HideBossHealth", "boss health", 0x1EC},
    {L"HideComboCounter", "combo counter", 0x1DC},
    {L"HideSouls", "gilt and XP pop-ups", 0x1D0},
    {L"HideReticle", "target reticle", 0x21C},
};

SafetyHookInline g_hook;
void** g_uiManagerPtr = nullptr;  // global holding UIManager*
bool g_hideAll = false;           // current state (ini HideAll, flipped by the toggle key)
bool g_weHid = false;             // we forced the flag on last frame
int g_toggleKey = 'H';
bool g_keyWasDown = false;

using FindById_t = void*(__fastcall*)(void*, int);
using IsVisible_t = bool(__fastcall*)(void*);
using SetVisible_t = void(__fastcall*)(void*, bool);

void** Vtbl(void* obj) { return *reinterpret_cast<void***>(obj); }

std::atomic<int> g_editorHide{-1};  // camera editor: -1 none, 0 HUD shown, 1 hidden (overrides g_hideAll)

void PollToggle() {
    if (!g_toggleKey) return;
    bool down = input::KeyDown(g_toggleKey);
    if (down && !g_keyWasDown && g_editorHide.load(std::memory_order_relaxed) < 0) {  // the editor has its own key
        g_hideAll = !g_hideAll;
        logger::Write(g_hideAll ? "HUD: hidden (toggle key)" : "HUD: shown (toggle key)");
    }
    g_keyWasDown = down;
}

void ApplyHideAll() {
    if (!g_uiManagerPtr) return;
    auto ui = reinterpret_cast<uint8_t*>(*g_uiManagerPtr);
    if (!ui) return;
    bool gameWants = *reinterpret_cast<int32_t*>(ui + 0x1D8) > 0;  // refcount from script setHideUI
    int editor = g_editorHide.load(std::memory_order_relaxed);
    if (editor >= 0 ? editor == 1 : g_hideAll) {
        ui[0x08] = 1;
        g_weHid = true;
    } else if (g_weHid) {
        ui[0x08] = gameWants ? 1 : 0;  // hand the flag back to the game
        g_weHid = false;
    }
}

void ApplyElements(void* hud) {
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    for (auto& e : g_elements) {
        if (!e.hide && !e.reshow) continue;
        int id = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + e.idOffset);
        void* w = findById(hud, id);
        if (!w) continue;
        if (e.reshow) {
            reinterpret_cast<SetVisible_t>(Vtbl(w)[0x68 / 8])(w, true);
            e.reshow = false;
            continue;
        }
        if (reinterpret_cast<IsVisible_t>(Vtbl(w)[0x70 / 8])(w))
            reinterpret_cast<SetVisible_t>(Vtbl(w)[0x68 / 8])(w, false);
    }
}

// ---- diagnostic: log the Flash paths the game reads/calls ([HUD] LogClipPaths = 1, undocumented) ----
SafetyHookInline g_getVarHook;
SafetyHookInline g_invokeHook;
std::mutex g_pathMutex;
std::set<std::string> g_seenPaths;

void LogPath(const char* kind, void* root, const char* path) {
    if (!path) return;
    std::lock_guard lock(g_pathMutex);
    if (g_seenPaths.size() > 2000) return;
    std::string key = std::string(kind) + path;
    if (!g_seenPaths.insert(key).second) return;
    logger::Info("HUD[paths]: {} root={:#x} {}", kind, reinterpret_cast<uintptr_t>(root), path);
}

bool __fastcall GetVariableDetour(void* root, void* out, const char* path) {
    LogPath("get", root, path);
    return g_getVarHook.call<bool>(root, out, path);
}

bool __fastcall InvokeDetour(void* root, const char* path, void* result, const void* args, unsigned n) {
    LogPath("invoke", root, path);
    return g_invokeHook.call<bool>(root, path, result, args, n);
}

// Probe likely clip names on the main HUD movie once, and log the AS2 ObjectInterface vtable.
struct GfxValue {
    void* objif;
    uint32_t type;
    uint32_t pad;
    union {
        double n;
        bool b;
        void* p;
        const char* s;
    };
};
using GetVariable_t = bool(__fastcall*)(void*, GfxValue*, const char*);
// ---- Flash clip helpers ----
// True if p points into the game exe's image (used to sanity-check vtable pointers before calling through them).
bool InImage(const void* p) {
    static uintptr_t lo = 0, hi = 0;
    if (!lo) {
        lo = memory::ModuleBase();
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(lo + reinterpret_cast<IMAGE_DOS_HEADER*>(lo)->e_lfanew);
        hi = lo + nt->OptionalHeader.SizeOfImage;
    }
    auto v = reinterpret_cast<uintptr_t>(p);
    return v >= lo && v < hi;
}

using SetVariable_t = bool(__fastcall*)(void*, const char*, const GfxValue*, int);

// AS2::MovieRoot of the main HUD movie (ui_core/HudHealth), reached through the minimap clip widget.
void* MainHudRoot(void* hud) {
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    int id = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + 0x210);
    auto w = reinterpret_cast<uint8_t*>(findById(hud, id));
    if (!w) return nullptr;
    void* movie = *reinterpret_cast<void**>(w + 0x190);
    return movie ? *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18) : nullptr;
}

void ReleaseValue(GfxValue& v) {
    if ((v.type & 0x40) && v.objif)
        reinterpret_cast<void(__fastcall*)(void*, GfxValue*, void*)>(Vtbl(v.objif)[2])(v.objif, &v, v.p);
    v = {};
}

bool GetNumber(void* root, const std::string& path, double& out) {
    GfxValue v{};
    bool ok = reinterpret_cast<GetVariable_t>(Vtbl(root)[0x128 / 8])(root, &v, path.c_str());
    uint32_t t = v.type & 0x8F;
    bool num = ok && (t == 3 || t == 4 || t == 5);
    if (num) out = t == 5 ? v.n : t == 3 ? static_cast<double>(*reinterpret_cast<int32_t*>(&v.n)) : static_cast<double>(*reinterpret_cast<uint32_t*>(&v.n));
    ReleaseValue(v);
    return num;
}

void SetNumber(void* root, const std::string& path, double n) {
    GfxValue v{};
    v.type = 5;
    v.n = n;
    reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path.c_str(), &v, 1);
}

void SetBool(void* root, const std::string& path, bool b) {
    GfxValue v{};
    v.type = 2;
    v.b = b;
    reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path.c_str(), &v, 1);
}

// [HUD] DebugHidePath = "id:path, id:path, ..." (diagnostic). id 0 = main HUD movie. F9 cycles which one is hidden.
std::vector<std::pair<int, std::string>> g_debugList;
size_t g_debugIndex = 0;
bool g_f9WasDown = false;

// Root of the movie owned by the control with this id (family A: own SWF at +0x188), or the main HUD movie for 0.
void* RootForId(void* hud, int id) {
    if (id == 0) return MainHudRoot(hud);
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    auto c = reinterpret_cast<uint8_t*>(findById(hud, id));
    if (!c) return nullptr;
    void* movie = *reinterpret_cast<void**>(c + 0x188);
    if (!movie || !InImage(Vtbl(movie))) return nullptr;
    void* root = *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18);
    return root && InImage(Vtbl(root)) ? root : nullptr;
}

void ApplyDebugHide(void* hud) {
    if (g_debugList.empty()) return;
    bool down = input::KeyDown(VK_F9);
    if (down && !g_f9WasDown) {
        auto& [oid, opath] = g_debugList[g_debugIndex];
        if (void* r = RootForId(hud, oid)) SetBool(r, opath + "._visible", true);  // restore previous
        g_debugIndex = (g_debugIndex + 1) % g_debugList.size();
        logger::Info("HUD[debug]: hiding {}:{}", g_debugList[g_debugIndex].first, g_debugList[g_debugIndex].second);
    }
    g_f9WasDown = down;
    auto& [id, path] = g_debugList[g_debugIndex];
    if (void* r = RootForId(hud, id)) SetBool(r, path + "._visible", false);
}

// Last viewports drawn (pixels). Written by the SetViewport hook, read by the HUD update (pinning the Soul Splitter
// prompt under the gear icon, measuring the parts for the layout presets).
struct Box {
    int32_t left = 0, top = 0, width = 0, height = 0;
    int32_t bufferWidth = 0, bufferHeight = 0;
    bool valid = false;
};

// ---- layout: move / scale elements ([HUDLayout]) ----
struct LayoutElem {
    const wchar_t* key;   // ini key prefix: <key>X, <key>Y, <key>Scale
    int controlId;        // 0 = main HUD movie, else the control owning its own movie
    const char* path;     // clip path in that movie
    float dx = 0, dy = 0, scale = 100;
    void* cachedRoot = nullptr;
    double baseX = 0, baseY = 0, baseSX = 100, baseSY = 100;
    bool restore = false;  // was moved, now default again: write the original transform once
    std::atomic<void*> movie{nullptr};  // own-SWF parts: the control's GFx::MovieImpl (moved via its viewport)
    void* loggedMovie = nullptr;        // movie whose viewport was logged
    bool badMovieLogged = false;
    double stageW = 0, stageH = 0;  // own-SWF parts: the movie's stage (shown whole and centred in its viewport)
    Box defBox, drawnBox;           // own-SWF parts: viewport as the game gives it / as drawn (g_boxMutex)
    bool active() const { return dx != 0 || dy != 0 || scale != 100; }
};
// In hudpresets::kPartKeys order (the presets index both the same way).
LayoutElem g_layout[] = {
    {L"Health", 5000, "_root"},
    {L"Potions", 0, "_root.gearmenu"},
    {L"ActiveGear", 5017, "_root"},
    // Minimap is not movable: its markers are drawn by the engine at a fixed position and would not follow.
    {L"BossHealth", 0, "_root.bosshealth"},
    {L"ButtonPrompts", 0, "_root.cinemaHelper"},
    {L"Souls", 5005, "_root"},
};
static_assert(std::size(g_layout) == hudpresets::kParts);
struct StageSize {
    int controlId;
    double w, h;
};
constexpr StageSize kStageSizes[] = {{5000, 600, 256}, {5017, 300, 300}, {5005, 550, 85}};  // own-SWF movies

// ---- layout through the movie viewport (own-SWF parts) ----
struct Viewport {  // Scaleform Render::Viewport, as the control draw fills it (0x140A0476F)
    int32_t bufferWidth, bufferHeight;
    int32_t left, top, width, height;  // the control's rectangle in pixels
    int32_t scissorLeft, scissorTop, scissorWidth, scissorHeight;
    uint32_t flags;
    float scale, aspectRatio;
};
static_assert(sizeof(Viewport) == 0x34);

SafetyHookInline g_viewportHook;
uintptr_t g_setViewport = 0;          // hooked MovieImpl::SetViewport; 0 = viewport layout off (clip fallback)
std::atomic<void*> g_mainMovie{nullptr};  // hudcanvas movie (parent movie of the minimap clip)
void* g_loggedMainMovie = nullptr;

std::mutex g_boxMutex;
Box g_mainBox;  // hudcanvas movie
Box g_gearBox;  // ActiveGear control, after our move/scale
Box g_gearDefaultBox;  // ActiveGear control, as the game draws it

void StoreBox(Box& b, const Viewport& v) {
    std::lock_guard lock(g_boxMutex);
    b = {v.left, v.top, v.width, v.height, v.bufferWidth, v.bufferHeight, v.width > 0 && v.height > 0};
}

std::string Narrow(const wchar_t* w) {
    std::string s;
    for (; *w; ++w) s += static_cast<char>(*w);
    return s;
}

void LogViewport(const char* what, const Viewport& v) {
    bool full = v.left <= 0 && v.top <= 0 && v.left + v.width >= v.bufferWidth && v.top + v.height >= v.bufferHeight;
    logger::Info("HUD: {} viewport {},{} {}x{} on {}x{}{}", what, v.left, v.top, v.width, v.height, v.bufferWidth,
                 v.bufferHeight, full ? " (full screen)" : "");
}

void (*g_drawListeners[32])(void* root) = {};  // 9 in use on 2026-11-30 (8 dropped the 9th silently)
void (*g_updateListeners[4])(void* hud, void* movie) = {};

void __fastcall SetViewportDetour(void* movie, const Viewport* vp) {
    if (movie)
        if (void* root = *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18))
            for (auto fn : g_drawListeners)
                if (fn) fn(root);
    if (movie && vp && vp->bufferWidth > 0 && vp->bufferHeight > 0 && vp->bufferHeight < 32768) {
        if (movie == g_mainMovie.load(std::memory_order_relaxed)) {
            StoreBox(g_mainBox, *vp);
            if (movie != g_loggedMainMovie) {
                g_loggedMainMovie = movie;
                LogViewport("main HUD movie", *vp);
            }
        }
        for (auto& e : g_layout) {
            if (e.controlId == 0 || movie != e.movie.load(std::memory_order_relaxed)) continue;
            if (e.loggedMovie != movie) {
                e.loggedMovie = movie;
                LogViewport(Narrow(e.key).c_str(), *vp);
            }
            bool gear = e.controlId == 5017;
            if (gear) StoreBox(g_gearDefaultBox, *vp);
            StoreBox(e.defBox, *vp);
            if (!e.active()) {
                if (gear) StoreBox(g_gearBox, *vp);
                StoreBox(e.drawnBox, *vp);
                break;
            }
            // HUD units: 1 unit = 1 pixel at 720p. The box scales from its top-left corner, like _xscale on _root did.
            Viewport v = *vp;
            double k = vp->bufferHeight / 720.0;
            double s = e.scale / 100.0;
            v.width = std::max(1, static_cast<int32_t>(std::lround(vp->width * s)));
            v.height = std::max(1, static_cast<int32_t>(std::lround(vp->height * s)));
            // Keep at least one pixel of the box on screen.
            v.left = std::clamp(static_cast<int32_t>(std::lround(vp->left + e.dx * k)), 1 - v.width, vp->bufferWidth - 1);
            v.top = std::clamp(static_cast<int32_t>(std::lround(vp->top + e.dy * k)), 1 - v.height, vp->bufferHeight - 1);
            if (gear) StoreBox(g_gearBox, v);
            StoreBox(e.drawnBox, v);
            g_viewportHook.call<void>(movie, &v);
            return;
        }
    }
    g_viewportHook.call<void>(movie, vp);
}

// A control's movie, if it is a GFx::MovieImpl whose SetViewport is the function we hooked (else nullptr).
void* CheckedMovie(void* movie) {
    if (!movie || !InImage(Vtbl(movie))) return nullptr;
    return reinterpret_cast<uintptr_t>(Vtbl(movie)[0x50 / 8]) == g_setViewport ? movie : nullptr;
}

// Each frame on the game thread: publish the movies whose viewport the SetViewport hook adjusts.
void UpdateLayoutMovies(void* hud) {
    if (!g_setViewport) return;
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    int mapId = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + 0x210);
    auto map = reinterpret_cast<uint8_t*>(findById(hud, mapId));
    g_mainMovie = map ? CheckedMovie(*reinterpret_cast<void**>(map + 0x190)) : nullptr;
    for (auto& e : g_layout) {
        if (e.controlId == 0) continue;
        auto c = reinterpret_cast<uint8_t*>(findById(hud, e.controlId));
        void* raw = c ? *reinterpret_cast<void**>(c + 0x188) : nullptr;
        void* movie = CheckedMovie(raw);
        if (raw && !movie && !e.badMovieLogged) {
            e.badMovieLogged = true;
            logger::Info("HUD: {} control has no recognised movie at +0x188, it can't be moved", Narrow(e.key));
        }
        e.movie = movie;
    }
}

void ApplyLayout(void* hud) {
    for (auto& e : g_layout) {
        if (e.controlId != 0 && g_setViewport) {  // moved through its viewport (SetViewportDetour)
            e.restore = false;
            continue;
        }
        if (e.restore) {
            if (void* root = RootForId(hud, e.controlId); root && root == e.cachedRoot) {
                std::string p(e.path);
                SetNumber(root, p + "._x", e.baseX);
                SetNumber(root, p + "._y", e.baseY);
                SetNumber(root, p + "._xscale", e.baseSX);
                SetNumber(root, p + "._yscale", e.baseSY);
            }
            e.restore = false;
            e.cachedRoot = nullptr;
        }
        if (!e.active()) continue;
        void* root = RootForId(hud, e.controlId);
        if (!root) continue;
        std::string p(e.path);
        if (root != e.cachedRoot) {  // new movie instance (level load): read the clip's original transform
            if (!GetNumber(root, p + "._x", e.baseX) || !GetNumber(root, p + "._y", e.baseY)) continue;
            GetNumber(root, p + "._xscale", e.baseSX);
            GetNumber(root, p + "._yscale", e.baseSY);
            e.cachedRoot = root;
            std::wstring k(e.key);
            logger::Info("HUD: {} original x {:.1f} y {:.1f} scale {:.1f}/{:.1f}", std::string(k.begin(), k.end()), e.baseX,
                         e.baseY, e.baseSX, e.baseSY);
        }
        SetNumber(root, p + "._x", e.baseX + e.dx);
        SetNumber(root, p + "._y", e.baseY + e.dy);
        SetNumber(root, p + "._xscale", e.baseSX * e.scale / 100.0);
        SetNumber(root, p + "._yscale", e.baseSY * e.scale / 100.0);
    }
}

// ---- Soul Splitter "Switch Forms (Hold)" prompt: pinned under the gear icon, or hidden ----
// Where the prompt's origin goes, as a fraction of the gear box (box top-left = 0,0, bottom-right = 1,1), and its
// size relative to the original, for a gear box of kGearBoxUnits stage units (the default box: 300x300 units).
// Taken from a hand placement under the default icon: box at 941.5,10.5 (300x300), prompt origin 994,169.7
// (original 598,112.7 moved by 396,57) at 94% size.
constexpr double kAnchorX = (994.0 - 941.5) / 300.0;
constexpr double kAnchorY = (169.7 - 10.5) / 300.0;
constexpr double kPromptScale = 0.94;
constexpr double kGearBoxUnits = 300.0;
constexpr double kStageW = 1280.0, kStageH = 720.0;  // hudcanvas stage
const std::string kPromptPath = "_root.splitterprompt";

struct {
    void* root = nullptr;  // hudcanvas root the originals below belong to
    double baseX = 0, baseY = 0, baseSX = 100, baseSY = 100, baseVisible = 1;
    bool forcedHidden = false;  // we hid it last frame
    bool pinned = false;        // we moved it last frame
    bool noBoxLogged = false;
    double loggedX = -1e9, loggedY = -1e9;
} g_prompt;

void RestorePrompt(void* root) {
    SetNumber(root, kPromptPath + "._x", g_prompt.baseX);
    SetNumber(root, kPromptPath + "._y", g_prompt.baseY);
    SetNumber(root, kPromptPath + "._xscale", g_prompt.baseSX);
    SetNumber(root, kPromptPath + "._yscale", g_prompt.baseSY);
    g_prompt.pinned = false;
}

void ApplySplitterPrompt(void* hud) {
    void* root = MainHudRoot(hud);
    if (!root) {
        g_prompt.root = nullptr;
        return;
    }
    if (root != g_prompt.root) {  // new movie instance (level load): read the clip's original state
        if (!GetNumber(root, kPromptPath + "._x", g_prompt.baseX) || !GetNumber(root, kPromptPath + "._y", g_prompt.baseY))
            return;
        GetNumber(root, kPromptPath + "._xscale", g_prompt.baseSX);
        GetNumber(root, kPromptPath + "._yscale", g_prompt.baseSY);
        if (!gfx::GetNumber(root, (kPromptPath + "._visible").c_str(), g_prompt.baseVisible)) g_prompt.baseVisible = 1;
        g_prompt.root = root;
        g_prompt.forcedHidden = g_prompt.pinned = false;
        g_prompt.loggedX = g_prompt.loggedY = -1e9;
        logger::Info("HUD: SplitterPrompt original x {:.1f} y {:.1f} scale {:.1f}/{:.1f} visible {}", g_prompt.baseX,
                     g_prompt.baseY, g_prompt.baseSX, g_prompt.baseSY, g_prompt.baseVisible != 0);
    }
    if (g_hideSplitter) {
        // Invisible and far off screen: whatever shows it (a call, its own timeline) can't bring it back into view.
        SetBool(root, kPromptPath + "._visible", false);
        SetNumber(root, kPromptPath + "._y", -10000.0);
        g_prompt.forcedHidden = true;
        g_prompt.pinned = true;  // the position is ours: restored or re-pinned below once shown again
        return;
    }
    if (g_prompt.forcedHidden) {
        SetBool(root, kPromptPath + "._visible", g_prompt.baseVisible != 0);
        g_prompt.forcedHidden = false;
    }
    Box main, gear;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
        gear = g_gearBox;
    }
    if (!main.valid || !gear.valid) {  // gear icon not drawn yet (or no viewport hook): leave it where the game has it
        if (g_prompt.pinned) RestorePrompt(root);
        if (!g_prompt.noBoxLogged && !g_setViewport) {
            g_prompt.noBoxLogged = true;
            logger::Write("HUD: no viewport hook, the Soul Splitter prompt stays at its original place");
        }
        return;
    }
    // Pixels -> hudcanvas stage units (the stage is shown whole and centred in its viewport).
    double s = std::min(main.width / kStageW, main.height / kStageH);
    double ox = main.left + (main.width - kStageW * s) / 2;
    double oy = main.top + (main.height - kStageH * s) / 2;
    double gx = (gear.left - ox) / s, gy = (gear.top - oy) / s;
    double gw = gear.width / s, gh = gear.height / s;
    double x = gx + kAnchorX * gw;
    double y = gy + kAnchorY * gh;
    double k = kPromptScale * gh / kGearBoxUnits;
    SetNumber(root, kPromptPath + "._x", x);
    SetNumber(root, kPromptPath + "._y", y);
    SetNumber(root, kPromptPath + "._xscale", g_prompt.baseSX * k);
    SetNumber(root, kPromptPath + "._yscale", g_prompt.baseSY * k);
    g_prompt.pinned = true;
    if (std::abs(x - g_prompt.loggedX) > 0.5 || std::abs(y - g_prompt.loggedY) > 0.5) {
        g_prompt.loggedX = x;
        g_prompt.loggedY = y;
        logger::Info("HUD: SplitterPrompt under the gear icon (box {:.1f},{:.1f} {:.1f}x{:.1f}): x {:.1f} y {:.1f} scale {:.1f}%",
                     gx, gy, gw, gh, x, y, k * 100.0);
    }
}

// ---- Gun ammo pips and overheat meter: follow the gear icon's box ----
struct Follower {
    const char* path;  // hudcanvas clip
    const char* name;  // for the log
    void* root = nullptr;  // hudcanvas root the originals below belong to
    double baseX = 0, baseY = 0, baseSX = 100, baseSY = 100;
    bool pinned = false;  // we moved it last frame
    double loggedX = -1e9, loggedY = -1e9, loggedK = 0;  // last place logged
};
Follower g_followers[] = {
    {"_root.gunPipsContainer", "Ammo pips"},
    {"_root.hudGunOverheat", "Gun overheat meter"},
};

struct StageRect {
    double x, y, w, h;
};

// Pixels -> hudcanvas stage units (the stage is shown whole and centred in its viewport).
StageRect ToStage(const Box& main, const Box& b) {
    double s = std::min(main.width / kStageW, main.height / kStageH);
    double ox = main.left + (main.width - kStageW * s) / 2;
    double oy = main.top + (main.height - kStageH * s) / 2;
    return {(b.left - ox) / s, (b.top - oy) / s, b.width / s, b.height / s};
}

void RestoreFollower(void* root, Follower& f) {
    std::string p(f.path);
    SetNumber(root, p + "._x", f.baseX);
    SetNumber(root, p + "._y", f.baseY);
    SetNumber(root, p + "._xscale", f.baseSX);
    SetNumber(root, p + "._yscale", f.baseSY);
    f.pinned = false;
}

void ApplyGearFollowers(void* hud) {
    void* root = MainHudRoot(hud);
    Box main, gear, def;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
        gear = g_gearBox;
        def = g_gearDefaultBox;
    }
    // Box not moved or scaled (or not drawn yet): the game's own place.
    bool follow = main.valid && gear.valid && def.valid &&
                  (gear.left != def.left || gear.top != def.top || gear.width != def.width || gear.height != def.height);
    StageRect g{}, d{};
    if (follow) {
        g = ToStage(main, gear);
        d = ToStage(main, def);
    }
    for (auto& f : g_followers) {
        if (!root) {
            f.root = nullptr;
            continue;
        }
        std::string p(f.path);
        if (root != f.root) {  // new movie instance (level load): read the clip's original transform
            if (!GetNumber(root, p + "._x", f.baseX) || !GetNumber(root, p + "._y", f.baseY)) continue;
            GetNumber(root, p + "._xscale", f.baseSX);
            GetNumber(root, p + "._yscale", f.baseSY);
            f.root = root;
            f.pinned = false;
            f.loggedX = f.loggedY = -1e9;
        }
        if (!follow) {
            if (f.pinned) RestoreFollower(root, f);
            continue;
        }
        double k = g.h / d.h;
        double x = g.x + (f.baseX - d.x) * k;
        double y = g.y + (f.baseY - d.y) * k;
        SetNumber(root, p + "._x", x);
        SetNumber(root, p + "._y", y);
        SetNumber(root, p + "._xscale", f.baseSX * k);
        SetNumber(root, p + "._yscale", f.baseSY * k);
        f.pinned = true;
        if (std::abs(x - f.loggedX) > 0.5 || std::abs(y - f.loggedY) > 0.5 || std::abs(k - f.loggedK) > 0.005) {
            f.loggedX = x;
            f.loggedY = y;
            f.loggedK = k;
            logger::Info("HUD: {} follow the gear icon (box {:.1f},{:.1f} {:.1f}x{:.1f}, game's {:.1f},{:.1f} {:.1f}x{:.1f}): "
                         "x {:.1f} y {:.1f} (original {:.1f},{:.1f}) scale {:.1f}%",
                         f.name, g.x, g.y, g.w, g.h, d.x, d.y, d.w, d.h, x, y, f.baseX, f.baseY, k * 100.0);
        }
    }
}

// ---- measuring the parts for the layout presets (hudpresetlogic.h) and the hudtest probe ----
// About once a second on the game thread (and when asked): each movable part's visible content (MovieClip.getBounds)
// in screen pixels, as drawn now and where the game itself puts it, plus the pips and the Splitter prompt.
//   Own-SWF parts: content bounds in the movie's stage (cut to the stage: the movie is clipped to its viewport),
//   mapped through the viewport the game gives (default) and the one we draw (now). Scale origin = the game's
//   viewport top-left, 1 HUD unit = screen height / 720 pixels (SetViewportDetour).
//   hudcanvas clips: bounds in _root (stage units, our _x/_y/_xscale applied), mapped through the hudcanvas viewport
//   (stage shown whole and centred). The game's place is the same bounds without our move: origin + (bounds - moved
//   origin) / scale. Scale origin = the clip's own origin, 1 HUD unit = 1 stage unit.
struct Snapshot {
    bool valid = false;
    int w = 0, h = 0;
    uint64_t frame = 0;
    MeasuredRect rects[kMeasuredRects];
};
std::mutex g_snapMutex;
Snapshot g_snap;
std::atomic<bool> g_measureNow{false};
uint64_t g_lastMeasure = 0;
int g_presetLevel = hudpresets::kOriginal;    // [HUDLayout] Preset line (LoadSettings)
std::atomic<int> g_presetW{0}, g_presetH{0};  // screen the preset was last worked out for
constexpr const char* kPartNames[hudpresets::kParts] = {"Health", "Potions", "Gear", "BossHealth", "ButtonPrompts", "Souls"};

template <class Fn>
Fn ObjSlot(const gfx::Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
// GFx 4 ObjectInterface::GetMember (vtable 0x20), as itemhelp.cpp uses it.
bool ObjMember(const gfx::Value& obj, const char* name, gfx::Value& out) {
    void* data = *reinterpret_cast<void* const*>(&obj.n);
    return ObjSlot<bool(__fastcall*)(void*, void*, const char*, gfx::Value*, bool)>(obj, 0x20)(
        obj.objif, data, name, &out, (obj.type & 0x8F) == 10);
}

// MovieClip.getBounds(_root) of `clip`, in _root's coordinates.
bool ClipBounds(void* root, const std::string& clip, hudpresets::Rect& out) {
    gfx::Value space, b;
    if (!gfx::GetValue(root, "_root", space)) return false;
    bool ok = gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &space, 1, b) && (b.type & 0x8F) >= 8 && b.objif;
    gfx::ReleaseValue(space);
    double v[4] = {};
    const char* names[4] = {"xMin", "yMin", "xMax", "yMax"};
    for (int i = 0; i < 4 && ok; ++i) {
        gfx::Value m;
        ok = ObjMember(b, names[i], m) && m.Num(v[i]);
        gfx::ReleaseValue(m);
    }
    gfx::ReleaseValue(b);
    out = {v[0], v[1], v[2], v[3]};
    return ok && out.w() > 0 && out.h() > 0 && out.w() < 1e5 && out.h() < 1e5;
}

bool ClipVisible(void* root, const std::string& clip) {
    double v = 1;
    return !gfx::GetNumber(root, (clip + "._visible").c_str(), v) || v != 0;
}

// Stage rect -> pixels in a viewport that shows the stage whole and centred.
hudpresets::Rect StageToBox(const hudpresets::Rect& r, const Box& b, double sw, double sh, double* scaleOut = nullptr) {
    double s = std::min(b.width / sw, b.height / sh);
    double ox = b.left + (b.width - sw * s) / 2, oy = b.top + (b.height - sh * s) / 2;
    if (scaleOut) *scaleOut = s;
    return {ox + r.l * s, oy + r.t * s, ox + r.r * s, oy + r.b * s};
}

void Measure(void* hud) {
    Box main;
    {
        std::lock_guard lock(g_boxMutex);
        main = g_mainBox;
    }
    void* hudRoot = MainHudRoot(hud);
    if (!main.valid || !hudRoot || main.bufferWidth <= 0 || main.bufferHeight <= 0) return;
    Snapshot snap;
    snap.w = main.bufferWidth;
    snap.h = main.bufferHeight;
    snap.frame = framelimiter::Frame();
    double ms = 0;
    StageToBox({}, main, kStageW, kStageH, &ms);
    for (int i = 0; i < hudpresets::kParts; ++i) {
        LayoutElem& e = g_layout[i];
        MeasuredRect& m = snap.rects[i];
        m.name = kPartNames[i];
        m.x = e.dx;
        m.y = e.dy;
        m.scale = e.scale;
        if (e.controlId != 0) {
            if (!g_setViewport) continue;  // moved inside its box only: not measured
            Box def, drawn;
            {
                std::lock_guard lock(g_boxMutex);
                def = e.defBox;
                drawn = e.drawnBox;
            }
            void* root = RootForId(hud, e.controlId);
            if (!root || !def.valid || !drawn.valid) continue;
            double sw = 0, sh = 0;
            for (auto& st : kStageSizes)
                if (st.controlId == e.controlId) sw = st.w, sh = st.h;
            hudpresets::Rect c;
            if (!ClipBounds(root, "_root", c)) c = {0, 0, sw, sh};
            c = {std::max(c.l, 0.0), std::max(c.t, 0.0), std::min(c.r, sw), std::min(c.b, sh)};
            if (c.w() <= 0 || c.h() <= 0) c = {0, 0, sw, sh};
            hudpresets::Rect d = StageToBox(c, def, sw, sh), n = StageToBox(c, drawn, sw, sh);
            m.valid = true;
            m.visible = ClipVisible(root, "_root");
            m.l = n.l, m.t = n.t, m.r = n.r, m.b = n.b;
            m.dl = d.l, m.dt = d.t, m.dr = d.r, m.db = d.b;
            m.px = def.left;
            m.py = def.top;
            m.unit = def.bufferHeight / 720.0;
        } else {
            hudpresets::Rect c;
            double x = 0, y = 0;
            std::string p(e.path);
            if (!ClipBounds(hudRoot, p, c) || !GetNumber(hudRoot, p + "._x", x) || !GetNumber(hudRoot, p + "._y", y)) continue;
            double bx = x, by = y, k = 1;
            if (e.active()) {  // our move is on the clip (ApplyLayout this frame): take it off again
                if (e.cachedRoot != hudRoot) continue;
                bx = e.baseX;
                by = e.baseY;
                k = e.scale / 100.0;
            }
            hudpresets::Rect d = {bx + (c.l - x) / k, by + (c.t - y) / k, bx + (c.r - x) / k, by + (c.b - y) / k};
            hudpresets::Rect n = StageToBox(c, main, kStageW, kStageH), dp = StageToBox(d, main, kStageW, kStageH);
            hudpresets::Rect o = StageToBox({bx, by, bx, by}, main, kStageW, kStageH);
            m.valid = true;
            m.visible = ClipVisible(hudRoot, p);
            m.l = n.l, m.t = n.t, m.r = n.r, m.b = n.b;
            m.dl = dp.l, m.dt = dp.t, m.dr = dp.r, m.db = dp.b;
            m.px = o.l;
            m.py = o.t;
            m.unit = ms;
        }
    }
    const char* extras[2][2] = {{"_root.gunPipsContainer", "Ammo pips"}, {"_root.splitterprompt", "Splitter prompt"}};
    for (int j = 0; j < 2; ++j) {
        MeasuredRect& m = snap.rects[hudpresets::kParts + j];
        m.name = extras[j][1];
        hudpresets::Rect c;
        if (!ClipBounds(hudRoot, extras[j][0], c)) continue;
        hudpresets::Rect n = StageToBox(c, main, kStageW, kStageH);
        m.valid = true;
        m.visible = ClipVisible(hudRoot, extras[j][0]) && !(j == 1 && g_hideSplitter);
        m.l = n.l, m.t = n.t, m.r = n.r, m.b = n.b;
    }
    // Health and the gear icon are always there in gameplay: without them the HUD is not really up (hidden, the
    // first frames in the world). The last good measurement stays.
    snap.valid = snap.rects[0].valid && snap.rects[2].valid;
    if (!snap.valid) return;
    std::lock_guard lock(g_snapMutex);
    g_snap = snap;
}

hudpresets::Part PartOf(const MeasuredRect& m) {
    hudpresets::Part p;
    p.valid = m.valid;
    p.def = {m.dl, m.dt, m.dr, m.db};
    p.px = m.px;
    p.py = m.py;
    p.unit = m.unit;
    return p;
}

// Each HUD update: measure about once a second, and work the preset out again when the screen changed (resolution,
// window size) or the parts are measured for the first time since the game started.
void UpdatePresets(void* hud) {
    uint64_t frame = framelimiter::Frame();
    if (!g_measureNow.exchange(false) && frame - g_lastMeasure < 60) return;
    g_lastMeasure = frame;
    Measure(hud);
    int w, h;
    {
        std::lock_guard lock(g_snapMutex);
        if (!g_snap.valid) return;
        w = g_snap.w;
        h = g_snap.h;
    }
    if (g_presetLevel <= hudpresets::kOriginal || g_presetLevel >= hudpresets::kCount) return;
    if (w == g_presetW && h == g_presetH) return;
    logger::Info("HUD: layout preset {} to be worked out for {}x{}", Narrow(hudpresets::kNames[g_presetLevel]), w, h);
    settings::ApplyHudLayoutPreset();
}

// ---- always show: keep the parts the game fades out when idle on screen (see the top of the file) ----
constexpr int kHealthControlId = 5000;  // HudHealthWrathControl (ui_core/HudHealth), as in g_layout
constexpr int kSoulsIdOffset = 0x1D0;   // Hud: HudSoulsID
constexpr const wchar_t* kAlwaysKeys[kAlwaysParts] = {L"AlwaysShowHealth", L"AlwaysShowPotions", L"AlwaysShowGilt"};
std::atomic<bool> g_alwaysOn[kAlwaysParts] = {};  // [HUD] AlwaysShow*, in AlwaysPart order
std::atomic<bool> g_alwaysGate{false};  // last HUD update: gameplay, HUD not hidden (always-show may act)
uintptr_t g_barVtbl = 0;    // health bar controller vtable (kHealthBarCtor)
void* g_soulsUpdate = nullptr;  // HudSouls control update (slot 0x228 of the kHudSoulsCtor vtable)
SafetyHookInline g_gearUpdateHook;
std::atomic<int> g_gearForced{0};  // gear updates we added the "show" reason to (probe / log)

bool ElementHidden(const wchar_t* key) {
    for (auto& e : g_elements)
        if (std::wcscmp(e.key, key) == 0) return e.hide;
    return false;
}

// The health / wrath bar controller, checked: its vtable, and its movie (+0x18) is the control's (+0x188).
uint8_t* HealthBar(void* hud) {
    if (!g_barVtbl) return nullptr;
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    auto c = reinterpret_cast<uint8_t*>(findById(hud, kHealthControlId));
    if (!c) return nullptr;
    auto bar = *reinterpret_cast<uint8_t**>(c + 0x1D0);
    if (!bar || reinterpret_cast<uintptr_t>(Vtbl(bar)) != g_barVtbl) return nullptr;
    void* movie = *reinterpret_cast<void**>(c + 0x188);
    return movie && *reinterpret_cast<void**>(bar + 0x18) == movie ? bar : nullptr;
}

// The gilt counter's HudSouls control, checked by its update function. The live control is a subclass: the factory
// (0x140260DF0) runs the HudSouls constructor, then puts its own vtable (0x14144C140) over the constructor's
// (0x14144BCE8), so comparing the vtable itself never matched. Both share the update (slot 0x228) that runs the
// display timer, which is what always-show relies on.
uint8_t* SoulsControl(void* hud) {
    if (!g_soulsUpdate) return nullptr;
    auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
    auto c = reinterpret_cast<uint8_t*>(findById(hud, *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + kSoulsIdOffset)));
    return c && InImage(Vtbl(c)) && Vtbl(c)[0x228 / 8] == g_soulsUpdate ? c : nullptr;
}

// Before Hud::Update, after ApplyHideAll (the hide-UI flag is final for this frame).
void ApplyAlwaysShow(void* hud) {
    auto ui = g_uiManagerPtr ? reinterpret_cast<uint8_t*>(*g_uiManagerPtr) : nullptr;
    bool gate = ui && ui[0x08] == 0 && gamestate::InGameplay() && !framelimiter::Loading();
    g_alwaysGate.store(gate, std::memory_order_relaxed);
    if (!gate) return;
    if (g_alwaysOn[kAlwaysHealth].load(std::memory_order_relaxed))
        if (uint8_t* bar = HealthBar(hud)) bar[0x4C] = 1;  // "changed": buildOn if off, 4.5 s timer restarted
    if (g_alwaysOn[kAlwaysGilt].load(std::memory_order_relaxed) && !ElementHidden(L"HideSouls"))
        if (uint8_t* souls = SoulsControl(hud)) {
            auto& timer = *reinterpret_cast<float*>(souls + 0x1E4);
            if (!(timer >= 1.0f)) timer = 1.0f;  // display timer: the control keeps forceShow on while it runs
        }
}

void __fastcall GearUpdateDetour(uint8_t* gear, float dt) {
    if (gear && g_alwaysOn[kAlwaysPotions].load(std::memory_order_relaxed) &&
        g_alwaysGate.load(std::memory_order_relaxed)) {
        gear[0x1A4] = 1;  // a reason to stay shown; the game's own gates (hide UI, menus) still decide
        g_gearForced.fetch_add(1, std::memory_order_relaxed);
    }
    g_gearUpdateHook.call<void>(gear, dt);
}

uintptr_t LeaTarget(uintptr_t insn) {  // lea rax, [rip+disp32]
    return insn + 7 + *reinterpret_cast<const int32_t*>(insn + 3);
}

void InstallAlwaysShow() {
    if (uintptr_t a = memory::Resolve(patches::kHealthBarCtor)) g_barVtbl = LeaTarget(a);
    if (uintptr_t a = memory::Resolve(patches::kHudSoulsCtor)) g_soulsUpdate = reinterpret_cast<void**>(LeaTarget(a))[0x228 / 8];
    if (uintptr_t a = memory::Resolve(patches::kHudGearUpdate))
        g_gearUpdateHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&GearUpdateDetour));
    logger::Info("HUD: always show: health bars {}, potions {}, gilt {}", g_barVtbl ? "ready" : "NOT available",
                 g_gearUpdateHook ? "ready" : "NOT available", g_soulsUpdate ? "ready" : "NOT available");
}

// Probe samples (hudalwaystest): taken after Hud::Update while asked for.
std::atomic<bool> g_alwaysSample{false};
std::mutex g_alwaysMutex;
AlwaysShowSample g_alwaysLast;

void SampleAlwaysShow(void* hud) {
    if (!g_alwaysSample.load(std::memory_order_relaxed)) return;
    AlwaysShowSample s;
    s.frame = framelimiter::Frame();
    s.gate = g_alwaysGate.load(std::memory_order_relaxed);
    s.gearForced = g_gearForced.load(std::memory_order_relaxed);
    auto read = [](void* root, const std::string& clip, AlwaysShowPart& p) {
        double a = 0, v = 0;
        if (!root || !gfx::GetNumber(root, (clip + "._alpha").c_str(), a) || !gfx::GetNumber(root, (clip + "._visible").c_str(), v))
            return;
        p.found = true;
        p.alpha = a;
        p.visible = v != 0;
    };
    // Health: the HudHealth movie's HealthControl_mc (its root timeline fades it); state = the controller's +0x53.
    read(RootForId(hud, kHealthControlId), "_root.HealthControl_mc", s.parts[kAlwaysHealth]);
    if (uint8_t* bar = HealthBar(hud)) s.parts[kAlwaysHealth].state = bar[0x53];
    // Potions: hudcanvas _root.gearmenu; state = the movie's gearStayAlive.
    void* main = MainHudRoot(hud);
    read(main, "_root.gearmenu", s.parts[kAlwaysPotions]);
    double n = 0;
    if (main && gfx::GetNumber(main, "_root.gearStayAlive", n)) s.parts[kAlwaysPotions].state = n != 0;
    if (main && gfx::GetNumber(main, "_root.forceGearHide", n)) s.parts[kAlwaysPotions].extra = n != 0;
    // Gilt: the HudSouls movie root; state = its currentState (DSConst), forceShow in `extra`.
    s.giltId = *reinterpret_cast<int32_t*>(reinterpret_cast<uint8_t*>(hud) + kSoulsIdOffset);
    {
        auto findById = reinterpret_cast<FindById_t>(Vtbl(hud)[0x238 / 8]);
        void* c = findById(hud, s.giltId);
        s.giltVtbl = c && InImage(Vtbl(c)) ? reinterpret_cast<uintptr_t>(Vtbl(c)) - memory::ModuleBase() + 0x140000000 : 0;
    }
    if (uint8_t* souls = SoulsControl(hud)) {
        void* movie = *reinterpret_cast<void**>(souls + 0x188);
        void* root = movie && InImage(Vtbl(movie)) ? *reinterpret_cast<void**>(reinterpret_cast<uint8_t*>(movie) + 0x18) : nullptr;
        if (root && InImage(Vtbl(root))) {
            read(root, "_root", s.parts[kAlwaysGilt]);
            if (gfx::GetNumber(root, "_root.currentState", n)) s.parts[kAlwaysGilt].state = static_cast<int>(n);
            if (gfx::GetNumber(root, "_root.forceShow", n)) s.parts[kAlwaysGilt].extra = static_cast<int>(n != 0);
        }
    }
    std::lock_guard lock(g_alwaysMutex);
    g_alwaysLast = s;
}

void InstallPathLogging() {
    if (uintptr_t a = memory::Resolve(patches::kGfxGetVariable))
        g_getVarHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&GetVariableDetour));
    if (uintptr_t a = memory::Resolve(patches::kGfxInvoke))
        g_invokeHook = safetyhook::create_inline(reinterpret_cast<void*>(a), reinterpret_cast<void*>(&InvokeDetour));
    logger::Write("HUD: logging Flash paths (diagnostic)");
}

std::atomic<void*> g_activeGearRoot{nullptr};
std::atomic<uint64_t> g_hudFrame{0};  // framelimiter frame of the last Hud::Update

// The root is only good while the HUD keeps updating: menus that take over the screen (merchant, Vulgrim, ...)
// stop Hud::Update, and the gear display's movie can be released meanwhile (a gear change rebuilds it), which left a
// freed root here (crash in Invoke, DS2Fix 0.5 test build). So: no root unless the HUD updated in the last two
// frames, and its vtable still points into the exe (a freed block's first qword is a heap link, not a vtable).
bool LiveRoot(void* root) {
    __try {
        return InImage(Vtbl(root));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __fastcall HudUpdateDetour(void* hud, float dt) {
    g_hudFrame.store(framelimiter::Frame(), std::memory_order_relaxed);
    void* gearRoot = RootForId(hud, 5017);
    // The gameplay HUD's gear display exists only while a level is loaded: log each arrival, so tests (and
    // anyone reading the log) know when the player is in the world.
    if (gearRoot && !g_activeGearRoot) logger::Write("HUD: in world");
    if (!gearRoot) {  // left the world: the next gear box comes from the next level's control
        std::lock_guard lock(g_boxMutex);
        g_gearBox.valid = g_gearDefaultBox.valid = false;
        for (auto& e : g_layout) e.defBox.valid = e.drawnBox.valid = false;
    }
    g_activeGearRoot = gearRoot;
    PollToggle();
    ApplyHideAll();
    ApplyAlwaysShow(hud);
    g_hook.call<void>(hud, dt);
    ApplyElements(hud);
    SampleAlwaysShow(hud);
    UpdateLayoutMovies(hud);
    ApplyLayout(hud);
    ApplySplitterPrompt(hud);
    ApplyGearFollowers(hud);
    UpdatePresets(hud);
    ApplyDebugHide(hud);
    void* movie = g_mainMovie.load(std::memory_order_relaxed);
    for (auto fn : g_updateListeners)
        if (fn) fn(hud, movie);
}

void** RipGlobal(uintptr_t insn) {  // mov rax, [rip+disp32]
    int32_t disp = *reinterpret_cast<const int32_t*>(insn + 3);
    return reinterpret_cast<void**>(insn + 7 + disp);
}
std::string LoadSettings() {
    g_hideAll = config::GetBool(kSection, L"HideAll", false);
    g_hideSplitter = config::GetBool(kSection, L"HideSplitterPrompt", false);
    g_toggleKey = config::GetKey(kSection, L"ToggleKey", 'H');
    std::string summary;
    for (auto& e : g_elements) {
        bool was = e.hide;
        e.hide = config::GetBool(kSection, e.key, false);
        if (was && !e.hide) e.reshow = true;
        if (e.hide) summary += (summary.empty() ? "hidden: " : ", ") + std::string(e.name);
    }
    std::string always;
    for (int i = 0; i < kAlwaysParts; ++i) {
        bool on = config::GetBool(kSection, kAlwaysKeys[i], false);
        g_alwaysOn[i] = on;
        if (on) always += (always.empty() ? "" : ", ") + Narrow(kAlwaysKeys[i] + 10);  // after "AlwaysShow"
    }
    if (!always.empty()) summary += (summary.empty() ? "" : "; ") + std::string("always shown: ") + always;
    std::string moved;
    for (auto& e : g_layout) {
        bool was = e.active();
        std::wstring k(e.key);
        e.dx = config::GetFloat(L"HUDLayout", (k + L"X").c_str(), 0.0f);
        e.dy = config::GetFloat(L"HUDLayout", (k + L"Y").c_str(), 0.0f);
        e.scale = std::clamp(config::GetFloat(L"HUDLayout", (k + L"Scale").c_str(), 100.0f), 10.0f, 400.0f);
        if (was && !e.active()) e.restore = true;
        if (e.active()) moved += (moved.empty() ? "" : ", ") + std::string(k.begin(), k.end());
    }
    g_presetLevel = hudpresets::Index(config::GetString(L"HUDLayout", L"Preset").c_str());
    if (!moved.empty()) summary += (summary.empty() ? "" : "; ") + std::string("moved: ") + moved;
    return summary.empty() ? std::string("no changes") : summary;
}
}  // namespace

void* ActiveGearRoot() {
    void* root = g_activeGearRoot;
    if (!root || framelimiter::Frame() - g_hudFrame.load(std::memory_order_relaxed) > 2) return nullptr;
    return LiveRoot(root) ? root : nullptr;
}

void AddDrawListener(void (*fn)(void* root)) {
    for (auto& slot : g_drawListeners)
        if (!slot) {
            slot = fn;
            return;
        }
    logger::Write("HUD: draw listener list full, a listener was NOT added");
}

void AddUpdateListener(void (*fn)(void* hud, void* movie)) {
    for (auto& slot : g_updateListeners)
        if (!slot) {
            slot = fn;
            return;
        }
    logger::Write("HUD: update listener list full, a listener was NOT added");
}

void Reload() { LoadSettings(); }

bool PresetLayout(int level, float (*out)[3]) {
    Snapshot snap;
    {
        std::lock_guard lock(g_snapMutex);
        snap = g_snap;
    }
    if (!snap.valid) return false;
    std::string text;
    for (int i = 0; i < hudpresets::kParts; ++i) {
        hudpresets::Layout l = hudpresets::Compute(level, PartOf(snap.rects[i]), snap.w, snap.h);
        if (!snap.rects[i].valid) l = {g_layout[i].dx, g_layout[i].dy, g_layout[i].scale};  // not measured: kept
        out[i][0] = static_cast<float>(l.x);
        out[i][1] = static_cast<float>(l.y);
        out[i][2] = static_cast<float>(l.scale);
        text += std::format("{}{} {:.0f},{:.0f} {:.0f}%{}", i ? ", " : "", kPartNames[i], l.x, l.y, l.scale,
                            snap.rects[i].valid ? "" : " (not measured: kept)");
    }
    g_presetW = snap.w;
    g_presetH = snap.h;
    logger::Info("HUD: layout preset {} on {}x{}: {}",
                 level >= 0 && level <= hudpresets::kCount ? Narrow(hudpresets::kNames[level]) : std::string("?"), snap.w,
                 snap.h, text);
    return true;
}

bool Measured(MeasuredRect (&out)[kMeasuredRects], int& screenW, int& screenH, uint64_t& frame) {
    std::lock_guard lock(g_snapMutex);
    if (!g_snap.valid) return false;
    for (int i = 0; i < kMeasuredRects; ++i) out[i] = g_snap.rects[i];
    screenW = g_snap.w;
    screenH = g_snap.h;
    frame = g_snap.frame;
    return true;
}

void RequestMeasure() { g_measureNow = true; }

void SetEditorOverride(int mode) {
    int old = g_editorHide.exchange(mode);
    if (old != mode)
        logger::Info("HUD: camera editor {}", mode < 0 ? "done, the HUD follows its settings again"
                                              : mode ? "hides the HUD" : "shows the HUD");
}

bool HiddenNow() { return g_weHid; }

void SetAlwaysShowSampling(bool on) { g_alwaysSample = on; }

bool AlwaysShowLast(AlwaysShowSample& out) {
    std::lock_guard lock(g_alwaysMutex);
    if (!g_alwaysLast.frame) return false;
    out = g_alwaysLast;
    return true;
}

// The Soul Splitter "Switch Forms (Hold)" prompt: the game calls SplitterPrompt_Show() on the main HUD movie
// (hudcanvas: _root.splitterprompt.gotoAndPlay("show")). [HUD] HideSplitterPrompt drops that call; it is not the
// only way the prompt appears, so ApplySplitterPrompt also keeps the clip hidden every frame.
bool OnInvoke(void*, const char* path, const gfx::Value*, unsigned) {
    return g_hideSplitter && std::strcmp(path, "SplitterPrompt_Show") == 0;
}

void Install() {
    std::string summary = LoadSettings();
    if (gfx::Install()) gfx::AddInvokeFilter(OnInvoke);
    if (config::GetBool(kSection, L"LogClipPaths", false)) InstallPathLogging();
    {
        std::string spec;
        for (wchar_t c : config::GetString(kSection, L"DebugHidePath")) spec += static_cast<char>(c);
        size_t pos = 0;
        while (pos < spec.size()) {
            size_t end = spec.find(',', pos);
            std::string item = spec.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = end == std::string::npos ? spec.size() : end + 1;
            while (!item.empty() && item.front() == ' ') item.erase(item.begin());
            size_t colon = item.find(':');
            if (colon == std::string::npos) continue;
            g_debugList.push_back({std::atoi(item.substr(0, colon).c_str()), item.substr(colon + 1)});
        }
        if (!g_debugList.empty()) logger::Info("HUD[debug]: {} hide candidates, F9 cycles", g_debugList.size());
    }

    uintptr_t at = memory::Resolve(patches::kHudUpdate);
    uintptr_t ref = memory::Resolve(patches::kUiManagerRef);
    if (!at || !ref) {
        logger::Write("HUD: NOT applied");
        return;
    }
    g_uiManagerPtr = RipGlobal(ref);
    if (uintptr_t vp = memory::Resolve(patches::kGfxSetViewport)) {
        g_viewportHook = safetyhook::create_inline(reinterpret_cast<void*>(vp), reinterpret_cast<void*>(&SetViewportDetour));
        if (g_viewportHook) g_setViewport = vp;
    }
    if (!g_setViewport) logger::Write("HUD: viewport hook missing, health/souls/top-right icon move inside their box only");
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&HudUpdateDetour));
    if (!g_hook) {
        logger::Info("HUD: failed to hook {:#x}", at);
        return;
    }
    InstallAlwaysShow();
    logger::Info("HUD: hooked at {:#x}, {}, toggle key {:#x}, {}", at,
                 std::string(g_hideAll ? "whole HUD hidden" : "HUD shown"), g_toggleKey, summary);
}
}  // namespace fixes::hud
