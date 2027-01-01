#pragma once

// DS2Fix's version while playing: a small line in the top right corner of the HUD.
namespace fixes::modversion {
void Install();  // after fixes::hud (HUD update listener)
void Reload();   // re-reads [HUD] ShowVersion
}  // namespace fixes::modversion
