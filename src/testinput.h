#pragma once
// Test input layer: in a test session the game is driven from inside DS2Fix, so it can run in the background while
// the player keeps using the PC (other windows in front, typing, the mouse).
//
// Test session = a probe flag file (DS2Fix_<name>test, e.g. DS2Fix_devtest) in the game folder at launch. Never for
// players: without such a file nothing here is installed. In a test session:
//   - input::Send (every probe, and DS2Fix's own features that send keys) never calls SendInput. Each event becomes
//     the raw input event the game reads (a WM_INPUT posted to the game window with a handle only DS2Fix's
//     GetRawInputData hook answers), the legacy key message plus its WM_CHAR (text entry, the DS2Fix menu), the test
//     key state (GetAsyncKeyState of the exe and input::KeyDown) and the test cursor (mouse moves).
//   - The session tools (tools/session/drv.py, tools/play.ps1) post the registered message "DS2Fix.TestInput" to the
//     game window instead of calling SendInput: keys, mouse, an absolute cursor position, and a screenshot request
//     (the game's own back buffer, saved as %LOCALAPPDATA%\DS2Fix test shots\<id>.bmp). Bit layout:
//     testinputlogic.h.
//   - While the game window is not the active window, the game is told it is (its GetForegroundWindow / GetFocus
//     imports answer with its window), its cursor reads and recentring use the test cursor (GetCursorPos /
//     SetCursorPos imports: the Windows cursor never moves), and it can't take the focus (ShowWindow without
//     activation, SetForegroundWindow / SetFocus do nothing, SetWindowPos never changes the Z order); its window is
//     put behind the other windows when it first shows. Real keyboard, mouse and pad input still never reaches it
//     (input.cpp blanks it while another window is active).
//   - While the game window IS the active window (the player clicked into it), real input works as usual, the test
//     cursor follows the Windows cursor and test moves move the Windows cursor too.
// Windows' power throttling of background processes is turned off for the game (timings stay as in front).

#include <windows.h>

#include <cstdint>
#include <string>

namespace testinput {
// DllMain, before fixes::borderless::Install (the window / cursor hooks here sit under borderless's): decides from
// the flag files whether this is a test session and, if so, installs the import hooks.
void InstallEarly(const std::wstring& gameDir);
// DllMain after input::InstallEarly: with a DS2Fix_padtest flag file (test session) the virtual pad is plugged in at
// rest; the session tools set its buttons / sticks / triggers (drv.pad).
void InstallPad(const std::wstring& gameDir);
// A test session (see the top).
bool Active();
// Test session only: a screenshot at the next frame, saved as %LOCALAPPDATA%\DS2Fix test shots\<id>.bmp (as the
// window message asks it; the local test tools' tracks). False outside a test session or with 16 already waiting. Any thread.
bool RequestShot(uint32_t id);
// The game's own window is the active (foreground) window for real.
bool Foreground();
// Test session only: one SendInput event into the game (see the top). Any thread. False if it was not sent (no game
// window yet, a hardware event).
bool Send(const INPUT& in);
// A raw input handle the layer made, and its data (GetRawInputData's contract). input.cpp's GetRawInputData hook.
bool IsFake(HRAWINPUT h);
UINT FakeRawData(HRAWINPUT h, UINT cmd, void* data, UINT* size, UINT headerSize);
// The test key state: a key or mouse button the layer has down (VK_SHIFT / VK_CONTROL / VK_MENU for either side).
bool KeyDown(int vk);
// The game window's procedure (menu.cpp's subclass): a message from the session tools. True = handled.
bool OnMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
// The cursor position the game reads (screen pixels): the test cursor while the game is in the background, else the
// Windows cursor. Not a test session: the Windows cursor.
bool CursorPos(POINT& p);
// Moves that cursor (the Windows cursor too while the game is in front, or outside a test session).
void MoveCursor(int x, int y);
}  // namespace testinput
