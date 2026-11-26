#pragma once

namespace menu {
// Registers the D3D9 callbacks; call from DllMain before the device is created.
void InstallEarly();
void Reload();  // re-read the menu key
bool IsOpen();
}  // namespace menu
