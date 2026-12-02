#pragma once
// Carried-over special abilities in combat: logs when an ability on an equipped possessed weapon actually fires (the
// first 5 times per ability in detail, then a count per minute) and warns when one should have fired and didn't. See
// sacrificefire.cpp. Logging only: nothing in the game changes.
#include <string>
#include <vector>

namespace fixes::sacrificefire {
void Install();  // after fixes::sacrificescript

// ---- For the in-game check (sacrificetest.cpp fight phase). Game thread. ----
struct AbilityStats {
    std::string key, label;
    bool script = false;      // a script ability (its handlers are counted)
    bool watched = false;     // an enhancement to watch is known for it
    int fires = 0;            // its enhancement applied (session)
    int handlerCalls = 0;     // its stand-in's script handlers called (session)
    int hits = 0, crits = 0;  // player hits / crits while it was equipped (session)
};
bool Ready();                       // the hooks are in
std::vector<AbilityStats> Stats();  // every ability seen on an equipped possessed weapon this session
int Hits();                         // player hits seen (onHitVictim), session
int Crits();
}  // namespace fixes::sacrificefire
