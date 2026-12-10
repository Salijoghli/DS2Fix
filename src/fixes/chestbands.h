#pragma once
// Chest loot bands: from Death's level 21 on, small / medium / large chests roll the rarity odds of their own 17-20
// band. In the shipped tables the 21-25, 26-28 and 29-30 bands are copies of the 1-9, 10-16 and 17-20 ones, so late
// chests fell back to early-game odds (a medium chest at 21-25: mostly Common). Item level, modifiers, gilt and the
// enemy tables stay as they are. The loaded tables are changed in memory (no game file, no save). See chestbands.cpp;
// decision in src/chestbandslogic.h.
#include <string>
#include <vector>

namespace fixes::chestbands {
void Install();

// F2 Testing toggle until the user has confirmed it (on by default; off = the shipped bands, put back in memory).
bool Enabled();
void SetEnabled(bool on);

// For the in-game check (src/chestbandstest.cpp). Game thread only.
struct TableState {
    std::string name;
    bool found = false;    // the table is loaded
    bool applied = false;  // the change is in memory now
    std::string error;     // why it was left alone ("" = fine)
    std::vector<std::string> now;      // what each level 0..31 rolls now (chestbandslogic::Describe, with ids)
    std::vector<std::string> vanilla;  // the same before the change (empty until the table was first seen)
};
std::vector<TableState> Inspect();
int Applied();  // tables changed in memory now
}  // namespace fixes::chestbands
