#pragma once
// In-game check for enemy level scaling (src/fixes/levelscaling.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_scalingtest is in the game folder at launch (it also installs the scaling while
// kAvailable is false; the ini stays ignored): then it deletes the flag file,
// forces the scaling on (mode and bosses as in the ini; DS2Fix.ini is not touched) and logs "ScalingTest:" lines for
// the next `count` enemies DS2Fix scales (default 5):
//   1. at the moment of the change: the enemy's level before and after, its attributes as the game computes them at
//      both levels (the game's own recompute, forced) for the stat table columns Health, Damage, Defense and
//      Resistance, the table's values at both levels (read with the game's own FloatTable lookup from the enemy's class
//      table) and the XP the game gives for it at both levels; each column must agree with the table
//      (scalinglogic::CheckAttr: exactly, or by the change between the levels when the class adds a constant);
//   2. the first frame after the change: health at the new maximum (at spawn: the game's init filled it; after
//      loading: DS2Fix raised it, a damaged enemy keeps its share);
//   3. two seconds later: the enemy still has the new level, its health is not above its (new) maximum, and its
//      attributes recompute to the same values (nothing put them back);
//   4. every boss DS2Fix had raised and the game then registered (registerBoss, boss scaling off): back at its own
//      level with health within its maximum ("ScalingTest: boss ... PASS|FAIL"; counted in the result).
//   "ScalingTest: RESULT PASS|FAIL|SKIP ..." at the end: PASS when every checked enemy passed, SKIP when no enemy was
//   scaled within `wait` seconds of play.
// Enemies that are already at or above Death's level are raised by `raise` levels anyway (default 3; "test raise" in
// the log), so the check works on any save; raise=0 tests only the real rule.
// Needs: a save in an area where enemies spawn (any combat area; walking into a fight or re-entering an area spawns
// them), and Death not killing them in the first two seconds. Flag file content (optional, one per line or space
// separated): "count=<1-20>", "raise=<0-10>", "wait=<30-3600 seconds>". Zero cost without the flag file.
#include <string>

namespace scalingtest {
// After levelscaling. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace scalingtest
