#include <doctest/doctest.h>

#include "collecthintlogic.h"

using namespace collecthintlogic;

TEST_CASE("Collectible hint: where a missing one of the shown map is") {
    CHECK(ClassifySpot(1, 1, 101, true, 3) == Where::Icon);
    CHECK(ClassifySpot(2, 1, 201, true, 3) == Where::OtherFloor);
    CHECK(ClassifySpot(1, 1, 101, true, 1) == Where::Unexplored);
    // Not explored wins over the floor: which floor it is on would give something away.
    CHECK(ClassifySpot(2, 1, 201, true, 1) == Where::Unexplored);
    CHECK(ClassifySpot(1, 1, 5000, true, 0) == Where::Side);
    // Rooms not readable, or the spot's room unknown: only the floor counts, as for the icons.
    CHECK(ClassifySpot(1, 1, 101, false, 0) == Where::Icon);
    CHECK(ClassifySpot(2, 1, 101, false, 0) == Where::OtherFloor);
    CHECK(ClassifySpot(1, 1, 0, true, 0) == Where::Icon);
}

TEST_CASE("Collectible hint: a dungeon that isn't on the map yet stays unnamed") {
    CHECK(ClassifyDungeon(true, true) == Where::Icon);
    CHECK(ClassifyDungeon(true, false) == Where::Unexplored);
    CHECK(ClassifyDungeon(false, false) == Where::Side);
    CHECK(ClassifyDungeon(false, true) == Where::Side);
}

TEST_CASE("Collectible hint: texts") {
    Missing m;
    CHECK(Hint(m).empty());
    m.dungeons = {{"The Drenchfort", 1}, {"The Cauldron", 0}};
    CHECK(Hint(m) == "1 in The Drenchfort");
    m.dungeons[1].missing = 5;
    CHECK(Hint(m) == "6 in 2 dungeons");
    m.unexplored = 1;
    CHECK(Hint(m) == "1 in an unexplored area, 6 in 2 dungeons");
    m.unexplored = 3;
    m.side = 1;
    CHECK(Hint(m) == "3 in unexplored areas, 6 in 2 dungeons, 1 in a side area");
    Missing f;
    f.otherFloor = 1;
    CHECK(Hint(f) == "1 on another floor");
    f.otherFloor = 2;
    f.side = 2;
    CHECK(Hint(f) == "2 on other floors, 2 in side areas");
    Missing n;
    n.dungeons = {{"", 2}};  // its name couldn't be read
    CHECK(Hint(n) == "2 in a dungeon");
}

TEST_CASE("Collectible hint: length in the movie's characters") {
    CHECK(Units("") == 0);
    CHECK(Units("Chests  1 / 2") == 13);
    CHECK(Units("F\xC3\xBCrst") == 5);
    CHECK(Units("\xE3\x82\xB9") == 1);
    CHECK(Units("\xF0\x9F\x98\x80") == 2);
}
