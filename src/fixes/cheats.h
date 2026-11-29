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

// In-game test support (src/cheattest.cpp, flag file DS2Fix_cheattest). Not used otherwise.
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
}  // namespace test
}  // namespace fixes::cheats
