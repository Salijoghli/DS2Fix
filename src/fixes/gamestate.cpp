// Gameplay vs menu state, from the game's own bookkeeping, for features that act on gameplay input.
//
// Why: gear switching asked only "not paused", but the merchant / Vulgrim shop doesn't pause the game. The wheel then
// switched gear inside the shop, with the HUD not updating, and crashed on the gear display's freed movie.
//
// Not gameplay when any of these holds (first match is the logged reason):
//   loading   Game::Tick's own loading check (framelimiter).
//   paused    game->pauseCount > 0: pause menu, character / inventory / options screens, radial menu.
//   no HUD    Hud::Update hasn't run in the last frames or the gear display is gone (hud::ActiveGearRoot): main menu,
//             loading, screens that replace the HUD.
//   menu window
//             The WindowManager (the script-facing UI stack behind pushWindow / popWindow / swapWindow / setWindow /
//             setRootWindow / setOverlayWindow, 0x140232D74...) has a window in front. Its fields, from those
//             functions: +0x38/+0x40 window stack (array, count), +0x48 overlay window (setOverlayWindow
//             0x140233694 -> 0x140233AF0), +0x50 active window (set-active-window 0x140233930; every push / pop /
//             swap / set ends there, closing a menu sets it to null), +0x58 root window (setRootWindow 0x140233214).
//             The active and overlay windows are read live every frame, so it doesn't matter how a window closes.
//             Window names come from get-window-by-name (all of the above look windows up through it); windows
//             named ui_hud/hud* are the gameplay HUD and don't count.
//   cutscene / NPC dialogue camera
//             The active camera state is a cinematic one or the NPC dialogue camera (camera::ScriptedCameraActive;
//             Vulgrim's shop keeps his dialogue camera).
//
// The WindowManager pointer and the window names come from itemhelp's hooks on get-window-by-name and
// set-active-window (the game calls them at the main menu already). Pointers are read with SEH and only compared.

#include "fixes/gamestate.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>

#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "log.h"
#include "testinput.h"

