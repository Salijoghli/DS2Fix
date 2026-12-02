#include <doctest/doctest.h>

#include "balllogic.h"

using namespace balllogic;

namespace {
// A Drenchfort-like ball: out-of-area rule only.
Ball Statue() {
    Ball b;
    b.name = "statue";
    b.home = {0, 0, 1000};
    b.minZ = 300;
    b.maxFromHome = 6000;
    return b;
}

// The Shadow Helm bridge ball: trap around (0, 0), way out at (-500, 0), ledge above the trap.
Ball Bridge() {
    Ball b;
    b.name = "bridge";
    b.home = {250, 0, 768};
    b.minZ = -800;
    b.maxFromHome = 8000;
    b.stuck = Stuck::Zone;
    b.zone = Zone{{0, 0, 0}, 600, -200, 600};
    b.except = Zone{{-520, 0, 0}, 220, -200, 600};
    b.roomRadius = 3000;
    b.goals[0] = {-770, 0, 128};
    b.numGoals = 1;
    return b;
}

// An Abyssal Forge ball resting in a corridor: Death trying at it.
Ball Corridor() {
    Ball b;
    b.name = "corridor";
    b.home = {0, 0, 0};
    b.minZ = -900;
    b.maxFromHome = 6000;
    b.stuck = Stuck::NearDeath;
    b.goals[0] = {2000, 0, 0};
    b.numGoals = 1;
    return b;
}

Sample At(Vec3 ball, Vec3 death) {
    Sample s;
    s.ball = ball;
    s.death = death;
    s.haveDeath = true;
    return s;
}

bool Near(double t, double want) { return t >= want - 0.15 && t <= want + 0.15; }

// Steps 10 times a second for `seconds`; the second at which it acted, -1 if not.
double Run(Watch& w, const Ball& b, const Sample& s, double seconds, Action* got = nullptr) {
    for (int i = 1; i <= static_cast<int>(seconds * 10 + 0.5); ++i) {
        Action a = w.Step(b, s, 0.1);
        if (a != Action::None) {
            if (got) *got = a;
            return i / 10.0;
        }
    }
    return -1;
}
}  // namespace

TEST_CASE("Balls: a ball below its room goes back after 3 s of play") {
    Watch w;
    Ball b = Statue();
    Action a = Action::None;
    CHECK(Near(Run(w, b, At({0, 0, 0}, {3000, 0, 1000}), 10, &a), 3.0));
    CHECK(a == Action::OutOfArea);
    // Far horizontally counts the same.
    Watch w2;
    CHECK(Near(Run(w2, b, At({7000, 0, 1000}, {3000, 0, 1000}), 10), 3.0));
    // In its room: never.
    Watch w3;
    CHECK(Run(w3, b, At({500, 0, 1000}, {3000, 0, 1000}), 600) < 0);
}

TEST_CASE("Balls: the out-of-area wait holds in cutscenes, a carried ball restarts it") {
    Watch w;
    Ball b = Statue();
    Sample s = At({0, 0, 0}, {3000, 0, 1000});
    CHECK(Run(w, b, s, 2) < 0);
    Sample scene = s;
    scene.gameplay = false;
    CHECK(Run(w, b, scene, 60) < 0);  // never during a scene
    CHECK(w.outFor == doctest::Approx(2.0));
    CHECK(Run(w, b, s, 1.05) > 0);  // the wait went on where it was
    Sample carried = s;
    carried.carried = true;
    CHECK(Run(w, b, s, 2) < 0);
    CHECK(Run(w, b, carried, 30) < 0);  // in the player's hands: never
    CHECK(w.outFor == 0.0);
}

TEST_CASE("Balls: nothing while Death stands on the ball's spot") {
    Watch w;
    Ball b = Statue();
    CHECK(Run(w, b, At({0, 0, 0}, {0, 100, 1000}), 30) < 0);
    CHECK(Run(w, b, At({0, 0, 0}, {2000, 0, 1000}), 1) > 0);  // he stepped off: at once (the wait is long over)
}

TEST_CASE("Balls: a ball resting in the trap with Death in the room goes back after 60 s") {
    Watch w;
    Ball b = Bridge();
    Action a = Action::None;
    double t = Run(w, b, At({200, 50, 190}, {1600, 0, 392}), 120, &a);
    CHECK(Near(t, 60.1));  // the first sample sets where it came to rest
    CHECK(a == Action::Stuck);
}

