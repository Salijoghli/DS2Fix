// Mouse cursor: a bounded ShowCursor count, visibility while another window is active, and a state log for cursor
// reports.
//
// How the game shows its cursor (see cursorlogic.h and patches::kCursorControllerRef): the Windows cursor, the arrow
// set once at startup; every frame the game decides whether it shows (input controller +0x48: menus and a paused
// game yes, gameplay no) and calls ShowCursor(TRUE) until the count is >= 0, or ShowCursor(FALSE) until it is < 0,
// on its window thread (do-while loops: one call every frame even when the count is already right, so the real count
// drifted by one per frame, see cursorlogic.h). In gameplay, while its window has the keyboard focus, it also puts
// the cursor back in the middle of the window (SetCursorPos, 0x140752700).
//
// Fix (always on): every hooked ShowCursor keeps the display count in [-1, 0] (cursorlogic::Bounded): a hide below
// -1 or a show above 0 is undone at once, so the count can't drift and one show is always enough to show the cursor.
//
// Background (always on): the game no longer pauses when its window loses focus (fixes/background.cpp), and that
// pause was what showed the cursor while another window was active. Without it the game kept hiding the cursor in
// gameplay, so the cursor vanished whenever it went over the game's window (it covers its whole monitor) while the
// player was in another app. ShowCursor is hooked in the exe's imports: while another window is active the game's
// ShowCursor(FALSE) is replaced by bringing the count to 0 (cursorlogic::Shown), and the game gets -1 back, which
// ends its hide loop. Once the game is in front again its next frame hides the cursor as usual.
//
// State log: one "Cursor:" line (at most one a second, quicker changes folded into it) a few frames after the menu
// window in front, the menu / gameplay state, the radial menu, the DS2Fix menu or the focus changes (the game
// updates the cursor during the frame), with what Windows reports (GetCursorInfo), the game thread's ShowCursor
// count (with its range since startup and the corrections made) and the game's own decision.

#include "fixes/cursor.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "cursorlogic.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/radialmenu.h"
#include "iat.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "menu/menu.h"
#include "patches.h"
#include "timing.h"

