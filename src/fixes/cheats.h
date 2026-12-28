#pragma once
#include <string>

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
// Menu status next to the Lost Relics / Stonebites buttons: what the quest says was found and turned in, and what the
// button would give ("" while cheats are off or nothing is known yet). Menu thread.
const char* LostRelicsStatus();
const char* StonebitesStatus();
// Lost Relics (false) / Stonebites (true) from their quest (works with cheats off): pieces the quest counted as found
// and how many of those were turned in to Ostegoth / Blackroot (found - held). False while the quest isn't started or
// can't be read. Game thread.
bool QuestTurnIn(bool stonebites, int& found, int& turnedIn, int& total);
// The game's player data object ([[game+0x1D0]+0x20]+0x10): gilt, skill points and the save values of the world
// objects (see collectibles.cpp). Null with no save loaded.
void* PlayerDataObject();

// Dev toolkit (src/fixes/devtools.cpp): game thread only, independent of the master switch. Results are logged by the
// caller.
void Untouchable(void* creature);  // blows do nothing to it (one at a time; null: none). Game thread.

namespace dev {
void* Player();                                   // the player character, null with no save loaded
int GiveItem(const char* classPath, int count);  // items given through Inventory::addItem (-1 = no player / not ready)
int Level();                                      // -1 = no player
int Holds(const char* classPath);                 // items of that class in the inventory (-1 = no player / unknown)
// Equips an item of that class (the item's equipExclusive, as a script's item.equipExclusive()), giving one first if
// none is held. 1 = equipped, 0 = not an item class / failed, -1 = no player / not ready.
int EquipItem(const char* classPath);
// Test only (dev skill=): learns a skill as the skill tree does (inventory addItem if not held) and puts it on ability
// hotkey 0-7 (HOTKEY_ABILITY1-8) with the Tab radial's setter, which also equips it. The result as a log text.
std::string LearnSkill(const char* classPath, int hotkey);
// Test only (dev skills): what ability hotkeys 0-7 hold (class, Level, equipped), whether classPath is held, wrath.
std::string SkillReport(const char* classPath);
bool PayGilt(int gilt);            // to the player, untouched by the gilt multiplier (false: no player / not ready)
bool Wrath(float& now, int& max);  // wrath now and its max (false = unreadable)
bool AddXp(int xp);                               // the game's addExperience (not scaled, never held for a scene)
int LevelUpTo(int level);                         // levels up (as Level up) until `level` or the cap; the level after
bool Heal();                                      // health (and wrath) to full
void SetGod(bool on);                             // god mode on regardless of [Cheats]
bool God();
// Quest objective status: 0 locked, 1 active, 2 completed through setStatus; 3 = complete as the quest scripts do
// (quantity to RequiredQuantity); -1 (read only) leaves it. Returns the status afterwards, -1 = quest not found /
// failed, -2 = objective not found.
int Objective(const char* questId, const char* objectiveId, int status);
int QuestStatus(const char* questId);             // quest vtable +0x78; -1 = not found
}  // namespace dev

// In-game test support (an in-game check, flag file DS2Fix_cheattest). Not used otherwise.
namespace test {
void ForceHorseStamina(bool on);  // unlimited horse stamina on regardless of the ini (off = back to the ini)
struct HorseDash {
    void* horse;     // the horse the last dash took a pip from (null = no dash seen yet)
    int pipsBefore;  // its pips when that dash started
    int taken;       // dashes seen (pips the game tried to take)
    int kept;        // of those, kept by the cheat
    bool installed;
};
HorseDash Horse();
int HorsePips(void* horse);  // Horse+0xE4C (Despair's dash pips), -1 if unreadable
void ForceUnlimitedAmmo(bool on);  // unlimited ammo / no overheat on regardless of the ini
struct GunShots {
    void* gun;        // the gun of the last shot (null = no shot seen yet)
    int ammoBefore;   // its ammo when that shot was taken
    int shots;        // shots seen that use ammo
    int kept;         // of those, kept full by the cheat
    int heatAdds;     // shots that added overheat
    int heatKept;     // of those, kept at no heat by the cheat
    bool installed;
};
GunShots Gun();
int GunAmmo(void* gun);  // RangedWeapon+0x3F0, -1 if unreadable
// What the Lost Relics (false) / Stonebites (true) button would do right now, without giving anything. Game thread.
struct TurnIn {
    const char* which;
    bool available;      // player and inventory found
    bool questReadable;  // the quest and its "find" objectives found (quest started)
    int lastStatus;      // the turn-in objective's status (0 locked, 1 active, 2 completed; -1 unknown)
    struct Part {
        int total, held, status, found, required, turnedIn, give;
    } parts[3];
    char text[160];      // the menu status
};
TurnIn ReadTurnIn(bool stonebites);
}  // namespace test
}  // namespace fixes::cheats
