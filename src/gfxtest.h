#pragma once
// Automated in-game test of the graphics settings (run by tools/gfxtest.ps1). Inactive unless the empty flag file
// DS2Fix_gfxtest is in the game folder: then, once the player is in gameplay with nothing touched, it switches each
// graphics setting through the same Reload path the F2 menu uses (values held in memory, DS2Fix.ini never written),
// captures the back buffer, compares, writes DS2Fix_gfxtest.txt plus BMP captures in DS2Fix_gfxtest_captures\, logs
// "GfxTest: done ..." and deletes the flag file.
#include <string>

namespace gfxtest {
// After postfx::Install, so the capture runs after the film grain is drawn. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
// From DllMain, before the device exists: the "watch" mode's sun atlas draw counting (d3d9hook). Nothing without the
// flag file.
void InstallEarly(const std::wstring& gameDir);
}  // namespace gfxtest
