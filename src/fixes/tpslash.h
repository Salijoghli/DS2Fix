#pragma once
#include <string>

namespace fixes::tpslash {
// Teleport Slash lands on the lock-on target when it is a target the skill accepts (see tpslash.cpp). Being tested:
// F2 Dev > Testing "Teleport Slash: lock-on target first", off by default until checked.
void Install();
bool Enabled();
void SetEnabled(bool on);
// Test only (dev toolkit tpland): which target of the last search the dash went to (nearest, health drop).
std::string TestLand();
// Test only (dev tpcast): notes the lock-on target, its health and the search count now (TestLand compares). Game thread.
std::string TestMark();
}  // namespace fixes::tpslash
