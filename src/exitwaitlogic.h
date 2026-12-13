#pragma once
// Close hang after a leaderboard request (src/fixes/exitwait.cpp): when the game's shutdown stops waiting for its
// Steam leaderboard manager. Pure, unit tested.
//
// At close the game waits `while (manager busy) Sleep(100)` for its leaderboard lookups, but nothing delivers their
// Steam results any more (SteamAPI_RunCallbacks runs only in the main loop), so a close while one is in flight waits
// forever. The wait is cut short once it has lasted kLimit.

namespace exitwaitlogic {

// Seconds the shutdown may wait for a busy leaderboard manager before it goes on without the results.
constexpr double kLimit = 2.0;

struct Wait {
    double start = -1;  // when the busy wait began (seconds), < 0 = not waiting

    // busy: the manager's busy check just returned true; now: seconds (any monotonic clock). True = end the wait now.
    bool Step(bool busy, double now) {
        if (!busy) {
            start = -1;
            return false;
        }
        if (start < 0) start = now;
        return now - start >= kLimit;
    }
};

}  // namespace exitwaitlogic
