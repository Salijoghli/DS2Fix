// Fullscreen and VSync (Options > Video) apply at once, without a restart.
//
// The game stores both when they are toggled and its options screen says "restart required": setDisplayFullscreen
// (0x1401AB6E4) only writes the option (+0x48 of the options object); the VSync toggle reaches the script native
// updateVSync (0x140144A28), which writes the option (+0x49) and runs the options apply, and that hands the mode to
// the D3D9 renderer (vtable +0x60: +0x30C = 1 on / 2 off, and the present interval ONE / IMMEDIATE in its present
// parameters) without resetting the device, so the interval only changes at the next device reset. The engine can
// do both while running, though:
//
// Fullscreen: the app's fullscreen setter (app vtable +0x118, 0x1409E81A0) stores the mode and sets the dirty bit; the
// app's frame update then runs the same apply as a resolution change (0x1409E81AC, see resolution.cpp): when the mode
// differs from the renderer's, the renderer's mode change (0x14074B3C4) sets the window style (0x90000000 popup /
// 0x10CA0000 framed), resets the device with Windowed = !fullscreen (swap effect DISCARD / COPY) and the game sizes
// its window (SetWindowPos, the client area at the resolution). So setDisplayFullscreen is hooked and, a moment
// after the toggle, DS2Fix calls that setter on the game thread.
//   - [Borderless] Enabled (default): the device stays windowed (d3d9hook); the option picks the window - on, the
//     full-screen borderless window; off, a framed window with the Video Resolution as its client area, centred
//     (borderless.cpp). Cursor mapping and the Present rectangle follow the window (they are worked out per call).
//   - [Borderless] off: the game's own exclusive fullscreen <-> windowed switch. One fix for it (d3d9hook): with
//     V-sync on, the game creates its fullscreen device with two back buffers and its windowed Reset (swap effect
//     COPY) keeps them - not allowed, the Reset would fail every frame - so COPY gets one back buffer. When the
//     window becomes windowed, DS2Fix centres it on its monitor (the game leaves it where the fullscreen one was).
//
// VSync: when the renderer's VSync setting differs from the present interval in effect (d3d9hook: what the last
// CreateDevice / Reset passed), DS2Fix sets the renderer's "reset failed" flag (+0x3B8) on the game thread: Game::Tick
// then skips that frame's Present and runs the game's own lost-device recovery (renderer vtable +0x28), which resets
// the device at its current size - the same Reset function as a resolution change, taking the interval from +0x30C
// - and clears the flag. Not while the device is really lost (the flag is set already: the game is at it) or while an
// apply is pending (the app's dirty bit: its Reset takes the new interval too).
// The options file's VSync was never applied at startup either (the game reads the file after creating its device
// and the renderer gets the mode without a reset; its default is off): resolution.cpp now puts the file's Fullscreen
// and VSync into the options object before the device is created, and should anything still differ at startup, the
// check above resets the device once.
//
// The options screen: once a change took effect, the movie's g_CurrentFullscreen / g_CurrentVSync are set and its
// UpdateApplyDisplayChanges hides the note (resolution.cpp, which handles the note for all three).
//
// The mouse: the game's pointer read (0x14075265C) takes the screen position as it is while bit 0 of its render
// settings (+0x44) says fullscreen, and subtracts the window's client origin otherwise. That bit is copied from the
// options only when the options file is read at startup, so after a live switch to a window it still said fullscreen
// and every menu read the pointer offset by the window frame and title bar (framed window: ~8 px right, ~31 px down).
// Subtracting the client origin is right in every mode (a full-screen window or exclusive fullscreen has its client
// origin at the monitor's corner: 0,0 on the main monitor, the monitor's position on another one), so DS2Fix keeps
// the bit clear, checked each frame on the game thread (the options read may set it again). Its only other readers
// run at startup, before the first frame (window size clamp, device creation, the app's initial mode).
//
// Never crashes the game over this: the renderer is identified by two vtable entries (its VSync setter and device
// recovery, found by pattern) before any of its fields is read or written, every read / write / call runs under an
// exception guard, and anything that does not come out as expected (no device reset within kApplyWait, the interval
// still wrong after it, repeated Reset failures) turns live changes of that option off for the session: the note
// says "restart required" again and the option applies at the next start (from the options file, see above). A
// fullscreen switch whose Reset keeps failing is switched back.

