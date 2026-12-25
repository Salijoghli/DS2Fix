#pragma once
// Junk (src/fixes/junk.cpp): which items the player marked, how a mark is remembered, and what one brings. Pure logic.
#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <string_view>

namespace junk {
// A merchant pays 20 % of an item's own value (getSellItemPriceScalar in the merchants' script); junk is sold from the
// inventory for a share of that.
constexpr double kMerchantShare = 0.2;
constexpr int kDefaultPercent = 40, kMinPercent = 1, kMaxPercent = 100;
constexpr size_t kMaxMarks = 500;

inline int ClampPercent(int v) { return std::clamp(v, kMinPercent, kMaxPercent); }

inline int MerchantPrice(double value) {
    return std::isfinite(value) && value > 0 && value < 1e9 ? static_cast<int>(value * kMerchantShare + 1e-6) : 0;
}
inline int JunkPrice(double value, int percent) {
    int m = MerchantPrice(value);
    return m <= 0 ? 0 : std::max(1, static_cast<int>(static_cast<long long>(m) * ClampPercent(percent) / 100));
}

// The game gives items no lasting number, so a mark is what the item is: class, name, level and value. Two items with the
// same of all that are the same item for the player. One that grows with Death's level keeps its mark without the numbers.
inline std::string Key(std::string_view cls, std::string_view name, std::string_view level, double value, bool scales) {
    auto clean = [](std::string_view s) {
        std::string r(s);
        for (char& c : r)
            if (c == '|' || c == '\n' || c == '\r') c = ' ';
        return r;
    };
    std::string k = clean(cls) + "|" + clean(name);
    if (!scales) k += "|" + clean(level) + "|" + std::to_string(static_cast<long long>(std::isfinite(value) ? value : 0));
    return k;
}

class Marks {
public:
    bool Has(const std::string& key) const { return set_.contains(key); }
    bool Toggle(const std::string& key) {  // true: marked now
        if (set_.erase(key)) return false;
        if (set_.size() >= kMaxMarks) return false;
        set_.insert(key);
        return true;
    }
    void Remove(const std::string& key) { set_.erase(key); }
    size_t Size() const { return set_.size(); }
    std::string Text() const {
        std::string out;
        for (auto& k : set_) out += k + "\n";
        return out;
    }
    void Load(std::string_view text) {
        set_.clear();
        while (!text.empty()) {
            size_t end = text.find('\n');
            std::string_view line = text.substr(0, end);
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
            if (line.find('|') != std::string_view::npos && set_.size() < kMaxMarks) set_.emplace(line);
            if (end == std::string_view::npos) break;
            text.remove_prefix(end + 1);
        }
    }

private:
    std::set<std::string> set_;
};

inline std::string Thousands(long long v) {
    std::string s = std::to_string(v);
    for (int i = static_cast<int>(s.size()) - 3; i > (v < 0 ? 1 : 0); i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}
inline std::string Items(int n) { return std::to_string(n) + (n == 1 ? " item" : " items"); }

// The question before the sale, and on a second line the names of the first few, so nothing marked long ago goes by surprise.
template <class Names>
std::string Question(const Names& names, long long gilt) {
    constexpr size_t kNamed = 4;
    const size_t n = names.size();
    std::string s = "Sell " + Items(static_cast<int>(n)) + " for " + Thousands(gilt) + " gilt?\n";
    for (size_t i = 0; i < n && i < kNamed; ++i) s += (i ? ", " : "") + std::string(names[i]);
    if (n > kNamed) s += " and " + std::to_string(n - kNamed) + " more";
    return s;
}
}  // namespace junk
