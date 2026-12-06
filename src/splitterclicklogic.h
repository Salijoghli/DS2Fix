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
    kCount
};

// stateAllowsGear: 1 the move state allows gear, 0 it doesn't, -1 unknown. carrying: the game's isCarrying.
inline Pass Decide(int stateAllowsGear, bool carrying, bool hookTarget, bool carryWins) {
    if (carryWins && carrying) return kCarrying;
    if (stateAllowsGear == 0) return kNoGearState;
    if (hookTarget) return kHookTarget;
    return kTake;
}
}  // namespace splitterclick
