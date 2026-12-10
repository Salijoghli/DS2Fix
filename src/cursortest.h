#pragma once
// Mouse cursor check (one section of a combined test session). Inactive unless the flag file DS2Fix_cursortest is in
// the game folder at launch: then it deletes the flag file and, once Death has been in gameplay for 2 s (plus
// "delay=<s>" from the flag file), goes through these sections with real input (SendInput), logging "CursorTest:" lines:
//   count       3 s of gameplay, then the ShowCursor count must be -1 (hidden) and its range since startup within
//               [-2, 1] (the game's do-while loops used to drift it by one a frame; the hook keeps [-1, 0])
//   inventory   Character Menu key, check, Esc
//   alttab      Alt+Tab away from gameplay (the game's hide must not take the cursor away over its window: its
//               ShowCursor count must stay >= 0 while another window is active), Alt+Tab back
//   menualttab  Character Menu key, Alt+Tab away and back, check, Esc
//   map         Chronicle Menu key (if bound), check, Esc
//   pause       Esc (pause menu), check, Esc
//   f2          Character Menu key, check, DS2Fix menu opened (the Windows cursor must be hidden, the menu draws its
//               own), closed with its key, check (the game's menu must have its cursor again), Esc
//   radial      the radial menu key (Gear Display, Tab), check, Esc
//   countend    3 s of gameplay again, count check as in "count" (after all the menus, F2 and Alt+Tab)
// A check moves the mouse a little (as a player looking for the pointer does), then logs the cursor state (GetCursorInfo
// flags and shape, the game thread's ShowCursor count, the game's own decision) and fails if the cursor is hidden while
// a menu needs it (cursorlogic::Problem) or the count's range since startup left [-2, 1]. At the end
// "CursorTest: ShowCursor count range <min>..<max> (within -2..1|OUT OF -2..1), <n> corrections" and
// "CursorTest: RESULT PASS|FAIL|SKIP": PASS needs no failed check and the count, inventory, f2 and countend sections
// run; a section whose menu never came up is skipped (logged).
// Needs: the game window in the foreground and another window to Alt+Tab to (the only probe that does: it switches
// windows for real, so it SKIPs in a test session with the game in the background; run it while nobody uses the PC).
#include <string>

namespace cursortest {
// After the fixes. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace cursortest
