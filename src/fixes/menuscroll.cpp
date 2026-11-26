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
#include "timing.h"

namespace fixes::menuscroll {
namespace {
// Each half of a press (key down, then key up before the next press) lasts at least one frame and at least this
// long: one frame each at 60 fps as before, a few frames at 144-240 fps so the game can't miss either half.
constexpr double kPhaseSeconds = 0.015;

long g_lastWheel = 0;  // game thread
int g_pending = 0;     // queued presses: + = Up, - = Down (game thread)
std::atomic<int> g_keyNotches{0};  // W / S presses from the window thread
WORD g_heldScan = 0;   // arrow currently held down by us (0 = none)
timing::Sustain g_phase;  // how long the current half (down, or up after a release) has lasted
bool g_inPhase = false;   // a press or its release gap is running

// Right stick up/down on the first controller as notches. Reads XInput directly (the game's own reads are
// unchanged); a disconnected controller is only re-checked every 2 s, since polling an empty slot is slow.
int PadNotches() {
    using GetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    static GetState_t getState = [] {
        HMODULE m = LoadLibraryW(L"xinput1_3.dll");
        return m ? reinterpret_cast<GetState_t>(GetProcAddress(m, MAKEINTRESOURCEA(2))) : nullptr;
    }();
    static uint64_t retryAt = 0, nextRepeat = 0;
    static int held = 0;  // -1 / 0 / +1
    if (!getState) return 0;
    uint64_t now = timing::Ms();  // GetTickCount64's 15.6 ms steps would make the 70 ms repeat uneven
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

void StartPhase(double now) {
    g_phase.Reset();
    g_phase.Update(true, now, 2, kPhaseSeconds);  // this frame is the phase's first
    g_inPhase = true;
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

// Game thread, start of every frame. A press is held down for a while, then released, and the next one waits a while
// after the release (the game reads key state once per frame and would miss a press and release that arrive
// together, or a release and the next press). "A while" = at least one frame and kPhaseSeconds: counting frames
// alone made a press only ~4 ms long at 240 fps.
void OnTick() {
    double now = timing::Seconds();
    bool phaseDone = !g_inPhase || g_phase.Update(true, now, 2, kPhaseSeconds);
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
    if (!phaseDone) return;
    g_inPhase = false;
    if (g_heldScan) {
        SendArrow(g_heldScan, true);
        g_heldScan = 0;
        StartPhase(now);  // the gap before the next press
        return;
    }
    if (!menu || g_pending == 0) return;
    g_heldScan = g_pending > 0 ? 0x48 : 0x50;  // Up / Down
    g_pending += g_pending > 0 ? -1 : 1;
    SendArrow(g_heldScan, false);
    StartPhase(now);
}
}  // namespace

void Install() {
    g_lastWheel = input::WheelTotal();
    framelimiter::AddTickListener(OnTick);
    input::AddKeyFilter(OnKey);
    logger::Write("MenuScroll: installed (mouse wheel, right stick and W / S scroll menus)");
}
}  // namespace fixes::menuscroll
