#pragma once
// Probes for three vanilla hang fixes (scriptfixlogic.h); each runs only with its flag file in the game folder at
// launch (deleted then), logs "ScriptFixTest: ..." lines and one "ScriptFixTest: RESULT <part> PASS|FAIL|SKIP ...".
// Options inside the flag file (key=value, one per line or space separated).
//
// DS2Fix_gearswaptest (#48 Phasewalker after Lilith, fixes/gearscroll.cpp). Watches only: logs the gear (radial slot,
//   equipped flag, the active one) whenever it changes, the swap and the refresh. RESULT gear PASS when a swap was
//   refreshed and the new item is equipped afterwards (and says whether it is the active gear); FAIL when the refresh
//   ran but the item isn't equipped; SKIP when no swap came within `wait` seconds (default 1800). "SHOT gearswap_after"
//   1 s after the refresh (the HUD's gear icon). Throwing a portal at the next Phasewalker portal is the real check.
//
// DS2Fix_scenestucktest (#19 a scene stuck at its end, fixes/cutsceneskip.cpp). After `delay` s of gameplay (default
//   3) the next main scene that ends is held at its end as if stuck (cutsceneskip::HoldNextSceneAtEnd). RESULT scene
//   PASS when DS2Fix finished it (about 5 s later) and its CinematicModule got a normal finish, and gameplay came back
//   within 15 s; FAIL when it stayed held 15 s or the module wasn't told; SKIP when no scene ended within `wait` s
//   (default 600). Start a scene with the dev toolkit (scene= / boss= / the Samael intro walk).
//
// DS2Fix_menustucktest (#18 an invisible menu holding the input, fixes/menustuck.cpp). After `delay` s of gameplay
//   (default 5), with the game window in front or a test session:
//   mode=sim (default): opens the character menu with its key, waits until it draws, then lets the fix see it as
//     drawing nothing (menustuck::TestSimulateHidden). PASS when the fix closed it and gameplay came back (the HUD
//     active window, not paused) within 8 s; FAIL otherwise; SKIP when the key opened nothing.
//   mode=race: tries the vanilla race: the character menu key, then the Chronicle menu key `gap` ms later, for each gap
//     in `gaps=0,30,60,100,150,250` (ms); after each try logs the windows and closes what is open with Esc. PASS when a
//     hidden menu came and the fix closed it back to gameplay; FAIL when a hidden menu stayed (or gameplay didn't come
//     back); SKIP "not reproduced" when every try ended normally.
//   "SHOT menustuck_<n>" lines after each try / step.
#include <string>

namespace scriptfixtest {
void Install(const std::wstring& gameDir);  // after the fixes it checks
}  // namespace scriptfixtest
