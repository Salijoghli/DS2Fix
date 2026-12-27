#pragma once
// Junk (src/fixes/junk.cpp): which items the player marked, how a mark is remembered, and what one brings. Pure logic.
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace junk {
// A merchant pays 20 % of an item's own value (getSellItemPriceScalar in the merchants' script); junk is sold from the
// inventory for a share of that.
constexpr double kMerchantShare = 0.2;
constexpr int kPercent = 40;  // out of the inventory
constexpr size_t kMaxMarks = 500;

inline int ClampPercent(int v) { return std::clamp(v, 1, 100); }

inline int MerchantPrice(double value) {
    return std::isfinite(value) && value > 0 && value < 1e9 ? static_cast<int>(value * kMerchantShare + 1e-6) : 0;
}
inline int JunkPrice(double value, int percent) {
    int m = MerchantPrice(value);
    return m <= 0 ? 0 : std::max(1, static_cast<int>(static_cast<long long>(m) * ClampPercent(percent) / 100));
}

// The game gives items no lasting number, so a mark is what the item is: class, name, level, value and all of its stats (`stats`: a text
// of them, kept as a hash). Only items with the same of all that are interchangeable. One that grows with Death's level keeps its mark
// without the numbers: the caller leaves them out of `stats`.
inline std::string Key(std::string_view cls, std::string_view name, std::string_view level, double value, bool scales, std::string_view stats) {
    auto clean = [](std::string_view s) {
        std::string r(s);
        for (char& c : r)
            if (c == '|' || c == '\n' || c == '\r') c = ' ';
        return r;
    };
    std::string k = clean(cls) + "|" + clean(name);
    if (!scales) k += "|" + clean(level) + "|" + std::to_string(static_cast<long long>(std::isfinite(value) ? value : 0));
    uint64_t h = 14695981039346656037ull;  // FNV-1a
    for (char c : stats) h = (h ^ static_cast<uint8_t>(c)) * 1099511628211ull;
    char hex[20];
    std::snprintf(hex, sizeof hex, "|%016llx", static_cast<unsigned long long>(h));
    return k + hex;
}

// An item the player has: what it is and which one (its address, good for this session).
struct Entry {
    std::string key;
    const void* id = nullptr;
    bool operator==(const Entry&) const = default;
};

// How many of each kind are junk, and which ones the player picked. Two that are the same in everything are told apart by address while the
// game runs; after a restart any of them stands for the other. Never more are junk than were marked.
class Marks {
public:
    size_t Size() const {
        size_t n = 0;
        for (auto& [k, c] : count_) n += static_cast<size_t>(c);
        return n;
    }
    int Count(const std::string& key) const {
        auto it = count_.find(key);
        return it == count_.end() ? 0 : it->second;
    }
    // Which of the items held are junk.
    std::vector<bool> Of(const std::vector<Entry>& held) const {
        std::vector<bool> on(held.size());
        std::map<std::string_view, int> left;
        for (auto& [k, c] : count_) left[k] = c;
        for (bool picked : {true, false})
            for (size_t i = 0; i < held.size(); ++i) {
                if (on[i] || picked_.contains(held[i].id) != picked) continue;
                auto it = left.find(held[i].key);
                if (it == left.end() || it->second <= 0) continue;
                --it->second;
                on[i] = true;
            }
        return on;
    }
    // Marks held[i], or takes its mark away. True: marked now.
    bool Toggle(const std::vector<Entry>& held, size_t i) {
        if (i >= held.size()) return false;
        const auto on = Of(held);
        for (size_t k = 0; k < held.size(); ++k)  // the others of its kind stay as they are
            if (held[k].key == held[i].key) on[k] ? (void)picked_.insert(held[k].id) : (void)picked_.erase(held[k].id);
        if (on[i]) {
            Remove(held[i]);
            return false;
        }
        if (Size() >= kMaxMarks) return false;
        ++count_[held[i].key];
        picked_.insert(held[i].id);
        return true;
    }
    void Remove(const Entry& e) {
        picked_.erase(e.id);
        auto it = count_.find(e.key);
        if (it != count_.end() && --it->second <= 0) count_.erase(it);
    }
    // Two looks at the inventory: a junk item gone since the first (sold by hand, dropped, sacrificed) takes its mark along, so one like it
    // found later isn't junk. Only within one loaded save: another one has none of the same items. True: a mark went.
    bool Left(const std::vector<Entry>& before, const std::vector<Entry>& now) {
        auto has = [&](const Entry& e) { return std::find(now.begin(), now.end(), e) != now.end(); };
        if (before == now || std::none_of(before.begin(), before.end(), has)) return false;
        const auto on = Of(before);
        bool any = false;
        for (size_t i = 0; i < before.size(); ++i)
            if (on[i] && !has(before[i])) Remove(before[i]), any = true;
        return any;
    }
    // One line per kind: "=<how many>|<key>". Lines of v1.1.0 have no "=" and no stats: they could mean another item, so they are dropped.
    std::string Text() const {
        std::string out;
        for (auto& [k, c] : count_) out += "=" + std::to_string(c) + "|" + k + "\n";
        return out;
    }
    void Load(std::string_view text) {
        count_.clear();
        picked_.clear();
        while (!text.empty()) {
            size_t end = text.find('\n');
            std::string_view line = text.substr(0, end);
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
            const size_t bar = line.find('|');
            int n = 0;
            if (line.starts_with('=') && bar != std::string_view::npos && bar + 1 < line.size())
                std::from_chars(line.data() + 1, line.data() + bar, n);
            if (n > 0 && Size() + static_cast<size_t>(std::min(n, 501)) <= kMaxMarks) count_[std::string(line.substr(bar + 1))] = n;
            if (end == std::string_view::npos) break;
            text.remove_prefix(end + 1);
        }
    }

private:
    std::map<std::string, int> count_;
    std::set<const void*> picked_;
};

inline std::string Thousands(long long v) {
    std::string s = std::to_string(v);
    for (int i = static_cast<int>(s.size()) - 3; i > (v < 0 ? 1 : 0); i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}
inline std::string Items(int n) { return std::to_string(n) + (n == 1 ? " item" : " items"); }

inline std::string Question(int n, long long gilt) { return "Sell " + Items(n) + " for " + Thousands(gilt) + " gilt?"; }
}  // namespace junk