namespace fixes::cursor {
namespace {
using ShowCursor_t = int(WINAPI*)(BOOL);
ShowCursor_t g_ShowCursor = nullptr;
std::atomic<int> g_count{INT_MIN};
std::atomic<uint32_t> g_hidesSkipped{0};
void** g_controller = nullptr;  // the global holding the game's input controller

std::atomic<int> g_min{INT_MAX}, g_max{INT_MIN};  // range of the count after the hooked calls
std::atomic<uint32_t> g_corrections{0};             // extra ShowCursor calls made to keep the count in [-1, 0]

int RealShowCursor(bool show) { return g_ShowCursor(show ? TRUE : FALSE); }

void Note(int c, int corrections) {
    g_count.store(c, std::memory_order_relaxed);
    if (corrections) g_corrections.fetch_add(static_cast<uint32_t>(corrections), std::memory_order_relaxed);
    int lo = g_min.load(std::memory_order_relaxed);
    while (c < lo && !g_min.compare_exchange_weak(lo, c, std::memory_order_relaxed)) {}
    int hi = g_max.load(std::memory_order_relaxed);
    while (c > hi && !g_max.compare_exchange_weak(hi, c, std::memory_order_relaxed)) {}
}

int WINAPI HookShowCursor(BOOL show) {
    int corrections = 0;
    if (cursorlogic::KeepVisible(show != FALSE, input::IsGameActive())) {
        Note(cursorlogic::Shown(RealShowCursor, corrections), corrections);
        g_hidesSkipped.fetch_add(1, std::memory_order_relaxed);
        return cursorlogic::kSkippedHideResult;
    }
    int c = cursorlogic::Bounded(show != FALSE, RealShowCursor, corrections);
    Note(c, corrections);
    return c;
}

int GameWants() {
    if (!g_controller) return -1;
    __try {
        auto* c = static_cast<const uint8_t*>(*g_controller);
        return c ? (c[0x48] != 0 ? 1 : 0) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// ---- State log (game thread) ---------------------------------------------------------------------------------------
struct Key {
    bool active = false, menu = false, radial = false, f2 = false;
    char window[96] = {};
    bool operator==(const Key& o) const {
        return active == o.active && menu == o.menu && radial == o.radial && f2 == o.f2 &&
               std::strcmp(window, o.window) == 0;
    }
};
Key g_last;
bool g_haveLast = false;
uint64_t g_logAt = 0;  // frame at which to log the change, 0 = nothing pending
int g_logs = 0;
int g_changes = 0;         // state changes since the last line
double g_lastLogT = -100;  // time of the last line
constexpr int kMaxLogs = 400;
constexpr uint64_t kSettleFrames = 3;
constexpr double kMinInterval = 1.0;  // at most one line a second; quicker changes are folded into the next one

Key Current() {
    Key k;
    k.active = input::IsGameActive();
    k.menu = gamestate::InMenu();
    k.radial = radialmenu::Open();
    k.f2 = menu::IsOpen();
    std::snprintf(k.window, sizeof k.window, "%s", gamestate::ActiveWindowName());
    return k;
}

void OnTick() {
    Key k = Current();
    uint64_t frame = framelimiter::Frame();
    if (!g_haveLast || !(k == g_last)) {
        g_last = k;
        g_haveLast = true;
        g_logAt = frame + kSettleFrames;
        ++g_changes;
        return;
    }
    if (!g_logAt || frame < g_logAt || g_logs >= kMaxLogs) return;
    double now = timing::Seconds();
    if (now - g_lastLogT < kMinInterval) return;  // stays pending: logged with the state then
    g_logAt = 0;
    g_lastLogT = now;
    if (++g_logs == kMaxLogs) {
        logger::Write("Cursor: state no longer logged");
        return;
    }
    char folded[48] = "";
    if (g_changes > 1) std::snprintf(folded, sizeof folded, " (%d changes since the last line)", g_changes);
    g_changes = 0;
    logger::Info("Cursor: {}, {}{}{}{}: {}{}", k.active ? "game window active" : "another window active",
                 k.menu ? "menu" : "gameplay", k.window[0] ? " " : "", k.window, k.radial ? ", radial menu" : "",
                 Describe(Read()) + (k.f2 ? ", DS2Fix menu open" : ""), folded);
}
}  // namespace

State Read() {
    State s;
    CURSORINFO ci{};
    ci.cbSize = sizeof ci;
    if (GetCursorInfo(&ci)) {
        s.infoOk = true;
        s.flags = ci.flags;
        s.showing = (ci.flags & CURSOR_SHOWING) != 0;
        s.shape = ci.hCursor;
    }
    s.count = g_count.load(std::memory_order_relaxed);
    s.gameWants = GameWants();
    s.gameActive = input::IsGameActive();
    s.hidesSkipped = g_hidesSkipped.load(std::memory_order_relaxed);
    s.countMin = g_min.load(std::memory_order_relaxed);
    s.countMax = g_max.load(std::memory_order_relaxed);
    s.corrections = g_corrections.load(std::memory_order_relaxed);
    return s;
}

std::string Describe(const State& s) {
    static const HCURSOR arrow = LoadCursorW(nullptr, IDC_ARROW);
    char shape[32];
    if (!s.shape) std::snprintf(shape, sizeof shape, "none");
    else if (s.shape == arrow) std::snprintf(shape, sizeof shape, "arrow");
    else std::snprintf(shape, sizeof shape, "%#llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(s.shape)));
    char count[64];
    if (s.count == INT_MIN) std::snprintf(count, sizeof count, "?");
    else std::snprintf(count, sizeof count, "%d (range %d..%d, %u corrections)", s.count, s.countMin, s.countMax,
                       s.corrections);
    char buf[320];
    std::snprintf(buf, sizeof buf,
                  "%s (GetCursorInfo flags %#x, shape %s), ShowCursor count %s, game wants it shown %s, hides skipped "
                  "in the background %u",
                  !s.infoOk ? "unknown" : (s.showing && s.shape) ? "shown" : "hidden", s.flags, shape, count,
                  s.gameWants < 0 ? "?" : s.gameWants ? "1" : "0", s.hidesSkipped);
    return buf;
}

void Install() {
    g_ShowCursor = reinterpret_cast<ShowCursor_t>(
        iat::Hook("USER32.dll", "ShowCursor", reinterpret_cast<void*>(&HookShowCursor)));
    uintptr_t ref = memory::Resolve(patches::kCursorControllerRef);
    auto* b = reinterpret_cast<const uint8_t*>(ref);
    if (ref && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D)
        g_controller = reinterpret_cast<void**>(memory::RelTarget(ref, 3, 7));
    framelimiter::AddTickListener(&OnTick);
    if (!g_ShowCursor) {
        logger::Write("Cursor: import USER32.dll!ShowCursor not found (the cursor may hide over the game while another "
                      "window is active); state log on");
        return;
    }
    logger::Info("Cursor: ShowCursor count kept in [-1, 0], kept visible over the game while another window is active; "
                 "state log on (game cursor state {})", g_controller ? "found" : "NOT found");
}
}  // namespace fixes::cursor
