#pragma once
#include <cstdint>

namespace fixes::background {
// Keeps the game running while another window is active (always on). Code hook; run on the hook thread, first thing
// (a focus loss before it is in pauses the game until the window is active again; the tick lifts such a pause).
void Install();
// The window suspend's entry as found before hooking it (0 if not found). fixes::audio reads its sound manager call.
uintptr_t SuspendAddress();
// Whether the game's own focus-loss pause is on (its inactive flag): 1 / 0, -1 if not known. Any thread.
int GameFocusPause();
// Times DS2Fix lifted a focus-loss pause the game had taken before the hook was in.
uint32_t PausesLifted();
// Times the game asked to suspend itself (focus loss, minimize, window move) since startup. For the background test.
uint32_t SuspendsSkipped();
// Background test only (tools/bgtest.ps1 -Baseline): let the game suspend itself as it used to, to show what the test
// measures without the fix.
void SetTestLetGamePause(bool on);
}  // namespace fixes::background
