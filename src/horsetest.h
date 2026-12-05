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
//   4. ends aim mode (a tap of the aim key, checked: the aim camera stops), gets off with the same key (pressed only
//      while riding, up to 3 tries), checks the riding flag stays off for 1.5 s and that a jump lifts Death, and logs
//      "HorseTest: RESULT PASS|FAIL ..." (FAIL while still riding; the line says whether the jump worked).
// Flag file content "shots=<n>" sets N (1-5, default 4); "delay=<s>" waits that much gameplay first; "aim=1" adds two
// rounds before the dismount while aiming (aim key held 0.4 s, then let go: the game's aim toggle stays on): N shots
// with the game's own aim camera on the horse (F2 Dev > Testing "Horse: the game's aim camera" on), then N with
// DS2Fix's horse aim (off: the riding view's distance and FOV, the game's over-the-shoulder offset), each with the aim
// camera's side / distance / FOV, the view and aim ray pitch and "SHOT horse_aim_<game|ds2fix>" / "..._fired" lines for
// screenshots (the shot count comes from the ammo, which a shot into Despair still uses: the pictures tell where the
// shots go). The switch is put back afterwards.
// Zero cost without the flag file.
#include <string>

namespace horsetest {
// After gearscroll and keybinds (it reads their state). Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace horsetest
