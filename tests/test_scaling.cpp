#include <doctest/doctest.h>

#include "scalinglogic.h"

using namespace scalinglogic;

namespace {
Config On(Mode m = Mode::Match, int below = 2, bool bosses = false) {
    Config c;
    c.enabled = true;
    c.mode = m;
    c.below = below;
    c.bosses = bosses;
    return c;
}
Input Enemy(int level, int player, bool boss = false, bool hostile = true) {
    Input in;
    in.level = level;
    in.playerLevel = player;
    in.boss = boss;
    in.hostile = hostile;
    return in;
}
}  // namespace

TEST_CASE("Scaling: off changes nothing") {
    Config c;  // default: off
    Decision d = Decide(c, Enemy(3, 20));
    CHECK_FALSE(d.Changed());
    CHECK(d.level == 3);
    CHECK(d.reason == Reason::Off);
}

TEST_CASE("Scaling: match raises lower enemies to the player's level") {
    Decision d = Decide(On(), Enemy(5, 18));
    CHECK(d.Changed());
    CHECK(d.level == 18);
    CHECK(d.reason == Reason::Scaled);
}

TEST_CASE("Scaling: never lowers an enemy") {
    CHECK(Decide(On(), Enemy(18, 18)).reason == Reason::AtOrAbove);
    Decision d = Decide(On(), Enemy(25, 18));
    CHECK_FALSE(d.Changed());
    CHECK(d.level == 25);
    // Below mode: an enemy between player-N and the player keeps its level.
    d = Decide(On(Mode::Below, 3), Enemy(16, 18));
    CHECK_FALSE(d.Changed());
    CHECK(d.level == 16);
}

TEST_CASE("Scaling: below mode keeps enemies N levels under the player") {
    Decision d = Decide(On(Mode::Below, 3), Enemy(4, 18));
    CHECK(d.Changed());
    CHECK(d.level == 15);
    CHECK(Target(On(Mode::Below, 3), 18) == 15);
    // never below level 1, and N is clamped to 1..kMaxBelow
    CHECK(Target(On(Mode::Below, 5), 2) == 1);
    CHECK(Target(On(Mode::Below, 0), 10) == 9);
    CHECK(Target(On(Mode::Below, 99), 30) == 30 - kMaxBelow);
    CHECK_FALSE(Decide(On(Mode::Below, 5), Enemy(1, 3)).Changed());  // target 1 = its level
}

TEST_CASE("Scaling: bosses only with the boss switch") {
    CHECK(Decide(On(), Enemy(5, 18, true)).reason == Reason::Boss);
    Decision d = Decide(On(Mode::Match, 2, true), Enemy(5, 18, true));
    CHECK(d.Changed());
    CHECK(d.level == 18);
}

TEST_CASE("Scaling: only hostile enemies") {
    CHECK(Decide(On(), Enemy(5, 18, false, false)).reason == Reason::Friendly);
    CHECK(Hostile(3, 0));
    CHECK_FALSE(Hostile(0, 0));
    CHECK_FALSE(Hostile(kFactionNone, 0));
    CHECK_FALSE(Hostile(3, kFactionNone));
    CHECK(Hostile(kFactionAll, 0));
    CHECK(Hostile(0, kFactionAll));
}

TEST_CASE("Scaling: unknown levels are left alone") {
    CHECK(Decide(On(), Enemy(0, 18)).reason == Reason::UnknownLevel);
    CHECK(Decide(On(), Enemy(-1, 18)).reason == Reason::UnknownLevel);
    CHECK(Decide(On(), Enemy(kMaxLevel + 1, 18)).reason == Reason::UnknownLevel);
    CHECK(Decide(On(), Enemy(5, 0)).reason == Reason::NoPlayer);
    CHECK(Decide(On(), Enemy(5, kMaxLevel + 1)).reason == Reason::NoPlayer);
}

TEST_CASE("Scaling: a scaled enemy that becomes a boss is put back") {
    CHECK(RevertOnBoss(On(), 18, 18));
    CHECK_FALSE(RevertOnBoss(On(Mode::Match, 2, true), 18, 18));  // bosses scaled: keep
    CHECK_FALSE(RevertOnBoss(On(), 18, 20));                      // changed since (script): leave alone
}

TEST_CASE("Scaling: health after a level change of a live enemy") {
    CHECK(RescaleHealth(500, 500, 900) == doctest::Approx(900));  // full stays full
    CHECK(RescaleHealth(499.6f, 500, 900) == doctest::Approx(900));
    CHECK(RescaleHealth(250, 500, 900) == doctest::Approx(450));  // keeps its share
    CHECK(RescaleHealth(0.1f, 500, 900) == doctest::Approx(1));   // never rounds a live enemy to 0
    CHECK(RescaleHealth(0, 500, 900) == doctest::Approx(0));      // dead stays dead
    CHECK(RescaleHealth(300, 0, 900) == doctest::Approx(300));    // unknown max: unchanged
}

TEST_CASE("Scaling: attribute from the stat table") {
    CHECK(RoundHalfAway(2.5f) == 3);
    CHECK(RoundHalfAway(2.49f) == 2);
    CHECK(RoundHalfAway(-2.5f) == -3);
    CHECK(ExpectedAttr(1234.6f, 0, 1.0f) == 1235);
    CHECK(ExpectedAttr(1000.f, 0, 1.5f) == 1500);
    CHECK(ExpectedAttr(999.f, 0, 0.5f) == 499);  // truncated like the game's cvttss2si

    // class adds nothing: exact
    AttrCheck a = CheckAttr(1500, 2700, 1000.f, 1800.f, 1.5f);
    CHECK(a.exact);
    CHECK(a.Pass());
    // class adds a constant 100 before the scale: not exact, but the change matches
    a = CheckAttr(1650, 2850, 1000.f, 1800.f, 1.5f);
    CHECK_FALSE(a.exact);
    CHECK(a.delta);
    CHECK(a.Pass());
    // stats didn't follow the level (still the old value): fails
    a = CheckAttr(1500, 1500, 1000.f, 1800.f, 1.5f);
    CHECK_FALSE(a.Pass());
}
