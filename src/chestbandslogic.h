#pragma once
// Chest loot bands (src/fixes/chestbands.cpp): which level bands of a chest loot table to change, and how.
//
// Loot_ChestSmall / Medium / Large (media/scripts.obsp) hold one nested ItemGeneratorTable per level band: 1-9,
// 10-16, 17-20, 21-25, 26-28, 29-30. The last three are copies of the first three, so from level 21 chests roll
// early-game rarity odds again (docs/development.md, "How the game rolls loot"). A band's level range lives on the
// nested table (Small) or on each of its entries (Medium, Large); an entry counts at a level when the level is inside
// its Min/MaxLevel (0x140599514).
// The fix (data-driven, no odds in the code): the band that ends at level 20 is stretched to the top of the copied
// bands (its Max 20 -> 30, wherever that bound is), and the copied bands are switched off (the nested table's
// MaxLevel set below its MinLevel, so it never counts). From 21 on a chest rolls exactly the 17-20 band.
// Only int fields of the loaded objects change; nothing is allocated or freed, and the old values go back when the
// switch is turned off.
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace chestbandslogic {
constexpr int kLastKept = 20;    // the last level whose band keeps its own odds
constexpr int kFirstCopied = 21; // the first level of the copied bands

struct Range {
    int min = 0, max = 100;  // the game's defaults
    bool Contains(int level) const { return level >= min && level <= max; }
    bool Empty() const { return max < min; }
};

// One entry of a band (an ItemGeneratorLink to Gear, usually).
struct Child {
    Range level;
    int rarity = -1;   // +0x28 (-1 = passed down)
    int chance = 100;  // +0x50
    uint64_t what = 0; // identity for comparisons (the link's generator name)
};

// One entry of the chest table. Bands are nested tables; other entries (Currency, Consumables links) are not.
struct Band {
    bool table = false;
    Range level;
    int chance = 100;
    std::vector<Child> children;
};

// The levels a band rolls at: its own range, narrowed to its children's (Medium / Large keep the range on them).
inline Range Effective(const Band& b) {
    if (b.level.Empty() || b.children.empty()) return b.level;
    int lo = b.children[0].level.min, hi = b.children[0].level.max;
    for (const Child& c : b.children) {
        lo = std::min(lo, c.level.min);
        hi = std::max(hi, c.level.max);
    }
    return {std::max(b.level.min, lo), std::min(b.level.max, hi)};
}

struct Plan {
    int source = -1;           // the band ending at kLastKept
    std::vector<int> targets;  // the bands from kFirstCopied on, in level order
    int top = 0;               // the highest level the targets cover
    std::string error;         // why the table is left alone
    bool Ok() const { return error.empty(); }
};

inline Plan MakePlan(const std::vector<Band>& bands) {
    Plan p;
    for (int i = 0; i < static_cast<int>(bands.size()); ++i) {
        if (!bands[i].table) continue;
        Range r = Effective(bands[i]);
        if (r.Empty()) continue;
        if (r.max == kLastKept && r.Contains(kLastKept)) {
            if (p.source >= 0) {
                p.error = "two bands end at level 20";
                return p;
            }
            p.source = i;
        } else if (r.min >= kFirstCopied) {
            p.targets.push_back(i);
        } else if (r.Contains(kLastKept) || r.Contains(kFirstCopied)) {
            p.error = "a band spans levels 20-21";
            return p;
        }
    }
    if (p.source < 0) {
        p.error = "no band ends at level 20";
        return p;
    }
    if (p.targets.empty()) {
        p.error = "no band from level 21 on";
        return p;
    }
    std::sort(p.targets.begin(), p.targets.end(),
              [&](int a, int b) { return Effective(bands[a]).min < Effective(bands[b]).min; });
    int next = kFirstCopied;
    for (int t : p.targets) {
        Range r = Effective(bands[t]);
        if (r.min != next) {
            p.error = r.min < next ? "the bands from level 21 on overlap" : "the bands from level 21 on have a gap";
            return p;
        }
        next = r.max + 1;
    }
    p.top = next - 1;
    return p;
}

// One int to write: band `band`'s own range (child -1) or its child's; `max` = the MaxLevel field (else MinLevel).
struct Write {
    int band = -1, child = -1;
    bool max = true;
    int value = 0;
};

inline std::vector<Write> Writes(const std::vector<Band>& bands, const Plan& p) {
    std::vector<Write> w;
    if (!p.Ok()) return w;
    const Band& s = bands[p.source];
    if (s.level.max == kLastKept) w.push_back({p.source, -1, true, p.top});
    for (int c = 0; c < static_cast<int>(s.children.size()); ++c)
        if (s.children[c].level.max == kLastKept) w.push_back({p.source, c, true, p.top});
    for (int t : p.targets) w.push_back({t, -1, true, bands[t].level.min - 1});  // never counts
    return w;
}

inline void Apply(std::vector<Band>& bands, const std::vector<Write>& writes) {
    for (const Write& x : writes) {
        Range& r = x.child < 0 ? bands[x.band].level : bands[x.band].children[x.child].level;
        (x.max ? r.max : r.min) = x.value;
    }
}

inline const char* RarityName(int r) {
    switch (r) {
        case -1: return "any";
        case 0: return "Common";
        case 1: return "Enchanted";
        case 2: return "Rare";
        case 3: return "Elite";
        case 4: return "Legendary";
        case 5: return "Possessed";
        default: return "?";
    }
}

// What the table's bands roll at `level`: "[<band chance> | <rarity> <weight>, ...]" per band that counts there, in
// table order ("-" = no band). Two levels with the same text roll the same rarity odds. `ids` adds the children's
// identities (for comparisons, not for the log).
inline std::string Describe(const std::vector<Band>& bands, int level, bool ids = false) {
    std::string s;
    for (const Band& b : bands) {
        if (!b.table || !b.level.Contains(level)) continue;
        std::string inner;
        for (const Child& c : b.children) {
            if (!c.level.Contains(level)) continue;
            if (!inner.empty()) inner += ", ";
            inner += std::string(RarityName(c.rarity)) + " " + std::to_string(c.chance);
            if (ids) inner += "#" + std::to_string(c.what);
        }
        if (inner.empty()) continue;
        if (!s.empty()) s += " ";
        s += "[" + std::to_string(b.chance) + " | " + inner + "]";
    }
    return s.empty() ? "-" : s;
}
}  // namespace chestbandslogic
