// Invisible menu holding the input (vanilla #18, "can't move after opening two menus at once", PCGW: opening a second
// menu while the first one opens leaves the first invisible and Death frozen until a restart).
//
// The WindowManager (gamestate.cpp) keeps the active window at +0x50 and, under it, the windows to go back to: a stack
// at +0x38 (array) / +0x40 (count). pushWindow puts the active one on the stack and activates the new one; popWindow
// (0x140232DF8, kWindowPop) takes the top of the stack and makes it the active window again (set-active-window raises
// onDeactivateWindow on the one leaving and onActivateWindow on the one coming back, the same path every menu close
// takes). The active window gets the input. A window is a script UI control (_UIControl: ui_core/pausemenu,
// ui_inventory/..., children at +0x20, each child's next sibling at +0x30) whose Scaleform movies live in its
// UIFlashControl children (vtable +0x358 = the movie getter, kUiMovieGetter; the movie at +0x188, its AS2 root at
// movie +0x18). Every visible control draws its movie every frame through MovieImpl::SetViewport (hud.cpp's draw
// listener sees each root).
//
// The stuck state, then: the active window is a menu (not ui_hud/hud*), it has movie controls, none of them drew for
// hiddenmenu::kHiddenFor (1 s) while the gameplay HUD's movie did draw, outside loading screens, scenes, NPC dialogue
// cameras and videos (scriptfixlogic.h hiddenmenu::Watch). A normal menu draws its movie every frame, so it is never
// touched; a menu still opening has not been active for a second. At most 10 closes a session.
//
// How it is closed (hiddenmenu::Watch has the order):
//   1. The menu's own exit: DS2Fix calls the window's script function onExit through the game's "call this object's
//      script function by name" (0x140105480, from kExecuteEvent +0x1D, as barrier.cpp). That is what Back / Esc does:
//      the menu movies' cancel key runs ExternalInterface.call("A", "parent", "onExit") (CharacterMenu_*.swf). The
//      character menus' onExit (ui_inventory/charactermenu_base) sets Focus off and calls postExit, which only flags
//      the window (+0x213); the window's own UI update then calls onPostExitConfirm at the game's point:
//      WindowManager.swapWindow("ui_core/transitionscreenOut") and setUITransition("ui_hud/hud", "Hud", 3), so the
//      transition screen loads the Hud UI category back and sets the HUD as the window, and the menu's onDeInit
//      unpauses (Game.setPaused). On a window without onExit the call returns false (nothing ran).
//   2. Only when the window has no exit, or is still the hidden active window a second after its exit: popWindow, and
//      only when the window it goes back to is the gameplay HUD and every movie control of it that has a movie file
//      (+0x168) has its movie (+0x188) loaded. popWindow re-adds the HUD to the UI manager as it is (pending list
//      +0x118, processed in the next UI update 0x140C8F4C4, whose add pass runs each control's +0x300 / +0x2B8); the
//      HUD's child controls then ask the HUD window for its movie (0x140A11A28, through the movie getter), and when
//      the menu's transition had swapped the Hud UI category for Inventory, that movie file can't load: null movie,
//      crash at 0x140A11AB0 (read 0x18). Session 2026-12-06-2: the probe's simulated hidden character menu (the HUD
//      really unloaded under it, only counted as shown) was closed with popWindow and the game crashed 26 ms later;
//      the popWindow had also left the menu's pause on.
//   3. Otherwise the window is left, logged once.
// Logged "MenuStuck: ...", with the window names, and each change of the active window after a close. The probe
// DS2Fix_menustucktest tries the two-menu race with real key presses, or simulates a hidden menu.

#include "fixes/menustuck.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/introvideos.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "scriptfixlogic.h"
#include "timing.h"

