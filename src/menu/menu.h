#pragma once

struct IDirect3DDevice9;

namespace menu {
// Registers the D3D9 callbacks; call from DllMain before the device is created.
void InstallEarly();
void Reload();  // re-read the menu key
bool IsOpen();
// Opens the menu at the next frame (any thread). Used by the pause menu's "Mod Settings" entry when there is no Options row.
void Open();
// Closes the menu now (Present thread: the camera editor closes it before returning to gameplay).
void Close();
// In-game checks only: fn runs at every Present after the overlay (F2 menu, camera editor panel) was drawn, so a
// capture of the back buffer shows what the player sees. One listener.
void SetAfterDrawListener(void (*fn)(IDirect3DDevice9* device));
}  // namespace menu
