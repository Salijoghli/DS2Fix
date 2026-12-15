// Radial menu (Tab: skills and items wheel) mouse and close key.
//
// The wheel is the RadialSelection Flash movie. The game drives it with `_root.UpdateGamePad(x, y)`, which picks
// the item in that direction (UpdateRadialIndicator). For the mouse the game doesn't pass the mouse position:
// every mouse event adds a fixed +-40 per axis to its own vector, whatever the real movement, so the selection
// jumps between items. While the mouse is in use we replace those calls with our own every frame: a virtual
// cursor from the real mouse movement (clamped to a circle), and the item is picked by its angle, like
// Witcher 3's wheel. Gamepad input still goes through the game's calls. The mouse wheel steps to the next
// (scroll down, clockwise) or previous usable item, reading the item positions from the movie.
//
// The wheel only closes with Escape (the movie's BACK input). While it's open, a new Tab press is turned into
// Escape. The release of the Tab press that opened it is left alone, or the wheel would close at once.
//
// Open = the game called OnInit on the wheel movie and the game has been paused since (it pauses while the
// wheel is up; closing unpauses).

#include "fixes/radialmenu.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "fixes/framelimiter.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "radialmenulogic.h"

namespace fixes::radialmenu {
namespace {
namespace rl = ::radialmenu;  // radialmenulogic.h: cursor, wheel steps, Tab
constexpr int64_t kMouseHoldMs = 400;  // the mouse "owns" the wheel this long after it last moved

std::atomic<void*> g_root{nullptr};  // the wheel's movie root
std::atomic<bool> g_initSeen{false};
bool g_wasOpen = false;                 // game thread
rl::Cursor g_cur;                       // virtual cursor, game thread
long g_lastX = 0, g_lastY = 0;          // mouse totals at the last frame, game thread
long g_lastWheel = 0;                   // game thread
std::atomic<int64_t> g_mouseAt{0};      // GetTickCount64 of the last mouse movement while open
bool g_tabRemap = false;                // window thread

}  // namespace

bool Open() { return g_initSeen && framelimiter::Paused(); }

namespace {

// Game's Invoke calls (game thread).
bool OnInvoke(void* root, const char* path, const gfx::Value*, unsigned) {
    if (std::strcmp(path, "_root.UpdateRadialSelectionOptions") == 0) g_root = root;
    if (root != g_root) return false;
    if (std::strcmp(path, "OnInit") == 0) {
        g_initSeen = true;
    } else if (std::strcmp(path, "UpdateGamePad") == 0 &&
               GetTickCount64() - g_mouseAt < static_cast<uint64_t>(kMouseHoldMs)) {
        return true;  // the mouse is driving the wheel; drop the game's quantized mouse vector
    }
    return false;
}

void SendDirection(void* root, double x, double y) {
    gfx::Value args[2] = {gfx::Value::Number(x), gfx::Value::Number(y)};
    gfx::Invoke(root, "UpdateGamePad", args, 2);
}

// Steps the cursor to the next usable item clockwise (dir > 0) or counter-clockwise from the current direction.
void StepItem(void* root, int dir) {
    double cx, cy;
    if (!gfx::GetNumber(root, "_root.m_PageMC.m_RadialBackground._x", cx) ||
        !gfx::GetNumber(root, "_root.m_PageMC.m_RadialBackground._y", cy))
        return;
    rl::Item items[16];
    char path[64];
    for (int i = 1; i <= 16; ++i) {
        rl::Item& it = items[i - 1];
        double active = 0;
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_Option%d.data.isactive", i);
        if (!gfx::GetNumber(root, path, active) || active == 0) continue;
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_Option%d._x", i);
        if (!gfx::GetNumber(root, path, it.x)) continue;
        std::snprintf(path, sizeof path, "_root.m_PageMC.m_Option%d._y", i);
        if (!gfx::GetNumber(root, path, it.y)) continue;
        it.active = true;
    }
    double best = 0;
    if (!rl::NextItem(rl::StartAngle(g_cur, dir), dir, items, 16, cx, cy, best)) return;  // no usable items
    g_cur = rl::OnAngle(best);
    g_mouseAt = GetTickCount64();
    SendDirection(root, std::cos(best), std::sin(best));
}

// Game thread, start of every frame.
void OnTick() {
    long tx, ty;
    input::MouseTotal(tx, ty);
    long dx = tx - g_lastX, dy = ty - g_lastY;
    g_lastX = tx;
    g_lastY = ty;
    long wheel = input::WheelTotal();
    bool open = Open();
    long keep = 0;
    int notches = rl::WheelNotches(wheel - g_lastWheel, open, keep);
    g_lastWheel = wheel - keep;

    if (!open) {
        if (g_wasOpen) g_initSeen = false;  // closed: wait for the next OnInit
        g_wasOpen = false;
        return;
    }
    if (!g_wasOpen) {
        g_wasOpen = true;
        g_cur = {};
        return;  // ignore movement from before it opened
    }
    void* root = g_root;
    if (!root) return;
    for (int n = notches; n != 0; n += n > 0 ? -1 : 1) StepItem(root, n > 0 ? -1 : 1);  // scroll down = clockwise
    if (dx == 0 && dy == 0) return;
    g_mouseAt = GetTickCount64();
    double ux, uy;
    if (rl::Move(g_cur, dx, dy, ux, uy)) SendDirection(root, ux, uy);
}

// Game window thread, every raw keyboard event.
void OnKey(RAWKEYBOARD& k) {
    if (k.VKey != VK_TAB) return;
    bool up = (k.Flags & RI_KEY_BREAK) != 0;
    if (!rl::TabToEscape(!up, Open(), g_tabRemap)) return;
    k.VKey = VK_ESCAPE;
    k.MakeCode = 0x01;
}
}  // namespace

void Install() {
    if (!gfx::Install()) {
        logger::Write("RadialMenu: NOT applied");
        return;
    }
    gfx::AddInvokeFilter(OnInvoke);
    framelimiter::AddTickListener(OnTick);
    input::AddKeyFilter(OnKey);
    logger::Write("RadialMenu: installed (free mouse, Tab closes)");
}
}  // namespace fixes::radialmenu
