#pragma once
// Enemy randomizer. Off by default ([Randomizer] Enabled). Swaps the type of regular enemies as their spawn points
// create them, for another regular type of the same size group that the loaded area already uses (with the same
// emerge state) and that the game's class registry already has loaded. Bosses, NPCs and enemies the level's scripts
// know by name are never touched. Every swap is logged ("Randomizer: ..."). See randomizer.cpp.
#include <cstdint>
#include <string>

#include "arenalogic.h"
#include "randomizerlogic.h"

namespace fixes::randomizer {
// Not tested in game yet: while false the fix is not installed, [Randomizer] in DS2Fix.ini is ignored and the Mod
// Settings rows are greyed out. Set to true once it has been tested.
constexpr bool kAvailable = false;
inline bool Available() { return kAvailable; }

void Install();  // after fixes::arena (shares its encounter spawn step hook)
void Reload();   // settings changed
bool Enabled();  // [Randomizer] Enabled as last read

// For the test probe (src/randomizertest.cpp). Called on the game thread right after a spawn point created an enemy
// of a listed type (and for every swap), with the enemy alive.
struct Spawn {
    void* spawnPoint = nullptr;
    void* module = nullptr;   // the encounter (SpawnMonsterEventModule) whose step spawned it, null for other spawns
    void* monster = nullptr;  // what the game created (null if nothing)
    std::string spawnPointName, from, to;  // to = from when kept
    randomizerlogic::Outcome outcome = randomizerlogic::Outcome::NotListed;
    arenalogic::Vec3 at;  // the spawn point's position
};
void SetTestListener(void (*fn)(const Spawn&));
int Swaps();  // swaps since the game started
}  // namespace fixes::randomizer
