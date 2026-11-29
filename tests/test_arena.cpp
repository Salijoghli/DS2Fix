#include <doctest/doctest.h>

#include "arenalogic.h"

using namespace arenalogic;

namespace {
// Four spawn points on a 2000 x 2000 square around (0, 0), floor at z = 100 (one point higher, on a ledge).
Arena Square() {
    const Vec3 pts[] = {{-1000, -1000, 100}, {1000, -1000, 100}, {1000, 1000, 100}, {-1000, 1000, 300}};
    return MakeArena(pts, 4);
}

// Polls once a second for `seconds`; returns the first non-None result (None if none).
Reason Run(Watch& w, const Arena& a, Sample s, int seconds) {
    for (int i = 0; i < seconds; ++i) {
        Reason r = w.Step(s, a, 1.0);
        if (r != Reason::None) return r;
    }
    return Reason::None;
}

int SecondsUntil(Watch& w, const Arena& a, Sample s, int limit) {
    for (int i = 1; i <= limit; ++i)
        if (w.Step(s, a, 1.0) != Reason::None) return i;
    return -1;
}
}  // namespace

TEST_CASE("Arena: area around the spawn points") {
    Arena a = Square();
    REQUIRE(a.valid);
    CHECK(a.center.x == doctest::Approx(0));
    CHECK(a.center.y == doctest::Approx(0));
    CHECK(a.center.z == doctest::Approx(100));  // the lowest spawn point
    CHECK(a.radius == doctest::Approx(1414.2f + Arena::kMargin).epsilon(0.001));
    CHECK(a.Inside({0, 0, 100}));
    CHECK(a.Inside({2300, 0, 100}));   // within the margin
    CHECK_FALSE(a.Inside({2500, 0, 100}));
    CHECK(a.Below({0, 0, 100 - Arena::kBelow - 1}));
    CHECK_FALSE(a.Below({0, 0, 100 - Arena::kBelow + 1}));
    CHECK(a.HasPlayer({500, 500, 120}));
    CHECK_FALSE(a.HasPlayer({500, 500, -1000}));  // fell under the arena
    CHECK_FALSE(a.HasPlayer({5000, 0, 100}));
    CHECK_FALSE(MakeArena(nullptr, 0).valid);
    CHECK_FALSE(MakeArena(nullptr, 0).Inside({0, 0, 0}));
}

TEST_CASE("Arena: an enemy outside the area is brought back after the wait, not before") {
    Arena a = Square();
    Watch w;
    Sample s{{3000, 0, 100}, {0, 0, 100}, true};
    CHECK(SecondsUntil(w, a, s, 60) == static_cast<int>(Watch::kOutsideSeconds));
    CHECK(w.Rescues() == 1);
}

TEST_CASE("Arena: below the floor counts like outside") {
    Arena a = Square();
    Watch w;
    Sample s{{200, 0, -900}, {0, 0, 100}, true};  // over the lava, under the arena floor
    CHECK(Run(w, a, s, 25) == Reason::Below);
}

TEST_CASE("Arena: coming back inside restarts the outside wait") {
    Arena a = Square();
    Watch w;
    Sample out{{3000, 0, 100}, {0, 0, 100}, true};
    Sample in{{500, 0, 100}, {0, 0, 100}, true};
    CHECK(Run(w, a, out, 15) == Reason::None);
    CHECK(Run(w, a, in, 1) == Reason::None);
    CHECK(Run(w, a, out, 15) == Reason::None);  // 15 + 15 but not in one stretch
    CHECK(Run(w, a, out, 5) == Reason::Outside);
}

TEST_CASE("Arena: an enemy fighting near the player is never stuck") {
    Arena a = Square();
    Watch w;
    Sample s{{600, 0, 100}, {0, 0, 100}, false};  // even with the path check saying no
    CHECK(Run(w, a, s, 300) == Reason::None);
}

TEST_CASE("Arena: far, still and not getting closer counts after the stuck wait") {
    // The area is big enough here that the enemy is inside it but far from the player.
    const Vec3 pts[] = {{-3000, 0, 0}, {3000, 0, 0}};
    Arena a = MakeArena(pts, 2);
    Watch w;
    Sample s{{2500, 0, 0}, {-500, 0, 0}, true};
    REQUIRE(a.Inside(s.pos));
    CHECK(SecondsUntil(w, a, s, 60) == static_cast<int>(Watch::kStuckSeconds));
}

