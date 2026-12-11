#pragma once
// The last 30 s before a problem report (always on, state changes only, next to no cost): keys and buttons pressed
// (the key / button and the game command bound to it; nothing typed into a text field, nothing while the F2 menu or a
// DS2Fix text prompt is open), Death's move states, screens and menus opening and closing, loading screens, travels
// (world / map area), gear selected and equipment changed, each with its time before the export. Kept in a ring of 256
// events in memory; written only into the report's summary.txt. Decisions and format in src/recentlogic.h.
#include <string>
#include <vector>

namespace diag::recent {
// After diag::traversal::Install (its tick reads Death's move state and hands it over with NoteMove).
void Install();
// Game thread: Death's move state this frame (the traversal log's reading; only on frames in gameplay).
void NoteMove(const char* state);
// The report block's lines (no heading), oldest first: the 30 s before `until` (timing::Seconds(); < 0 = now; the
// note prompt's opening, so the time spent typing doesn't push the moments before out). Any thread.
std::vector<std::string> ReportLines(double until = -1);
// "N.N us per frame over N frames" (the ring's own cost since startup), for the report.
std::string CostText();
// The cost since the last call, for the per-minute "Perf:" line ("ring N.NN us/frame").
std::string PerfText();
}  // namespace diag::recent
