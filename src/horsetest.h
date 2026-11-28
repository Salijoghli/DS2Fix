#pragma once
// Probe for the horse / Redemption check (one section of a combined test session). Inactive unless the flag file
// DS2Fix_horsetest is in the game folder at launch: then it deletes the flag file and, once Death is in gameplay,
// drives the check itself and logs "HorseTest:" lines:
//   1. summons Despair with the key bound to the game's Mount command (skipped if already riding; "RESULT SKIP" if
//      Despair doesn't come, e.g. indoors);
//   2. rolls the mouse wheel one notch up, down, down, up: Redemption must stay the active gear and DS2Fix must not
//      select Soul Splitter (before the fix the loop could reach it and swallow the next middle click);
//   3. fires Redemption N times with middle click (80 ms press, 0.7 s apart, above the gun's 0.333 s cooldown) and
//      counts the shots from the HUD ammo pips (the game's GunPips_SetAmmo calls), then N one-frame clicks (pressed
//      for a single frame: shows whether a very short click is lost at the current frame rate);
//   4. dismounts with the same key and logs "HorseTest: RESULT PASS|FAIL ...".
// Flag file content "shots=<n>" sets N (1-5, default 4). Zero cost without the flag file.
#include <string>

namespace horsetest {
// After gearscroll and keybinds (it reads their state). Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace horsetest
