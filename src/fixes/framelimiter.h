#pragma once
#include <cstdint>

namespace fixes::framelimiter {
void Install();
void Reload();  // re-read settings (menu)
double GameplayCap();  // the gameplay cap in use, 0 = none (graphics self-test)
bool Paused();  // game paused (pause menu, radial menu, ...) as of the last frame
bool Loading(); // loading screen (level load / fast travel) as of the last frame
// Frames started since the hook was installed (counted at the start of Game::Tick, before the tick listeners run).
// For "did X happen this frame / last frame" checks; any thread.
uint64_t Frame();
// Called on the game thread at the start of every frame (up to 16 listeners).
void AddTickListener(void (*fn)());
}
