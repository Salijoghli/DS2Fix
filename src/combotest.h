#pragma once
// Probe for the key combo modifier check (one section of a combined test session). Inactive unless the flag file
// DS2Fix_combotest is in the game folder at launch: then it deletes the flag file and, once Death has been in
// gameplay for 2 s (game window active, DS2Fix menu closed), runs the check itself and logs "ComboTest:" lines:
//   1. binds a temporary combo, Shift + J by default, on a free spare key (F13-F24; never saved to DS2Fix.ini, or
//      the player's own if they have that combo) and lets the modifier count as bound to an action of its own;
//   2. for the mode Wait, then Instant (the [KeyCombos] settings are not touched), sends four key sequences like a
//      real keyboard and records every key event that reaches the game after DS2Fix's filters:
//        tap    modifier down 60 ms, up
//        combo  modifier down, 50 ms, J down, 80 ms, J up, 50 ms, modifier up
//        hold   modifier down for the hold time + 300 ms, up
//        other  modifier down, 50 ms, K down, 50 ms, K up, 50 ms, modifier up (K is no combo)
//      and checks them: Wait: tap -> modifier pressed at the release; combo -> only the combo's spare key, never the
//      modifier; hold -> modifier pressed at the hold time, while still held; other -> modifier pressed right after
//      K. Instant: the modifier pressed at once every time, the combo's spare key with J. Every press is released.
//   3. removes the combo and logs "ComboTest: RESULT PASS|FAIL ..." (or SKIP if no spare key is free / input can't
//      be sent).
// DS2Fix's own "KeyCombos:" trace lines in between show each decision. The modifier's and J's / K's real actions in
// the game (if any are bound) do happen; the check only reads what reaches the game. Flag file content (optional,
// any order): "mod=Alt" (Shift, Ctrl or Alt), "key=J" (combo key), "other=K" (key names as in DS2Fix.ini).
// Zero cost without the flag file.
#include <string>

namespace combotest {
// After keybinds (keycombos must be installed: the probe adds its observer filter after DS2Fix's key filter).
void Install(const std::wstring& gameDir);
}  // namespace combotest
