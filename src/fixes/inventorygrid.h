#pragma once

namespace fixes::inventorygrid {
// The inventory screen's item grid (see inventorygrid.cpp): every gear category shows its full capacity (42 slots,
// empty tiles after the items), the scroll indicator sits right against the grid, and the left-hand panel moves left
// by what the indicator adds, so nothing of it reaches further right (towards Death) than the game's grid did.
// After appearancemenu (its Invoke filter must fill the look catalog before the list is padded).
void Install();

// ---- For the in-game check (invtest.cpp). Game thread, inventory in front. ----
struct Rect {
    double l = 0, r = 0, t = 0, b = 0;
    bool ok = false;
};
struct Layout {
    bool placed = false;       // DS2Fix placed the indicator and moved the panel in this movie
    double gap = 0;            // wanted gap between the grid and the indicator's bar column (movie units)
    double shift = 0;          // how far the panel was moved left (m_PageMC units)
    Rect gridInv, columnInv, barInv;          // m_Inventory coordinates: tiles, indicator bar column, whole indicator
    Rect gridRoot, barRoot, panelRoot, headerRoot, categoriesRoot;  // _root (stage) coordinates, measured now
    Rect dollRoot;             // the paper doll's picture (its quad in the movie, from the SWF), _root coordinates
    double panelX = 0, panelBase = 0;   // m_ItemSelection._x now and before the move
    double categoriesX = 0, categoriesBase = 0;
    double headerX = 0, headerBase = 0;
    bool headerFound = false;  // the unnamed header backdrop (category name and icons) was found and moved
    bool barVisible = false;
};
bool ReadLayout(Layout& out);
// The grid list: real entries (items) and its length (with the empty padding entries). False if unreadable.
bool ReadList(int& real, int& length);
// Grid tiles: how many show an empty (padding) entry but still take mouse clicks, and how many show an item but
// don't. Both 0 when it works. -1 if unreadable.
int TileClickState(int& emptyClickable, int& itemBlocked);
struct Stats {
    int padded = 0;        // gear lists padded
    int clamped = 0;       // selections moved off an empty tile
    int popupsBlocked = 0; // item popups not shown for an empty tile
};
Stats GetStats();
}  // namespace fixes::inventorygrid
