#pragma once
// Probe for the pause menu opening without its rows flickering (menu/native.cpp, "No row flicker as a list opens").
// Inactive unless the flag file DS2Fix_pausetest holds "delay=<s>" at launch (the file's other contents are the pause
// menu test modes of menu/native.cpp, read by tools/pausetest.ps1 and restarttest.ps1; those leave this probe off).
// Then it deletes the flag file, waits for gameplay plus <s> seconds (default 5) and opens and closes the pause menu 7
// times with Esc (input::Send, like a real keyboard). Each time, from the first draw of the movie after DS2Fix set the
// list up, it logs 10 draws in a row (game thread, right before each draw):
//   "PauseTest: open <k> draw <d>: [1] y 256.0 a 100 v 1 'Resume' [2] ... pending <n>"
// (per row clip: _y, _alpha, _visible, the label text; pending = redraws the list or a row still has queued), then
// "PauseTest: open <k>: PASS ..." or "PauseTest: open <k>: FAIL <why>". A flicker is any row of the list that moves,
// fades, shows / hides or changes its text after the first draw, or a row that is not fully shown with its label at
// the first draw (hidden, transparent, empty, or the SWF's placeholder "textField" / CLIK's "Empty"). The line also
// says how many draws the movie had before the game set its list up (rows hidden by DS2Fix meanwhile).
// Each opening also checks the list DS2Fix set up (menu::native::GetPauseInfo), with all of DS2Fix's rows (openings
// 1, 4..7), without Photo mode (2) and without Restart and Photo mode (3) (menu::native::SetTestDrop): 6..8 rows with
// the game's five, in order (Resume, Restart, Photo mode, the game's rows, Mod Settings, Quit), each row's label and
// what choosing it does (a game row its own index; Restart the game's Quit, Photo mode its Resume, Mod Settings its
// Options), every row at its height and ending inside the frame, the frame inside the 720 px stage, no unused row clip
// shown, the list not scrolling and Resume selected; that the game's calls into movies reach DS2Fix before each Esc
// (gfx::FiltersOn) and the rows came at the game's ShowDialog. Regression checks for the pause menu without DS2Fix's
// rows (2026-12-02): before opening 6 a fault inside one of DS2Fix's own movie calls is simulated and caught outside it
// (gfx::TestOwnCallFault: the game's calls must still reach DS2Fix and the rows come at ShowDialog); for opening 7 the
// game's calls are hidden from DS2Fix (gfx::TestFiltersOff, the bug itself) and the rows must be added at the list's
// draw instead (menu::native's fallback, "pause rows added there"; Restart left out there). After the seventh:
// "PauseTest: RESULT PASS|FAIL <n> of 7 openings steady with correct rows".
// Needs: a save in gameplay and the game window in the foreground or a test session. Nothing is chosen in the menu.
#include <string>

namespace pausetest {
// After menu::native. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace pausetest
