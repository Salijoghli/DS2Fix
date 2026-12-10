#pragma once
// New Game Plus again after an NG+ run: the end-game pop-up ("start New Game Plus?") after the final boss is offered
// for a save that is already NG+ too, so a finished NG+ run can start another one, with the game's own NG+ carry-over
// and scaling (it has one NG+ step: a second run plays like the first NG+). Vanilla shows it only after a first run.
// See ngplus.cpp; decision in src/ngpluslogic.h.

namespace fixes::ngplus {
void Install();

// F2 Testing toggle until the user has checked it in game (on by default; off = the game's own end-game check).
bool Enabled();
void SetEnabled(bool on);

// For the in-game check (src/ngplustest.cpp). Any thread.
int Answers();  // times the end-game handler was told "not NG+" on an NG+ save this session
}  // namespace fixes::ngplus