namespace fixes::menustuck {
namespace {
namespace hm = scriptfix::hiddenmenu;
constexpr int kFirstChild = 0x20, kNextSibling = 0x30, kMovieSlot = 0x358, kMovie = 0x188, kMovieRoot = 0x18;
constexpr int kMovieFile = 0x168;      // the movie control's movie file (a Name; 0 = none, the getter never loads)
constexpr int kExecCallOffset = 0x1D;  // kExecuteEvent: E8 call of the script-function call by name
constexpr double kFollowFor = 10;      // after a close, the active window is followed this long for the log
constexpr int64_t kDrawnWithinMs = 300;  // "drew in the last moments"
constexpr int kMaxMovies = 8;

using PopWindow_t = void(__fastcall*)(void* wm);
using Name = uint64_t;
using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using NameDtor_t = void(__fastcall*)(Name*);
using CallScript_t = bool(__fastcall*)(void* obj, const Name* function);
PopWindow_t g_pop = nullptr;
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
CallScript_t g_call = nullptr;
uintptr_t g_movieGetter = 0;

std::atomic<bool> g_sim{false};
hm::Watch g_watch;  // game thread
double g_last = 0;
std::atomic<unsigned> g_closes{0};
std::atomic<const char*> g_lastWay{""};
struct Follow {  // game thread: the window closed last, until the active window is the HUD or kFollowFor passed
    void* window = nullptr;
    void* lastActive = nullptr;
    const char* way = "";
    double since = 0;
};
Follow g_follow;
bool g_hidden = false;
double g_hiddenFor = 0;
int g_movies = 0;
bool g_drawnReal = false, g_hudReal = false;
void* g_hudRoot = nullptr;  // the HUD gear display's movie root, last seen

// Movie roots drawn and when (any thread: the draw listener runs where the UI draws).
struct Drawn {
    std::atomic<void*> root{nullptr};
    std::atomic<int64_t> ms{0};
};
Drawn g_drawn[64];

void OnDraw(void* root) {
    if (!root) return;
    int64_t now = static_cast<int64_t>(timing::Ms());
    Drawn* free = nullptr;
    for (auto& d : g_drawn) {
        void* r = d.root.load(std::memory_order_relaxed);
        if (r == root) {
            d.ms.store(now, std::memory_order_relaxed);
            return;
        }
        if (!free && (!r || now - d.ms.load(std::memory_order_relaxed) > 5000)) free = &d;
    }
    if (!free) return;
    free->root.store(root, std::memory_order_relaxed);
    free->ms.store(now, std::memory_order_relaxed);
}

int64_t DrawAge(void* root) {  // ms since the root drew, -1 never (or too long ago to be kept)
    if (!root) return -1;
    for (auto& d : g_drawn)
        if (d.root.load(std::memory_order_relaxed) == root)
            return static_cast<int64_t>(timing::Ms()) - d.ms.load(std::memory_order_relaxed);
    return -1;
}

bool DrawnRecently(void* root) {
    int64_t age = DrawAge(root);
    return age >= 0 && age <= kDrawnWithinMs;
}

void** Vtbl(void* p) { return *reinterpret_cast<void***>(p); }

// The window's Scaleform movie controls (the window itself and its children, two levels down). Returns how many
// (at most kMaxMovies), -1 if unreadable.
int MovieControls(void* window, uint8_t* (&out)[kMaxMovies]) {
    int n = 0;
    __try {
        void* level[1 + 16] = {window};
        int count = 1;
        for (int depth = 0; depth < 3 && count; ++depth) {
            void* next[16];
            int nn = 0;
            for (int i = 0; i < count; ++i) {
                auto* ctl = static_cast<uint8_t*>(level[i]);
                if (reinterpret_cast<uintptr_t>(Vtbl(ctl)[kMovieSlot / 8]) == g_movieGetter && n < kMaxMovies)
                    out[n++] = ctl;
                for (auto* c = *reinterpret_cast<uint8_t**>(ctl + kFirstChild); c && nn < 16;
                     c = *reinterpret_cast<uint8_t**>(c + kNextSibling))
                    next[nn++] = c;
            }
            for (int i = 0; i < nn; ++i) level[i] = next[i];
            count = nn;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// The window's movie controls' movie roots (nullptr for a movie never loaded). Returns how many movie controls it
// has, -1 if unreadable.
int MovieRoots(void* window, void* (&roots)[kMaxMovies]) {
    uint8_t* ctls[kMaxMovies] = {};
    int n = MovieControls(window, ctls);
    __try {
        for (int i = 0; i < n; ++i) {
            void* movie = *reinterpret_cast<void**>(ctls[i] + kMovie);
            roots[i] = movie ? *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + kMovieRoot) : nullptr;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// How many of the window's movie controls have a movie file but no movie loaded (its UI category isn't loaded: the
// movie getter would try to load it and come back empty). -1 if unreadable.
int UnloadedMovies(void* window) {
    uint8_t* ctls[kMaxMovies] = {};
    int n = MovieControls(window, ctls);
    if (n < 0) return -1;
    int unloaded = 0;
    __try {
        for (int i = 0; i < n; ++i)
            if (*reinterpret_cast<uint64_t*>(ctls[i] + kMovieFile) && !*reinterpret_cast<void**>(ctls[i] + kMovie))
                ++unloaded;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return unloaded;
}

// The window's script function onExit (its Back action): 1 ran, 0 the window has none, -1 the call faulted.
int CallExit(void* window) {
    if (!g_call || !g_nameCtor || !g_nameDtor) return 0;
    Name n = 0;
    int r = -1;
    __try {
        g_nameCtor(&n, "onExit", false);
        r = g_call(window, &n) ? 1 : 0;
        g_nameDtor(&n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = -1;
    }
    return r;
}

bool PopGuarded(void* wm) {
    __try {
        g_pop(wm);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const char* NameOr(void* w, const char* none) {
    if (!w) return none;
    const char* n = gamestate::WindowName(w);
    return n ? n : "(window without a known name)";
}

void Closed(void* window, const char* way, double now) {
    ++g_closes;
    g_lastWay = way;
    g_sim = false;
    g_follow = {window, window, way, now};
}

// After a close: logs each change of the active window until it is the HUD (or none), or kFollowFor passed.
void FollowUp(double now) {
    if (!g_follow.window) return;
    void* active = gamestate::ActiveWindowNow();
    double t = now - g_follow.since;
    if (active != g_follow.lastActive) {
        g_follow.lastActive = active;
        logger::Info("MenuStuck: {:.2f} s after {}: active window now {}, game {}", t, g_follow.way,
                     NameOr(active, "none"), framelimiter::Paused() ? "paused" : "not paused");
        if (!active || gamestate::IsHudWindow(gamestate::WindowName(active))) g_follow = {};
        return;
    }
    if (t > kFollowFor) {
        logger::Info("MenuStuck: {:.0f} s after {}: the active window is still {}", kFollowFor, g_follow.way,
                     NameOr(active, "none"));
        g_follow = {};
    }
}

bool g_testOn = true;  // game thread; dev sw=menustuck

void Tick() {
    double now = timing::Seconds();
    double dt = g_last > 0 ? now - g_last : 0;
    g_last = now;
    if (void* r = hud::ActiveGearRoot()) g_hudRoot = r;
    hm::Inputs in;
    void* active = gamestate::ActiveWindowNow();
    bool sim = g_sim.load(std::memory_order_relaxed);
    if (active && !gamestate::IsHudWindow(gamestate::WindowName(active))) {
        void* roots[kMaxMovies] = {};
        int n = MovieRoots(active, roots);
        in.window = active;
        in.movies = n > 0 ? n : 0;
        for (int i = 0; i < n && !in.drawn; ++i) in.drawn = DrawnRecently(roots[i]);
    }
    g_movies = in.movies;
    g_drawnReal = in.drawn;
    g_hudReal = DrawnRecently(g_hudRoot);
    if (sim && in.window) in.drawn = false;
    in.hudShown = sim || g_hudReal;
    in.excluded = framelimiter::Loading() || camera::ScriptedCameraActive() || introvideos::VideoPlaying();
    void* under = gamestate::WindowUnderActiveNow();
    in.underIsHud = under && gamestate::IsHudWindow(gamestate::WindowName(under));
    int unloaded = in.underIsHud && hm::Watch::Hidden(in) ? UnloadedMovies(under) : -1;  // only read when it counts
    in.underLoaded = unloaded == 0;
    g_hidden = hm::Watch::Hidden(in);
    FollowUp(now);
    if (!g_pop || !g_testOn) {
        g_watch = {};
        g_hiddenFor = 0;
        return;
    }
    auto act = g_watch.Step(in, dt);
    g_hiddenFor = g_watch.hidden;
    if (act == hm::Watch::None) return;
    char state[512];
    Describe(state, sizeof state);
    const char* name = NameOr(active, "none");
    if (act == hm::Watch::Exit) {
        logger::Info("MenuStuck: {} is the active window but none of its {} movie(s) drew for {:.1f} s while the "
                     "gameplay HUD shows{} ({}); closing it with its own exit (onExit, what Back does)",
                     name, in.movies, hm::kHiddenFor, sim ? " (probe: simulated)" : "", state);
        int r = CallExit(active);
        if (r == 1) {
            Closed(active, "onExit", now);
            logger::Info("MenuStuck: onExit ran on {}; the game closes it at its own point", name);
            return;
        }
        logger::Info("MenuStuck: {}: {}", name,
                     r == 0 ? "no onExit (or the script call isn't available)" : "onExit FAILED (exception)");
        act = g_watch.NoExit(in);
        if (act == hm::Watch::None) return;
    } else {
        logger::Info("MenuStuck: {} is still the hidden active window a second after its own exit ({})", name, state);
    }
    if (act == hm::Watch::Leave) {
        char why[192];
        if (!in.underIsHud)
            std::snprintf(why, sizeof why, "the window under it is %s, not the gameplay HUD", NameOr(under, "none"));
        else
            std::snprintf(why, sizeof why,
                          "%d movie(s) of the HUD under it not loaded (its UI category is unloaded; popWindow would "
                          "crash the game)",
                          unloaded);
        logger::Info("MenuStuck: {} NOT closed: {}", name, why);
        g_sim = false;
        return;
    }
    logger::Info("MenuStuck: closing {} with popWindow (back to the HUD, its movies loaded)", name);
    bool ok = PopGuarded(gamestate::WindowManager());
    if (ok) Closed(active, "popWindow", now);
    g_sim = false;
    void* after = gamestate::ActiveWindowNow();
    logger::Info("MenuStuck: popWindow {}: active window now {}", ok ? "done" : "FAILED (exception)",
                 NameOr(after, "none"));
}
}  // namespace


Info Now() {
    Info i;
    i.closes = g_closes.load();
    i.lastWay = g_lastWay.load();
    i.hidden = g_hidden;
    i.hiddenFor = g_hiddenFor;
    i.simulated = g_sim.load();
    i.movies = g_movies;
    i.drawn = g_drawnReal;
    i.hudShown = g_hudReal;
    return i;
}

void Describe(char* out, size_t cap) {
    void* active = gamestate::ActiveWindowNow();
    void* under = gamestate::WindowUnderActiveNow();
    void* overlay = gamestate::OverlayWindowNow();
    int len = std::snprintf(out, cap,
                            "active %s, under it %s (%d movie(s) not loaded), overlay %s, %s, HUD drew %lld ms ago",
                            NameOr(active, "none"), NameOr(under, "none"), under ? UnloadedMovies(under) : 0,
                            NameOr(overlay, "none"), framelimiter::Paused() ? "paused" : "not paused",
                            static_cast<long long>(DrawAge(g_hudRoot)));
    if (active && len > 0 && static_cast<size_t>(len) < cap) {
        void* roots[kMaxMovies] = {};
        int n = MovieRoots(active, roots);
        len += std::snprintf(out + len, cap - len, ", its movies %d:", n);
        for (int i = 0; i < n && len > 0 && static_cast<size_t>(len) + 40 < cap; ++i) {
            if (!roots[i]) len += std::snprintf(out + len, cap - len, " (not loaded)");
            else len += std::snprintf(out + len, cap - len, " drew %lld ms ago", static_cast<long long>(DrawAge(roots[i])));
        }
    }
}

void SetTestEnabled(bool on) { g_testOn = on; }
void TestSimulateHidden(bool on) {
    g_sim = on;
    logger::Info("MenuStuck: probe: the active menu window {} as drawing nothing", on ? "now counts" : "no longer counts");
}

void Install() {
    g_pop = reinterpret_cast<PopWindow_t>(memory::Resolve(patches::kWindowPop));
    g_movieGetter = memory::Resolve(patches::kUiMovieGetter);
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_nameCtor = reinterpret_cast<NameCtor_t>(call(site + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(call(site + 0xB9));
    }
    if (uintptr_t exec = memory::Resolve(patches::kExecuteEvent))
        g_call = reinterpret_cast<CallScript_t>(call(exec + kExecCallOffset));
    if (!g_pop || !g_movieGetter) {
        logger::Info("MenuStuck: NOT installed (popWindow {}, movie getter {})", g_pop != nullptr, g_movieGetter != 0);
        return;
    }
    hud::AddDrawListener(&OnDraw);
    framelimiter::AddTickListener(&Tick);
    logger::Info("MenuStuck: installed (closes a menu window that draws nothing while the gameplay HUD shows{})",
                 g_call && g_nameCtor && g_nameDtor ? "" : "; its own exit NOT available, popWindow only");
}
}  // namespace fixes::menustuck
