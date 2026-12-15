#pragma once
// Probe for "right click leaves a conversation" (fixes/dialogexit.cpp). Inactive unless the flag file
// DS2Fix_dialogexittest is in the game folder at launch: then it deletes the flag file and, "delay=<s>" after the
// first gameplay frame (wall time, default 3; then in gameplay):
//   1. puts Death next to an NPC with the dev toolkit (goto= ~65 units in front of the spawn point, inside the interact
//      reach): Vulgrim (Z1_OS_05; with new stock his talk opens the shop at once: it is closed and he is talked to
//      again), then Tri-Stone's Muria, Thane and Alya (they walk around: one of them was at the spot in each run);
//      go=0: Death is already next to an NPC;
//   2. within 150 units, does what the interact key does (fixes::gun::test::Interact) every 3 s, at most 3 times,
//      until the conversation's topic choice is up for 0.5 s with no menu window over it (dialogexit::ConversationUp);
//      a shop / trainer window instead (transition screens don't count), or nothing: that window is closed (Esc) and the
//      NPC is talked to once more, then the next one; none left: SKIP;
//   3. 1.5 s after the options came up, a right mouse button press and release (input::Send): DS2Fix must turn it into
//      the conversation's Back (dialogexit::Backs) and the conversation must be gone, back in gameplay, within 10 s (a farewell line
//      may come first: 6.5 s).
//   Whatever the result, a menu or conversation still open is closed (Esc / E, up to 6 presses) before the RESULT line,
//   so the session's next steps find gameplay.
// "DialogExitTest: RESULT PASS|FAIL|SKIP ...". Options: "delay=<0-600>", "go=0", "timeout=<30-3600>" (default 900,
// from the launch). Needs the dev toolkit (DS2Fix_devtest) for the travel; its save guard covers the trip.
#include <string>

namespace dialogexittest {
// After dialogexit and devtools. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace dialogexittest
