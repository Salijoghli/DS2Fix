#pragma once

namespace fixes::keybinds {
void Install();
// The game's input owner (global 0x141FF71A0: +0x58 the keyboard map, +0x60 the pad map), nullptr if not found.
// Any thread.
void* InputOwner();
// The keyboard / mouse key (Windows VK code) bound to a GameplayCommandId (first binding found, any context), 0 if
// none or the input map isn't readable. Any thread (plain reads under SEH).
int BoundKey(int command);
// The keyboard key or mouse button bound to a GameplayCommandId in the gameplay context (input context 0, the one
// that applies on foot; context 1 is the menus, where e.g. Primary Attack is Enter), as a Windows VK code: mouse
// buttons come back as VK_LBUTTON / VK_RBUTTON / VK_MBUTTON. 0 if none (or only a mouse axis / the wheel), or the input
// map isn't readable. For the test probes, which press the key the way a player would. Any thread.
int GameplayInput(int command);
// The same for another input context (as the game looks it up: the action's entry for that context, or its only entry
// if that is context 0, which applies everywhere). Contexts: 0 gameplay, 1 menus, 2 riding Despair, 3 constructs,
// 4 swimming, 6 aiming / firing.
int ContextInput(int command, int context);
// Bit n set: the command has its own entry for input context n.
unsigned BoundContexts(int command);
}
