#pragma once
// The list of the boss rematch (fixes/rematch.h): opened from General > Enemies and bosses > Fight a boss again... in Mod Settings and the F2 menu. It
// closes the menus as the camera editor does and shows the bosses with their best times over the game.
namespace menu::bosslist {
void InstallEarly();  // key filter; with menu::InstallEarly
void Open();          // the row's action, any thread; ignored unless Available()
bool Available();     // a game is loaded and Death is in it. Any thread.
bool Active();        // the list is up (input to the game blocked)
bool Busy();          // opening, up, or holding input until the closing key is up
// For menu.cpp, on the Present thread (as cameditor's).
bool Update();
void Draw();
// The mouse pointer while the list is up (back buffer pixels); false while it is hidden (keys or a controller in use).
bool Pointer(float& x, float& y);
}  // namespace menu::bosslist
