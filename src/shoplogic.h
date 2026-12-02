#pragma once
// Pure logic of the shop features (fixes/shop.cpp): how many of a row the player can buy at once, stepping the
// quantity, the totals shown in the row and the summary line of a multi-buy. No game access; unit tested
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

// `value` written the way `like` writes its number: the same thousands separator (',', '.', '\'' or a space) if it
// has one between digits, else plain digits.
inline std::string FormatLike(const std::string& like, long long value) {
    std::string digits = std::to_string(value < 0 ? 0 : value);
    char sep = 0;
    for (size_t i = 1; i + 1 < like.size(); ++i) {
        char c = like[i];
        if ((c == ',' || c == '.' || c == '\'' || c == ' ') && std::isdigit(static_cast<unsigned char>(like[i - 1])) &&
            std::isdigit(static_cast<unsigned char>(like[i + 1]))) {
            sep = c;
            break;
        }
    }
    if (!sep) return digits;
    std::string out;
    int lead = static_cast<int>(digits.size() % 3);
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (static_cast<int>(i) - lead) % 3 == 0) out += sep;
        out += digits[i];
    }
    return out;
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

// The overlay window that shows what a box gave ("Random Item", ui_merchant/genericitempopup).
inline bool IsItemPopup(const char* name) {
    if (!name) return false;
    std::string n(name);
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string tail = "genericitempopup";
    return n.size() >= tail.size() && n.compare(n.size() - tail.size(), tail.size(), tail) == 0;
}

// The number fields of the highlighted row, picked from the row's text fields (left to right): the quantity is the
// leftmost number when it is left of the item's name (or there is no name); the price is the number equal to the
// gold price; the coins the number equal to the Boatman price right of the price. -1 = none.
struct Field {
    double x = 0;
    long long value = -1;  // ParseCount of its text
    bool name = false;     // shows the item's name
};
struct RowFields {
    int quantity = -1, price = -1, coins = -1;
};
inline RowFields PickRowFields(const std::vector<Field>& f, long long price, long long boatman) {
    RowFields r;
    double nameX = 1e18;
    for (const auto& x : f)
        if (x.name) nameX = std::min(nameX, x.x);
    int left = -1;
    for (int i = 0; i < static_cast<int>(f.size()); ++i)
        if (f[i].value >= 0 && (left < 0 || f[i].x < f[left].x)) left = i;
    if (left >= 0 && f[left].x < nameX) r.quantity = left;
    for (int i = 0; i < static_cast<int>(f.size()); ++i)
        if (i != r.quantity && price > 0 && f[i].value == price && (r.price < 0 || f[i].x < f[r.price].x)) r.price = i;
    for (int i = 0; i < static_cast<int>(f.size()); ++i) {
        if (i == r.quantity || i == r.price || boatman <= 0 || f[i].value != boatman) continue;
        if (r.price >= 0 && f[i].x <= f[r.price].x) continue;
        if (r.coins < 0 || f[i].x > f[r.coins].x) r.coins = i;
    }
    return r;
}
}  // namespace shoplogic
