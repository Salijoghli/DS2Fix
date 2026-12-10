#pragma once
// Probe for the enemy randomizer (src/fixes/randomizer.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_randomizertest is in the game folder at launch (it also installs the randomizer
// while kAvailable is false; the ini stays ignored): then it deletes the flag file,
// turns the randomizer on for this session (same swaps every time, seed 1 or the file's; DS2Fix.ini is not written)
// and logs "RandomizerTest:" lines:
//   1. every spawn of a listed regular enemy type, swapped or kept and why (the randomizer's own "Randomizer:" lines
//      show the swaps in detail), while it waits (up to `wait` seconds of play, default 600) for an encounter
//      (SpawnMonsterEventModule) spawn that gets swapped;
//   2. from then on it keeps (references) the enemies of that encounter's spawns, up to 16; 5 s later it checks each
//      one: a Monster, on the encounter's alive list (arena.cpp's TestInFight: what the gates wait for), alive, near its
//      spawn point;
//   3. then, for up to 120 s of play, it watches them die: each one killed must leave the alive list within 10 s (the
//      encounter's "All Dead" depends on it). Kill them (the cheats' one-hit kills make it quick) or let it time out.
//   Over every spawn seen: the level the spawn point gave a swapped enemy against the level a spawn of its original type
//   got in the same area (since the last loading screen; "RandomizerTest: level at ...: OK|LEVEL MISMATCH", more than 3
//   apart fails), and how long each spawn took (a swapped spawn over 250 ms fails: a type that had to be loaded).
//   "RandomizerTest: SHOT swapped_enemies" at the check (the session's screenshot: the new types are drawn).
//   "RandomizerTest: RESULT PASS|FAIL|SKIP ..." at the end. FAIL: a swapped enemy that is not a Monster or not on the
//   alive list, a dead one still on it after 10 s, a level mismatch or a stall. SKIP: no swapped encounter spawn in time, or a level load. The
//   result says how many deaths were seen; PASS without deaths only shows the encounter tracks them.
// Needs: a save next to an arena fight whose area uses two or more regular types of the same size (e.g. skeletons and
// skeleton soldiers in the Crucible or a Lost Temple, constructs in the Forge Lands); walk in so the fight starts.
// Flag file content "wait=<seconds>" (30-3600) and "seed=<n>" (0-9999). Zero cost without the flag file. The
// randomizer stays on until the game is restarted.
#include <string>

namespace randomizertest {
// After the randomizer. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace randomizertest
