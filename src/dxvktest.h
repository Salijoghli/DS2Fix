#pragma once
// Renderer probe ([Graphics] Renderer, fixes/renderer.cpp). Inactive unless the flag file DS2Fix_dxvktest is in the
// game folder at launch: then it deletes the flag file and, after "frames=<n>" Presents (default 300, counted by
// DS2Fix's own Present hook, so a count at all shows the hooks sit above whichever d3d9.dll draws), logs "DxvkTest:"
// lines: the renderer asked for and whether DS2Fix\dxvk\d3d9.dll is installed, every d3d9.dll loaded in the process
// (path, product name), the d3d9.dll the device came from, the CreateDevice result, the fallback reason if any, and
// the present parameters. "renderer=Vulkan" / "renderer=DirectX9" in the flag file sets the renderer for this session
// only (never saved). "DxvkTest: RESULT PASS|FAIL": the device came from DXVK when Vulkan was asked for and DXVK is
// installed, from the system d3d9.dll otherwise (Vulkan asked for without DXVK installed passes when it fell back).
#include <string>

// More options, for the Vulkan start guard (rendererlogic.h):
//   nogpu=1            DXVK finds no graphics card it can use (its own device filter), as on a driver that is too old
//   die=create         the process dies right before DXVK is loaded; die=<n>: at the n-th Present
//   how=crash|kill     an access violation (default) or TerminateProcess
//   expect=DirectX9    RESULT PASS needs the system d3d9.dll although Vulkan is asked for
namespace dxvktest {
// From DllMain before fixes::renderer::InstallEarly (the session override must be in place before it reads the
// setting). Zero cost without the flag file.
void InstallEarly(const std::wstring& gameDir);
// Called by fixes::renderer right before it loads DXVK.
void AtCreate();
}  // namespace dxvktest
