#pragma once

namespace fixes::cheats {
void Install();
void Reload();  // re-read settings (menu)
bool Enabled();  // the master switch ([Cheats] Enabled): while off every cheat is inactive

// One-time actions (F2 menu buttons). Safe to call from any thread: they are queued and run on the game thread.
void AddGilt100k();
void AddSkillPoint();
void LevelUp();
void MaxLevel();  // up to the game's level cap for this playthrough
void AddBoatmanCoins20();
// Collectibles: each gives every one of that type the player doesn't hold yet, through the game's Inventory::addItem.
void CollectBookOfTheDead();
void CollectLostRelics();
void CollectStonebites();
void CollectGnomes();
void CollectArbiterScrolls();
}  // namespace fixes::cheats
