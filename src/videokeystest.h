#pragma once
// Probe for the keys in story videos (the new game / NG+ opening video; cutscenelogic::VideoKeys, cutsceneskip.cpp).
// Inactive unless the flag file DS2Fix_videokeystest is in the game folder at launch: then it deletes it and logs
// "VideoKeysTest:" lines. A save that opens with the story video; the session taps Continue at the title.
// During the one video it runs phases, each a mode and a list of keys pressed one at a time (0.15 s, then 1.5 s
// watched: the skip prompt shown, a skip, the video ended, the pause menu) with one line and a "SHOT p<n>_<mode>_<key>"
// line per key. Modes: vanilla = the game's own (none of DS2Fix's scene input), on = DS2Fix's keys, both as a dry run
// (a skip, the game's or DS2Fix's, is logged and the prompt taken down; the video goes on), real = DS2Fix's keys for
// real (its skip ends the video), gamereal = the game's own for real (DS2Fix's keys off). Before a key the prompt is taken down, except for a key written ~key (pressed while
// it is up). Keys: esc, w, enter, space, click, pada, padb, padstart (pad keys need DS2Fix_padtest at launch).
// Content: phases=<mode>:<key>,<key>...;<mode>:...   default on:esc,w,~enter;real:space
// "VideoKeysTest: RESULT PASS|FAIL|SKIP": the on / real phases checked (Esc, W, a fresh Enter, pad A / Start show the
// prompt and skip nothing; Enter / pad B on the prompt, Space and a click skip); vanilla is logged only.
#include <string>

namespace videokeystest {
void Install(const std::wstring& gameDir);  // after the cutscene skip
}  // namespace videokeystest
