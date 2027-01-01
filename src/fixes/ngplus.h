#pragma once
// New Game Plus again after an NG+ run: the end-game pop-up ("start New Game Plus?") after the final boss is offered
// for a save that is already NG+ too, so a finished NG+ run can start another one, with the game's own NG+ carry-over
// and scaling (it has one NG+ step: a second run plays like the first NG+). Vanilla shows it only after a first run.
// See ngplus.cpp; decision in src/ngpluslogic.h.

namespace fixes::ngplus {
void Install();

// F2 Testing toggle until confirmed (on by default; off = the game's own end-game check).
bool Enabled();
void SetEnabled(bool on);

// How much harder this run is: 0 in the first two, 1 in the third ... 5 from the seventh on (ngpluslogic.h). Game thread.
int Step();
void ForceRun(int run);  // test only: as if this were run N; 0 = the save's own

// For the in-game check. Any thread.
int Answers();  // times the end-game handler was told "not NG+" on an NG+ save this session
}  // namespace fixes::ngplus
