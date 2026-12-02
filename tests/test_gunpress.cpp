#include <doctest/doctest.h>

#include "gunpresslogic.h"

using namespace gunpress;

TEST_CASE("gun press: a tap never reaches the game") {
    CHECK(Answer(0, 300, false) == Show::Up);
    CHECK(Answer(150, 300, false) == Show::Up);
    CHECK(KeptOnRelease(150, 300, false));
}

TEST_CASE("gun press: held for the hold time it reaches the game (drop)") {
    CHECK(Answer(300, 300, false) == Show::Down);
    CHECK(Answer(900, 300, false) == Show::Down);
    CHECK_FALSE(KeptOnRelease(300, 300, false));
}

TEST_CASE("gun press: a press the context manager used (chest, item) never drops, even held") {
    CHECK(Answer(0, 300, true) == Show::Up);
    CHECK(Answer(2000, 300, true) == Show::Up);
    CHECK_FALSE(KeptOnRelease(100, 300, true));
}

TEST_CASE("gun press: no hold time is the game's behaviour") {
    CHECK(Answer(0, 0, false) == Show::Down);
    CHECK_FALSE(KeptOnRelease(0, 0, false));
}
