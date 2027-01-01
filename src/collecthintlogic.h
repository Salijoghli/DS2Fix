#pragma once
// The hint behind a collectibles legend row on the world map (fixes/collectibles.cpp): where the missing ones are,
// "1 in The Drenchfort" or "2 in unexplored areas". Never an exact spot, and never the name of a dungeon whose entrance
// isn't on the player's map yet. Pure logic, unit tested in tests/test_collecthint.cpp.

#include <cstddef>
#include <string>
#include <vector>

namespace collecthintlogic {

enum class Where {
    Icon,        // drawn on the map: no hint
    OtherFloor,  // explored, on a floor that isn't shown
    Unexplored,  // in a room (or a dungeon) the player hasn't revealed
    Side,        // in a part the game has no name or no room for on the shown map
};

// A missing collectible of the shown map. `roomState`: 0 the map doesn't list its room, bit 1 (value 1) listed, bit 2
// (value 2) revealed; `haveRooms` false = the map's rooms can't be read, room 0 = unknown: only the floor counts then.
inline Where ClassifySpot(int level, int shownLevel, int room, bool haveRooms, int roomState) {
    if (haveRooms && room) {
        if (!roomState) return Where::Side;
        if (!(roomState & 2)) return Where::Unexplored;
    }
    return level == shownLevel ? Where::Icon : Where::OtherFloor;
}

// A dungeon on the shown overworld map, by its entrance icon.
inline Where ClassifyDungeon(bool haveIcon, bool revealed) {
    return !haveIcon ? Where::Side : revealed ? Where::Icon : Where::Unexplored;
}

struct Dungeon {
    std::string name;
    int missing = 0;
};

struct Missing {
    int unexplored = 0, otherFloor = 0, side = 0;
    std::vector<Dungeon> dungeons;  // known ones, each once
};

inline std::string Hint(const Missing& m) {
    std::string s;
    auto add = [&](int n, const std::string& where) {
        if (n > 0) s += (s.empty() ? "" : ", ") + std::to_string(n) + " " + where;
    };
    add(m.unexplored, m.unexplored == 1 ? "in an unexplored area" : "in unexplored areas");
    add(m.otherFloor, m.otherFloor == 1 ? "on another floor" : "on other floors");
    int count = 0, sum = 0;
    const Dungeon* only = nullptr;
    for (const auto& d : m.dungeons)
        if (d.missing > 0) ++count, sum += d.missing, only = &d;
    if (count == 1) add(sum, only->name.empty() ? "in a dungeon" : "in " + only->name);
    else add(sum, "in " + std::to_string(count) + " dungeons");
    add(m.side, m.side == 1 ? "in a side area" : "in side areas");
    return s;
}

// Characters of UTF-8 text (as the movie counts them: UTF-16 units).
inline size_t Units(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) n += (c & 0xC0) == 0x80 ? 0 : c >= 0xF0 ? 2 : 1;
    return n;
}

}  // namespace collecthintlogic
