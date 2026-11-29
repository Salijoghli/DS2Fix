#pragma once

namespace fixes::appearancemenu {
// Looks chosen in the inventory: the game's item popup (Accept on an armor piece or weapon) gets Preview look /
// Keep look / Cancel preview / Default look rows; the preview shows on the inventory's Death at once. See
// appearancemenu.cpp. After itemhelp and appearance.
void Install();
// For the in-game check (game thread): the same preview the popup's "Preview look" starts (in memory only), and its
// cancel. PreviewSlot: the previewed slot, -1 = none.
bool PreviewFor(int slot, int look);
void CancelPreview();
int PreviewSlot();
}  // namespace fixes::appearancemenu
