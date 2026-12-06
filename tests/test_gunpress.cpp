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

TEST_CASE("gun press: which pickup guns drop on the raw press") {
    CHECK(Classify("demon_gun/demon_gun") == Kind::RawDrop);
    CHECK(Classify("demon_gun/demon_gun_dlc") == Kind::RawDrop);
    CHECK(Classify("demon_gun/demon_gun_dlc90") == Kind::RawDrop);
    CHECK(Classify("angel_gun/angel_gun") == Kind::Handler);
    CHECK(Classify("guns/angel_gun") == Kind::Handler);
    // Not the gun in hand: no class, Redemption, other carried or aimed objects.
    CHECK(Classify("") == Kind::Unknown);
    CHECK(Classify("gear_gun/gear_gun_dlc3") == Kind::Unknown);
    CHECK(Classify("gear_ghosthook/death_ghosthook_dlc3") == Kind::Unknown);
    CHECK(Classify("weapons/weapon_tonfa_icedragon") == Kind::Unknown);
}