TEST_CASE("Arena: far and moving counts only when the game says it can't reach the player") {
    const Vec3 pts[] = {{-3000, 0, 0}, {3000, 0, 0}};
    Arena a = MakeArena(pts, 2);
    Watch walking, blocked;
    // Walks back and forth along y (more than kStill each second) at the same distance from the player.
    for (int i = 0; i < 60; ++i) {
        float y = (i % 2) ? 400.f : -400.f;
        Sample s{{2500, y, 0}, {-500, 0, 0}, true};
        CHECK(walking.Step(s, a, 1.0) == Reason::None);
    }
    int at = -1;
    for (int i = 1; i <= 60 && at < 0; ++i) {
        float y = (i % 2) ? 400.f : -400.f;
        Sample s{{2500, y, 0}, {-500, 0, 0}, false};  // pacing along the wall, no path to the player
        if (blocked.Step(s, a, 1.0) == Reason::NoProgress) at = i;
    }
    CHECK(at == static_cast<int>(Watch::kStuckSeconds));
}

TEST_CASE("Arena: getting closer restarts the stuck wait") {
    const Vec3 pts[] = {{-4000, 0, 0}, {4000, 0, 0}};
    Arena a = MakeArena(pts, 2);
    Watch w;
    Sample s{{3500, 0, 0}, {-500, 0, 0}, true};
    CHECK(Run(w, a, s, 25) == Reason::None);
    s.pos.x = 3000;  // 500 closer than its best: progress
    CHECK(Run(w, a, s, 25) == Reason::None);
    CHECK(Run(w, a, s, 10) == Reason::NoProgress);
}

TEST_CASE("Arena: a long hitch counts as at most kMaxStep") {
    Arena a = Square();
    Watch w;
    Sample s{{3000, 0, 100}, {0, 0, 100}, true};
    CHECK(w.Step(s, a, 0.0) == Reason::None);
    CHECK(w.Step(s, a, 500.0) == Reason::None);
    CHECK(w.OutsideFor() == doctest::Approx(Watch::kMaxStep));
}

TEST_CASE("Arena: at most kMaxRescues bring-backs, then one give-up report") {
    Arena a = Square();
    Watch w;
    Sample s{{3000, 0, 100}, {0, 0, 100}, true};
    for (int i = 0; i < Watch::kMaxRescues; ++i) CHECK(Run(w, a, s, 25) == Reason::Outside);
    CHECK(w.GaveUp());
    CHECK(Run(w, a, s, 25) == Reason::GaveUp);
    CHECK(Run(w, a, s, 200) == Reason::None);
    CHECK(w.Rescues() == Watch::kMaxRescues);
}

TEST_CASE("Arena: shorter test waits") {
    Arena a = Square();
    Watch w;
    w.outsideSeconds = 8;
    Sample s{{3000, 0, 100}, {0, 0, 100}, true};
    CHECK(SecondsUntil(w, a, s, 60) == 8);
}

TEST_CASE("Arena: destination is a spawn point near the player, not on top of them") {
    Arena a = Square();
    const Vec3 pts[] = {{-1000, -1000, 100}, {1000, -1000, 100}, {1000, 1000, 100}, {-1000, 1000, 300}};
    // Player right on the first spawn point: that one is too close, the next ones are ~2000 / ~2800 away.
    int i = PickDestination(pts, 4, {-1000, -1000, 100}, a);
    CHECK(i == 1);  // 2000 away at the player's height wins over the ledge at the same distance
    // Player in the middle: all ~1414 away; the ledge one is 200 higher, so one of the floor ones.
    i = PickDestination(pts, 4, {0, 0, 100}, a);
    CHECK(i >= 0);
    CHECK(i != 3);
    // Prefers about kIdealFromPlayer away.
    const Vec3 line[] = {{100, 0, 0}, {800, 0, 0}, {2000, 0, 0}};
    Arena b = MakeArena(line, 3);
    CHECK(PickDestination(line, 3, {0, 0, 0}, b) == 1);
}

TEST_CASE("Arena: all spawn points close to the player: the farthest one") {
    const Vec3 pts[] = {{100, 0, 0}, {250, 0, 0}, {-50, 0, 0}};
    Arena a = MakeArena(pts, 3);
    CHECK(PickDestination(pts, 3, {0, 0, 0}, a) == 1);
    CHECK(PickDestination(pts, 0, {0, 0, 0}, a) == -1);
}
