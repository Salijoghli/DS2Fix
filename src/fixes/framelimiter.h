#pragma once

namespace fixes::framelimiter {
void Install();
void Reload();  // re-read settings (menu)
bool Paused();  // game paused (pause menu, radial menu, ...) as of the last frame
// Called on the game thread at the start of every frame (up to 16 listeners).
void AddTickListener(void (*fn)());
}
