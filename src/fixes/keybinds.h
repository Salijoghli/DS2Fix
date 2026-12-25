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
// All of them (up to max, in the map's order), into out; the count.
int ContextInputs(int command, int context, int* out, int max);
// The commands with a binding (device 1 keyboard VK / 2 mouse map code, e.g. 0x19 / 0x1A the wheel) in a context, up
// to max, into out; the count, -1 if the input map isn't readable. Any thread.
int CommandsOn(int device, int key, int context, int* out, int max);
// Test probes only, game thread: replace a command's keys in one context as the Key Bindings screen does (the game's
// SetBinding; device 1 keyboard with a VK code, 2 mouse with the map's code, e.g. 0x16 middle). Not saved to
// controls.dcon by DS2Fix. False if the input map isn't readable.
bool TestSetBinding(int command, int context, int device, int key);
// Test probes only: save the bindings (controls.dcon) on the next game tick, the way DS2Fix does after a remap or a
// reset on the Key Bindings screen (the same flag their answers set). Saves: how many times DS2Fix saved them. Any thread.
void TestRequestSave();
void SetTestSaveEnabled(bool on);  // dev sw=keysave: off = saved only when the game is left through its menu (the game's way)
unsigned Saves();
// Bit n set: the command has its own entry for input context n.
unsigned BoundContexts(int command);
// The global holding the input owner (its +0x58 command map, +0x60 pad map); nullptr before Install found it.
void** InputOwnerGlobal();
}
