#pragma once
// Script special abilities carried over to a possessed weapon (Midas Touch, Execution, Fate, ...): runs the source
// weapon's script class for the possessed weapon while it is equipped. See sacrificescript.cpp.
#include <string>

namespace fixes::sacrificescript {
void Install();  // after fixes::sacrifice
bool Ready();

// ---- For the in-game check (sacrificetest.cpp). Game thread only. ----
// Runs `className`'s script for `possessed` as if it were equipped: a stand-in instance of that class attached to
// the possessed weapon's owner, then its onEquip. Returns the stand-in (owned by the caller of Disarm), or nullptr.
void* Arm(void* possessed, const char* className);
// onUnequip, detach and release of a stand-in from Arm.
bool Disarm(void* standIn);
void* Owner(void* object);           // the object's owner (getOwner), borrowed; nullptr if none
int Armed();                         // stand-ins the equip watcher keeps armed right now
std::string ClassFor(void* possessed, const std::string& abilityKey);  // "" = not a script ability
}  // namespace fixes::sacrificescript
