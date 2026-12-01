#pragma once
// [Graphics] Renderer = DirectX9 | Vulkan (restart). Vulkan: the game's Direct3DCreate9 call goes to DXVK's d3d9.dll
// (D3D9 on Vulkan) from DS2Fix\dxvk\ instead of the system one; the exe's own import (and so the game folder) is left
// alone. DS2Fix's D3D9 hooks sit on the device's vtable, so they work on DXVK's device the same way. DXVK's config
// (DXVK_CONFIG_FILE) is DS2Fix\dxvk\dxvk.conf and its logs go to that folder (DXVK_LOG_PATH), unless set already.
// Falls back to DirectX 9 with a log line when the dll is missing, won't load, its Direct3DCreate9 fails, or
// CreateDevice fails on it (no Vulkan driver, too old a GPU).
#include <string>

namespace fixes::renderer {
// From DllMain, before d3d9hook::InstallEarly is called by the game's first Direct3DCreate9 (only stores the choice;
// the dll is loaded on that call, outside the loader lock).
void InstallEarly(const std::wstring& gameDir);
// DS2Fix\dxvk\d3d9.dll is there (the menu offers Vulkan only then).
bool DxvkAvailable();

struct Status {
    bool askedVulkan = false;   // the setting (read at startup)
    bool dxvkLoaded = false;    // DXVK's d3d9.dll was loaded and gave an IDirect3D9
    bool fellBack = false;      // asked for Vulkan, runs on DirectX 9
    std::string reason;         // why it fell back (empty otherwise)
};
Status GetStatus();
}  // namespace fixes::renderer
