#pragma once
// Dialogue line skip: Space skips dialogue lines again after a talk that ended at its topic choice (a game bug: the
// dialog manager's "early topic wheel" flag stays on). Always on. See dialogskip.cpp.

namespace fixes::dialogskip {
void Install();
}  // namespace fixes::dialogskip
