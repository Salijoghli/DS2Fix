#pragma once
// Pure logic of the shop features (fixes/shop.cpp): which rows can be bought several at once and how many, stepping
// the quantity, the totals and the summary line of a multi-buy. No game access; unit tested
// (tests/test_shop.cpp).
#include <algorithm>
#include <cctype>
#include <climits>
#include <string>
#include <vector>

namespace shoplogic {
// The most bought with one Accept (each purchase runs the merchant's script; Vulgrim's boxes also autosave).
constexpr int kMaxQuantity = 20;

// How many the player can pay for: gilt / price and coins / Boatman price (a price of 0 doesn't limit), at most
// `cap`, never below 0. Negative funds (unknown) count as 0.
inline int Affordable(long long gilt, long long coins, long long price, long long boatman, int cap = kMaxQuantity) {
    long long n = cap;
    if (price > 0) n = std::min(n, std::max(0LL, gilt) / price);
    if (boatman > 0) n = std::min(n, std::max(0LL, coins) / boatman);
    return static_cast<int>(std::max(0LL, n));
}

// The quantity after a step of `delta` (Left / Right, wheel, D-pad, stick): clamped to 1..max (a max below 1 counts
// as 1, so the row always buys at least one, as the game does).
inline int Step(int quantity, int delta, int max) {
    max = std::max(1, max);
    long long q = static_cast<long long>(quantity) + delta;
    return static_cast<int>(std::clamp<long long>(q, 1, max));
}

// price * n, saturating (shown in the row).
inline long long Total(long long price, int n) {
    if (price <= 0 || n <= 0) return 0;
    if (price > LLONG_MAX / n) return LLONG_MAX;
    return price * n;
}

// A row's number as the movie shows it ("1000", "1,000", " 25 000 ") -> its value; -1 if it is not a whole number
// (letters, empty, a sign). Thousands separators and spaces are skipped.
inline long long ParseCount(const std::string& text) {
    long long v = 0;
    int digits = 0;
    for (unsigned char c : text) {
        if (std::isdigit(c)) {
            if (v > LLONG_MAX / 10) return -1;
            v = v * 10 + (c - '0');
            ++digits;
        } else if (c != ',' && c != '.' && c != '\'' && c != ' ' && c != '\t') {
            return -1;
        }
    }
    return digits > 0 ? v : -1;
}

// &, <, > for an html text field.
inline std::string EscapeHtml(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}

// What a multi-buy gave, counted, in the order first received: "3x Talisman, 1x Axe". Empty names are skipped.
inline std::string Summary(const std::vector<std::string>& names) {
    std::vector<std::pair<std::string, int>> counted;
    for (const auto& n : names) {
        if (n.empty()) continue;
        auto it = std::find_if(counted.begin(), counted.end(), [&](const auto& p) { return p.first == n; });
        if (it == counted.end()) counted.emplace_back(n, 1);
        else ++it->second;
    }
    std::string out;
    for (const auto& [name, count] : counted) {
        if (!out.empty()) out += ", ";
        out += std::to_string(count) + "x " + name;
    }
    return out;
}

// The popup's description for a multi-buy: the game's own line ("You received:") and the list. Without a list the
// line stays as it is.
inline std::string SummaryLine(const std::string& gameLine, const std::vector<std::string>& names, bool html) {
    std::string list = Summary(names);
    if (list.empty()) return gameLine;
    if (html) list = EscapeHtml(list);
    if (gameLine.empty()) return list;
    return gameLine + " " + list;
}

// Window names of the screens the quantity is offered in: the merchants (ui_merchant/merchantmenu) and Vulgrim
// (ui_vulgrim_menu/vendermenu). Not Blackroot's stones, the trainer or the tome.
inline bool IsShopWindow(const char* name) {
    if (!name) return false;
    std::string n(name);
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return n == "ui_merchant/merchantmenu" || n == "ui_vulgrim_menu/vendermenu";
}

// A purchase that can be repeated: a loot box, by its name key ($Items.Consumable.LootBox.Gilded / .Jeweled /
// .Ornate / .Legacy / .Artifact: Vulgrim's boxes and the Legacy Artifact). Respec ($Items.Consumable.Respec.Label),
// potions, gear and everything else buy one at a time.
inline bool IsRepeatable(const std::string& nameKey) {
    static const std::string prefix = "$Items.Consumable.LootBox.";
    return nameKey.size() > prefix.size() && nameKey.compare(0, prefix.size(), prefix) == 0;
}

// The overlay window that shows what a box gave ("Random Item", ui_merchant/genericitempopup).
inline bool IsItemPopup(const char* name) {
    if (!name) return false;
    std::string n(name);
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string tail = "genericitempopup";
    return n.size() >= tail.size() && n.compare(n.size() - tail.size(), tail.size(), tail) == 0;
}

}  // namespace shoplogic
