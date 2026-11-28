#pragma once

namespace fixes::gearscroll {
void Install();
void Reload();  // re-read settings (menu)

// For the horse test probe (horsetest.cpp).
bool Riding();           // the gear owner rides Despair (as last seen in gameplay)
bool InstantSelected();  // DS2Fix has instant gear (Soul Splitter) selected for middle click
void* Owner();           // the gear owner (the player), as captured from the game's getActiveGear calls
// Game thread: radial slot of the active gear (0 Redemption, 1 Deathgrip, 2 Interdiction / Soul Splitter,
// 3 Voidwalker), -1 none or other gear, -2 no live gear owner.
int ActiveRadialSlot();
}