namespace fixes::gamestate {
bool IsHudWindow(const char* name) { return name && _strnicmp(name, "ui_hud/hud", 10) == 0; }

namespace {
constexpr size_t kStackOffset = 0x38, kOverlayOffset = 0x48, kActiveOffset = 0x50;

std::atomic<void*> g_wm{nullptr};
std::atomic<bool> g_gameplay{false}, g_menu{true};

// Window object -> name it was looked up by (game thread).
struct Named {
    void* window;
    char name[72];
};
Named g_names[32] = {};
int g_nextName = 0;

char g_reason[128] = "starting";  // game thread
void* g_lastActive = nullptr;     // game thread: for the change log
void* g_lastOverlay = nullptr;
int g_windowLogs = 0;

void* ReadPtr(void* base, size_t off) {
    __try {
        return *reinterpret_cast<void**>(static_cast<char*>(base) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const char* NameOf(void* window) {
    for (auto& n : g_names)
        if (n.window == window) return n.name;
    return nullptr;
}


void LogWindow(const char* what, void* window) {
    if (!testinput::Active()) {  // the test tools follow these lines through a whole run
        if (g_windowLogs >= 60) return;
        ++g_windowLogs;
    }
    if (!testinput::Active() && g_windowLogs == 60) {
        logger::Write("GameState: window changes no longer logged");
        return;
    }
    const char* name = window ? NameOf(window) : nullptr;
    logger::Info("GameState: {} {}", what, window ? (name ? name : "(window without a known name)") : "none");
}

// Game thread, start of every frame (registered before the features that ask).
void Update() {
    void* active = nullptr;
    void* overlay = nullptr;
    if (void* wm = g_wm.load(std::memory_order_relaxed)) {
        active = ReadPtr(wm, kActiveOffset);
        overlay = ReadPtr(wm, kOverlayOffset);
    }
    if (active != g_lastActive) LogWindow("menu window:", active);
    if (overlay != g_lastOverlay) LogWindow("overlay window:", overlay);
    g_lastActive = active;
    g_lastOverlay = overlay;

    const char* activeName = active ? NameOf(active) : nullptr;
    const char* overlayName = overlay ? NameOf(overlay) : nullptr;
    bool window = (active && !IsHudWindow(activeName)) || (overlay && !IsHudWindow(overlayName));

    bool menu = true;
    if (framelimiter::Loading()) {
        std::snprintf(g_reason, sizeof g_reason, "loading");
    } else if (framelimiter::Paused()) {
        std::snprintf(g_reason, sizeof g_reason, "paused");
    } else if (!hud::ActiveGearRoot()) {
        std::snprintf(g_reason, sizeof g_reason, "no gameplay HUD");
    } else if (window) {
        bool useActive = active && !IsHudWindow(activeName);
        const char* name = useActive ? activeName : overlayName;
        std::snprintf(g_reason, sizeof g_reason, "%s %s", useActive ? "menu window" : "overlay window",
                      name ? name : "(unnamed)");
    } else {
        menu = false;
        if (camera::ScriptedCameraActive())
            std::snprintf(g_reason, sizeof g_reason, "cutscene or NPC dialogue camera");
        else
            g_reason[0] = 0;
    }
    g_menu.store(menu, std::memory_order_relaxed);
    g_gameplay.store(g_reason[0] == 0, std::memory_order_relaxed);
}
}  // namespace

void NoteWindowManager(void* wm) {
    if (wm && g_wm.exchange(wm, std::memory_order_relaxed) != wm) logger::Write("GameState: WindowManager found");
}

void NoteWindowName(void* window, const char* name) {
    if (!window || !name) return;
    Named* slot = nullptr;
    for (auto& n : g_names)
        if (n.window == window) slot = &n;  // a reused pointer: the latest name wins
    if (!slot) {
        slot = &g_names[g_nextName];
        g_nextName = (g_nextName + 1) % static_cast<int>(sizeof g_names / sizeof g_names[0]);
    }
    slot->window = window;
    strncpy_s(slot->name, name, _TRUNCATE);
}

bool InGameplay() { return g_gameplay.load(std::memory_order_relaxed); }
bool InMenu() { return g_menu.load(std::memory_order_relaxed); }
const char* Reason() { return g_reason; }
const char* ActiveWindowName() {
    const char* name = g_lastActive ? NameOf(g_lastActive) : nullptr;
    return name ? name : "";
}

void* WindowManager() { return g_wm.load(std::memory_order_relaxed); }
void* ActiveWindowNow() {
    void* wm = WindowManager();
    return wm ? ReadPtr(wm, kActiveOffset) : nullptr;
}
void* OverlayWindowNow() {
    void* wm = WindowManager();
    return wm ? ReadPtr(wm, kOverlayOffset) : nullptr;
}
const char* WindowName(void* window) { return window ? NameOf(window) : nullptr; }

bool MenuWindowUpNow(const char** name) {
    void* windows[2] = {ActiveWindowNow(), OverlayWindowNow()};
    for (void* w : windows) {
        if (!w) continue;
        const char* n = NameOf(w);
        if (IsHudWindow(n)) continue;
        if (name) *name = n ? n : "(unnamed)";
        return true;
    }
    return false;
}

namespace {
void* StackTop(void* wm) {
    __try {
        auto* p = static_cast<char*>(wm);
        int count = *reinterpret_cast<int*>(p + kStackOffset + 8);
        void** arr = *reinterpret_cast<void***>(p + kStackOffset);
        return count > 0 && count < 64 && arr ? arr[count - 1] : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
}  // namespace

void* WindowUnderActiveNow() {
    void* wm = WindowManager();
    return wm ? StackTop(wm) : nullptr;
}

void Install() {
    framelimiter::AddTickListener(Update);
    logger::Write("GameState: installed (gameplay vs menus, for gear switching and menu scrolling)");
}
}  // namespace fixes::gamestate
