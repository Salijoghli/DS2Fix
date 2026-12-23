#pragma once
// The Soul Arbiter's Maze (src/fixes/mazebook.cpp): the way through each level. Pure, unit tested.
//
// From the level data (z2_world, one plinthmanager per level): its PortalNames are the four portals in the order north,
// south, east, west, its two Sequences the portals to take, one ending at the stairs to the next level, one in the
// secret room. The scrolls lying around in the world say the same, one direction list each, but for one mistake.

#include <string>
#include <string_view>
#include <vector>

namespace mazebook {

inline constexpr int kLevels = 10;

struct Level {
    const char* way;     // to the next level
    const char* secret;  // to the secret room
    const char* prize;   // what lies there: a text key of the game, nullptr = a large chest
};

inline constexpr const char* kBlackDemise = "$Item.Weapons.Legendary.Scythe.BlackDemise.PickupTitle";
inline constexpr Level kTable[kLevels] = {
    {"NW", "SE", nullptr},
    {"ESN", "NN", nullptr},
    {"WENN", "NSE", nullptr},
    {"EWNS", "WEN", nullptr},
    {"WWNE", "WNS", kBlackDemise},
    {"SEENN", "EEES", nullptr},
    {"SWEEE", "SSWNN", nullptr},
    {"NWNWE", "NSSEN", nullptr},
    {"ENENS", "SWEEN", nullptr},
    {"WENSW", "NSEW", nullptr},
};
// The Soul Arbiter behind the last level: his talisman is given, the claws are in his loot.
inline constexpr const char* kArbiterPrizes[] = {"$Item.Quest.Z2_SQ1_Crown_Of_Dead.PickupTitle",
                                                 "$Item.Weapons.Legendary.Melee.ExecutionersHooks.PickupTitle"};

// The text key of the scroll for a level (0-based).
inline std::string ScrollKey(int level, bool secret) {
    const int n = level + 1;
    return std::string("$Item.Quest.MazeScroll_Level") + (n < 10 ? "0" : "") + std::to_string(n) + (secret ? "_Special" : "") +
           ".PickupDetails";
}

// The scroll itself, as an item. It stays in the inventory (and the save) once picked up.
inline std::string ScrollItem(int level, bool secret) {
    const int n = level + 1;
    return std::string("items/item_arbiter_maze_scroll_level_") + (n < 10 ? "0" : "") + std::to_string(n) + (secret ? "_special" : "");
}

// The scrolls picked up: [level][0 stairs, 1 secret room]. A way is only shown with its scroll.
struct Found {
    bool have[kLevels][2] = {};
    int Count() const {
        int n = 0;
        for (const auto& level : have) n += level[0] + level[1];
        return n;
    }
};
inline constexpr const char* kUnknown = "?";

// The last `count` words of a scroll's text if each is a single letter ("... Maze: N W"): the directions as the game's
// language writes them. Empty if the text isn't like that.
inline std::vector<std::string> ScrollLetters(std::string_view text, size_t count) {
    std::vector<std::string> words;
    std::string word;
    auto flush = [&] {
        if (!word.empty()) words.push_back(word);
        word.clear();
    };
    for (char c : text) {
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == ',' || c == '.' || c == ':') flush();
        else word += c;
    }
    flush();
    if (count == 0 || words.size() < count) return {};
    auto single = [](const std::string& w) {  // one character (UTF-8)
        int n = 0;
        for (char c : w)
            if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n;
        return n == 1;
    };
    std::vector<std::string> out(words.end() - static_cast<std::ptrdiff_t>(count), words.end());
    for (const std::string& w : out)
        if (!single(w)) return {};
    if (words.size() > count && single(words[words.size() - count - 1])) return {};  // the scroll has more of them
    return out;
}

// N, S, E and W as the game's language writes them, from the two scrolls of the first level (N W and S E).
struct Letters {
    std::string n = "N", s = "S", e = "E", w = "W";
    const std::string& Of(char c) const { return c == 'N' ? n : c == 'S' ? s : c == 'E' ? e : w; }
};
inline Letters LettersFrom(std::string_view wayScroll, std::string_view secretScroll) {
    const std::vector<std::string> nw = ScrollLetters(wayScroll, 2), se = ScrollLetters(secretScroll, 2);
    if (nw.empty() || se.empty() || nw[0] == nw[1] || se[0] == se[1] || nw[0] == se[0] || nw[0] == se[1] || nw[1] == se[0] ||
        nw[1] == se[1])
        return {};
    return {nw[0], se[0], se[1], nw[1]};
}

// "NW" -> "N  W" in those letters. The route is always the table's: one scroll is wrong (level 5's secret says W S N, the
// portals want W N S).
inline std::string Directions(std::string_view way, const Letters& letters) {
    std::string s;
    for (char c : way) {
        if (!s.empty()) s += "  ";
        s += letters.Of(c);
    }
    return s;
}

// A level of the maze (Z2_MD5_Rm02..22): the game has no map of them, so the minimap is an empty circle there. The hall with
// the book (Rm01) and the way to it have one.
inline bool NoMap(std::string_view region) { return region.starts_with("Z2_MD5_Rm") && region != "Z2_MD5_Rm01"; }

}  // namespace mazebook
