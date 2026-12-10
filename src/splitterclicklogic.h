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
}  // namespace splitterclick
