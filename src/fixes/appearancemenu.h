#pragma once

namespace fixes::appearancemenu {
// Looks chosen in the inventory: the game's item popup (Accept on an armor piece or weapon) gets "Use this look"
// (another item's look for the equipped item of that slot, applied and saved at once) and "Default look". See
// appearancemenu.cpp. After itemhelp and appearance.
void Install();
}  // namespace fixes::appearancemenu
