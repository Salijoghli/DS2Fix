// Teleport Slash on the lock-on target (src/tpslashlogic.h).
#include <doctest/doctest.h>

#include "tpslashlogic.h"

using namespace tpslash;

TEST_CASE("tpslash: only the skill's own target search is recognised") {
    CHECK(IsTeleportSlashSearch(1200.0f, 60.0f, 1));
    CHECK_FALSE(IsTeleportSlashSearch(1200.0f, 60.0f, 0));
    CHECK_FALSE(IsTeleportSlashSearch(1200.0f, 60.0f, 2));
    CHECK_FALSE(IsTeleportSlashSearch(900.0f, 60.0f, 1));   // e.g. Demonfire's burst
    CHECK_FALSE(IsTeleportSlashSearch(1200.0f, 50.0f, 1));  // the class default height
    CHECK_FALSE(IsTeleportSlashSearch(150.0f, 50.0f, 1));   // the class defaults
}

TEST_CASE("tpslash: the locked target goes first, the rest keep their order") {
    int a = 1, b = 2, c = 3, d = 4;
    int* list[] = {&a, &b, &c, &d};
    CHECK(MoveToFront(list, 4, &c) == 2);
    CHECK(list[0] == &c);
    CHECK(list[1] == &a);
    CHECK(list[2] == &b);
    CHECK(list[3] == &d);
    // already first: unchanged
    CHECK(MoveToFront(list, 4, &c) == 0);
    CHECK(list[0] == &c);
    CHECK(list[1] == &a);
    // last
    CHECK(MoveToFront(list, 4, &d) == 3);
    CHECK(list[0] == &d);
    CHECK(list[1] == &c);
    CHECK(list[2] == &a);
    CHECK(list[3] == &b);
}

TEST_CASE("tpslash: no locked target in the list: nothing changes") {
    int a = 1, b = 2, x = 9;
    int* list[] = {&a, &b};
    CHECK(MoveToFront(list, 2, &x) == -1);
    CHECK(MoveToFront(list, 2, static_cast<int*>(nullptr)) == -1);
    CHECK(MoveToFront(list, 0, &a) == -1);
    CHECK(MoveToFront(static_cast<int**>(nullptr), 2, &a) == -1);
    CHECK(list[0] == &a);
    CHECK(list[1] == &b);
}
