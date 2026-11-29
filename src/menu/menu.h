#pragma once

namespace menu {
// Registers the D3D9 callbacks; call from DllMain before the device is created.
void InstallEarly();
void Reload();  // re-read the menu key
bool IsOpen();
// Opens the menu at the next frame (any thread). Used by the pause menu's "Mod Settings" entry when there is no Options row.
void Open();
}  // namespace menu
