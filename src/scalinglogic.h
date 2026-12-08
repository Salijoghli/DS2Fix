#pragma once
// Enemy level scaling: the decision (which level an enemy gets), free of game access so it can be unit tested
// (tests/test_scaling.cpp). The hook and the game calls are in src/fixes/levelscaling.cpp.
//
// Rules:
//   - off: nothing changes;
//   - target = the player's level (Match) or the player's level minus N (Below), at least 1, at most kMaxLevel;
//   - an enemy is only ever raised, never lowered: enemies already at or above the target keep their level;
//   - bosses (the game's registerBoss) only with the boss switch;
//   - only enemies hostile to the player (their faction differs from Death's; faction "none" is left alone);
//   - unknown levels (not 1..kMaxLevel) are left alone.
#include <cmath>
#include <cstdint>
#include <unordered_map>

namespace scalinglogic {

constexpr int kMaxLevel = 100;     // sanity bound; the game's own cap (MaxNGPPlayerLevel) is far below this
constexpr int kMaxBelow = 10;      // LevelsBelow range 1..kMaxBelow
constexpr int kDefaultBelow = 2;

enum class Mode { Match, Below };

struct Config {
    bool enabled = false;
    Mode mode = Mode::Match;
    int below = kDefaultBelow;  // Mode::Below: target = player level - below
    bool bosses = false;        // scale the game's registered bosses too
};

// Faction ids as the game's getFactionID returns them (0x14052043C): -1 = none (not an enemy of anyone), -2 = enemy
// of everyone, otherwise two characters are enemies when their ids differ (the game's isEnemy, 0x1407199DC).
constexpr int kFactionNone = -1, kFactionAll = -2;
inline bool Hostile(int enemyFaction, int playerFaction) {
    if (enemyFaction == kFactionNone || playerFaction == kFactionNone) return false;
    if (enemyFaction == kFactionAll || playerFaction == kFactionAll) return true;
    return enemyFaction != playerFaction;
}

struct Input {
    int level = 0;        // the enemy's level as the game set it (template, spawner, region table, NG+)
    int playerLevel = 0;  // 0 = unknown
    bool boss = false;
    bool hostile = true;
};

enum class Reason { Scaled, Off, UnknownLevel, NoPlayer, Boss, Friendly, AtOrAbove };

struct Decision {
    int level = 0;  // the level the enemy should have (== Input::level unless Scaled)
    Reason reason = Reason::Off;
    bool Changed() const { return reason == Reason::Scaled; }
};

inline int Clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// The level enemies are raised to for this player level.
inline int Target(const Config& c, int playerLevel) {
    int t = c.mode == Mode::Below ? playerLevel - Clamp(c.below, 1, kMaxBelow) : playerLevel;
    return Clamp(t, 1, kMaxLevel);
}

inline Decision Decide(const Config& c, const Input& in) {
    Decision d{in.level, Reason::Off};
    if (!c.enabled) return d;
    if (in.level < 1 || in.level > kMaxLevel) return d.reason = Reason::UnknownLevel, d;
    if (in.playerLevel < 1 || in.playerLevel > kMaxLevel) return d.reason = Reason::NoPlayer, d;
    if (in.boss && !c.bosses) return d.reason = Reason::Boss, d;
    if (!in.hostile) return d.reason = Reason::Friendly, d;
    int t = Target(c, in.playerLevel);
    if (t <= in.level) return d.reason = Reason::AtOrAbove, d;  // never lower
    d.level = t;
    d.reason = Reason::Scaled;
    return d;
}

// An enemy scaled at spawn that the game registers as a boss later (registerBoss runs from the boss's script, after
// it spawned): put it back to its own level when bosses aren't scaled. `current` is its level now; when it differs
// from the level DS2Fix gave it, something else changed it since, and it is left alone.
inline bool RevertOnBoss(const Config& c, int scaledTo, int current) { return !c.bosses && current == scaledTo; }

// The enemies DS2Fix raised, by object address, for the registerBoss revert. The game reuses the memory of a dead
// enemy for a new one, so every enemy that goes through the init hook forgets whatever was recorded for its address
// first (Spawned): otherwise a boss created where a scaled enemy used to be, and already at that enemy's new level,
// would be "put back" to the old enemy's level, i.e. lowered.
template <class Key>
struct ScaledTracker {
    struct Entry {
        int from = 0, to = 0;
    };
    std::unordered_map<Key, Entry> entries;
    size_t cap = 4096;  // a safety bound; the hook clears it at every loading screen anyway

