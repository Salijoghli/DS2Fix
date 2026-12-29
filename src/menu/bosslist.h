#pragma once
// The list of the boss rematch (fixes/rematch.h), opened from General > Enemies and bosses > Fight a boss again... in Mod Settings and
// the F2 menu. It is the game's own pause menu list with the bosses in it (menu/native.cpp, "Boss list"); this part gets there: the
// Mod Settings page closes, the pause menu behind it comes back with the bosses, never seen with its own rows. From gameplay (F2)
// Esc opens the pause menu first.
namespace menu::bosslist {
void Open();       // the row's action, any thread; ignored unless Available()
bool Available();  // a game is loaded and Death is in it. Any thread.
bool Busy();       // on the way to the list
void Update();     // Present thread, every frame (menu.cpp)
}  // namespace menu::bosslist
