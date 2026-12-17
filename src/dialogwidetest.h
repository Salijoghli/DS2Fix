#pragma once
// Probe for the pause menu and the Yes / No popup on screens wider than 16:9 (dialogwidelogic.h, fixes/dialogwide.cpp).
// Inactive unless the flag file DS2Fix_dialogwidetest is in the game folder at launch (with DS2Fix_padtest: the menus are
// opened with the virtual pad): then it deletes the flag file and, "delay=<s>" of gameplay later (default 5), at the start
// size and at each "sizes=<w>x<h>,..." size (default 2560x1080,3840x1080,1920x1200; a size larger than the monitor becomes
// the largest of its shape that fits), changed live and never saved:
//   Start opens the pause menu; stick down and A open the "Restart from checkpoint" question; B answers No (nothing is
//   restarted); the pause menu is back (at the first two sizes also the game's own Quit question, answered No); B closes
//   it. The questions' box must be sized to their text (popuplogic.h). Each of the three is read back from its movie: the dialog's row
//   in the middle of the screen, the viewport the whole screen, the shade over the whole width, and at 16:9 and narrower
//   the game's own viewport with nothing drawn by DS2Fix.
// "DialogWideTest: SHOT dialog_<w>x<h>_<pause|popup|back|quit>", "DialogWideTest: RESULT PASS|FAIL|SKIP ...". Then the
// start size is back. ~14-19 s per size.
#include <string>

namespace dialogwidetest {
// After fixes::hud, fixes::resolution. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace dialogwidetest
