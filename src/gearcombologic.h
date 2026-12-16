#pragma once
// Gear switching by a held button (fixes/gearscroll.cpp, the Controller tab's "DS2Fix gear buttons": LB + D-pad): while
// the game's Wrath button (LB) is held, the two potion buttons (D-pad right / left) step through gear; alone they are
// the game's potions, at once. Decisions only, unit tested (tests/test_gearcombo.cpp).
//
// Each potion button's press belongs to one side from its first read until it is let go: to DS2Fix (a step, hidden from
// the game) when the Wrath button is down in the same read or was in the one before (the two let go / pressed within
// one read can't be told apart: never a potion then), else to the game. So letting go of the Wrath button first doesn't
// hand the rest of the press to the game (a potion), and pressing it while a potion button is already down steps nothing.
// Outside gameplay every new press is the game's (menus); a press DS2Fix took stays hidden until it is let go.
namespace gearcombo {
struct Press {
    bool down = false;   // as of the last read
    bool taken = false;  // DS2Fix's press: hidden from the game until it is let go
};
struct State {
    bool held = false;  // the Wrath button as of the last read
    Press next, prev;
};
struct Out {
    int step = 0;  // +1 next gear, -1 previous
    bool hideNext = false, hidePrev = false;
};

// One read of the pad: the Wrath button, the next / previous gear (potion) buttons, and whether a new press may be taken
// (the choice is on, gameplay).
inline Out Step(State& s, bool hold, bool next, bool prev, bool take) {
    const bool combo = take && (hold || s.held);
    auto one = [&](Press& p, bool down) {
        const bool pressed = down && !p.down;
        if (pressed) p.taken = combo;
        if (!down) p.taken = false;
        p.down = down;
        return pressed && p.taken;
    };
    Out o;
    if (one(s.next, next)) ++o.step;
    if (one(s.prev, prev)) --o.step;
    o.hideNext = s.next.taken;
    o.hidePrev = s.prev.taken;
    s.held = hold;
    return o;
}
}  // namespace gearcombo
