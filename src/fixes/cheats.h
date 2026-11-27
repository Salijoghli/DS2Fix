#pragma once

namespace fixes::cheats {
void Install();
void Reload();  // re-read settings (menu)

// One-time actions (F2 menu buttons). Safe to call from any thread: they are queued and run on the game thread.
void AddGilt100k();
void AddSkillPoint();
void LevelUp();
void MaxLevel();  // up to the game's level cap for this playthrough
void AddBoatmanCoins20();
}  // namespace fixes::cheats
