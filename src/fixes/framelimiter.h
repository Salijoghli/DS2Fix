#pragma once
#include <cstdint>

namespace fixes::framelimiter {
void Install();
void Reload();  // re-read settings (menu)
double GameplayCap();  // the gameplay cap in use, 0 = none (graphics self-test)
// Test probes only: gameplay cap override in fps (0 = uncapped), < 0 = back to [FrameLimiter] MaxFps. Any thread.
void SetTestGameplayCap(double fps);
bool Paused();  // game paused (pause menu, radial menu, ...) as of the last frame
// Camera editor: hold one pause count of DS2Fix's own (the world stops, rendering goes on), taken / given back at the
// start of the next frame; given back by itself when a loading screen starts. Frozen(): the count is held. Any thread.
void SetFreeze(bool on);
bool Frozen();
bool Loading(); // loading screen (level load / fast travel) as of the last frame
// Frames started since the hook was installed (counted at the start of Game::Tick, before the tick listeners run).
// For "did X happen this frame / last frame" checks; any thread.
uint64_t Frame();
// Called on the game thread at the start of every frame (up to 24 listeners).
void AddTickListener(void (*fn)());
}
