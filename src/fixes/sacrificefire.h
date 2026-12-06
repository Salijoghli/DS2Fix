#pragma once
// Carried-over special abilities in combat: logs per ability whether its trigger was met and whether it then fired
// (the first 5 in detail, then counts per minute) and warns when one should have fired and didn't. See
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
    int triggerCalls = 0;     // script: calls of its trigger handler (onHitVictim / onKilled)
    int triggerMet = 0;       // script: of those, the ones in which the script did something (its condition passed)
};
bool Ready();                       // the hooks are in
std::vector<AbilityStats> Stats();  // every ability seen on an equipped possessed weapon this session
int Hits();                         // player hits seen (onHitVictim), session
int Crits();
}  // namespace fixes::sacrificefire
