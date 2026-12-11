#pragma once
// Traversal log (always on, a few microseconds a frame): one "Traversal:" line in DS2Fix.log per Death Grip / wall run /
// pole / ledge / fall / kill region state change, chains with a summary line, "BACKWARDS" and "after hook" marks;
// the problem report's summary.txt gets the last two minutes. Decisions in src/traversallogic.h; docs/development.md
// "Traversal log".
#include <string>
#include <vector>

namespace diag::traversal {
// Code switch: false = no tick listener, no lines, no report block (there is no setting; it costs next to nothing).
constexpr bool kEnabled = true;

// After fixes::framelimiter, fixes::gearscroll, fixes::padbinds and fixes::keybinds.
void Install();
// The report block: lines of the last two minutes (oldest first) and the open chain; empty if none. Any thread.
std::vector<std::string> ReportLines();
// "N.N us per frame over N frames" (the log's own cost), for the report.
std::string CostText();
}  // namespace diag::traversal
