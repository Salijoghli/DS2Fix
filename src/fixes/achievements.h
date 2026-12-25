#pragma once

namespace fixes::achievements {
// BFA (unlock every achievement) unlocks once Steam has all the others, at stats load and after each unlock.
void Install();
// While on, the game's unlocks are dropped (a boss rematch, fixes/rematch.cpp). Any thread.
void Hold(bool on);
}  // namespace fixes::achievements
