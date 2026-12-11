#pragma once
// Controller bindings: one controller button per game action, put into the game's own pad input map ([Controller],
// the Controller tab's action rows, menu/modpage.cpp). See padbinds.cpp; decisions in padbindslogic.h.
#include "padbindslogic.h"

namespace fixes::padbinds {
void Install();  // after keybinds and gearscroll
void Reload();   // re-read [Controller] (menu)
// [Controller] Remap is on (and remapping is available, accessinput.h kRemapAvailable). Any thread.
bool On();
// The layout as set (DS2Fix.ini), whether it is applied or not. Any thread.
::padbinds::Layout Current();
// The buttons DS2Fix's gear stepping takes in gameplay, as pr::Button bits (gearscroll). Any thread.
unsigned Reserved();
// Puts action a on button b (the action that had b gets a's old button), writes [Controller] and applies it. False if
// refused (Start / Back / a gear stepping button) or remapping is off. Game thread.
bool Assign(int action, int button);
// Every action back on its default button ([Controller] action keys removed). Game thread.
void Reset();
// The pr::Button the game's Use gear action (GAMEPLAY_GEAR_DISPLAY) is on right now: the layout's while it is in the
// game's map (remapping on, outside the menus), else RT. The Soul Splitter pad filter (gearscroll) follows it. Any thread.
int GearButton();
// Action a's row can be changed: remapping is on and its button isn't one DS2Fix's gear stepping takes. Any thread.
bool Changeable(int action);
// Action a's button is a gear stepping button: next (1) or previous (-1) gear, 0 if not. Any thread.
int GearStep(int action);
// Test sessions: the XInput button id each action slot of the game's pad map holds now (-1 if the map isn't found).
int SlotNow(int action);
}  // namespace fixes::padbinds
