#pragma once
// Blocks the game's input while the DS2Fix menu is open and hands the mouse to the menu. The game reads mouse
// and keyboard through Raw Input (exe import of GetRawInputData) and pads through XInput (XInputGetState).
// DirectInput is wrapped too (we are the game's dinput8.dll), though this build of the game doesn't use it.

#include <windows.h>
#include <xinput.h>

#include <cstdint>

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
// Filters run on every raw keyboard event before the game sees it (game window thread; up to 32, in the order they
// were added; releases also while the DS2Fix menu is open). A filter can remap the key, or hide it by setting VKey
// to 0xFF (the game then doesn't see the event at all). The game reads RAWKEYBOARD.Message (key down / up) and VKey; a filter that turns a release into a press
// must set Message too.
void AddKeyFilter(void (*fn)(RAWKEYBOARD& k));
// Filters run on every successful XInputGetState result before the game sees it (may clear buttons; up to 16, in the
// order they were added; not while input is blocked).
void AddPadFilter(void (*fn)(DWORD user, WORD& buttons));
// Filters run on every successful XInputGetState result before the button filters above (up to 4, in the order they
// were added; not while input is blocked): the whole pad (buttons, triggers, sticks), e.g. remapped buttons. The
// button filters and the game then see what they leave. ReadPad (DS2Fix's own reads) is not filtered.
void AddPadStateFilter(void (*fn)(DWORD user, XINPUT_GAMEPAD& pad));
// Filters run on every raw mouse event before the game sees it (game window thread; up to 8, in the order they
// were added; not while the DS2Fix menu is open). A filter may clear button flags to hide a press from the game.
void AddMouseFilter(void (*fn)(RAWMOUSE& m));
// True while one of the game's windows is the active (foreground) window, or in a test session (testinput.h: probes
// and the session tools drive the game, also from the background). No real input may reach the game or a DS2Fix
// feature otherwise; the helpers below are the only way features read keys / the pad or send keys themselves.
bool IsGameActive();
// True only while one of the game's windows really is the active window (test session or not).
bool IsForeground();
// A DS2Fix text entry is open (fixes/rename.cpp: a weapon name being typed): KeyDown, HotkeysAllowed and
// PressedBindableKey see no key meanwhile, so no DS2Fix hotkey (menu key, HUD key, ...) fires while the player types.
// Any thread.
void SetTextEntry(bool on);
bool TextEntry();
// GetAsyncKeyState(vk) is down and the game is in front (not a key typed in another app), or the test input layer
// has the key down (test session).
bool KeyDown(int vk);
// DS2Fix's key bindings (menu key, HUD key) may act now: the game is active, no Alt or Windows key is held (Alt+Tab,
// Win+... belong to Windows), and the game has been the active window for 0.3 s (not the press that brought it back).
// Callers fire on a press edge seen with KeyDown and only if this is true at that moment, so a press made while it
// was false never fires later.
bool HotkeysAllowed();
// For a key row waiting for a key: the first key held now that config::KeyBindable accepts (not Esc, which cancels),
// or 0; always 0 while Alt or a Windows key is held (Alt+Tab is never taken) or another app is active.
int PressedBindableKey();
// The physical key state, also while another app is active (test session: the test input layer's keys, and real keys
// only while the game is in front). Only for noticing keys that are up (lost releases), never to act on a press.
bool PhysicalKeyDown(int vk);
// One key / mouse event into the game. Normally SendInput, only while the game is in front (it would go to the other
// app). In a test session the test input layer (testinput.h) instead: never SendInput, works in the background. True
// if sent.
bool Send(const INPUT& in);
// Test probes only (cursortest): Alt+Tab, to switch away from the game and back the way a player does. Real input to
// Windows: in a test session only while the game is in front (else it would switch the user's windows). True if sent.
bool SendAltTab();
// The cursor position the game reads (screen pixels), whatever window is active: the Windows cursor, or in a test
// session with the game in the background the test cursor. Only for mapping positions (borderless maps the game's own
// reads between window and back buffer pixels; probes check that), never to act on input.
bool CursorPos(POINT& p);
// Probes only (restest): puts that cursor at screen x, y (the Windows cursor unless the test cursor is in use).
void MoveCursor(int x, int y);
// Hooks the exe's GetCursorPos import (borderless); the original goes to *original before the import is redirected.
void* HookCursorPosImport(void* replacement, void** original);
// The device the player used last: true = the pad (a button, stick or trigger), false = keyboard / mouse (a key or
// button press, the wheel, or a real mouse movement). Followed on every input the game window gets. Any thread.
bool PadUsedLast();
// The game's own prompt mode (gamepromptslogic.h): its button platform (PlatformHelper +0x38; 1 = keyboard prompts,
// 4 / 5 = controller), -1 when not readable. GamePromptsPad: the game shows controller prompts (unknown: PadUsedLast).
// Anything drawn beside the game's prompts follows this; PadUsedLast stays for what is about DS2Fix's own input
// (which device pressed, DS2Fix's own screens). Any thread.
int GameButtonPlatform();
bool GamePromptsPad();
// A PlayStation pad is plugged in (Sony game pad in the Raw Input device list; it reaches the game through Steam
// Input / DS4Windows as XInput). Looked up again after a device change and every few seconds. Present thread.
bool PlayStationPad();
// XInputGetState without DS2Fix's pad filter (what the pad really does), idle while another window is active.
// An empty slot is answered from the same cache as the game's calls (re-checked every 2 s).
// The virtual pad (SetFakePad) is answered as the pad in slot 0, in the background too.
DWORD ReadPad(DWORD user, XINPUT_STATE* state);
// Test probes only (swingtest): a virtual pad in slot 0. While set, the game's XInputGetState / GetCapabilities for
// slot 0 answer "connected" with this state (the pad filters still run on it; never blanked while another window is
// active, so it drives the game in the background); nullptr takes it away again (slot 0 then answers as before). Any
// thread.
void SetFakePad(const XINPUT_GAMEPAD* pad);
// Short presses at low frame rates (inputlatchlogic.h): a key / mouse button / pad button or trigger pressed and let go
// between two of the game's once-per-frame input reads is kept for one frame, so the game sees it (at 20 fps it lost
// about half of the 20-35 ms taps, and ordinary presses inside a frame spike). Always on; SetShortPresses: test probes
// only (dev `sw=shortpresses=0` compares with the game's once-per-frame read). Any thread.
bool ShortPresses();
void SetShortPresses(bool on);
// Counts for the log / probes: presses kept that the game would have lost (raw releases held back, pad presses).
struct ShortPressCounts {
    unsigned raw = 0, pad = 0;
};
ShortPressCounts ShortPressesKept();
// Presses the game got (counts since startup, only going up) and how many of them the short-press latch kept (released
// in their frame). Raw Input keys / mouse buttons by VK (VK_LBUTTON .. VK_XBUTTON2 for the mouse); pad buttons by
// XInput bit number 0-15 (XINPUT_GAMEPAD_A = 12), 16 = LT, 17 = RT (any slot). For the traversal log. Any thread.
struct PressCount {
    uint32_t presses = 0, kept = 0;
};
PressCount KeyPresses(int vk);
PressCount PadPresses(int index);
// Goes up with every press counted above (one atomic to check per frame before scanning the counts). Any thread.
uint32_t PressSerial();
// Local test tools (test sessions): XInputGetState calls of the game for slot 0 so far and the last pad state it was given.
struct XiSeen { uint64_t calls; uint16_t buttons; uint8_t rt; int16_t lx, ly; };
XiSeen LastXi();
uint64_t RawMiddleDowns();  // middle mouse button down / up events the game read (GetRawInputData)
uint64_t RawMiddleUps();
}  // namespace input
