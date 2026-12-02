#include <doctest/doctest.h>

#include "splitteraimlogic.h"

using namespace splitteraim;

TEST_CASE("splitter aim: nothing is held back without Soul Splitter") {
    Input in;
    CHECK_FALSE(BlockAimKey(in));
    CHECK_FALSE(TakeGearKey(in));
    in.aiming = true;
    CHECK_FALSE(BlockAimKey(in));
    CHECK_FALSE(TakeGearKey(in));
}

TEST_CASE("splitter aim: with Soul Splitter selected the keys don't start aim mode") {
    Input in;
    in.splitterSelected = true;
    CHECK(BlockAimKey(in));
    CHECK(TakeGearKey(in));
}

TEST_CASE("splitter aim: an aim already up can always be left (toggle off, fire)") {
    Input in;
    in.splitterSelected = true;
    in.aiming = true;  // started before the selection, or on the other split body
    CHECK_FALSE(BlockAimKey(in));
    CHECK_FALSE(TakeGearKey(in));
}

TEST_CASE("splitter aim: toggle off keeps the old block (stuck aim possible)") {
    Input in;
    in.splitterSelected = true;
    in.aiming = true;
    in.leaveAllowed = false;
    CHECK(BlockAimKey(in));
    CHECK(TakeGearKey(in));
}
