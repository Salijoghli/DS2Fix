#pragma once
// Probe for [HUD] BossName (fixes/enemyinfo.cpp). Needs a boss fight: a save before a boss, then e.g.
// `goto=Z1_MD1_Rm09` (the Drenchfort's Gharn arena) or `goto=Z1_MD2_Rm17` with the dev toolkit (F2 Dev command line or
// DS2Fix_devtest), or the Crucible's boss waves; the boss only spawns where the save hasn't beaten it yet.
// Inactive unless the flag file DS2Fix_enemyinfotest is in the game folder at launch: then it deletes the flag file
// and, once Death has been in gameplay with the HUD up for 2 s (plus "delay=<s>"), runs two phases with in-memory
// overrides (DS2Fix.ini is not written; HideAll held off, BossHealth = Auto):
//   game  BossName = Game, 6 s: the name label must stay hidden.
//   boss  BossName = Top: start the boss fight (its health bar shows); ends 10 s after the name first showed, or after
//         "wait=<s>" (default 600).
// Every 0.5 s it logs what enemyinfo decided and what the HUD movie shows ("EnemyInfoTest:" lines: boss registered /
// alive, boss bar shown and its bounds, name, label text / y / textWidth read back, its text format read back (font,
// size, colour), glyph check). Each sample must match: label shown exactly while the boss bar is (and the boss alive),
// saying exactly the boss's name, in the reticle name's style (font $MenuFontMedium, colour #FF0000, size as set), in
// letters (glyph check), at the top unless the bar is there, never overlapping the bar. "EnemyInfoTest: SHOT
// boss_name" when the name first shows: the session script takes a screenshot (compare with the lock-on reticle's
// name). "EnemyInfoTest: RESULT PASS|FAIL|SKIP"; SKIP when no boss bar came within wait=, or no gameplay with the HUD
// within timeout= (default 600).
// Flag file content (optional, space or line separated): "delay=<0-3600>", "wait=<10-3600>", "timeout=<30-3600>",
// "boss=1": nothing (no override, no phase) until the boss manager has a live boss, then the phases as above with the
// fight already on (the regression launch: the Samael fight after its intro scene; BossName = Top needed for the boss
// state, the shipped value).
#include <string>

namespace enemyinfotest {
// After fixes::enemyinfo. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace enemyinfotest
