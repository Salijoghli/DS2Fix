#pragma once
// Probe for the stuck-enemy fix in arena fights (src/fixes/arena.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_arenatest is in the game folder at launch: then it deletes the flag file and
// logs "ArenaTest:" lines:
//   1. waits (up to `wait` seconds of play, default 600) until Death is inside the area of a running fight: an
//      encounter spawned by a SpawnMonsterEventModule with at least one enemy alive, held for 3 s;
//   2. shortens the fix's waits to 8 s (outside) / 12 s (stuck), takes the enemy closest to Death and holds it
//      outside the fight's area (800 units beyond the area's edge, on the side away from the centre, at its own
//      height) with the game's Monster.warp every frame, as if it were stuck behind the arena wall;
//   3. stops holding as soon as the fix brings it back, waits 4 s and checks: on the fight's list (alive), inside the
//      area, not on top of Death (at least 300 units away). The fix's own "Arena:" lines in between show the
//      detection and the move.
//   "ArenaTest: RESULT PASS|FAIL|SKIP ..." at the end; SKIP when no fight comes up in time or the enemy leaves the
//   fight (killed, fell out of the world) during the hold. The fix's normal waits are restored afterwards.
// Needs: a save next to an arena fight; walk in (or let the session's input do it) so the fight starts, then keep
// Death inside it, ideally standing still with the cheats' god mode on so the fight doesn't end first. Flag file
// content "wait=<seconds>" sets how long to wait for a fight (30-3600); "done=1" starts only once the fight has spawned
// its last enemy (the game then empties its spawn point list; the fix keeps the points it saw: the case of a stuck
// last enemy). Each change of the counts is logged ("fight's spawn points: N in the game's list, M kept by DS2Fix").
// Zero cost without the flag file.
#include <string>

namespace arenatest {
// After the arena fix. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace arenatest
