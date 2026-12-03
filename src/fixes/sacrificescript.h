#pragma once
// Script special abilities carried over to a possessed weapon (Midas Touch, Execution, Fate, ...): runs the source
// weapon's script class for the possessed weapon while it is equipped. See sacrificescript.cpp.
#include <string>
#include <vector>

namespace fixes::sacrificescript {
void Install();  // after fixes::sacrifice
bool Ready();

// ---- For the in-game check (sacrificetest.cpp). Game thread only. ----
// Runs `className`'s script for `possessed` as if it were equipped: a stand-in instance of that class attached to
// the possessed weapon's owner, then its onEquip. Returns the stand-in (owned by the caller of Disarm), or nullptr
// (also while the game hasn't attached the weapon to a container yet).
void* Arm(void* possessed, const char* className);
// onUnequip, detach and release of a stand-in from Arm.
bool Disarm(void* standIn);
void* Owner(void* object);           // the object's owner (getOwner), borrowed; nullptr if none
int Armed();                         // stand-ins the equip watcher runs for the body in control right now
int Parked();                        // stand-ins left with a body not in control (Soul Splitter), not called into
std::string ClassFor(void* possessed, const std::string& abilityKey);  // "" = not a script ability

// ---- For sacrificefire (game thread) ----
// Every special ability on an equipped possessed weapon (all of them are copies: legendaries are never possessed), as
// the equip watcher saw them at its last check (4 times a second). Script abilities: the source class and, while it
// runs, its stand-in.
struct Carried {
    void* item;       // the possessed weapon (borrowed)
    std::string key;  // $Item.Attributes.Legendary.<Name>
    void* standIn;    // script ability running: its stand-in (borrowed), else nullptr
    std::string cls;  // script ability: source class, else ""
};
std::vector<Carried> CarriedEquipped();
void* Player();  // the player object the watcher last saw (borrowed; nullptr before gameplay)
// Items of this class in that player's inventory, every container (-1: unreadable). Fate's buff item, for its log.
int CountInInventory(const char* className);
}  // namespace fixes::sacrificescript
