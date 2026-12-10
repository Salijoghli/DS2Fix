#pragma once
// Probe for the smooth keyboard movement check ([Movement] SmoothKeyboard; one section of a combined test session).
// Inactive unless the flag file DS2Fix_movetest is in the game folder at launch: then it deletes the flag file and,
// once Death has been in gameplay for 2 s, runs rounds of key presses itself and logs "MoveTest:" lines.
// Each round sets SmoothKeyboard (off = game behaviour, then on, alternating; fixed turn speed 480 deg/s), waits
// 1 s, then presses the keys bound to Move Forward / Move Right / Move Back: W (0.8 s), W+D (0.6 s), D (0.8 s),
// nothing (0.4 s), W (0.6 s), S (0.6 s, released together with W pressed: a reversal), nothing (0.5 s). Every read
// of the player's keyboard move stick is recorded (the keys' direction and the direction sent on to the game), and
// a timeline of both (heading in degrees: 0 = forward, 90 = right, 180 = back) is logged about every 50 ms and at
// every change. Afterwards the ini value is restored and "MoveTest: RESULT PASS|FAIL|SKIP" is logged.
// PASS needs, in every round: the stick read throughout; zero sent on every read with no key down (stops at once);
// the first read after a press from rest, and the reversal W -> S, sent unchanged. Off rounds: every read sent
// unchanged. On rounds: the two 45 degree turns (W -> W+D -> D) eased, reaching the keys' direction after
// 45 / 480 s = 94 ms (0.5x to 1.5x, plus 50 ms), always between the old and the new direction, at the keys' length.
// Needs: Death standing on open, flat ground with about 5 m free ahead and to the right (no ledge, water, ladder or
// enemies), the game's keyboard bindings for Move Forward / Back / Right (read from the input map), keyboard and
// mouse as the active input (no controller in use), the game window in the foreground or a test session, and nobody touching the
// keyboard during the check (about 6 s per round). Flag file content "rounds=<n>" sets the number of off/on round
// pairs (1-3, default 1).
#include <string>

namespace movetest {
// After keybinds and keymove. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace movetest
