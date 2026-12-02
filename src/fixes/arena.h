#pragma once
// Stuck enemies in arena fights. A locked fight (gates closed until every enemy is dead) waits for the enemies its
// SpawnMonsterEventModule spawned; one that gets stuck where Death can't reach it (behind the arena wall, over lava)
// keeps the gates shut for good. When such an enemy has been out of reach for a while with Death inside the fight's
// area, DS2Fix brings it back onto one of the fight's spawn points near Death, with the game's own Monster.warp. It
// never kills anything. Always on.
#include "arenalogic.h"

namespace fixes::arena {
void Install();

// The enemy randomizer (src/fixes/randomizer.cpp) shares the hook on the encounter spawn step: `fn` runs on the game
// thread right before (before = true) and after each step of a SpawnMonsterEventModule. One listener.
void SetSpawnStepListener(void (*fn)(void* module, bool before));

// Moves a Monster (an NPC spawned by an encounter or spawn point) to pos with the game's Monster.warp, game thread.
// False if obj isn't a Monster or the call failed. Also used by the cutscene skip (a walk completed at once).
bool WarpMonster(void* obj, const arenalogic::Vec3& pos);

// F2 Dev > Testing "Arena: keep the spawn points" (on by default, session only): a fight's area comes from every
// spawn point seen while it ran, also after the game emptied its list at the end of spawning; off = the live list
// only (no area once spawning is done, as before). Any thread.
bool RememberSpawnPoints();
void SetRememberSpawnPoints(bool on);

// For the test probe (src/arenatest.cpp), game thread only.
// The fight `monster` is on: the game's live spawn point count and the count DS2Fix keeps. False if on no fight.
bool TestSpawnPoints(void* monster, int* live, int* seen);
// An enemy a fight is waiting for, in a fight whose area Death is in (the one closest to Death). False if none.
bool TestPick(void** monster, arenalogic::Arena* area);
bool TestPosition(void* monster, arenalogic::Vec3* out);
bool TestPlayer(arenalogic::Vec3* out);  // Death's position
bool TestWarp(void* monster, const arenalogic::Vec3& pos);
bool TestInFight(void* monster);  // still on a fight's list (alive as far as the fight is concerned)
int Rescues(void* monster);
float TestHealth(void* monster);    // -1 = unreadable
bool TestIsMonster(void* obj);       // how often the fix brought it back
void SetTestTimes(double outsideSeconds, double stuckSeconds);  // shorter waits for the probe
}  // namespace fixes::arena
