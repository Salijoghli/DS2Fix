#pragma once
// Blackroot's stone trade (src/fixes/stonetable.cpp): what each three Stonebites give. Pure, unit tested.
//
// The game's data: base/merchant_blackroot (media/scripts.obsp) sorts the three stones and looks the reward up in its
// table of items/item_br_buff_<a>_<b>_<c>, so only the mix counts, not the order. Each reward is one ItemModifier (label
// key and value below); all ten were traded in the game and gave these values.

#include <algorithm>
#include <string_view>

namespace stonetable {

enum Stone { kPower, kMystic, kResistance, kStones };  // red, blue, yellow

struct Combo {
    int need[kStones];
    const char* label;  // the game's own text key
    const char* value;
};

inline constexpr int kCombos = 10;
inline constexpr int kSlots = 3;
inline constexpr Combo kTable[kCombos] = {
    {{3, 0, 0}, "$Item.Attributes.Strength", "+5"},
    {{0, 3, 0}, "$Item.Attributes.Arcane", "+5"},
    {{0, 0, 3}, "$Item.Attributes.Resistance", "+20"},
    {{2, 1, 0}, "$Item.Attributes.CriticalChance", "+2%"},
    {{2, 0, 1}, "$Item.Attributes.CriticalDamage", "+10%"},
    {{1, 2, 0}, "$Item.Attributes.ArcaneCriticalChance", "+2%"},
    {{0, 2, 1}, "$Item.Attributes.ArcaneCriticalDamage", "+10%"},
    {{1, 0, 2}, "$Item.Attributes.Defense", "+20"},
    {{0, 1, 2}, "$Item.Attributes.Wrath", "+20"},
    {{1, 1, 1}, "$Item.Attributes.Health", "+30"},
};

// The stone a slot shows, from its icon's name (ui_blackroot_icon_red / _blue / _yellow); -1 if none of them.
constexpr int StoneOf(std::string_view image) {
    if (image.find("blackroot_icon_red") != image.npos) return kPower;
    if (image.find("blackroot_icon_blue") != image.npos) return kMystic;
    if (image.find("blackroot_icon_yellow") != image.npos) return kResistance;
    return -1;
}

constexpr const char* IconOf(int stone) {
    return stone == kPower    ? "img://ui_icons_small/ui_blackroot_icon_red"
           : stone == kMystic ? "img://ui_icons_small/ui_blackroot_icon_blue"
                              : "img://ui_icons_small/ui_blackroot_icon_yellow";
}

// The stone's name (the game's pickup title), and a letter for it: the three have one shape and differ only in colour.
constexpr const char* NameOf(int stone) {
    return stone == kPower    ? "$Item.Quest.Z1_SQ11_Enchantment_Stone_Red.PickupTitle"
           : stone == kMystic ? "$Item.Quest.Z1_SQ11_Enchantment_Stone_Blue.PickupTitle"
                              : "$Item.Quest.Z1_SQ11_Enchantment_Stone_Gold.PickupTitle";
}
constexpr const char* LetterOf(int stone) { return stone == kPower ? "P" : stone == kMystic ? "M" : stone == kResistance ? "R" : ""; }

// The list at [MenuText] Size (1..1.5): grown as a whole from its top left corner, moved up so that it stays between the
// window's name bar and its prompts.
struct ListPlace {
    double x, y, scale;
};
constexpr ListPlace PlaceList(double x, double y, double h, double textScale) {
    constexpr double kTop = 108, kBottom = 612;
    const double k = std::clamp(textScale, 1.0, (kBottom - kTop) / h);
    return {x, std::max(kTop, std::min(y, kBottom - h * k)), k};
}

struct Placed {
    int count[kStones] = {};
    int total() const { return count[kPower] + count[kMystic] + count[kResistance]; }
    bool operator==(const Placed&) const = default;
};

// The combination can still be made by adding stones to the placed ones (or is what they are).
constexpr bool Reachable(const Combo& c, const Placed& p) {
    for (int s = 0; s < kStones; ++s)
        if (p.count[s] > c.need[s]) return false;
    return true;
}

// Index of the combination the three placed stones make, -1 with fewer than three.
constexpr int Result(const Placed& p) {
    for (int i = 0; i < kCombos; ++i) {
        const int* n = kTable[i].need;
        if (p.count[kPower] == n[kPower] && p.count[kMystic] == n[kMystic] && p.count[kResistance] == n[kResistance])
            return i;
    }
    return -1;
}

// The n-th stone (0..2) drawn for a combination: the stone there is most of first, a single one last.
constexpr int StoneAt(const Combo& c, int n) {
    int order[kStones] = {kPower, kMystic, kResistance};
    for (int i = 0; i < kStones; ++i)
        for (int j = i + 1; j < kStones; ++j)
            if (c.need[order[j]] > c.need[order[i]]) {
                int t = order[i];
                order[i] = order[j];
                order[j] = t;
            }
    for (int s : order) {
        if (n < c.need[s]) return s;
        n -= c.need[s];
    }
    return -1;
}

// What to do with the window's own request for its fourth prompt (context2), which it always leaves empty: `accept` is
// the label it last asked for the Accept prompt. "Combinations" goes there except while the reward is shown.
constexpr bool WantsPrompt(std::string_view accept) {
    return accept == "$UI.Blackroot.Nav.TradeStones" || accept == "$UI.Blackroot.Nav.AddStone";
}

}  // namespace stonetable
