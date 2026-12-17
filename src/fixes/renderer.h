#pragma once
// [Graphics] Renderer = DirectX9 | Vulkan (restart). Vulkan: the game's Direct3DCreate9 call goes to DXVK's d3d9.dll
// (D3D9 on Vulkan) from DS2Fix\dxvk\ instead of the system one; the exe's own import (and so the game folder) is left
// alone. DS2Fix's D3D9 hooks sit on the device's vtable, so they work on DXVK's device the same way. DXVK's config
// (DXVK_CONFIG_FILE) is DS2Fix\dxvk\dxvk.conf and its logs go to that folder (DXVK_LOG_PATH), unless set already.
// Falls back to DirectX 9 with a log line when the dll is missing, won't load, its Direct3DCreate9 fails, or
// CreateDevice fails on it (no Vulkan driver, too old a GPU).
// Vulkan start guard (rendererlogic.h): a start on Vulkan that dies before the game got going makes the next one run on
// DirectX 9, until the player asks for Vulkan again (or DXVK / the card / the driver changes). The setting
// stays, unless the card or driver can't do Vulkan at all: then DirectX9 is saved as the setting.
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
    bool otherInstance = false; // another game was starting on Vulkan at the same time
};
Status GetStatus();

// The title / pause menu is up: the start is over; tells the player once when Vulkan is off.
void NoteMenuShown();
// The window is being closed or Windows shuts down: not a failed start.
void NoteClosing();
// Crash handler: this start's record says it crashed (deleted as usual if the game gets going after all). No allocation.
void NoteCrash();
// Vulkan is off on record and this run is on DirectX 9 (the "Try Vulkan again" row), its text, and the row's action
// (also when the player changes the Renderer setting) and state.
bool VulkanOff();
std::string VulkanOffText();
void TryVulkanAgain();
const char* TryAgainStatus();
}  // namespace fixes::renderer
