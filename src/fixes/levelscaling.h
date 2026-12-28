#pragma once
// Enemy level scaling (off by default, [LevelScaling] in DS2Fix.ini, General > Enemy level scaling in the menus):
// enemies below Death's level are raised to it (or to it minus N) when they spawn, so earlier areas stay a fight.
// The level is set where the game sets its own (right after its New Game Plus level scale, before the stats are
// computed), so health, damage, defense, resistance and the XP they give all come from the game's own per-level
// tables. Never lowers an enemy; bosses only with their own switch. The decision is in src/scalinglogic.h.

#include <string>

namespace fixes::levelscaling {
// Not tested in game yet: while false the fix is not installed, [LevelScaling] in DS2Fix.ini is ignored and the
// Mod Settings rows are greyed out. Set to true once it has been tested. The in-game check's flag file
// (DS2Fix_scalingtest) installs it anyway for that session, so it can be tested before (the ini is still ignored).
constexpr bool kAvailable = true;
inline bool Available() { return kAvailable; }

void Install(const std::wstring& gameDir);
void Reload();            // re-read settings (menu)
bool Enabled();           // [LevelScaling] Enabled (menu: the other rows are greyed out while off)

// One enemy to `level` (never lowered), its health and damage times these factors on top of what the level gives. Its health is full afterwards if it
// was, else it keeps its share. Whatever makes the game compute its attributes again undoes the factors. Game thread.
bool Toughen(void* enemy, int level, float health, float damage);
void SetHealth(void* enemy, float health);  // game thread

// In-game check (an in-game check, flag file DS2Fix_scalingtest). Not used otherwise. Game thread.
namespace test {
// Called around every level change DS2Fix makes: before = still at `from`, after = set to `to` (attributes
// invalidated). deferred = the enemy had spawned while there was no player level to scale to (loading) and is scaled
// now, alive and initialised.
struct Hooks {
    void (*before)(void* enemy, int from, int to, bool deferred) = nullptr;
    void (*after)(void* enemy, int from, int to, bool deferred) = nullptr;
    // registerBoss put an enemy DS2Fix had raised back to its own level (bosses not scaled): from = the raised level,
    // to = its own; attributes recomputed and health rescaled already.
    void (*reverted)(void* enemy, int from, int to) = nullptr;
};
// Scaling on regardless of the ini (mode and bosses from the ini). raise > 0: an enemy the rules leave alone because
// it is already at or above the target is raised by `raise` levels anyway, so the check has something to measure.
void Force(int raise, const Hooks& hooks);

// The stat table columns the check compares (the monster tables: Level, ExperienceGiven, Health, Damage, Defense,
// Resistance).
constexpr int kColumns = 4;
const char* ColumnName(int i);  // Health, Damage, Defense, Resistance
struct Table {                  // the enemy class's stat table at one level
    bool have[kColumns] = {};
    float value[kColumns] = {};
    int attr[kColumns] = {};     // attribute the column feeds (-1 = none)
    float scale[kColumns] = {};  // the class's multiplier for that attribute (1 if none)
    int xp = -1;                 // ExperienceGiven at that level (the game's own lookup)
};
bool ReadTable(void* enemy, int level, Table* out);
// Forces the game's attribute recompute (vtable 0x468) and reads the attributes of the table's columns.
bool Measure(void* enemy, const Table& t, int out[kColumns]);
int Level(void* enemy);       // -1 = unreadable
float Health(void* enemy);    // -1 = unreadable
int MaxHealth(void* enemy);   // the game's getMaxHealth (difficulty applied); 0 = unknown
bool EnemyName(void* enemy, char* buf, int size);
void AddRef(void* obj);
void Release(void* obj);
}  // namespace test
}  // namespace fixes::levelscaling
