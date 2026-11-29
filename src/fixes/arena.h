#pragma once
// Stuck enemies in arena fights. A locked fight (gates closed until every enemy is dead) waits for the enemies its
// SpawnMonsterEventModule spawned; one that gets stuck where Death can't reach it (behind the arena wall, over lava)
// keeps the gates shut for good. When such an enemy has been out of reach for a while with Death inside the fight's
// area, DS2Fix brings it back onto one of the fight's spawn points near Death, with the game's own Monster.warp. It
// never kills anything. Always on.
#include "arenalogic.h"

namespace fixes::arena {
void Install();

// For the test probe (src/arenatest.cpp), game thread only.
// An enemy a fight is waiting for, in a fight whose area Death is in (the one closest to Death). False if none.
bool TestPick(void** monster, arenalogic::Arena* area);
bool TestPosition(void* monster, arenalogic::Vec3* out);
bool TestPlayer(arenalogic::Vec3* out);  // Death's position
bool TestWarp(void* monster, const arenalogic::Vec3& pos);
bool TestInFight(void* monster);  // still on a fight's list (alive as far as the fight is concerned)
int Rescues(void* monster);       // how often the fix brought it back
void SetTestTimes(double outsideSeconds, double stuckSeconds);  // shorter waits for the probe
}  // namespace fixes::arena
