#pragma once
#include <cstdint>

namespace fixes::background {
// Keeps the game running while another window is active (always on). Code hook; run on the hook thread.
void Install();
// Times the game asked to suspend itself (focus loss, minimize, window move) since startup. For the background test.
uint32_t SuspendsSkipped();
// Background test only (tools/bgtest.ps1 -Baseline): let the game suspend itself as it used to, to show what the test
// measures without the fix.
void SetTestLetGamePause(bool on);
}  // namespace fixes::background
