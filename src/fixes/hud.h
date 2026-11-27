#pragma once

namespace fixes::hud {
void Install();
void Reload();  // re-read settings (menu)
// Movie root of the top-right active gear display (HudActiveGear), as of the last HUD update; game thread.
void* ActiveGearRoot();
// fn(root) runs whenever a UI control draws its Scaleform movie (MovieImpl::SetViewport, every frame for every
// visible control), with that movie's AS2 root, before the movie is drawn. Up to 4. Runs on whatever thread draws:
// listeners check the thread themselves.
void AddDrawListener(void (*fn)(void* root));
}
