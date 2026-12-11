#pragma once
// Middle click with Soul Splitter selected (gearscroll.cpp): who gets it. DS2Fix uses Soul Splitter only when the
// game's own gear button would use the active gear; otherwise the click goes to the game, which does what the
// current situation does with the gear button. Pure logic, unit tested (tests/test_splitterclick.cpp).

namespace splitterclick {
enum Pass : int {
    kTake = 0,     // free state: the click uses Soul Splitter
    kHookTarget,   // a Deathgrip target in reach: the game's contextual Deathgrip wins
    kNoGearState,  // the move state doesn't allow gear (its own transition handles the button)
    kCarrying,     // Death carries something on an attach point (bomb ball, held bomb, lantern, stone, pickup gun):
                   // the game throws / uses it with the gear button, even in a state that allows gear
    kEnemyTarget,  // the gear under Soul Splitter is Deathgrip and its target record holds a creature (set, not
                   // validated as a contextual grab point): the game's Deathgrip pulls to it
    kCount
};

// The Deathgrip gear's target record (type, 0 = none; target-valid flag) as an enemy target for the gear under Soul
// Splitter. The game's GhostHookConditional (the contextual Deathgrip of any gear) pulls only with both set; a
// creature in reach fills the type but leaves the flag clear (the Swarm's phantoms: type 4, valid 0). The active gear
// Deathgrip itself still pulls to such a target, so with Deathgrip under Soul Splitter the target counts.
inline bool EnemyTarget(int recordType, bool valid, bool deathgripUnder) {
    return deathgripUnder && recordType != 0 && !valid;
}

// stateAllowsGear: 1 the move state allows gear, 0 it doesn't, -1 unknown. carrying: the game's isCarrying.
// hookTarget: a contextual Deathgrip target (type and valid set). enemyTarget: EnemyTarget() above.
inline Pass Decide(int stateAllowsGear, bool carrying, bool hookTarget, bool carryWins, bool enemyTarget = false) {
    if (carryWins && carrying) return kCarrying;
    if (stateAllowsGear == 0) return kNoGearState;
    if (hookTarget) return kHookTarget;
    if (enemyTarget) return kEnemyTarget;
    return kTake;
}

// The controller's gear button (the right trigger; the game's pad map has no other layout) with Soul Splitter
// selected. The pad has no middle click, and RT reached the game, whose gear-button handler DS2Fix holds back while
// Soul Splitter is selected (or which used the real gear under it): a controller never split (0.7 report "Soul
// Splitter: nothing works"). Each XInput read of RT goes through PadStep: a press (down edge) DS2Fix may take (take:
// Soul Splitter selected on the body you control, gameplay, not riding, no aim up; pass: Decide() above) uses Soul
// Splitter as a taken middle click does; the trigger then reads 0 to the game until it is released. Any other press,
// and a press already held when the selection began, reaches the game unchanged.
struct PadGear {
    bool last = false;    // the button was down last frame
    bool hidden = false;  // the current press was taken for Soul Splitter
};
struct PadStepOut {
    bool hide = false;  // clear the down byte this frame
    bool use = false;   // this frame's press uses Soul Splitter
    bool passed = false;  // this frame's press goes to the game while Soul Splitter is selected (pass != kTake)
};
inline PadStepOut PadStep(PadGear& s, bool down, bool on, bool take, int pass) {
    PadStepOut out;
    if (down && !s.last) {
        s.hidden = on && take && pass == kTake;
        out.use = s.hidden;
        out.passed = on && take && pass != kTake;
    }
    if (!down) s.hidden = false;
    s.last = down;
    out.hide = down && s.hidden;
    return out;
}
}  // namespace splitterclick
