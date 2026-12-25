#pragma once
// Enemy randomizer (src/fixes/randomizer.cpp): which enemy types may stand in for which, and the pick. Pure, unit
// tested (tests/test_randomizer.cpp) without a game.
//
// A spawn point's ClassToSpawn is "package/class" (worlds.bin, e.g. 'skeleton/skeleton', also 'Skeleton/Skeleton':
// case doesn't matter to the game's class registry). Only the types in kClasses are ever touched, as the original or
// as the replacement: regular enemies, sorted by size and how they move. Anything else (bosses, NPCs, quest and
// cinematic variants, spawners like hives and mounds, stationary or no-XP variants, ambient creatures) isn't listed and
// is never swapped.

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace randomizerlogic {

// A type is only swapped for one of the same group.
enum class Group {
    None,      // not listed: never touched
    Small,     // beasts below human size: scarabs, prowlers
    Humanoid,  // human-sized foot soldiers: skeletons, mummies, constructs, legion soldiers, stalkers
    Elite,     // bigger fighters: generals, champions
    Large,     // big creatures: hulks, abominations
    Flying,    // fly: stingers, vengeful spirits
};

inline const char* GroupName(Group g) {
    switch (g) {
        case Group::Small: return "small";
        case Group::Humanoid: return "humanoid";
        case Group::Elite: return "elite";
        case Group::Large: return "large";
        case Group::Flying: return "flying";
        default: return "not listed";
    }
}

// The game gives the "hard" variants their own, much higher level in its region table (base/enemy_levels_by_region,
// one column per enemy class: e.g. Forge Lands Z1_OS_03 has constructs, stalkers and prowlers at 2-4 but
// construct_hard 17, stalker_hard 18, prowler_hard 17; Kingdom of the Dead Z2_OS_RN03b skeletons 13, skeleton_hard /
// _soldier_hard / _general_hard 17; the crypts Z2_Crypt_* skeletons 13, ice_skeleton 16). The spawn point looks the
// level up for the class it created, so a swap across tiers would put a level 17 enemy into a level 2 area (or the
// other way round). A type is only swapped for one of the same tier.
enum class Tier { Normal, Hard };

struct ClassEntry {
    const char* cls;  // ClassToSpawn, lower case
    Group group;
    Tier tier = Tier::Normal;
};

// From the ClassToSpawn values of the spawn points in worlds.bin (3901 spawn points), each one a class package in
// scripts.obsp. Left out on purpose: types whose scripts call registerBoss (jailer, bone_giant, mud_golem and the
// boss classes), the two ClassToSpawn values with no class behind them, and every "_quest", "_boss", "_npc",
// "cinematic", "_stationary", "_noxp", "_ambient", hive and mound variant.
inline constexpr ClassEntry kClasses[] = {
    // small
    {"scarab/scarab", Group::Small},
    {"scarab_undead/scarab_undead", Group::Small},
    {"prowler/prowler", Group::Small},
    {"prowler_med/prowler_med", Group::Small},
    {"prowler_hard/prowler_hard", Group::Small, Tier::Hard},
    {"prowler_hard/prowler_ice", Group::Small, Tier::Hard},
    {"prowler_undead/prowler_undead", Group::Small},
    {"prowler_common/prowler_common", Group::Small},
    // humanoid
    {"skeleton/skeleton", Group::Humanoid},
    {"skeleton/skeleton_hard", Group::Humanoid, Tier::Hard},
    {"skeleton_soldier/skeleton_soldier", Group::Humanoid},
    {"skeleton_soldier/skeleton_soldier_hard", Group::Humanoid, Tier::Hard},
    {"skeleton_ranged/skeleton_ranged", Group::Humanoid},
    {"skeleton_ghost/skeleton_ghost", Group::Humanoid},
    {"skeleton_ghost/wh_skeleton", Group::Humanoid},
    {"iceskeleton_dlc/iceskeleton_dlc", Group::Humanoid},
    {"iceskeleton_dlc/iceskeleton_soldier_dlc", Group::Humanoid},
    {"ice_skeleton/ice_skeleton", Group::Humanoid, Tier::Hard},
    {"mummy/mummy", Group::Humanoid},
    {"legion/legion_soldier", Group::Humanoid},
    {"legionsoldier_dlc90/legionsoldier_dlc90", Group::Humanoid},
    {"legionsoldier_dlc90/legionsoldier_hard_dlc90", Group::Humanoid, Tier::Hard},
    {"legionranged_dlc90/legion_ranged", Group::Humanoid},
    {"legionranged_dlc90/legion_ranged_hard", Group::Humanoid, Tier::Hard},
    {"construct_guardian_melee/construct_melee", Group::Humanoid},
    {"construct_guardian_melee_med/construct_melee_medium", Group::Humanoid},
    {"construct_guardian_melee_hard/construct_melee_hard", Group::Humanoid, Tier::Hard},
    {"construct_guardian_range/construct_range", Group::Humanoid},
    {"construct_guardian_range_med/construct_range_medium", Group::Humanoid},
    {"construct_guardian_range_hard/construct_range_hard", Group::Humanoid, Tier::Hard},
    {"construct_guardian_common/construct_guardian_common", Group::Humanoid},
    {"constructsoldier_dlc60/construct_soldier", Group::Humanoid},
    {"constructsoldier_dlc60/construct_soldier_hard", Group::Humanoid, Tier::Hard},
    {"constructrange_dlc60/construct_range_dlc60", Group::Humanoid},
    {"constructrange_dlc60/construct_range_hard_dlc60", Group::Humanoid, Tier::Hard},
    {"stalker/stalker", Group::Humanoid},
    {"stalker_med/stalker_med", Group::Humanoid},
    {"stalker_hard/stalker_hard", Group::Humanoid, Tier::Hard},
    {"stalker_hard/stalker_ice", Group::Humanoid, Tier::Hard},
    {"stalker_undead/stalker_undead", Group::Humanoid},
    {"stalker_common/stalker_common", Group::Humanoid},
    // elite
    {"skeleton_general/skeleton_general", Group::Elite},
    {"skeleton_general/skeleton_general_hard", Group::Elite, Tier::Hard},
    {"undead_general/undead_general", Group::Elite},
    {"construct_guardian_champion/construct_champion", Group::Elite},
    {"construct_guardian_champion_med/construct_champion_medium", Group::Elite},
    {"construct_guardian_champion_hard/construct_champion_hard", Group::Elite, Tier::Hard},
    {"legion_champion/legion_champion", Group::Elite},
    {"legionguard_dlc90/legion_guard", Group::Elite},
    {"legionguard_dlc90/legion_guard_hard", Group::Elite, Tier::Hard},
    {"iceskeleton_dlc/iceskeleton_champion_dlc", Group::Elite},
    // large
    {"scarab_hulk/scarab_hulk", Group::Large},
    {"scarab_hulk_undead/scarab_hulk_undead", Group::Large},
    {"undead_abomination/undead_abomination", Group::Large},
    // flying
    {"stinger/stinger", Group::Flying},
    {"stinger_hard/stinger_hard", Group::Flying, Tier::Hard},
    {"stinger_dlc60/stinger_dlc60", Group::Flying},
    {"vengeful_spirit/vengeful_spirit", Group::Flying},
};

inline char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

inline std::string Lower(std::string_view s) {
    std::string r(s);
    for (char& c : r) c = Lower(c);
    return r;
}

inline bool SameText(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (Lower(a[i]) != Lower(b[i])) return false;
    return true;
}

// Bosses that may stand in for a regular enemy: each one seen in a meadow of the Forge Lands to turn up, chase Death, hurt him and
// die, without its own arena and level script. Left out: moss_noss, dead_lord_champion/spiderlord, scribe, wicked_k, madsmith (stand
// there), undead_guardian_v2, belial, archon, legion_captain, frostjuggernaught (not killed in the test), noss (rooted to its spot),
// and those that need their arena (guardian, samael, the wailing host, bheithir, frostbane).
inline constexpr const char* kBosses[] = {
    "mud_golem/mud_golem",
    "bone_giant/bone_giant",
    "bone_giant_ice/bone_giant_ice_crucible",
    "construct_champion_ghorn/construct_ghorn",
    "construct_guardian_champion/construct_champion_boss",
    "jailer/jailer",
    "absolom/absolom_crucible",
    "constructchampion_dlc60/construct_champion_dlc60",
    "dead_lord/dead_lord_pharisee",
    "dead_lord_arbiter/dead_lord_arbiter",
    "suffering/suffering",
    "construct_hulk/construct_hulk",
    "wicked_fat/wicked_fat",
};
inline constexpr int kBossCount = static_cast<int>(sizeof(kBosses) / sizeof(kBosses[0]));

inline const char* FindBoss(std::string_view cls) {
    for (const char* b : kBosses)
        if (SameText(cls, b)) return b;
    return nullptr;
}

inline const ClassEntry* Find(std::string_view cls) {
    for (const ClassEntry& e : kClasses)
        if (SameText(cls, e.cls)) return &e;
    return nullptr;
}

inline Group GroupOf(std::string_view cls) {
    const ClassEntry* e = Find(cls);
    return e ? e->group : Group::None;
}

// Templates other types are built from: a spawn point or two of the game name them, but on their own they are unfinished
// (level 1 whatever the area). Never drawn for another area.
inline bool IsTemplate(std::string_view cls) {
    return cls.size() > 7 && SameText(cls.substr(cls.size() - 7), "_common");
}

inline Tier TierOf(std::string_view cls) {
    const ClassEntry* e = Find(cls);
    return e ? e->tier : Tier::Normal;
}

// More enemies ([Randomizer] Amount): how many a spawn point brings on top of its own one. A half (1.5x) is drawn from the
// spawn point's key, so the same spots have one more every time. Never more than one more of the big ones.
inline double AmountOf(std::string_view text) {
    if (text == "1.5x") return 1.5;
    if (text == "2x") return 2;
    if (text == "3x") return 3;
    return 1;
}
constexpr float kExtraXp = 0.5f;  // of what the enemy gives else
inline int Extras(double amount, Group group, uint64_t key) {
    if (group == Group::None || !(amount > 1)) return 0;
    int whole = static_cast<int>(amount);
    int n = whole - 1 + (amount - whole > 0 && (key >> 7) % 100 < static_cast<uint64_t>((amount - whole) * 100 + 0.5) ? 1 : 0);
    return group == Group::Elite || group == Group::Large ? std::min(n, 1) : n;
}

// Two listed types that may stand in for each other: same size group and same tier.
inline bool Compatible(std::string_view a, std::string_view b) {
    const ClassEntry* x = Find(a);
    const ClassEntry* y = Find(b);
    return x && y && x->group == y->group && x->tier == y->tier;
}

// FNV-1a over the lower-case text, then a final mix. Stable across runs and builds (the "same swaps" option).
inline uint64_t Mix(uint64_t x) {
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ull;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBull;
    x ^= x >> 31;
    return x;
}

inline uint64_t Hash(std::string_view s, uint64_t h = 0xCBF29CE484222325ull) {
    for (char c : s) {
        h ^= static_cast<uint8_t>(Lower(c));
        h *= 0x100000001B3ull;
    }
    return Mix(h);
}

// The key a spawn's pick is drawn from. Stable: the seed and the spawn point's name (unique in a level and the same
// on every load), so a spawn point always gets the same type while the same types are around. Otherwise a fresh draw
// per spawn (session nonce + spawn counter).
inline uint64_t StableKey(uint32_t seed, std::string_view spawnPoint) { return Hash(spawnPoint, Mix(seed + 1ull)); }
inline uint64_t RandomKey(uint64_t nonce, uint64_t counter) { return Mix(nonce ^ Mix(counter + 0x9E3779B97F4A7C15ull)); }

// A type that may stand in: a ClassToSpawn of a spawn point that is loaded right now (or of the same encounter),
// with the emerge state that spawn point uses, and whether the game's class registry has it loaded.
struct Candidate {
    std::string cls;
    std::string emerge;     // SpawnEmergeState of the spawn point it was seen on ("" = the class's own default)
    bool resident = false;  // in the class registry without loading anything
    // A ClassToSpawn of the encounter that is spawning now: the game creates (and loads) it in this step anyway, so it
    // counts as available whatever order the step spawns in (the same swaps on every load).
    bool encounter = false;
};

struct Request {
    std::string cls;      // the spawn point's ClassToSpawn
    std::string emerge;   // its SpawnEmergeState
    bool named = false;   // it has an NPCName: the level's scripts know the spawned enemy by that name
    uint64_t key = 0;     // StableKey / RandomKey
};

enum class Outcome {
    Swap,           // index = the replacement
    Kept,           // the draw picked the original type (index = its candidate, or -1)
    Named,          // scripted enemy (NPCName): never touched
    NotListed,      // not a regular enemy type in kClasses (bosses, NPCs, ...)
    NoAlternative,  // no other loaded type of the same group and tier with the same emerge state
};

inline const char* OutcomeText(Outcome o) {
    switch (o) {
        case Outcome::Swap: return "swapped";
        case Outcome::Kept: return "kept (drawn)";
        case Outcome::Named: return "kept (named by the level's scripts)";
        case Outcome::NotListed: return "kept (not a listed regular enemy)";
        case Outcome::NoAlternative: return "kept (no other loaded type of its size, tier and emerge state)";
    }
    return "?";
}

struct Decision {
    Outcome outcome = Outcome::NotListed;
    int index = -1;    // into the candidates
    int eligible = 0;  // distinct types it was drawn from (the original included)
};

// A candidate qualifies when it is listed in the same group and tier (Compatible), uses the same emerge state (a spawn
// that rises out of the ground or drops from the air plays that state on the new type, so the new type must be one the
// level uses it with), and is resident or used by the encounter spawning now. Duplicates (same type) count once. The
// original type takes part in the draw, so some spawns keep it. Rendezvous hashing: each type scores
// Mix(key ^ Hash(type)) and the highest wins, so a type coming or going only changes the spawns it wins.
inline Decision Pick(const Request& r, const std::vector<Candidate>& cands) {
    Decision d;
    if (r.named) {
        d.outcome = Outcome::Named;
        return d;
    }
    Group g = GroupOf(r.cls);
    if (g == Group::None) {
        d.outcome = Outcome::NotListed;
        return d;
    }
    std::vector<int> picked;  // first index of each distinct qualifying type
    bool originalIn = false;
    for (int i = 0; i < static_cast<int>(cands.size()); ++i) {
        const Candidate& c = cands[i];
        if (!(c.resident || c.encounter) || !Compatible(c.cls, r.cls) || !SameText(c.emerge, r.emerge)) continue;
        bool dup = false;
        for (int k : picked) dup |= SameText(cands[k].cls, c.cls);
        if (dup) continue;
        picked.push_back(i);
        originalIn |= SameText(c.cls, r.cls);
    }
    int others = static_cast<int>(picked.size()) - (originalIn ? 1 : 0);
    d.eligible = others + 1;
    if (others <= 0) {
        d.outcome = Outcome::NoAlternative;
        d.index = originalIn ? picked[0] : -1;
        return d;
    }
    // The original always takes part, also when it wasn't among the candidates.
    uint64_t best = Mix(r.key ^ Hash(r.cls));
    int bestIdx = -1, originalIdx = -1;
    for (int i : picked) {
        if (SameText(cands[i].cls, r.cls)) {
            originalIdx = i;
            continue;
        }
        uint64_t s = Mix(r.key ^ Hash(cands[i].cls));
        if (s > best) best = s, bestIdx = i;
    }
    d.outcome = bestIdx >= 0 ? Outcome::Swap : Outcome::Kept;
    d.index = bestIdx >= 0 ? bestIdx : originalIdx;
    return d;
}

// [Randomizer] Enemies = + Bosses: which boss comes instead of the enemy of this spawn point, nullptr for none (nearly always).
// Outdoors ("..._OS_..." regions) any walking enemy can be one, 1 in 40; elsewhere only a big one, whose place has the room, 1 in 8
// (outdoors too). Never for one of the extra enemies.
inline constexpr int kBossOneIn = 40, kBossOneInBig = 8;
inline bool Outdoors(std::string_view point) {
    return Lower(point).find("_os_") != std::string::npos;
}
inline const char* PickBoss(Group group, std::string_view point, int extra, uint64_t key) {
    const bool big = group == Group::Elite || group == Group::Large;
    if (extra || group == Group::None || group == Group::Flying || (!big && !Outdoors(point))) return nullptr;
    const uint64_t roll = Mix(key ^ Hash("boss"));
    if (roll % static_cast<uint64_t>(big ? kBossOneInBig : kBossOneIn)) return nullptr;
    return kBosses[(roll >> 20) % kBossCount];
}
}  // namespace randomizerlogic
