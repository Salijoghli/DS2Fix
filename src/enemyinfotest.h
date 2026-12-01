#pragma once
// Probe for [HUD] BossName / BossLevel (fixes/enemyinfo.cpp). Needs a boss fight: a save before a boss, then e.g.
// `goto=Z1_MD1_Rm09` (the Drenchfort's Gharn arena) or `goto=Z1_MD2_Rm17` with the dev toolkit (F2 Dev command line or
// DS2Fix_devtest), or the Crucible's boss waves; the boss only spawns where the save hasn't beaten it yet.
// Inactive unless the flag file DS2Fix_enemyinfotest is in the game folder at launch: then it deletes the flag file
// and, once Death has been in gameplay with the HUD up for 2 s (plus "delay=<s>"), runs these phases with in-memory
// overrides (DS2Fix.ini is not written):
//   game        BossName = Game, BossLevel = Game, 6 s: the name label must stay hidden.
//   boss        BossName = Top, BossLevel = Looking. Start the boss fight (its health bar shows), keep the boss in the
//               middle of the screen, turn the camera away from it, lock on. Ends 2 s after the name was shown both
//               with the level (looking) and without it (looked away), or after "wait=<s>" (default 600).
//   never       BossLevel = Never, 15 s: no level.
//   game level  BossLevel = Game, 20 s: the level exactly while locked on (the boss reticle on screen).
// Every 0.5 s it logs what enemyinfo decided and what the HUD movie shows ("EnemyInfoTest:" lines: boss registered /
// alive, boss bar shown and its bounds, name, level, angle off the middle, label text / y read back, its textWidth,
// font, glyph check, the boss reticle's visible / opacity). Each sample must match: label shown exactly while the boss
// bar is (and the boss alive), saying "Name" or "Name  Lv N", in a font that passed the glyph check (letters, not
// boxes), at the top unless the bar is there, never overlapping the bar; the camera matrix read. "EnemyInfoTest: SHOT
// <name>" when a case first shows (boss_level, boss_nolevel, boss_locked, boss_never): the session script takes a
// screenshot. "EnemyInfoTest: RESULT PASS|FAIL|SKIP"; SKIP when no boss bar came within wait=, or no gameplay with the
// HUD within timeout= (default 600).
// Flag file content (optional, space or line separated): "delay=<0-600>", "wait=<10-3600>", "timeout=<30-3600>".
#include <string>

namespace enemyinfotest {
// After fixes::enemyinfo. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace enemyinfotest
