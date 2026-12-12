#pragma once
// Probe for the jump camera hold (fixes/camera.cpp; one section of a combined test session).
// Inactive unless the flag file DS2Fix_jumptest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s, turns the hold on (put back afterwards) and runs eight
// rounds itself, logging "JumpTest:" lines:
//  1. Space jump: Jump only.
//  2. Space jump attack: Jump, then the primary attack at 0.25 s.
//  3. Weapon air combo: Jump, then from 0.2 s six attack presses 0.25 s apart (primary; every third one the secondary
//     attack, GAMEPLAY_POWERATTACK, when it has a key).
//  4. Slam: Jump, then the secondary attack at 0.3 s and three more times 0.25 s apart (a heavy secondary weapon's
//     "Heavy - Air Slam" on the first press, a light melee one's "Melee - Air Combo 4 - Fall": Death is driven down
//     to the ground; the camera must stay still all the way down, in one hold). SKIP with the reason when the
//     secondary weapon is a gun.
//  5. Primary, primary, jump (0.35 s apart): a ground combo's jump finisher (flip kick / launch); held in one hold
//     from take-off to landing (no AirAttack state needed).
//  6. Secondary, secondary, jump (0.45 s apart): the same with the secondary weapon (SKIP without its key).
//  7. Two rolls (evade key, 0.9 s apart): must never hold the camera (PASS = no hold at all; no rise needed).
//  8. Aim, pause, resume: holds the aim key (GAMEPLAY_AIMMODE), samples the rendered camera at 1 s, presses Esc (pause
//     menu), samples at 2.0 and 2.6 s, Esc again, samples at 3.6 s, lets go (SHOT aimpause_before / _paused /
//     _paused2 / _resumed). PASS = the view behind the pause menu within 0.5 units / 0.1 degrees of before.
// Before each round it waits 1.2 s with Death on the ground; a round ends 0.6 s after the hold and its release ease
// are over (at least 1 s, at most 8 s). Measured is the rendered gameplay camera, the matrix the game draws with:
// while the camera is held, its height and pitch against the camera at take-off, next to what the game's own matrix
// did in the same frames. Each round logs Death's rise, the held updates / matrices, the game's and the rendered
// camera's up/down and pitch change, the sideways follow, the correction left at the end, and every move state Death
// went through (name, flags, frames), and for the 0.5 s after each landing how far the rendered camera moved against
// the last held one (the catch-up) next to the game's own camera, and the largest one-frame step of the rendered
// camera in the 1.5 s after landing (FAIL from 3 units / 1 deg: the catch-up must not step). "JumpTest: RESULT PASS|FAIL|SKIP": PASS needs, in every round, the hold acting
// (5+ held matrices), the rendered camera within 2 units and 0.5 degrees of take-off while held, and back on the
// game's camera (correction under 0.5 / 0.05 deg) after landing. A round is SKIP when Death rose less than 20 units
// (no jump came out), in rounds 2-4 no AirAttack move state showed up, or in round 4 no slam move state (no
// secondary key, or the secondary weapon isn't a heavy one). Rounds 4-6 also FAIL when the hold started over or
// ended mid-air; round 7 FAILs on any hold (SKIP when no roll / evade move state showed up). Held matrices that the
// hold turned toward Death to keep him in the picture (KeepInFrame) don't count as pitch changes; they are logged. Phase changes of the first 20 holds of every session are logged too.
// Nothing is pressed while the game isn't in gameplay (pause menu, Mod Settings, other menus, scenes, loading) or the
// F2 menu is open: the round in progress is dropped and runs again after 2 s back in gameplay ("JumpTest: paused").
// Needs: Death standing on open, flat ground with headroom (no ledge, water or enemies close by), and the game
// window in the foreground or a test session (the game may be in the background). Keys come from the gameplay bindings (keyboard key or mouse button; Primary Attack is the
// left mouse button by default). Flag file content: "rounds=<n>" repeats the eight rounds n times (1-4, default 1),
// "delay=<s>" waits that much longer before starting, "jumpkey=0x.." / "attackkey=0x.." / "weaponkey=0x.." /
// "evadekey=0x.." override the keys (Windows VK codes, 1 = left mouse button, 2 = right), "shot=<s>" sets how often a
// "JumpTest: SHOT r<round>_<nn> t=<s> held|easing|free" line is logged through each round as a screenshot cue
// (default 0.2 s, 0 = none). While recording, every
// hold phase change is logged ("Camera: jump hold: ...") with the move state's name and flags.
#include <string>

namespace jumptest {
// After camera and keybinds. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace jumptest