    void Spawned(Key k) { entries.erase(k); }
    void Record(Key k, int from, int to) {
        if (entries.size() >= cap) entries.clear();
        entries[k] = {from, to};
    }
    // registerBoss: the level to put the enemy back to, or 0 to leave it. The entry is used up either way.
    int TakeForBoss(Key k, const Config& c, int current) {
        auto it = entries.find(k);
        if (it == entries.end()) return 0;
        Entry e = it->second;
        entries.erase(it);
        return RevertOnBoss(c, e.to, current) ? e.from : 0;
    }
    bool Has(Key k) const { return entries.count(k) != 0; }
    void Clear() { entries.clear(); }
};

// Current health after a level change of a live enemy (one that was already initialised): a full enemy stays full,
// a damaged one keeps its share of health.
inline float RescaleHealth(float health, float oldMax, float newMax) {
    if (health <= 0.f || oldMax <= 0.f || newMax <= 0.f) return health;
    if (health >= oldMax - 0.5f) return newMax;
    float h = health * newMax / oldMax;
    return h < 1.f ? 1.f : h;
}

inline const char* Text(Reason r) {
    switch (r) {
        case Reason::Scaled: return "scaled";
        case Reason::Off: return "off";
        case Reason::UnknownLevel: return "unknown level";
        case Reason::NoPlayer: return "no player level";
        case Reason::Boss: return "boss (not scaled)";
        case Reason::Friendly: return "not hostile";
        case Reason::AtOrAbove: return "already at or above the target";
    }
    return "?";
}

// ---- how the game turns a level into stats (Character attribute recompute, 0x14053D5E0), for the in-game check
// Each column of the character's stat table (Level, ExperienceGiven, Health, Damage, Defense, Resistance) adds the
// table's value at the character's level, rounded half away from zero, to one attribute; afterwards a few attributes
// are multiplied by the class's scale (MaxHealth by +0x4C, ...) and truncated.
inline int RoundHalfAway(float v) { return static_cast<int>(v < 0.f ? std::ceil(v - 0.5f) : std::floor(v + 0.5f)); }
inline int ExpectedAttr(float tableValue, int added, float scale) {
    return static_cast<int>(static_cast<float>(RoundHalfAway(tableValue) + added) * scale);
}
// The attribute the game computed at both levels agrees with the table: exactly (within 1, float rounding) when the
// class adds nothing else to it, otherwise the change between the two levels matches the table's change (within 2:
// both values are truncated).
struct AttrCheck {
    bool exact = false;  // attr(L) == expected(L) at both levels
    bool delta = false;  // attr(L1) - attr(L0) == expected(L1) - expected(L0)
    bool Pass() const { return exact || delta; }
};
inline AttrCheck CheckAttr(int attr0, int attr1, float table0, float table1, float scale) {
    auto within = [](int a, int b, int tol) { return a - b <= tol && b - a <= tol; };
    int e0 = ExpectedAttr(table0, 0, scale), e1 = ExpectedAttr(table1, 0, scale);
    AttrCheck r;
    r.exact = within(attr0, e0, 1) && within(attr1, e1, 1);
    r.delta = within(attr1 - attr0, e1 - e0, 2);  // two truncations
    return r;
}
}  // namespace scalinglogic
