#pragma once
// Blocks the game's input while the DS2Fix menu is open and hands the mouse to the menu. The game reads mouse
// and keyboard through Raw Input (exe import of GetRawInputData) and pads through XInput (XInputGetState).
// DirectInput is wrapped too (we are the game's dinput8.dll), though this build of the game doesn't use it.

#include <windows.h>
#include <xinput.h>

namespace input {
void InstallEarly();                 // Raw Input and XInput import hooks
void WrapDirectInput(void* dinput);  // called by the dinput8 proxy with the IDirectInput8 it returns
void SetBlocked(bool blocked);
// Windows reported a device change (WM_DEVICECHANGE): re-check empty controller slots soon.
void DevicesChanged();
bool Blocked();

// Mouse input captured from the game's raw input while blocked (it registers raw input without legacy
// messages, so the window gets no WM_MOUSEMOVE). Returns the movement since the last call and the current button state.
struct MouseInput {
    long dx = 0, dy = 0, wheel = 0;
    bool buttons[3] = {};
};
MouseInput TakeMouse();

// Total relative mouse movement the game has received (or would have, while blocked), since startup.
void MouseTotal(long& x, long& y);
// Total mouse wheel movement since startup (120 per notch, positive = away from the user).
long WheelTotal();
// Filters run on every raw keyboard event before the game sees it (game window thread; up to 12, in the order they
// were added; releases also while the DS2Fix menu is open). A filter can remap the key, or hide it by setting VKey
// to 0xFF (the game then doesn't see the event at all). The game reads RAWKEYBOARD.Message (key down / up) and VKey; a filter that turns a release into a press
// must set Message too.
void AddKeyFilter(void (*fn)(RAWKEYBOARD& k));
// Filters run on every successful XInputGetState result before the game sees it (may clear buttons; up to 8, in the
// order they were added; not while input is blocked).
void AddPadFilter(void (*fn)(DWORD user, WORD& buttons));
// Filters run on every successful XInputGetState result before the button filters above (up to 4, in the order they
// were added; not while input is blocked): the whole pad (buttons, triggers, sticks), e.g. remapped buttons. The
// button filters and the game then see what they leave. ReadPad (DS2Fix's own reads) is not filtered.
void AddPadStateFilter(void (*fn)(DWORD user, XINPUT_GAMEPAD& pad));
// Filters run on every raw mouse event before the game sees it (game window thread; up to 6, in the order they
// were added; not while the DS2Fix menu is open). A filter may clear button flags to hide a press from the game.
void AddMouseFilter(void (*fn)(RAWMOUSE& m));
// True while one of the game's windows is the active (foreground) window. No input may reach the game or a DS2Fix
// feature otherwise; the helpers below are the only way features read keys / the pad or send keys themselves.
bool IsGameActive();
// A DS2Fix text entry is open (fixes/rename.cpp: a weapon name being typed): KeyDown, HotkeysAllowed and
// PressedBindableKey see no key meanwhile, so no DS2Fix hotkey (menu key, HUD key, ...) fires while the player types.
// Any thread.
void SetTextEntry(bool on);
bool TextEntry();
// GetAsyncKeyState(vk) is down, and the game is active (not a key typed in another app).
bool KeyDown(int vk);
// DS2Fix's key bindings (menu key, HUD key) may act now: the game is active, no Alt or Windows key is held (Alt+Tab,
// Win+... belong to Windows), and the game has been the active window for 0.3 s (not the press that brought it back).
// Callers fire on a press edge seen with KeyDown and only if this is true at that moment, so a press made while it
// was false never fires later.
bool HotkeysAllowed();
// For a key row waiting for a key: the first key held now that config::KeyBindable accepts (not Esc, which cancels),
// or 0; always 0 while Alt or a Windows key is held (Alt+Tab is never taken) or another app is active.
int PressedBindableKey();
// The physical key state, also while another app is active. Only for noticing keys that are up (lost releases),
// never to act on a press.
bool PhysicalKeyDown(int vk);
// SendInput of one event, only while the game is active (it would go to the other app). True if sent.
bool Send(const INPUT& in);
// Test probes only (cursortest): Alt+Tab, also while another window is active, to switch away from the game and back
// the way a player does. True if sent.
bool SendAltTab();
// The Windows cursor position (screen), whatever window is active. Only for mapping positions (borderless maps the
// game's own reads between window and back buffer pixels; probes check that), never to act on input.
bool CursorPos(POINT& p);
// Hooks the exe's GetCursorPos import (borderless); returns the original, or null.
void* HookCursorPosImport(void* replacement);
// The device the player used last: true = the pad (a button, stick or trigger), false = keyboard / mouse (a key or
// button press, the wheel, or a real mouse movement). Followed on every input the game window gets. Any thread.
bool PadUsedLast();
// A PlayStation pad is plugged in (Sony game pad in the Raw Input device list; it reaches the game through Steam
// Input / DS4Windows as XInput). Looked up again after a device change and every few seconds. Present thread.
bool PlayStationPad();
// XInputGetState without DS2Fix's pad filter (what the pad really does), idle while another window is active.
// An empty slot is answered from the same cache as the game's calls (re-checked every 2 s).
DWORD ReadPad(DWORD user, XINPUT_STATE* state);
// Test probes only (swingtest): a virtual pad in slot 0. While set, the game's XInputGetState / GetCapabilities for
// slot 0 answer "connected" with this state (the pad filters still run on it); nullptr takes it away again (slot 0
// then answers as before). Any thread.
void SetFakePad(const XINPUT_GAMEPAD* pad);
}  // namespace input
