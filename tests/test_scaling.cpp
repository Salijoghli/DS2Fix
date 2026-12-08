#include <doctest/doctest.h>

#include <string>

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

TEST_CASE("Scaling: level math across the range") {
    // Match: every enemy below the player goes to the player's level, whatever the gap.
    for (int player = 1; player <= kMaxLevel; ++player)
        for (int enemy : {1, player / 2, player - 1, player, player + 1}) {
            if (enemy < 1 || enemy > kMaxLevel) continue;
            Decision d = Decide(On(), Enemy(enemy, player));
            CHECK(d.level >= enemy);  // never lowered
            CHECK(d.level == (enemy < player ? player : enemy));
            CHECK(d.Changed() == (enemy < player));
        }
    // Below N for every N: target = player - N, at least 1; never lowers.
    for (int n = 1; n <= kMaxBelow; ++n)
        for (int player = 1; player <= 40; ++player) {
            int target = player - n < 1 ? 1 : player - n;
            CHECK(Target(On(Mode::Below, n), player) == target);
            for (int enemy = 1; enemy <= 45; ++enemy) {
                Decision d = Decide(On(Mode::Below, n), Enemy(enemy, player));
                CHECK(d.level == (enemy < target ? target : enemy));
            }
        }
    // The player's level is capped like the enemy's.
    CHECK(Target(On(), kMaxLevel) == kMaxLevel);
    CHECK(Decide(On(), Enemy(kMaxLevel - 1, kMaxLevel)).level == kMaxLevel);
}

TEST_CASE("Scaling: bosses option and the order of the checks") {
    // A boss that is not hostile stays a boss decision (logged as a boss), and with the switch on it's still friendly.
    CHECK(Decide(On(), Enemy(5, 18, true, false)).reason == Reason::Boss);
    CHECK(Decide(On(Mode::Match, 2, true), Enemy(5, 18, true, false)).reason == Reason::Friendly);
    // A boss above the player is never lowered, also with boss scaling on.
    Decision d = Decide(On(Mode::Match, 2, true), Enemy(30, 18, true));
    CHECK_FALSE(d.Changed());
    CHECK(d.level == 30);
    // Below mode applies to bosses the same way.
    d = Decide(On(Mode::Below, 4, true), Enemy(5, 18, true));
    CHECK(d.level == 14);
    // Reason texts exist for every reason.
    for (Reason r : {Reason::Scaled, Reason::Off, Reason::UnknownLevel, Reason::NoPlayer, Reason::Boss, Reason::Friendly,
                     Reason::AtOrAbove})
        CHECK(std::string(Text(r)) != "?");
}

TEST_CASE("Scaling: boss revert tracker") {
    ScaledTracker<int> t;
    Config off = On();
    Config bosses = On(Mode::Match, 2, true);
    // Scaled 5 -> 18, then registered as a boss: back to 5, once.
    t.Record(1, 5, 18);
    CHECK(t.Has(1));
    CHECK(t.TakeForBoss(1, off, 18) == 5);
    CHECK_FALSE(t.Has(1));
    CHECK(t.TakeForBoss(1, off, 18) == 0);
    // Boss scaling on: kept (entry used up).
    t.Record(2, 5, 18);
    CHECK(t.TakeForBoss(2, bosses, 18) == 0);
    CHECK_FALSE(t.Has(2));
    // Its level changed since (a script): left alone.
    t.Record(3, 5, 18);
    CHECK(t.TakeForBoss(3, off, 20) == 0);
    // Never scaled: nothing to put back.
    CHECK(t.TakeForBoss(4, off, 18) == 0);
}

TEST_CASE("Scaling: a new enemy at a reused address is not put back") {
    // The game reuses a dead enemy's memory. A scaled enemy (5 -> 18) dies; a boss is created at the same address at
    // level 18 on its own (not scaled: already at the player's level). registerBoss must not "put it back" to 5.
    ScaledTracker<int> t;
    t.Record(7, 5, 18);
    t.Spawned(7);  // the init hook sees the new object
    CHECK(t.TakeForBoss(7, On(), 18) == 0);
    // A new enemy there that is scaled itself is tracked with its own levels.
    t.Record(7, 3, 18);
    t.Spawned(8);  // another address: no effect
    CHECK(t.TakeForBoss(7, On(), 18) == 3);
    // Loading screen: everything forgotten.
    t.Record(9, 1, 2);
    t.Clear();
    CHECK_FALSE(t.Has(9));
}

TEST_CASE("Scaling: tracker stays bounded") {
    ScaledTracker<int> t;
    t.cap = 8;
    for (int i = 0; i < 20; ++i) t.Record(i, 1, 2);
    CHECK(t.entries.size() <= 8);
    CHECK(t.Has(19));  // the newest is always kept
}

TEST_CASE("Scaling: rescaled health stays within the new maximum") {
    for (float oldMax : {100.f, 537.f, 2000.f})
        for (float newMax : {50.f, 900.f, 12345.f})
            for (float frac : {0.01f, 0.25f, 0.5f, 0.99f, 1.f}) {
                float h = RescaleHealth(oldMax * frac, oldMax, newMax);
                CHECK(h > 0.f);
                CHECK(h <= newMax);
            }
    // Lowered (a boss put back): a full boss stays full at its own maximum.
    CHECK(RescaleHealth(900, 900, 500) == doctest::Approx(500));
    CHECK(RescaleHealth(450, 900, 500) == doctest::Approx(250));
}
