#pragma once
// Probe for the aerial attack camera check ([Camera] AerialFollow; one section of a combined test session).
// Inactive unless the flag file DS2Fix_jumptest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s, runs rounds of "jump, then air combo" itself and logs "JumpTest:" lines.
// Each round: set AerialFollow (game behaviour, then height held, alternating), wait 1 s, press Jump, at 0.2 s press
// the primary attack once (an air attack low over the ground: the hold starts there), from 0.35 s press Jump every
// 0.15 s until Death's move state is a double jump ("Jump - Double"; up to 1.4 s), wait for the double jump's top,
// then press the primary attack 6 times 0.25 s apart (mashing it while airborne continues the air combo), then wait
// 3 s for the fall, the landing and the camera easing back. The hold lasts while Death is in the air after an air
// attack, so the double jump takes him past the game's 95-unit air margin above the held height wherever it runs.
// Logged per round: the focus height range (Death), the camera look-at and rendered camera height ranges (relative to
// the start), how many frames the focus character was in an AirAttack move state / held, and every move state Death
// went through (name, flags, frames). Afterwards the ini value is restored and "JumpTest: RESULT PASS|FAIL|SKIP"
// is logged: PASS needs an aerial attack seen in every round, the hold active in the held rounds, the look-at rising
// at least 10 units less with the hold than without it, the look-at staying within 3 units of its take-off height
// while held (whatever Death's rise; the result names the "above-95 case" PASS when Death passed the game's 95-unit
// air margin above the held height, the case the first version missed, else SKIP with what to change), and the
// camera back on Death (look-at within 20 units of the focus) at the end of every round. Each round also logs
// Death's max rise and, for held rounds, his and the look-at's rise above take-off while held.
// Needs: Death standing on open, flat ground with headroom (no ledge, water or enemies close by), and the game
// window in the foreground. Jump and Primary Attack are pressed with their gameplay bindings from the input map
// (keyboard key or mouse button; Primary Attack is the left mouse button by default). Flag file content:
// "rounds=<n>" sets the number of round pairs (1-4, default 2), "delay=<s>" waits that much longer before starting,
// "jumpkey=0x.." / "attackkey=0x.." override the keys (Windows VK codes, 1 = left mouse button).
#include <string>

namespace jumptest {
// After camera and keybinds. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace jumptest
