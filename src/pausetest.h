#pragma once
// Probe for the pause menu opening without its rows flickering (menu/native.cpp, "No row flicker as a list opens").
// Inactive unless the flag file DS2Fix_pausetest holds "delay=<s>" at launch (the file's other contents are the pause
// menu test modes of menu/native.cpp, read by tools/pausetest.ps1 and restarttest.ps1; those leave this probe off).
// Then it deletes the flag file, waits for gameplay plus <s> seconds (default 5) and opens and closes the pause menu 5
// times with Esc (SendInput, like a real keyboard). Each time, from the first draw of the movie after DS2Fix set the
// list up, it logs 10 draws in a row (game thread, right before each draw):
//   "PauseTest: open <k> draw <d>: [1] y 256.0 a 100 v 1 'Resume' [2] ... pending <n>"
// (per row clip: _y, _alpha, _visible, the label text; pending = redraws the list or a row still has queued), then
// "PauseTest: open <k>: PASS ..." or "PauseTest: open <k>: FAIL <why>". A flicker is any row of the list that moves,
// fades, shows / hides or changes its text after the first draw, or a row that is not fully shown with its label at
// the first draw (hidden, transparent, empty, or the SWF's placeholder "textField" / CLIK's "Empty"). The line also
// says how many draws the movie had before the game set its list up (rows hidden by DS2Fix meanwhile). After the
// fifth: "PauseTest: RESULT PASS|FAIL <n> of 5 openings steady".
// Needs: a save in gameplay and the game window in the foreground. Nothing is chosen in the menu.
#include <string>

namespace pausetest {
// After menu::native. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace pausetest
