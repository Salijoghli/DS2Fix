#pragma once

namespace fixes::keybinds {
void Install();
// The keyboard / mouse key (Windows VK code) bound to a GameplayCommandId (first binding found, any context), 0 if
// none or the input map isn't readable. Any thread (plain reads under SEH).
int BoundKey(int command);
}
