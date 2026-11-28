#pragma once
// Probe for the background-running test (tools/bgtest.ps1). Inactive unless the flag file DS2Fix_bgtest is in the
// game folder: then it deletes the flag file and logs a "BgTest:" sample line four times a second with what the game
// is doing (window active, pause count, world updates and simulated time, frames, presents, device resets, the
// player's position, skipped suspends). The script switches windows and sends keys; the DLL only measures. Flag file
// content "baseline": the game suspends itself on focus loss as it did before the fix (to show what the test sees).
#include <string>

namespace bgtest {
// After framelimiter and background. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace bgtest
