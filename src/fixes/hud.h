#pragma once

namespace fixes::hud {
void Install();
void Reload();  // re-read settings (menu)
// Movie root of the top-right active gear display (HudActiveGear), as of the last HUD update; game thread.
// nullptr while the HUD is not updating (out of the world, loading, menus that replace the HUD) or once that movie
// was released, so non-null also means "the gameplay HUD is up".
void* ActiveGearRoot();
// fn(root) runs whenever a UI control draws its Scaleform movie (MovieImpl::SetViewport, every frame for every
// visible control), with that movie's AS2 root, before the movie is drawn. Up to 8. Runs on whatever thread draws:
// listeners check the thread themselves.
void AddDrawListener(void (*fn)(void* root));
// fn(hud, movie) runs on the game thread at the end of every HUD update, with the HUD control and the main HUD
// movie (hudcanvas, a GFx::MovieImpl; nullptr if not found). Both are alive for the duration of the call. Up to 4.
void AddUpdateListener(void (*fn)(void* hud, void* movie));
}
