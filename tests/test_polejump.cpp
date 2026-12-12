#include <doctest/doctest.h>

#include <cmath>

#include "polejumplogic.h"

using namespace polejumplogic;

namespace {
In Frame(double now, bool down, bool prev, float x = 0, float y = 0, int quadrant = 0) {
    In in;
    in.onPole = true;
    in.now = now;
    in.jumpDown = down;
    in.jumpPrevDown = prev;
    in.stickX = x;
    in.stickY = y;
    in.quadrant = quadrant;
    return in;
}
}  // namespace

TEST_CASE("polejump: Jump with the stick at rest feeds the away stick while held in the window") {
    State s;
    Out o = Step(s, Frame(1.0, true, false));
    CHECK(o.press);
    CHECK(o.feed);
    CHECK(o.blockClimb);  // the fed stick must not climb
    o = Step(s, Frame(1.1, true, true));
    CHECK(o.feed);
    CHECK(o.blockClimb);
    o = Step(s, Frame(1.3, true, true));  // past the window
    CHECK_FALSE(o.feed);
    CHECK_FALSE(o.blockClimb);
}

TEST_CASE("polejump: letting go of Jump or moving the stick ends the feed") {
    State s;
    Step(s, Frame(1.0, true, false));
    Out o = Step(s, Frame(1.03, false, true));
    CHECK_FALSE(o.feed);
    o = Step(s, Frame(1.06, true, false));  // a new press feeds again
    CHECK(o.feed);
    o = Step(s, Frame(1.09, true, true, 0.f, -1.f, 0));  // the player takes the stick: his own direction
    CHECK_FALSE(o.feed);
    CHECK_FALSE(o.blockClimb);  // quadrant 0 (toward the pole): the game's move
}

TEST_CASE("polejump: stick away + Jump blocks the climb; other directions keep the game's moves") {
    State s;
    Out o = Step(s, Frame(2.0, true, false, 0.f, -1.f, kAway));
    CHECK(o.press);
    CHECK_FALSE(o.feed);
    CHECK(o.blockClimb);
    o = Step(s, Frame(2.2, true, true, 0.f, -1.f, kAway));
    CHECK(o.blockClimb);
    o = Step(s, Frame(2.3, true, true, 0.f, -1.f, kAway));
    CHECK_FALSE(o.blockClimb);  // window over: holding the stick climbs again
    State t;
    CHECK_FALSE(Step(t, Frame(3.0, true, false, 1.f, 0.f, 1)).blockClimb);  // side jump direction
    CHECK_FALSE(Step(t, Frame(3.1, true, true, 1.f, 0.f, 2)).blockClimb);
    CHECK_FALSE(Step(t, Frame(3.2, false, true, 0.f, -1.f, 0)).blockClimb);
}

TEST_CASE("polejump: a real stick away keeps its sideways part (the lean's wall run off a pole wins)") {
    // Z0_CF_Rm04 pillar beside a wall, camera 260: stick left = quadrant 3; held, it leans (LeanLeft) and Jump
    // wall-runs. Only the climb (vertical) may be hidden, never the sideways part.
    State s;
    Out o = Step(s, Frame(1.0, true, false, -1.f, 0.f, kAway));
    CHECK(o.blockClimb);
    CHECK_FALSE(o.blockSide);
    CHECK_FALSE(o.feed);
    o = Step(s, Frame(1.1, true, true, -1.f, 0.f, kAway));
    CHECK_FALSE(o.blockSide);
    State t;  // A off: nothing at all
    In off = Frame(2.0, true, false, -1.f, 0.f, kAway);
    off.helpA = false;
    o = Step(t, off);
    CHECK_FALSE(o.blockClimb);
    CHECK_FALSE(o.blockSide);
}

TEST_CASE("polejump: the fed stick is hidden whole (no lean, no climb)") {
    State s;
    Out o = Step(s, Frame(1.0, true, false));
    CHECK(o.feed);
    CHECK(o.blockClimb);
    CHECK(o.blockSide);
    o = Step(s, Frame(1.03, false, true));  // released: nothing blocked
    CHECK_FALSE(o.blockSide);
}

TEST_CASE("polejump: the stick alone (no Jump) is never touched") {
    State s;
    for (int i = 0; i < 30; ++i) {
        Out o = Step(s, Frame(4.0 + i / 30.0, false, false, 0.f, -1.f, kAway));
        CHECK_FALSE(o.feed);
        CHECK_FALSE(o.blockClimb);
        CHECK_FALSE(o.press);
    }
}

