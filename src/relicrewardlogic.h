#pragma once
// Ostegoth's Lost Relics (src/fixes/itemhelp.cpp): what each one gives when it is sold to him. Pure, unit tested.
//
// The game's data: base/merchant_ostegoth onItemSold (media/scripts.obsp; the same in its two copies for the later
// zones), n = relics sold; he always buys the whole stack:
//   scarce          gilt 3000 * n, + 20000 with the last of all 15 (MainPlayer.addCurrency)
//   rare            k = n, + 2 with the last of all 10: k times enhancement_bonus_health_increase and
//                   ..._wrath_increase; the reward popup names 35 * k health and 10 * k wrath
//   extremely rare  n skill points, + 1 with the last of all 5 (addBonusSkillPoints)
// Sold in the game: 5 scarce 15000 gilt, 5 rare 175 / 50, 2 extremely rare 2 skill points. The game names a reward only in
// the popup after the sale; DS2Fix shows it as value rows in the relic's panel.

#include <cstring>
#include <string>
#include <vector>

namespace relicreward {

struct Gain {
    const char* label;  // the game's own text key
    const char* word;   // in DS2Fix's sentence
    int each;
};
struct Relic {
    const char* cls;
    int total;
    Gain gains[2];     // the second empty (label nullptr) if there is one
    const char* last;  // what the last of its kind gives on top
};

inline constexpr Relic kRelics[] = {
    {"items/item_z2_sq3_ostegoth_relic_scarce", 15, {{"$Merchant.Ostegoth.GiltReward", "gilt", 3000}, {}}, "20000 gilt"},
    {"items/item_z2_sq3_ostegoth_relic_rare",
     10,
     {{"$Item.Attributes.Health", "Health", 35}, {"$Item.Attributes.Wrath", "Wrath", 10}},
     "70 Health and 20 Wrath"},
    {"items/item_z2_sq3_ostegoth_relic_extremely_rare",
     5,
     {{"$Merchant.Ostegoth.SkillPointsReward", "skill point", 1}, {}},
     "1 skill point"},
};

// The relic an item's script class is, nullptr if it isn't one.
inline const Relic* Find(const char* cls) {
    if (!cls) return nullptr;
    for (const Relic& r : kRelics)
        if (_stricmp(r.cls, cls) == 0) return &r;
    return nullptr;
}

// The panel's rows for a stack of `count`: what selling it gives, then (a stack) what a single one gives. `label` is a text
// key or, for the single one's rows, DS2Fix's text with the key's translation put in for "%s".
struct Row {
    std::string key, format, value;
};
inline std::vector<Row> Rows(const Relic& r, int count) {
    std::vector<Row> rows;
    if (count < 1) count = 1;
    for (const Gain& g : r.gains)
        if (g.label) rows.push_back({g.label, "%s", "+" + std::to_string(g.each * count)});
    if (count == 1) return rows;
    const bool two = r.gains[1].label != nullptr;
    for (const Gain& g : r.gains)
        if (g.label) rows.push_back({g.label, two ? "One relic: %s" : "One relic", "+" + std::to_string(g.each)});
    return rows;
}

// A row's text: the translation without the colon some of the game's texts end with.
inline std::string Label(const Row& row, std::string translated) {
    while (!translated.empty() && (translated.back() == ':' || translated.back() == ' ')) translated.pop_back();
    const size_t at = row.format.find("%s");
    return at == std::string::npos ? row.format : row.format.substr(0, at) + translated + row.format.substr(at + 2);
}

// For the item's description (More Info).
inline std::string Sentence(const Relic& r) {
    std::string gives;
    for (const Gain& g : r.gains)
        if (g.label) gives += (gives.empty() ? "" : " and ") + std::to_string(g.each) + " " + g.word;
    return "Selling one relic gives " + gives + ". The last of all " + std::to_string(r.total) + " gives " + r.last + " on top.";
}

}  // namespace relicreward
