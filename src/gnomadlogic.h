#pragma once
// GnoMAD letter fix (src/fixes/gnomad.cpp): when to hand over the Gnomad scythe. Pure, unit tested.

namespace gnomadlogic {
// What the fix reads from the game. Objective status: -1 = quest / objective not found, 0 locked, 1 active,
// 2 completed. heldScythe / scytheInGift: -1 = unknown (not readable).
struct State {
    int findStatus = -1;     // Z1SQ15_obj1_find_gnomes: the four statues
    int mailboxStatus = -1;  // Z1SQ15_obj2_visit_a_mailbox: completed by the scythe's own onAttach
    int heldScythe = -1;     // Gnomad scythes in the inventory
    int scytheInGift = -1;   // Gnomad scythes still waiting in the Serpent Tome's gifts
};

// The reward is lost: all four statues found, the scythe never reached the player (its onAttach would have
// completed the mailbox objective), none held and none waiting in a gift. Anything unknown: no.
inline bool RewardLost(const State& s) {
    return s.findStatus == 2 && (s.mailboxStatus == 0 || s.mailboxStatus == 1) && s.heldScythe == 0 &&
           s.scytheInGift == 0;
}

// The state has to stay "lost" for a while before the fix acts: right after the fourth statue the game adds the
// gift on a later timer tick, so a single look could come between the two.
struct Watch {
    double lostFor = 0;  // seconds the reward has looked lost in a row
    bool done = false;   // acted (once per player object)

    // dt: seconds since the last look. True when the fix should give the scythe now.
    bool Step(const State& s, double dt, double needed = 10.0) {
        if (done) return false;
        if (!RewardLost(s)) {
            lostFor = 0;
            return false;
        }
        lostFor += dt;
        if (lostFor < needed) return false;
        done = true;
        return true;
    }
};
}  // namespace gnomadlogic
