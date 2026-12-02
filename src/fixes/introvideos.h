#pragma once
#include <string>

namespace fixes::introvideos {
// Import hook on BinkOpen; must run before the first video opens, i.e. from DllMain.
void InstallEarly(const std::wstring& gameDir);
// Code hooks (logo end check, story recap); run on the hook thread.
void InstallHooks();
// Re-read settings (menu).
void Reload();
}  // namespace fixes::introvideos
