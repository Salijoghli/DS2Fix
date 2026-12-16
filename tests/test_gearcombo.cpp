// Gear switching by the held Wrath button + the potion buttons (gearcombologic.h): every press order.
#include <doctest/doctest.h>

#include "gearcombologic.h"

using namespace gearcombo;

namespace {
// The pad over time: feeds reads to Step and keeps what the game saw and the gear steps.
struct Pad {
    State s;
    int steps = 0, healthPresses = 0, wrathPresses = 0;  // presses the game got (prev = health, next = wrath potion)
    bool gameNext = false, gamePrev = false;
    bool play = true;
    Pad& Read(bool hold, bool next, bool prev) {
        Out o = Step(s, hold, next, prev, play);
        const bool n = next && !o.hideNext, p = prev && !o.hidePrev;
        wrathPresses += n && !gameNext;
        healthPresses += p && !gamePrev;
        gameNext = n, gamePrev = p;
        steps += o.step;
        return *this;
    }
    int Potions() const { return healthPresses + wrathPresses; }
};
}  // namespace

TEST_CASE("gear combo: a potion button alone is the game's at once, no gear step") {
    Pad p;
    p.Read(false, true, false);
    CHECK(p.wrathPresses == 1);  // in the very read of the press
    p.Read(false, true, false).Read(false, false, false);
    p.Read(false, false, true).Read(false, false, false);
    CHECK(p.wrathPresses == 1);
    CHECK(p.healthPresses == 1);
    CHECK(p.steps == 0);
}

TEST_CASE("gear combo: the held button, then a potion button: one step, the game sees nothing") {
    Pad p;
    p.Read(true, false, false).Read(true, true, false).Read(true, true, false).Read(true, false, false);
    CHECK(p.steps == 1);
    p.Read(true, false, true).Read(true, false, false);
    CHECK(p.steps == 0);
    p.Read(true, true, false).Read(true, false, false).Read(true, true, false).Read(true, false, false);
    CHECK(p.steps == 2);  // one per press while it stays held
    p.Read(false, false, false);
    CHECK(p.Potions() == 0);
}

TEST_CASE("gear combo: the held button let go first: the rest of the press stays hidden") {
    Pad p;
    p.Read(true, false, false).Read(true, true, false).Read(false, true, false).Read(false, true, false);
    CHECK(p.Potions() == 0);
    p.Read(false, false, false);
    CHECK(p.steps == 1);
    CHECK(p.Potions() == 0);
    p.Read(false, true, false);  // the next press alone is a potion again
    CHECK(p.wrathPresses == 1);
    CHECK(p.steps == 1);
}

TEST_CASE("gear combo: both pressed, or one let go as the other is pressed, within one read: never a potion") {
    Pad both;
    both.Read(true, true, false).Read(true, true, false).Read(false, false, false);
    CHECK(both.steps == 1);
    CHECK(both.Potions() == 0);
    Pad swap;
    swap.Read(true, false, false).Read(false, false, true).Read(false, false, true).Read(false, false, false);
    CHECK(swap.steps == -1);
    CHECK(swap.Potions() == 0);
    Pad late;  // a read later it is a press of its own
    late.Read(true, false, false).Read(false, false, false).Read(false, false, true);
    CHECK(late.steps == 0);
    CHECK(late.healthPresses == 1);
}

TEST_CASE("gear combo: a potion button already down when the held button comes: the game keeps it, no step") {
    Pad p;
    p.Read(false, true, false).Read(true, true, false).Read(true, true, false);
    CHECK(p.steps == 0);
    CHECK(p.wrathPresses == 1);  // one press, not two
    p.Read(true, false, false).Read(true, true, false);
    CHECK(p.steps == 1);
    CHECK(p.wrathPresses == 1);
}

TEST_CASE("gear combo: the two potion buttons are followed apart") {
    Pad p;
    p.Read(false, false, true).Read(true, false, true).Read(true, true, true).Read(false, true, false);
    CHECK(p.healthPresses == 1);
    CHECK(p.wrathPresses == 0);
    CHECK(p.steps == 1);
    Pad same;  // both at once cancel out
    same.Read(true, true, true);
    CHECK(same.steps == 0);
    CHECK(same.Potions() == 0);
}

TEST_CASE("gear combo: menus get the buttons; a press goes on as it began across a menu") {
    Pad p;
    p.play = false;
    p.Read(true, true, false);
    CHECK(p.steps == 0);
    CHECK(p.wrathPresses == 1);
    p.play = true;
    p.Read(true, true, false);  // back in gameplay, still down: the game's
    CHECK(p.steps == 0);
    CHECK(p.wrathPresses == 1);
    p.Read(true, false, false).Read(true, true, false);
    CHECK(p.steps == 1);
    p.play = false;
    p.Read(true, true, false).Read(false, true, false);  // a menu opened: not a new press for it
    CHECK(p.wrathPresses == 1);
}
