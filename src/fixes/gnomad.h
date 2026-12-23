#pragma once
// GnoMAD (known bug #53): gives the Gnomad scythe when all four gnome statues were found but the Serpent Tome letter
// came without it. Always on. See gnomad.cpp.

namespace fixes::gnomad {
void Install();

// For the in-game check, game thread only. -1 = unknown / not found.
struct Snapshot {
    bool player = false;
    bool classes = false;  // scythe and GiftComponent classes found
    int findStatus = -1, mailboxStatus = -1;  // the quest's two objectives (0 locked, 1 active, 2 completed)
    int held = -1;     // Gnomad scythe in the inventory (0 / 1)
    int inGifts = -1;  // Gnomad scythes waiting in the Serpent Tome's gifts
    int gifts = -1;    // gifts in the Serpent Tome
};
Snapshot Probe();
int Gives();
void SetTestEnabled(bool on);  // dev sw=gnomad: off = a lost reward stays lost (the game's way)  // times the fix gave the scythe this session
}  // namespace fixes::gnomad
