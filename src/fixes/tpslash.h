#pragma once

namespace fixes::tpslash {
// Teleport Slash lands on the lock-on target when it is a target the skill accepts (see tpslash.cpp). Being tested:
// F2 Dev > Testing "Teleport Slash: lock-on target first", on by default.
void Install();
bool Enabled();
void SetEnabled(bool on);
}  // namespace fixes::tpslash
