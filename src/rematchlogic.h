#pragma once
// Boss rematch (src/fixes/rematch.cpp, src/menu/bosslist.cpp): what is listed, the best times and what comes next. Pure
// (unit tested).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>

namespace rematchlogic {

// The clock: "1:23.4".
inline std::string Clock(double seconds) {
    if (!(seconds >= 0)) return "-";
    long long tenths = static_cast<long long>(std::floor(seconds * 10 + 1e-6));
    char b[32];
    std::snprintf(b, sizeof b, "%lld:%02lld.%lld", tenths / 600, tenths / 10 % 60, tenths % 10);
    return b;
}

// The first row of the list on screen: `top` as it is, moved only as far as the selected row needs.
inline int FirstShown(int top, int sel, int shown, int rows) {
    if (sel < top) top = sel;
    if (sel >= top + shown) top = sel - shown + 1;
    return std::max(0, std::min(top, rows - shown));
}

// Best times by boss key; a text file, one "key=seconds" per line.
class Times {
public:
    void Load(std::string_view text) {
        best_.clear();
        while (!text.empty()) {
            size_t e = text.find('\n');
            std::string line(text.substr(0, e));
            text = e == std::string_view::npos ? std::string_view{} : text.substr(e + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            size_t q = line.find('=');
            if (q == std::string::npos || q == 0) continue;
            double s = std::atof(line.c_str() + q + 1);
            if (s > 0) Add(line.substr(0, q), s);
        }
    }
    std::string Text() const {
        std::string out;
        char b[32];
        for (auto& [k, s] : best_) {
            std::snprintf(b, sizeof b, "=%.2f\n", s);
            out += k + b;
        }
        return out;
    }
    double Best(const std::string& key) const {  // -1 = none
        auto it = best_.find(key);
        return it == best_.end() ? -1 : it->second;
    }
    bool Add(const std::string& key, double s) {  // true: a new best
        double b = Best(key);
        if (s <= 0 || (b > 0 && b <= s)) return false;
        best_[key] = s;
        return true;
    }

private:
    std::map<std::string, double> best_;
};

// From the choice in the list to the way back. The save guard is on from Start until the real save has been loaded again.
enum class Step { Idle, Start, Fight, Won, Reload };
struct Seen {
    bool started = false;     // the start command has finished
    bool failed = false;      // ... without a boss
    bool boss = false;        // the boss is in the world
    bool bossAlive = false;
    bool newPlayer = false;   // Death is another object than when the fight began: a save was loaded (he died, or a restart)
    bool title = false;       // back at the title
    double inStep = 0;        // seconds in this step
};
inline constexpr double kWonWait = 6;       // the result stays that long before the way back
inline constexpr double kStartTimeout = 240;
inline constexpr double kReloadTimeout = 120;
inline Step Next(Step s, const Seen& w) {
    if (s == Step::Idle) return s;
    if (w.title) return Step::Idle;
    switch (s) {
        case Step::Start:
            if (w.started && w.failed) return Step::Reload;
            if (w.started && w.boss) return Step::Fight;
            return w.inStep > kStartTimeout ? Step::Reload : s;
        case Step::Fight:
            if (w.newPlayer) return Step::Idle;  // the game has loaded the save itself
            return w.boss && !w.bossAlive ? Step::Won : s;
        case Step::Won:
            if (w.newPlayer) return Step::Idle;
            return w.inStep >= kWonWait ? Step::Reload : s;
        case Step::Reload:
            return w.newPlayer ? Step::Idle : s;  // never Idle without the load: the guard has to stay on
        default:
            return s;
    }
}
}  // namespace rematchlogic
