// Mouse wheel, right stick and W / S scrolling in the game's menus.
//
// The menus' lists scroll with the arrow keys / D-pad but ignore the mouse wheel: the scroll bar has to be
// dragged. While a menu is open, DS2Fix turns each wheel notch into an Up / Down arrow key press (and the right
// stick on a controller into the same presses: one on a push, repeating while held, faster when pushed all the
// way), so the highlighted row moves and the list follows it. W and S do the same as Up and Down (an extra arrow
// press after each W / S press, key repeat included); W / S themselves still reach the game, so binding W or S in
// the Key Bindings prompt still works (the highlight then also moves one row).
//
// Why not deliver a real wheel event: the game's CLIK lists do have wheel handlers, but the game never passes the
// wheel to Scaleform, and the menu screens are stacked movies (background, header, list) whose full-screen layers
// sit on top of the list, so calling the handlers under the pointer from outside doesn't reach it.
//
// "A menu is open" = the game is paused (pause menu, character / inventory / options screens) or not in the
// world (main menu). Skipped where the wheel already does something: gameplay (gear switching), the world map
// (zoom), the radial menu (stepping through items), and the DS2Fix menu.

#include "fixes/menuscroll.h"

#include <windows.h>
#include <atomic>
#include <xinput.h>

#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/radialmenu.h"
#include "fixes/worldmap.h"
#include "input.h"
#include "log.h"

namespace fixes::menuscroll {
namespace {
long g_lastWheel = 0;  // game thread
int g_pending = 0;     // queued presses: + = Up, - = Down (game thread)
std::atomic<int> g_keyNotches{0};  // W / S presses from the window thread
WORD g_heldScan = 0;   // arrow currently held down by us (0 = none)

// Right stick up/down on the first controller as notches. Reads XInput directly (the game's own reads are
// unchanged); a disconnected controller is only re-checked every 2 s, since polling an empty slot is slow.
int PadNotches() {
    using GetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    static GetState_t getState = [] {
        HMODULE m = LoadLibraryW(L"xinput1_3.dll");
        return m ? reinterpret_cast<GetState_t>(GetProcAddress(m, MAKEINTRESOURCEA(2))) : nullptr;
    }();
    static ULONGLONG retryAt = 0, nextRepeat = 0;
    static int held = 0;  // -1 / 0 / +1
    if (!getState) return 0;
    ULONGLONG now = GetTickCount64();
    if (now < retryAt) return 0;
    XINPUT_STATE st = {};
    if (getState(0, &st) != ERROR_SUCCESS) {
        retryAt = now + 2000;
        held = 0;
        return 0;
    }
    int y = st.Gamepad.sThumbRY;  // + = up
    int dir = y > 16000 ? 1 : y < -16000 ? -1 : 0;
    if (dir == 0) {
        held = 0;
        return 0;
    }
    bool full = y > 30000 || y < -30000;
    if (dir != held) {  // fresh push: one step now, repeat after a pause
        held = dir;
        nextRepeat = now + 350;
        return dir;
    }
    if (now < nextRepeat) return 0;
    nextRepeat = now + (full ? 70 : 140);
    return dir;
}

void SendArrow(WORD scan, bool up) {
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = scan;
    in.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY | (up ? KEYEVENTF_KEYUP : 0);
    SendInput(1, &in, sizeof(INPUT));
}

bool MenuOpen() {
    if (input::Blocked() || radialmenu::Open() || worldmap::IsOpen()) return false;
    return framelimiter::Paused() || !hud::ActiveGearRoot();
}

// Window thread: W / S in a menu queue an Up / Down press.
void OnKey(RAWKEYBOARD& k) {
    if (k.Flags & RI_KEY_BREAK) return;
    if (k.VKey != 'W' && k.VKey != 'S') return;
    if (!MenuOpen()) return;
    g_keyNotches += k.VKey == 'W' ? 1 : -1;
}

// Game thread, start of every frame. One press per two frames: down this frame, up the next (the game reads key
// state once per frame and would miss a press and release that arrive together).
void OnTick() {
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    int notches = PadNotches() + g_keyNotches.exchange(0);
    if (dw <= -120 || dw >= 120) {
        g_lastWheel = wheel - dw % 120;
        notches += static_cast<int>(dw / 120);
    }
    bool menu = MenuOpen();
    if (menu) g_pending += notches;
    else g_pending = 0;
    if (g_heldScan) {
        SendArrow(g_heldScan, true);
        g_heldScan = 0;
        return;
    }
    if (!menu || g_pending == 0) return;
    g_heldScan = g_pending > 0 ? 0x48 : 0x50;  // Up / Down
    g_pending += g_pending > 0 ? -1 : 1;
    SendArrow(g_heldScan, false);
}
}  // namespace

void Install() {
    g_lastWheel = input::WheelTotal();
    framelimiter::AddTickListener(OnTick);
    input::AddKeyFilter(OnKey);
    logger::Write("MenuScroll: installed (mouse wheel, right stick and W / S scroll menus)");
}
}  // namespace fixes::menuscroll
