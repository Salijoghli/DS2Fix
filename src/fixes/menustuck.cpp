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
// cameras and videos (scriptfixlogic.h hiddenmenu::Watch). DS2Fix then calls popWindow, only when the window it goes
// back to is the gameplay HUD (otherwise it logs and leaves it), at most 10 times a session. A normal menu draws its
// movie every frame, so it is never touched; a menu still opening has not been active for a second. Logged
// "MenuStuck: ...", with the window names. F2 Dev > Testing "Hidden menu: close it" (on by default).
// The probe DS2Fix_menustucktest tries the two-menu race with real key presses, or simulates a hidden menu
// (scriptfixtest.cpp).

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
constexpr int64_t kDrawnWithinMs = 300;  // "drew in the last moments"
constexpr int kMaxMovies = 8;

using PopWindow_t = void(__fastcall*)(void* wm);
PopWindow_t g_pop = nullptr;
uintptr_t g_movieGetter = 0;

std::atomic<bool> g_on{true};
std::atomic<bool> g_sim{false};
hm::Watch g_watch;  // game thread
double g_last = 0;
std::atomic<unsigned> g_pops{0};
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

// The window's Scaleform movie controls (the window itself and its children, two levels down): their movie roots
// (nullptr for a movie never loaded). Returns how many movie controls it has, -1 if unreadable.
int MovieRoots(void* window, void* (&roots)[kMaxMovies]) {
    int n = 0;
    __try {
        void* level[1 + 16] = {window};
        int count = 1;
        for (int depth = 0; depth < 3 && count; ++depth) {
            void* next[16];
            int nn = 0;
            for (int i = 0; i < count; ++i) {
                auto* ctl = static_cast<uint8_t*>(level[i]);
                if (reinterpret_cast<uintptr_t>(Vtbl(ctl)[kMovieSlot / 8]) == g_movieGetter && n < kMaxMovies) {
                    void* movie = *reinterpret_cast<void**>(ctl + kMovie);
                    roots[n++] = movie ? *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + kMovieRoot) : nullptr;
                }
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
    g_hidden = hm::Watch::Hidden(in);
    if (!g_on.load(std::memory_order_relaxed) || !g_pop) {
        g_watch = {};
        g_hiddenFor = 0;
        return;
    }
    auto act = g_watch.Step(in, dt);
    g_hiddenFor = g_watch.hidden;
    if (act == hm::Watch::None) return;
    char state[512];
    Describe(state, sizeof state);
    if (act == hm::Watch::NotUnderHud) {
        logger::Info("MenuStuck: {} is the active window but draws nothing while the HUD shows; NOT closed: the window "
                     "under it is {}, not the gameplay HUD ({})",
                     NameOr(active, "none"), NameOr(under, "none"), state);
        return;
    }
    logger::Info("MenuStuck: {} is the active window but none of its {} movie(s) drew for {:.1f} s while the gameplay HUD "
                 "shows{} ({}); closing it with popWindow",
                 NameOr(active, "none"), in.movies, hm::kHiddenFor, sim ? " (probe: simulated)" : "", state);
    bool ok = PopGuarded(gamestate::WindowManager());
    ++g_pops;
    g_sim = false;
    void* after = gamestate::ActiveWindowNow();
    logger::Info("MenuStuck: popWindow {}: active window now {}, game {}", ok ? "done" : "FAILED (exception)",
                 NameOr(after, "none"), framelimiter::Paused() ? "still paused (until the next frame?)" : "not paused");
}
}  // namespace

bool On() { return g_on.load(); }
void SetOn(bool on) {
    if (g_on.exchange(on) != on) logger::Info("MenuStuck: closing hidden menus {} (F2 Dev > Testing)", on ? "on" : "off");
}

Info Now() {
    Info i;
    i.pops = g_pops.load();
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
    int len = std::snprintf(out, cap, "active %s, under it %s, overlay %s, %s, HUD drew %lld ms ago",
                            NameOr(active, "none"), NameOr(under, "none"), NameOr(overlay, "none"),
                            framelimiter::Paused() ? "paused" : "not paused", static_cast<long long>(DrawAge(g_hudRoot)));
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

void TestSimulateHidden(bool on) {
    g_sim = on;
    logger::Info("MenuStuck: probe: the active menu window {} as drawing nothing", on ? "now counts" : "no longer counts");
}

void Install() {
    g_pop = reinterpret_cast<PopWindow_t>(memory::Resolve(patches::kWindowPop));
    g_movieGetter = memory::Resolve(patches::kUiMovieGetter);
    if (!g_pop || !g_movieGetter) {
        logger::Info("MenuStuck: NOT installed (popWindow {}, movie getter {})", g_pop != nullptr, g_movieGetter != 0);
        return;
    }
    hud::AddDrawListener(&OnDraw);
    framelimiter::AddTickListener(&Tick);
    logger::Write("MenuStuck: installed (closes a menu window that draws nothing while the gameplay HUD shows)");
}
}  // namespace fixes::menustuck
