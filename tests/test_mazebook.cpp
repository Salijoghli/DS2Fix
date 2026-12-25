#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <string_view>

#include "mazebooklogic.h"

using namespace mazebook;

TEST_CASE("mazebook: every level has two different ways of the four directions") {
    for (const Level& l : kTable) {
        for (std::string_view way : {std::string_view(l.way), std::string_view(l.secret)}) {
            CHECK(way.size() >= 2);
            CHECK(way.size() <= 5);
            CHECK(way.find_first_not_of("NSEW") == way.npos);
        }
        // Neither may start with the other: its portal would be reached first.
        const std::string_view a = l.way, b = l.secret;
        CHECK(a.substr(0, b.size()) != b);
        CHECK(b.substr(0, a.size()) != a);
    }
}

TEST_CASE("mazebook: only the maze's levels have no map") {
    CHECK(NoMap("Z2_MD5_Rm02"));
    CHECK(NoMap("Z2_MD5_Rm11"));
    CHECK(NoMap("Z2_MD5_Rm22"));
    for (const char* r : {"Z2_MD5_Rm01", "Z2_MD5_INT", "Z2_MD5_Tn01", "Z2_MD5_Door", "Z2_MD3_Rm09", "Z1_OS_05", ""}) CHECK_FALSE(NoMap(r));
}

TEST_CASE("mazebook: scroll keys") {
    CHECK(ScrollKey(0, false) == "$Item.Quest.MazeScroll_Level01.PickupDetails");
    CHECK(ScrollKey(9, true) == "$Item.Quest.MazeScroll_Level10_Special.PickupDetails");
    CHECK(ScrollItem(0, false) == "items/item_arbiter_maze_scroll_level_01");
    CHECK(ScrollItem(9, true) == "items/item_arbiter_maze_scroll_level_10_special");
}

TEST_CASE("mazebook: scrolls found") {
    Found f;
    CHECK(f.Count() == 0);
    f.have[0][0] = f.have[4][1] = true;
    CHECK(f.Count() == 2);
    for (auto& level : f.have) level[0] = level[1] = true;
    CHECK(f.Count() == 2 * kLevels);
}

TEST_CASE("mazebook: directions in the game's language") {
    const Letters en = LettersFrom("Follow these coordinates to escape the Soul Arbiter's Maze: N W", "The way: S E");
    CHECK(Directions("WNS", en) == "W  N  S");
    const Letters de = LettersFrom("Folge diesen Koordinaten: N, W.", "Geheimnis: S, O");
    CHECK(Directions("ESN", de) == "O  S  N");
    const Letters ru = LettersFrom("\xD0\x9F\xD1\x83\xD1\x82\xD1\x8C: \xD0\xA1 \xD0\x97", "XX: \xD0\xAE \xD0\x92");
    CHECK(Directions("NW", ru) == "\xD0\xA1  \xD0\x97");
    // Not two single letters each, or the same letter twice: the plain ones.
    CHECK(Directions("NSEW", LettersFrom("", "")) == "N  S  E  W");
    CHECK(Directions("NW", LettersFrom("Maze: A B C", "Maze: S E")) == "N  W");
    CHECK(Directions("NW", LettersFrom("Maze: A B", "Maze: B C")) == "N  W");
}
