#pragma once
// Dialogue line skip: Space skips dialogue lines again after a talk that ended at its topic choice (a game bug: the
// dialog manager's "early topic wheel" flag stays on). Always on. See dialogskip.cpp.

namespace fixes::dialogskip {
void Install();
// Probes (dialogexittest): an NPC's line is still running with the topic wheel already up over it (the manager's early
// wheel flag, in a running dialog). The game ignores Back meanwhile. Game thread.
bool EarlyWheel();
}  // namespace fixes::dialogskip
