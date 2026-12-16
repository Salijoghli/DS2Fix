#pragma once
// Controller bindings: one controller button per game action, put into the game's own pad input map ([Controller],
// the Controller tab's action rows, menu/modpage.cpp). See padbinds.cpp; decisions in padbindslogic.h.
#include "padbindslogic.h"

namespace fixes::padbinds {
void Install();  // after keybinds and gearscroll
void Reload();   // re-read [Controller] (menu)
// [Controller] Remap is on (and remapping is available, accessinput.h kRemapAvailable). Any thread.
bool On();
// The layout in use and on the Controller tab: the one set in DS2Fix.ini with remapping on, else the game's buttons
// with only the gear stepping moves (padbindslogic.h Shown / GearOnly). Any thread.
::padbinds::Layout Current();
// DS2Fix's gear stepping buttons ([Gear] ControllerNext / ControllerPrev as gearscroll has them). Any thread.
::padbinds::Gear GearButtons();
// Puts action a's row on button b (the action that had b gets a's old button; a gear stepping row moves the gear
// stepping too, padbindslogic.h Assign), writes [Controller] (and [Gear] ControllerNext / ControllerPrev) and applies
// it. False if refused (Start / Back, gear stepping onto a trigger) or the row can't be changed now (Changeable).
// Game thread.
bool Assign(int action, int button);
// DS2Fix's gear buttons (the Controller tab's "DS2Fix gear buttons" row): Buttons while [Gear] ControllerNext or
// ControllerPrev names a button, Hold while [Gear] ControllerHold is on without them, else Off. SetGear: Buttons = the
// potions' buttons (D-pad right / left) step through gear instead, Hold = they do while the Wrath button (LB) is held
// and stay the potions alone, Off = the game's (padbindslogic.h TurnGearOn / TurnGearOff). Game thread.
::padbinds::GearMode GearModeNow();
void SetGear(::padbinds::GearMode mode);
// Every action back on its default button ([Controller] action keys removed), gear stepping off. Game thread.
void Reset();
// The pr::Button the game's Use gear action (GAMEPLAY_GEAR_DISPLAY) is on right now: the layout's while it is in the
// game's map (remapping on, outside the menus), else RT. The Soul Splitter pad filter (gearscroll) follows it. Any thread.
int GearButton();
// The same for any action: the pr::Button it is on right now. Any thread.
int ButtonOf(int action);
// Action a's row can be changed: remapping is on, or the row is DS2Fix's gear stepping (with remapping off too).
// Any thread.
bool Changeable(int action);
// Action a's button is a gear stepping button: next (1) or previous (-1) gear, 0 if not. Any thread.
int GearStep(int action);
// Test sessions: the game's controller state has the wrath potion's action (GEAR_RIGHT, D-pad right) down right now, or
// the health potion's (GEAR_LEFT, D-pad left).
bool PotionDown(bool health = false);
bool WrathDown();  // test sessions: the same for the Wrath button's action (WRATH_DISPLAY, LB)
// Test sessions: the XInput button id each action slot of the game's pad map holds now (-1 if the map isn't found).
int SlotNow(int action);
}  // namespace fixes::padbinds
