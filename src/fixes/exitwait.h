#pragma once
// Close hang after a story video skip: the game's shutdown waits forever for Steam leaderboard lookups whose results
// can no longer arrive; DS2Fix ends that wait after 2 s. Always on (a hang fix). See exitwait.cpp.

namespace fixes::exitwait {
void Install();
}  // namespace fixes::exitwait
