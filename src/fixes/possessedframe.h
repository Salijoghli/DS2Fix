#pragma once
#include <string>

namespace fixes::possessedframe {
// Possessed weapons' tile frames in the possessed red (the names' red) instead of the legendary gold, in every list of
// item tiles: the inventory grid and its overview, the possessed weapon's sacrifice list and the merchant lists
// (see possessedframe.cpp, possessedframelogic.h). After itemhelp, inventorygrid and shop.
void Install();

// F2 Dev > Testing switch until the user confirms it (on by default).
bool Enabled();
void SetEnabled(bool on);

// ---- For the in-game check. Game thread. ----
struct Stats {
    int tinted = 0;      // frames turned red (each tile each time it got a possessed item)
    int cleared = 0;     // frames given back their own colour (the tile got another item, or the switch went off)
    int red = 0;         // tiles red now (last draw of the last screen)
    int possessed = 0;   // tiles on the possessed frame now (same draw); equal to red while on
    int draws = 0;       // draws of item tile screens handled
    double avgUs = 0;    // average time per handled draw (microseconds)
    double maxUs = 0;    // the longest
    std::string screen;  // the last screen handled ("inventory", "merchant")
};
Stats GetStats();

// Dev toolkit possct=<rm>,<gm>,<bm>[,<ro>,<go>,<bo>]: m_Frame's possessed transform live (no values: the built-in one
// again); tiles already red get it at the next draw. Game thread. Returns the note to log.
std::string SetDevFrameCt(const double* v, int n);
}  // namespace fixes::possessedframe
