#pragma once
// Modifier key combos (Shift+1, Ctrl+Q, Alt+E) for the Key Bindings screen. See keycombos.cpp.
#include <cstdint>
#include <string>

namespace fixes::keycombos {
// inputMap returns the game's input map (or nullptr); called on the game thread.
void Install(const void* (*inputMap)());
// Sets the fixed modifier handling again (every modifier with an action and combos waits, 50 ms) and logs it.
void Reload();
// Game thread, right before the game answers the key prompt (CallbackKeyRemapResponse): the prompt has its key.
void OnRemapResponse();
// Game thread, when the Key Bindings list is requested (after every remap and after Reset Keys): forgets combos
// whose spare key no action has any more.
void OnKeyBindingsList();
bool Any();
// Replaces the game's name of spare keys (in a list row or the prompt's key text) with the combo, e.g. "F13" ->
// "Shift + 1". The game has no name for F13-F24 on most layouts and shows "Unlocalizable_Key" for each of them, so
// the spare keys the text is known to show are passed in, in order: each replaces one such name (with its combo,
// or "F13" if it has none). Spare names the game could spell are replaced wherever they appear. True if changed.
bool RewriteKeyText(std::string& html, const int* spares, int count);
bool RewriteKeyText(std::string& html);
// Game thread: the spare key DS2Fix gave the current key prompt for a combo, 0 if the last key was a plain key.
int PromptSpare();
// True while the Key Bindings prompt waits for a key (from requestKeyRemapping until the game answers it). Nothing
// may send keys then: the prompt would take them (menuscroll's W / S -> arrow presses).
bool PromptOpen();
// The combo hook is in place (the Key Bindings prompt takes combos).
bool Enabled();
// Wait: how long a modifier is held back at most when no combo key comes (50 ms).
uint32_t HoldMs();

// Combo test (combotest.cpp). TestBegin: a temporary combo mod + vk (mod 1 Shift, 2 Ctrl, 3 Alt) that is never saved
// (or the player's own, if they have that combo), the modifier counted as bound to an action, and every modifier
// decision logged. Returns the combo's spare key (VK), 0 if no spare key is free. TestMode: the mode for every
// modifier, -1 = the player's settings, 0 Instant, 1 Wait. TestEnd undoes all of it.
int TestBegin(int mod, int vk);
void TestMode(int mode);
void TestEnd();
}  // namespace fixes::keycombos