#include "fixes/displaymode.h"

#include <windows.h>
#include <d3d9.h>
#include <atomic>
#include <cstdint>
#include <format>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "d3d9hook.h"
#include "fixes/borderless.h"
#include "fixes/framelimiter.h"
#include "fixes/resolution.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::displaymode {
namespace {
constexpr double kSettle = 0.3;     // after a toggle, before applying (a quick double toggle is one change)
constexpr double kApplyWait = 5.0;  // no device reset after this long: not applied
constexpr int kResetFailLimit = 3;  // failed Resets after a fullscreen switch before it is switched back

using Toggle_t = void(__fastcall*)(void*, bool);
SafetyHookInline g_fsHook, g_vsHook;
uintptr_t g_fsAddr = 0, g_vsAddr = 0;
Toggle_t g_appSetFullscreen = nullptr;
uintptr_t g_rendererSetVSync = 0, g_rendererRecover = 0;
void** g_appGlobal = nullptr;
std::atomic<DWORD> g_gameThread{0};
bool g_probeCall = false;  // the probe's call (game thread)

std::atomic<bool> g_fsLive{false}, g_vsLive{false};
std::atomic<int> g_keepFs{-1}, g_keepVs{-1};
std::atomic<int> g_fsApplied{0}, g_vsApplied{0};
std::atomic<int> g_fsNow{-1}, g_vsNow{-1}, g_vsWanted{-1};
std::atomic<bool> g_busy{false};

// Fullscreen (game thread)
int g_fsWant = -1;  // toggled, not handed to the app yet
double g_fsAt = 0;
int g_fsSent = -1;  // handed to the app, waiting for the switch
double g_fsSentAt = 0;
int g_fsSentResets = 0, g_fsSentFails = 0;
bool g_fsReverting = false;

// VSync (game thread)
double g_vsAt = -1;  // last updateVSync call
std::atomic<bool> g_vsToggled{false};  // VSync toggled in the options after the first frame (never at startup)
bool g_vsSent = false;
double g_vsSentAt = 0;
int g_vsSentResets = 0;
unsigned g_vsSentFor = 0;
int g_vsTries = 0;
bool g_vsOffLogged = false;
bool g_startLogged = false;
bool g_rendererMissingLogged = false;

const char* OnOff(bool on) { return on ? "on" : "off"; }

unsigned IntervalFor(int mode) {  // the renderer's mapping (0x14074B650 / 0x14074E8DA)
    return mode == 0 ? D3DPRESENT_INTERVAL_TWO : mode == 1 ? D3DPRESENT_INTERVAL_ONE : D3DPRESENT_INTERVAL_IMMEDIATE;
}
int VSyncOf(unsigned interval) {
    return interval == D3DPRESENT_INTERVAL_ONE ? 1 : interval == D3DPRESENT_INTERVAL_IMMEDIATE ? 0 : -1;
}
std::string IntervalText(unsigned i) {
    return i == D3DPRESENT_INTERVAL_ONE ? "ONE" : i == D3DPRESENT_INTERVAL_IMMEDIATE ? "IMMEDIATE"
                                                                                    : std::format("{:#x}", i);
}

void* App() {
    if (!g_appGlobal) return nullptr;
    __try {
        return *g_appGlobal;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The D3D9 renderer (app +0x58), when its vtable is the one these offsets belong to.
uint8_t* Renderer(void* app) {
    if (!app) return nullptr;
    __try {
        auto* r = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(app) + 0x58);
        if (!r) return nullptr;
        void** vt = *reinterpret_cast<void***>(r);
        if (reinterpret_cast<uintptr_t>(vt[0x60 / 8]) != g_rendererSetVSync ||
            reinterpret_cast<uintptr_t>(vt[0x28 / 8]) != g_rendererRecover)
            return nullptr;
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

struct RendererState {
    int vsMode = -1;      // +0x30C
    bool fullscreen = false;  // +0x1C8
    bool resetPending = false;  // +0x3B8 (device lost / last reset failed)
};
bool ReadRenderer(const uint8_t* r, RendererState& s) {
    __try {
        s.vsMode = *reinterpret_cast<const int*>(r + 0x30C);
        s.fullscreen = r[0x1C8] != 0;
        s.resetPending = r[0x3B8] != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool RequestReset(uint8_t* r) {
    __try {
        r[0x3B8] = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool AppDirty(void* app) {
    __try {
        return (*reinterpret_cast<const uint32_t*>(static_cast<uint8_t*>(app) + 0x18) & 0x80) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

bool CallAppSetFullscreen(void* app, bool on) {
    __try {
        g_appSetFullscreen(app, on);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadOption(int offset) {  // the options object's toggle (+0x48 Fullscreen, +0x49 VSync), -1 if unknown
    auto* o = static_cast<const uint8_t*>(resolution::OptionsObject());
    if (!o) return -1;
    __try {
        return o[offset] != 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The probe's values are not saved: the file keeps the value the options object had before the probe's first change.
// The player's own toggle in Options > Video drops that (saved as usual from then on).
void NoteToggle(std::atomic<int>& keep, int before, bool on, const char* what) {
    if (g_probeCall) {
        if (keep.load() < 0 && before >= 0) keep = before;
    } else if (keep.exchange(-1) >= 0) {
        logger::Info("{}: {} chosen in Options > Video: saved as usual from now on", what, OnOff(on));
    }
}

void __fastcall SetDisplayFullscreenDetour(void* self, bool on) {
    int before = ReadOption(0x48);
    g_fsHook.call<void>(self, on);
    NoteToggle(g_keepFs, before, on, "Fullscreen");
    g_fsWant = on ? 1 : 0;
    g_fsAt = timing::Seconds();
    g_busy = true;
}

void __fastcall UpdateVSyncDetour(void* self, bool on) {
    int before = ReadOption(0x49);
    g_vsHook.call<void>(self, on);
    NoteToggle(g_keepVs, before, on, "VSync");
    g_vsAt = timing::Seconds();
    if (g_startLogged) g_vsToggled = true;
}

HWND RendererWindow(const uint8_t* r) {  // +0x1A8, the game window
    __try {
        return *reinterpret_cast<HWND const*>(r + 0x1A8);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// [Borderless] off, after switching to windowed: the game leaves the window where the fullscreen one was (its
// SetWindowPos keeps the position); centre it in the work area.
void CentreWindow(HWND hwnd) {
    RECT wr;
    if (!hwnd || !GetWindowRect(hwnd, &wr)) return;
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) return;
    int w = wr.right - wr.left, h = wr.bottom - wr.top;
    const RECT& wa = mi.rcWork;
    int x = wa.left + ((wa.right - wa.left) - w) / 2, y = wa.top + ((wa.bottom - wa.top) - h) / 2;
    if (x < wa.left) x = wa.left;
    if (y < wa.top) y = wa.top;
    SetWindowPos(hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void FullscreenTick(double now, void* app, uint8_t* r, const RendererState& rs, const d3d9hook::PresentState& ps) {
    if (g_fsSent >= 0) {
        if (rs.fullscreen == (g_fsSent == 1) && ps.resetsOk > g_fsSentResets) {
            g_fsNow = g_fsSent;
            if (g_fsReverting) {
                logger::Info("Fullscreen: back to {} after the failed switch; Fullscreen changes need a restart this "
                             "session",
                             OnOff(g_fsSent == 1));
                g_fsLive = false;
            } else {
                logger::Info("Fullscreen: now {} ({}; device reset after {:.2f} s: {}, swap effect {}, {} back "
                             "buffer(s))",
                             OnOff(g_fsSent == 1),
                             borderless::Enabled() ? (g_fsSent ? "full-screen borderless window" : "framed window")
                                                   : (g_fsSent ? "exclusive fullscreen" : "window"),
                             now - g_fsSentAt, ps.windowed ? "windowed device" : "exclusive", ps.swapEffect,
                             ps.backBufferCount);
                if (!borderless::Enabled() && g_fsSent == 0) CentreWindow(RendererWindow(r));
            }
            g_fsApplied.fetch_add(1);
            g_fsSent = -1;
            g_fsReverting = false;
            return;
        }
        if (ps.resetsFailed - g_fsSentFails >= kResetFailLimit && !g_fsReverting) {
            int back = g_fsSent == 1 ? 0 : 1;
            logger::Info("Fullscreen: the device reset failed {} times after switching {}: switching back",
                         ps.resetsFailed - g_fsSentFails, OnOff(g_fsSent == 1));
            g_fsReverting = true;
            g_fsLive = false;
            if (CallAppSetFullscreen(app, back == 1)) {
                g_fsSent = back;
                g_fsSentAt = now;
                g_fsSentResets = ps.resetsOk;
                g_fsSentFails = ps.resetsFailed;
            } else {
                g_fsSent = -1;
            }
            return;
        }
        if (now - g_fsSentAt > kApplyWait) {
            logger::Info("Fullscreen: asked the game for {} {:.0f} s ago, not applied (renderer {}, {} resets); "
                         "Fullscreen changes need a restart this session",
                         OnOff(g_fsSent == 1), kApplyWait, OnOff(rs.fullscreen), ps.resetsOk - g_fsSentResets);
            g_fsLive = false;
            g_fsSent = -1;
            g_fsReverting = false;
            g_fsApplied.fetch_add(1);  // the options screen re-checks its note
        }
        return;
    }
    if (g_fsWant < 0 || now - g_fsAt < kSettle) return;
    int want = g_fsWant;
    g_fsWant = -1;
    if (!g_fsLive.load()) {
        logger::Info("Fullscreen: {} applies at the next start", OnOff(want == 1));
        return;
    }
    if (rs.fullscreen == (want == 1)) {
        g_fsNow = want;
        g_fsApplied.fetch_add(1);
        return;  // toggled back before it was applied
    }
    if (!CallAppSetFullscreen(app, want == 1)) {
        logger::Info("Fullscreen: could not hand {} to the game; it applies at the next start", OnOff(want == 1));
        g_fsLive = false;
        return;
    }
    logger::Info("Fullscreen: switching {} now", OnOff(want == 1));
    g_fsSent = want;
    g_fsSentAt = now;
    g_fsSentResets = ps.resetsOk;
    g_fsSentFails = ps.resetsFailed;
}

void VSyncTick(double now, void* app, uint8_t* r, const RendererState& rs, const d3d9hook::PresentState& ps) {
    unsigned want = IntervalFor(rs.vsMode);
    if (g_vsSent) {
        if (ps.resetsOk > g_vsSentResets && ps.interval == want) {
            logger::Info("VSync: now {} (present interval {}; device reset after {:.2f} s)", OnOff(want == D3DPRESENT_INTERVAL_ONE),
                         IntervalText(ps.interval), now - g_vsSentAt);
            g_vsSent = false;
            g_vsTries = 0;
            g_vsApplied.fetch_add(1);
            return;
        }
        bool wrong = ps.resetsOk > g_vsSentResets && !rs.resetPending;  // reset, but not with the interval wanted
        if (!wrong && now - g_vsSentAt <= kApplyWait) return;
        g_vsSent = false;
        ++g_vsTries;
        logger::Info("VSync: {} (asked for interval {}, in effect {}; try {})",
                     wrong ? std::string("the device was reset with another present interval")
                           : std::format("no device reset {:.0f} s after asking", kApplyWait),
                     IntervalText(g_vsSentFor), IntervalText(ps.interval), g_vsTries);
        if (g_vsTries >= 2) {
            g_vsLive = false;
            g_vsApplied.fetch_add(1);  // the options screen re-checks its note
            logger::Write("VSync: changes need a restart this session");
        }
        return;
    }
    if (ps.interval == want) {
        g_vsTries = 0;
        return;
    }
    if (!g_vsLive.load()) {
        if (!g_vsOffLogged)
            logger::Info("VSync: the renderer has VSync {} (interval {}), the device {}: applies at the next start",
                         OnOff(want == D3DPRESENT_INTERVAL_ONE), IntervalText(want), IntervalText(ps.interval));
        g_vsOffLogged = true;
        return;
    }
    // Only a toggle in the options is applied live. At startup the renderer's VSync can differ from the interval the
    // device was made with (VSync off in the options file, renderer still at its default "on"); a Reset then, while
    // the title loads, fails (D3DERR_INVALIDCALL) and the game crashes on the lost device.
    if (!g_vsToggled.load()) return;
    if (g_vsAt >= 0 && now - g_vsAt < kSettle) return;  // just toggled: let it rest
    if (rs.resetPending || AppDirty(app)) return;        // the game resets its device anyway (with the new interval)
    if (!RequestReset(r)) {
        g_vsLive = false;
        logger::Write("VSync: renderer not writable: changes need a restart this session");
        return;
    }
    logger::Info("VSync: applying {} now (present interval {} -> {}, through the game's device reset)",
                 OnOff(want == D3DPRESENT_INTERVAL_ONE), IntervalText(ps.interval), IntervalText(want));
    g_vsSent = true;
    g_vsSentAt = now;
    g_vsSentResets = ps.resetsOk;
    g_vsSentFor = want;
}

// ---- the pointer read's fullscreen bit (see the top)
uintptr_t* g_renderSettings = nullptr;  // the global holding the render settings object (0x141FF8C58)
int g_mouseFixes = 0;

// Clears bit 0 of the render settings flags (+0x44). Returns 1 if it was set, 0 if clear, -1 if unreadable.
int ClearMouseFullscreenBit() {
    __try {
        auto* o = reinterpret_cast<uint8_t*>(*g_renderSettings);
        if (!o) return -1;
        auto* flags = reinterpret_cast<volatile uint32_t*>(o + 0x44);
        if (!(*flags & 1)) return 0;
        *flags = *flags & ~1u;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void MouseTick() {
    if (!g_renderSettings) return;
    int r = ClearMouseFullscreenBit();
    if (r < 0) {
        logger::Write("Display: the render settings could not be read: the pointer read is left as the game has it");
        g_renderSettings = nullptr;
        return;
    }
    if (r == 0) return;
    if (++g_mouseFixes <= 3)
        logger::Info("Display: the game's pointer read now subtracts the window's client origin (its fullscreen bit "
                     "was set; renderer {}){}",
                     g_fsNow.load() == 1 ? "fullscreen" : g_fsNow.load() == 0 ? "windowed" : "mode not known yet",
                     g_mouseFixes == 3 ? "; not logged again" : "");
}

std::atomic<const char*> g_resetWanted{nullptr};  // RequestDeviceReset: why (nullptr = none)

// A reset asked for by another fix: once nothing else is resetting the device.
void ResetTick(void* app, uint8_t* r, const RendererState& rs) {
    const char* why = g_resetWanted.load();
    if (!why || rs.resetPending || AppDirty(app)) return;
    g_resetWanted = nullptr;
    if (RequestReset(r)) logger::Info("Display: device reset for {} (the game's own reset path)", why);
    else logger::Info("Display: device reset for {} not possible (renderer not writable): applies at the next start", why);
}

void OnTick() {
    g_gameThread = GetCurrentThreadId();
    auto ps = d3d9hook::GetPresentState();
    if (!ps.valid) return;
    void* app = App();
    uint8_t* r = Renderer(app);
    RendererState rs;
    if (!r || !ReadRenderer(r, rs)) {
        if (!g_rendererMissingLogged && (g_fsLive.load() || g_vsLive.load()))
            logger::Write("Display: the D3D9 renderer was not found (app +0x58): Fullscreen and VSync need a restart");
        g_rendererMissingLogged = true;
        g_fsLive = g_vsLive = false;
        return;
    }
    if (!g_startLogged) {
        g_startLogged = true;
        logger::Info("Display: renderer {} VSync {} (interval {}); device: {}, present interval {}, swap effect {}, {} "
                     "back buffer(s)",
                     rs.fullscreen ? "fullscreen," : "windowed,", rs.vsMode == 1 ? "on" : rs.vsMode == 2 ? "off" : "?",
                     IntervalText(IntervalFor(rs.vsMode)), ps.windowed ? "windowed" : "exclusive fullscreen",
                     IntervalText(ps.interval), ps.swapEffect, ps.backBufferCount);
    }
    double now = timing::Seconds();
    FullscreenTick(now, app, r, rs, ps);
    VSyncTick(now, app, r, rs, ps);
    ResetTick(app, r, rs);
    g_fsNow = rs.fullscreen ? 1 : 0;
    g_vsNow = VSyncOf(ps.interval);
    g_vsWanted = rs.vsMode == 1 ? 1 : rs.vsMode == 2 ? 0 : -1;
    g_busy = g_fsWant >= 0 || g_fsSent >= 0 || g_vsSent || (g_vsLive.load() && g_vsToggled.load() && ps.interval != IntervalFor(rs.vsMode));
}
}  // namespace

void Install() {
    g_fsAddr = memory::Resolve(patches::kSetDisplayFullscreen);
    g_vsAddr = memory::Resolve(patches::kUpdateVSync);
    uintptr_t appSetFs = memory::Resolve(patches::kAppSetFullscreen);
    g_rendererSetVSync = memory::Resolve(patches::kRendererSetVSync);
    g_rendererRecover = memory::Resolve(patches::kRendererRecover);
    if (uintptr_t call = memory::Resolve(patches::kCursorReadSettings)) {
        uintptr_t getter = memory::RelTarget(call, 1, 5);  // call rel32 -> the render settings getter
        auto* g = reinterpret_cast<const uint8_t*>(getter);
        if (getter && g[4] == 0x48 && g[5] == 0x8B && g[6] == 0x05)  // sub rsp, 0x28; mov rax, [rip+disp]
            g_renderSettings = reinterpret_cast<uintptr_t*>(memory::RelTarget(getter + 4, 3, 7));
    }
    if (g_renderSettings) {
        fixes::framelimiter::AddTickListener(&MouseTick);
        logger::Write("Display: the game's pointer read subtracts the window's client origin in every mode");
    } else {
        logger::Write("Display: the pointer read's render settings were not found: in a window after a live Fullscreen "
                      "change, menus may read the pointer offset by the window frame");
    }
    if (!g_rendererSetVSync || !g_rendererRecover) {
        logger::Write("Display: the D3D9 renderer's functions were not found: Fullscreen and VSync need a restart");
        return;
    }
    if (g_fsAddr) g_appGlobal = reinterpret_cast<void**>(memory::RelTarget(g_fsAddr + 0xA, 3, 7));  // mov rcx, [rip+disp]
    if (!g_appGlobal) {
        logger::Write("Display: setDisplayFullscreen not found (the app): Fullscreen and VSync need a restart");
        return;
    }
    if (appSetFs) {
        g_appSetFullscreen = reinterpret_cast<Toggle_t>(appSetFs);
        hooks::Inline(g_fsHook, reinterpret_cast<void*>(g_fsAddr), reinterpret_cast<void*>(&SetDisplayFullscreenDetour));
    }
    g_fsLive = g_fsHook && g_appSetFullscreen;
    if (!g_fsLive.load()) logger::Write("Display: Fullscreen hooks missing: Fullscreen changes need a restart");
    if (g_vsAddr)
        hooks::Inline(g_vsHook, reinterpret_cast<void*>(g_vsAddr), reinterpret_cast<void*>(&UpdateVSyncDetour));
    // VSync applies without the hook too (the renderer's setting is compared each frame); the hook is for the
    // settle time and for keeping the probe's values out of the options file.
    g_vsLive = true;
    if (!g_vsHook) logger::Write("Display: updateVSync not hooked (VSync still applies live; a probe value could be saved)");
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("Display: Options > Video Fullscreen {} and VSync apply live", g_fsLive.load() ? "" : "(no)");
}

State GetState() {
    State s;
    s.fullscreenLive = g_fsLive.load();
    s.vsyncLive = g_vsLive.load();
    s.fullscreenApplied = g_fsApplied.load();
    s.vsyncApplied = g_vsApplied.load();
    s.fullscreen = g_fsNow.load();
    s.vsync = g_vsNow.load();
    s.vsyncWanted = g_vsWanted.load();
    s.busy = g_busy.load();
    return s;
}

void KeptToggles(int& fullscreen, int& vsync) {
    fullscreen = g_keepFs.load();
    vsync = g_keepVs.load();
}

bool ProbeSetFullscreen(bool on) {
    if (!g_fsHook || GetCurrentThreadId() != g_gameThread.load()) return false;
    g_probeCall = true;
    reinterpret_cast<Toggle_t>(g_fsAddr)(nullptr, on);  // through the hook, like the movie's call
    g_probeCall = false;
    return true;
}

bool ProbeSetVSync(bool on) {
    if (!g_vsHook || GetCurrentThreadId() != g_gameThread.load()) return false;
    g_probeCall = true;
    reinterpret_cast<Toggle_t>(g_vsAddr)(nullptr, on);
    g_probeCall = false;
    return true;
}
void RequestDeviceReset(const char* why) { g_resetWanted = why; }
}  // namespace fixes::displaymode
