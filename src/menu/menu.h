#pragma once
#include <cstdint>
#include <string>

struct IDirect3DDevice9;
struct ImFont;

namespace menu {
// Registers the D3D9 callbacks; call from DllMain before the device is created.
void InstallEarly();
void Reload();  // re-read the menu key
bool IsOpen();
// Opens the menu at the next frame (any thread). Used by the pause menu's "Mod Settings" entry when there is no Options row.
void Open();
// A serif font like the game's menus for a panel over the game (menu/bosslist.cpp), kSerifPx high as baked; nullptr if Windows
// has none (Wine): the panel uses the default one. Present thread.
inline constexpr float kSerifPx = 40;
ImFont* SerifFont();
// Closes the menu now (Present thread: the camera editor closes it before returning to gameplay).
void Close();
// Shows `text` in a small box at the top of the screen for `seconds`, menu open or not (Mod Settings, gameplay). Any
// thread. Used to say where the problem report was saved.
void Notify(const std::string& text, double seconds = 10);
// In-game checks only: fn runs at every Present after the overlay (F2 menu, camera editor panel) was drawn, so a
// capture of the back buffer shows what the player sees. Up to 4 listeners (the test input layer's screenshots, a probe).
void AddAfterDrawListener(void (*fn)(IDirect3DDevice9* device));
// A text entry in the game's own menus (fixes/rename.cpp: weapon names) takes the keyboard messages: fn gets every
// WM_KEYDOWN, WM_KEYUP and WM_CHAR of the game window (window thread; not while the DS2Fix menu is open) and returns
// true to keep the message from the game. One listener.
void SetTextListener(bool (*fn)(unsigned msg, uintptr_t wp, intptr_t lp));
// A one-line text prompt in a small DS2Fix box over the game (any screen; the F2 menu closed): typed characters,
// Backspace; Enter or pad A answers done(true, text) (UTF-8, may be empty), Esc or pad B done(false, ""). While it is
// open the game gets no input (input::SetBlocked) and DS2Fix's hotkeys are off (input::SetTextEntry); keys and buttons
// already held when it opened (the press that chose the menu row) are ignored until released, and the key or button
// that closed it stays hidden from the game until released. done runs on the Present thread. Any thread; false if a
// prompt is already open.
bool AskLine(const std::string& title, const std::string& hint, void (*done)(bool ok, const std::string& text));
bool AskingLine();
}  // namespace menu