TEST_CASE("polejump: holding Jump onto the pole is not a press; off the pole nothing happens") {
    State s;
    Out o = Step(s, Frame(5.0, true, true));  // Jump held from before the catch
    CHECK_FALSE(o.press);
    CHECK_FALSE(o.feed);
    In off = Frame(5.1, true, false);
    off.onPole = false;
    o = Step(s, off);
    CHECK_FALSE(o.press);
    CHECK_FALSE(o.feed);
    CHECK_FALSE(o.blockClimb);
}

TEST_CASE("polejump: the switches") {
    State s;
    In in = Frame(6.0, true, false);
    in.helpB = false;
    Out o = Step(s, in);
    CHECK_FALSE(o.feed);
    CHECK_FALSE(o.blockClimb);
    State t;
    In away = Frame(7.0, true, false, 0.f, -1.f, kAway);
    away.helpA = false;
    CHECK_FALSE(Step(t, away).blockClimb);
    // B without A: the fed stick still blocks the climb (else the fed stick would climb)
    State u;
    In b = Frame(8.0, true, false);
    b.helpA = false;
    o = Step(u, b);
    CHECK(o.feed);
    CHECK(o.blockClimb);
}

TEST_CASE("polejump: the away stick points behind Death in the camera's basis") {
    const float right[3] = {1, 0, 0}, fwd[3] = {0, 1, 0};
    float x = 0, y = 0;
    const float facingFwd[3] = {0, 1, 0};  // Death faces along the camera's forward
    REQUIRE(AwayStick(facingFwd, right, fwd, x, y));
    CHECK(x == doctest::Approx(0));
    CHECK(y == doctest::Approx(-1));
    const float facingRight[3] = {0.6f, 0.8f, 0};
    REQUIRE(AwayStick(facingRight, right, fwd, x, y));
    CHECK(x == doctest::Approx(-0.6f));
    CHECK(y == doctest::Approx(-0.8f));
    CHECK(std::sqrt(x * x + y * y) == doctest::Approx(1));
    const float up[3] = {0, 0, 1};  // facing straight up: no horizontal direction
    CHECK_FALSE(AwayStick(up, right, fwd, x, y));
}

TEST_CASE("polejump: a camera axis made horizontal") {
    const float tilted[3] = {0.f, 0.6f, -0.8f};  // looking down at Death
    float out[3];
    REQUIRE(Horizontal(tilted, out));
    CHECK(out[0] == doctest::Approx(0));
    CHECK(out[1] == doctest::Approx(1));
    CHECK(out[2] == 0);
    const float down[3] = {0, 0, -1};
    CHECK_FALSE(Horizontal(down, out));
}

TEST_CASE("polejump: a stick held away before Jump (already climbing) keeps the game's move") {
    State s;
    Step(s, Frame(1.0, false, false));                     // at rest
    Step(s, Frame(1.02, false, false, 0.f, -1.f, kAway));   // stick away: the game climbs
    Step(s, Frame(1.30, false, false, 0.f, -1.f, kAway));
    Out o = Step(s, Frame(1.52, true, false, 0.f, -1.f, kAway));  // Jump 0.5 s later
    CHECK(o.press);
    CHECK_FALSE(o.blockClimb);  // 2026-12-12: blocking here only stopped the climb for 0.25 s, no jump
    State t;  // one frame of stick before the press already climbs (2026-12-12: 16 ms -> no JumpBack): the game's move
    Step(t, Frame(2.0, false, false));
    Step(t, Frame(2.016, false, false, 0.f, -1.f, kAway));
    CHECK_FALSE(Step(t, Frame(2.033, true, false, 0.f, -1.f, kAway)).blockClimb);
    State t2;  // stick and Jump in the same frame: blocked, the JumpBack fires
    Step(t2, Frame(2.5, false, false));
    CHECK(Step(t2, Frame(2.516, true, false, 0.f, -1.f, kAway)).blockClimb);
    State u;  // Jump first, the stick after it within the window
    Step(u, Frame(3.0, true, false));
    CHECK(Step(u, Frame(3.1, true, true, 0.f, -1.f, kAway)).blockClimb);
    State v;  // a custom lead (dev)
    Step(v, Frame(4.0, false, false, 0.f, -1.f, kAway));
    In in = Frame(4.2, true, false, 0.f, -1.f, kAway);
    in.lead = 0.3;
    CHECK(Step(v, in).blockClimb);
    State w;  // stick back to rest and away again: the new push counts
    Step(w, Frame(5.0, false, false, 0.f, -1.f, kAway));
    Step(w, Frame(5.5, false, false));
    CHECK(Step(w, Frame(5.55, true, false, 0.f, -1.f, kAway)).blockClimb);
}
