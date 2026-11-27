#pragma once

namespace fixes::camera {
void Install();
void Reload();            // re-read settings (menu)
bool AimChangeEnabled();  // [Camera] AimChange (the menu greys out the strength slider while off)
}