TEST_CASE("Balls: the trap rule leaves a moving ball, the way out, its spot, a plate and an empty room alone") {
    Ball b = Bridge();
    {  // keeps moving (rolling, or riding the bridge as it turns): the rest starts over every time
        Watch w;
        for (int i = 0; i < 1200; ++i)
            CHECK(w.Step(b, At({-200.f + static_cast<float>(i % 2) * 100.f, 0, 190}, {1600, 0, 392}), 0.1) ==
                  Action::None);
    }
    {  // at the one-way gate: the player can push it through
        Watch w;
        CHECK(Run(w, b, At({-450, 0, 190}, {1600, 0, 392}), 600) < 0);
    }
    {  // on the ledge it starts on
        Watch w;
        CHECK(Run(w, b, At({250, 0, 768}, {1600, 0, 392}), 600) < 0);
    }
    {  // on the switch past the gate (solved)
        Watch w;
        CHECK(Run(w, b, At({-770, 0, 190}, {1600, 0, 392}), 600) < 0);
    }
    {  // Death elsewhere: not counted (and the rest counted so far is dropped)
        Watch w;
        CHECK(Run(w, b, At({200, 0, 190}, {9000, 0, 392}), 600) < 0);
    }
    {  // no player position: never
        Watch w;
        Sample s = At({200, 0, 190}, {1600, 0, 392});
        s.haveDeath = false;
        CHECK(Run(w, b, s, 600) < 0);
    }
}

TEST_CASE("Balls: Death trying at a still ball for 90 s in total") {
    Watch w;
    Ball b = Corridor();
    Vec3 ball{800, 0, 0};
    // 50 s next to it, 100 s away (doesn't count), 40 s next to it again.
    CHECK(Run(w, b, At(ball, {900, 0, 0}), 50) < 0);
    CHECK(Run(w, b, At(ball, {3000, 0, 0}), 100) < 0);
    Action a = Action::None;
    double t = Run(w, b, At(ball, {900, 0, 0}), 60, &a);
    CHECK(Near(t, 40.1));
    CHECK(a == Action::Stuck);
}

TEST_CASE("Balls: Death trying, but the ball moves, rests on a plate or on its spot, or is carried") {
    Ball b = Corridor();
    {  // pushed along: each move over 40 units restarts it
        Watch w;
        for (int i = 0; i < 2000; ++i)
            CHECK(w.Step(b, At({800.f + static_cast<float>(i % 2) * 60.f, 0, 0}, {900, 0, 0}), 0.1) == Action::None);
    }
    {  // a small wobble is still "resting"
        Watch w;
        Sample s1 = At({800, 0, 0}, {900, 0, 0}), s2 = At({820, 0, 0}, {900, 0, 0});
        bool acted = false;
        for (int i = 0; i < 950 && !acted; ++i) acted = w.Step(b, i % 2 ? s1 : s2, 0.1) != Action::None;
        CHECK(acted);
    }
    {  // on the plate: solved
        Watch w;
        CHECK(Run(w, b, At({2050, 0, 60}, {2100, 0, 0}), 600) < 0);
    }
    {  // on its spot
        Watch w;
        CHECK(Run(w, b, At({100, 0, 0}, {300, 0, 0}), 600) < 0);
    }
    {  // dragged / held
        Watch w;
        Sample s = At({800, 0, 0}, {900, 0, 0});
        s.carried = true;
        CHECK(Run(w, b, s, 600) < 0);
    }
}

TEST_CASE("Balls: a long gap between updates counts as at most half a second") {
    Watch w;
    Ball b = Statue();
    Sample s = At({0, 0, 0}, {3000, 0, 1000});
    CHECK(w.Step(b, s, 600.0) == Action::None);
    CHECK(w.outFor == doctest::Approx(0.5));
    CHECK(w.Step(b, s, -3.0) == Action::None);
    CHECK(w.outFor == doctest::Approx(0.5));
}

TEST_CASE("Balls: zones") {
    Zone z{{0, 0, 0}, 600, -200, 600};
    CHECK(z.Contains({0, 0, 0}));
    CHECK(z.Contains({599, 0, 599}));
    CHECK_FALSE(z.Contains({601, 0, 0}));
    CHECK_FALSE(z.Contains({0, 0, 700}));
    CHECK_FALSE(z.Contains({0, 0, -300}));
    CHECK_FALSE(Zone{}.Contains({0, 0, 0}));  // an empty zone holds nothing
}
