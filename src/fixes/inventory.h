#pragma once
// Inventory size: more slots in Death's gear containers (weapons, armor pieces, talismans).
//
// The game caps each of the seven gear categories at 21 items (one 3 x 7 screen): Death's script sets the
// container's NumSlots to 21, and an item only goes in while count < NumSlots (Item::canAddTo). DS2Fix answers
// that check with a fixed 42 instead (3 more rows of 7), so pickups, merchant purchases and rewards fit until 42.
// The grid scrolls to the extra rows (itemhelp shows its scroll indicator and lets the wheel scroll it).
//
// The game data is not changed: NumSlots stays 21 in memory and in the save. A save simply holds more items in a
// category; the game's own loader takes every saved item without a slot check. Without DS2Fix such a save still
// loads with all its items, but a category above 21 takes nothing new (loot stays on the ground, as when the bag
// is full) until it is back below 21.
namespace fixes::inventory {
void Install();
void Reload();  // no-op (the size is fixed); only until the old settings row is gone

// DS2Fix's slots per gear category (42), and the slots a container with this NumSlots may use.
int Slots();
int EffectiveSlots(int numSlots);
// Whether both hooks are in, and how often the game's check was answered "fits" only because of DS2Fix.
bool Installed();
unsigned RaisedCount();
}  // namespace fixes::inventory
