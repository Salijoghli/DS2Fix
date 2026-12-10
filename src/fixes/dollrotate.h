#pragma once

namespace fixes::dollrotate {
// Turn Death in the inventory: drag the 3D Death (the paper doll picture) left / right with the left mouse button, or
// push the right stick left / right. He faces front again whenever the inventory opens (the game makes a new doll).
void Install();
// F2 Dev > Testing switch until confirmed in game (on by default).
bool Enabled();
void SetEnabled(bool on);
// Room above Death's head in the picture (the game's camera moved back and up, his feet where they were). F2 Dev >
// Testing switch until confirmed in game (on by default).
bool Headroom();
void SetHeadroom(bool on);
}  // namespace fixes::dollrotate
