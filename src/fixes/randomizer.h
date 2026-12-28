#pragma once
// Enemy randomizer. Off by default ([Randomizer] Enemies). Swaps the type of regular enemies as their spawn points
// create them, for another regular type of the same size group that the loaded area already uses (with the same
// emerge state) and that the game's class registry already has loaded. Bosses, NPCs and enemies the level's scripts
// know by name are never touched. Every swap is logged ("Randomizer: ..."). See randomizer.cpp.
#include <cstdint>
#include <string>

#include "arenalogic.h"
#include "randomizerlogic.h"

namespace fixes::randomizer {
// While false the fix is not installed, [Randomizer] in DS2Fix.ini is ignored and the Mod
// Settings rows are greyed out. The test probe's flag file
// (DS2Fix_randomizertest) installs it anyway for that session, so it can be tested before (the ini is still ignored).
constexpr bool kAvailable = true;
inline bool Available() { return kAvailable; }

void Install(const std::wstring& gameDir);  // after fixes::arena (shares its encounter spawn step hook)
void Reload();   // settings changed
bool Enabled();  // [Randomizer] Enemies is not Off, as last read

// For the test probe. Called on the game thread right after a spawn point created an enemy
// of a listed type (and for every swap), with the enemy alive.
struct Spawn {
    void* spawnPoint = nullptr;
    void* module = nullptr;   // the encounter (SpawnMonsterEventModule) whose step spawned it, null for other spawns
    void* monster = nullptr;  // what the game created (null if nothing)
    std::string spawnPointName, from, to;  // to = from when kept
    randomizerlogic::Outcome outcome = randomizerlogic::Outcome::NotListed;
    arenalogic::Vec3 at;  // the spawn point's position
    int level = -1;       // the enemy's level as the spawn point left it (before the object's init; -1 = unreadable)
    double ms = 0;        // how long the game's spawn took (a type that had to be loaded first shows as a stall)
};
void SetTestListener(void (*fn)(const Spawn&));
// Every AI spawn, bosses included, right after it was made: its class and the object (nullptr if nothing was made). Game
// thread; one listener (fixes/rematch.cpp).
void AddSpawnWatch(void (*fn)(const char* cls, void* monster));
// The spawn point brings its own enemy now, whatever its level script waits for (a boss whose fight can't be started otherwise). Game thread.
bool SpawnNow(void* spawnPoint);
// The spawn point of the area nearest to `near3` makes one of the class `cls` (it needn't be a listed type); its own enemy stays its own. A
// reference comes with it; null: none. Needs KeepPoints(true) for a while before, or the randomizer on. Game thread.
void* SpawnAs(const char* cls, const float* near3);
void KeepPoints(bool on);
int Swaps();  // swaps since the game started
// Test only (dev rndwhole / rndforce / classload): draw from every listed type of the game (2: also for enemies with an
// NPCName; force: these types in turn, comma-separated), load one type as the spawn would and time it, and the list of types.
std::string SetTestWhole(int mode, const std::string& force);
std::string TestLoadClass(const std::string& cls);
std::string TestTypes();
}  // namespace fixes::randomizer
