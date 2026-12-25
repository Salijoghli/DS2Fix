#pragma once
#include <string>

// The Foundry (Z1_LD): Karn sometimes never picks up the second or third heartstone after Death pulls it down, and
// nothing in the game makes him try again (the quest can't be finished). Detects that state and asks him again through
// the game's own event, once per level load per stone. Always on. Also logs (only) when Karn stands still far from
// Death for two minutes (#37). See foundry.cpp.
namespace fixes::foundry {
void Install();
// A save flag of Death's world: "True", "False", "" = never set, "?" = not read. Game thread.
std::string SaveFlag(const char* level, const char* flag);

// ---- For the in-game check. Game thread.
// The wait before asking Karn again (seconds; -1 = the fix's own 30 s).
void SetTestGrace(double seconds);
void SetTestEnabled(bool on);  // dev sw=heartstone
// Finds a named object in Death's world and its position; false if it isn't loaded.
bool TestStone(const char* name, void** stone, float pos[3]);
// Moves an object with the game's setPosition (vtable +0x68).
bool TestMove(void* obj, const float pos[3]);
// Per stone (0 second, 1 third), this session: times Karn was asked again, picked it up after that, didn't.
void TestCounts(int stone, int* fires, int* pickups, int* misses);
}  // namespace fixes::foundry
