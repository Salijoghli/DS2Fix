#pragma once
// Probe for the ride skip (fixes/cutsceneskip.cpp, rides; ridelist.h). Inactive unless the flag file DS2Fix_ridetest
// is in the game folder at launch: then it deletes the flag file and switches the ride skip on (off without it until
// confirmed in game). Default: it waits for a ride (the griffon flight in Z3_AO_03, after Cutscene 15.1), presses
// Space 3 s after the player is on board, and logs "RideTest:" lines every 2 s (distance flown, rider on board, the
// scene playing) until the player is off the griffon: PASS when the jump landed at the ride's skipTo and the player
// got off through the level script's dismount (the ride's own end) within 60 s; FAIL otherwise. Flag file content
// "manual": the skip is only switched on (press Space / Esc yourself), the log lines are the same.
#include <string>

namespace ridetest {
// After cutsceneskip. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace ridetest
