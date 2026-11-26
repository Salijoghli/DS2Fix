#pragma once

namespace fixes::cheats {
void Install();
void Reload();  // re-read settings (menu)

// One-time actions (F2 menu buttons). Safe to call from any thread: they are queued and run on the game thread.
void AddGold10k();
void AddGold100k();
void AddSkillPoint();
void AddSkillPoints5();
void LevelUp();
}  // namespace fixes::cheats
