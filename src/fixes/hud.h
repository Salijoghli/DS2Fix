#pragma once

namespace fixes::hud {
void Install();
void Reload();  // re-read settings (menu)
// Movie root of the top-right active gear display (HudActiveGear), as of the last HUD update; game thread.
void* ActiveGearRoot();
}
