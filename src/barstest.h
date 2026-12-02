#pragma once
// Probe for the black bars settings (src/fixes/blackbars.cpp). Inactive unless the flag file DS2Fix_barstest is in the
// game folder at launch: then it deletes the flag file and, after `delay` seconds of gameplay (default 5), runs parts,
// each for one bar set (cutscene or lock-on) from one source:
//   forced  the probe switches the camera's flag of each set on itself, as the game's scenes and lock-on camera do
//           (the game's own update slides the bars in and its own draw draws them); `force=0` leaves this out
//   lockon  the probe holds the key bound to Focus (lock-on) until the lock-on bars came in (needs an enemy in reach;
//           SKIP when none came in 4 s); `lockon=0` leaves this out
//   scene   any cutscene bars the game switches on during `watch` seconds after that (default 90 when the flag file
//           has dev toolkit lines, else 0): every other line of the flag file (goto=, pos=, scene=, wait=, ...) is
//           queued to the dev toolkit after the lock-on part, so `goto=<region>` + `scene=<name>` plays a scene
// Each part: until the bars are fully in, then the game's draw (the in-memory override "show", whatever the settings
// say), then hidden (override "hide"), each sampled for 0.5 s and held `hold` seconds (default 3) after a
// "BarsTest: SHOT bars_<set>_<source>_<game|hidden>" line for the session's screenshot. Every 0.25 s a line with the
// camera's flag, amount and kept bar height against blackbarslogic::BarHeight, the draws drawn / kept from the game and
// the viewport; at the end of each phase the back buffer's top rows (as far as the expected bar reaches, middle half
// of the width) against the middle of the picture: black with the game's bars, the scene without (a dark top band
// there is logged as WARN: a dark scene, or nothing rendered under the bars).
// A part passes when the game drew the bars with the expected height and, hidden, drew none and kept height 0.
// "BarsTest: RESULT PASS|FAIL|SKIP" at the end; the settings in DS2Fix.ini are never written.
#include <string>

namespace barstest {
// After fixes::blackbars and the dev toolkit. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace barstest
