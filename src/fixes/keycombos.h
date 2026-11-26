#pragma once
// Modifier key combos (Shift+1, Ctrl+Q, Alt+E) for the Key Bindings screen. See keycombos.cpp.
#include <string>

namespace fixes::keycombos {
// inputMap returns the game's input map (or nullptr); called on the game thread.
void Install(const void* (*inputMap)());
// Game thread, right before the game answers the key prompt (CallbackKeyRemapResponse): the prompt has its key.
void OnRemapResponse();
// Game thread, when the Key Bindings list is requested (after every remap and after Reset Keys): forgets combos
// whose spare key no action has any more.
void OnKeyBindingsList();
bool Any();
// Replaces the game's name of each spare key that holds a combo (in a list row or the prompt's key text) with the
// combo, e.g. "F13" -> "Shift + 1". Returns true if it changed anything.
bool RewriteKeyText(std::string& html);
}  // namespace fixes::keycombos
