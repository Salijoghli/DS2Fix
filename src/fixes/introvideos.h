#pragma once
#include <string>

namespace fixes::introvideos {
// Import hook on BinkOpen; must run before the first video opens, i.e. from DllMain.
void InstallEarly(const std::wstring& gameDir);
// Code hooks (logo end check, story recap); run on the hook thread.
void InstallHooks();
// Re-read settings (menu).
void Reload();
// F2 Testing: [Debug] IntroBlackout (black while the logos are skipped), written to DS2Fix.ini; used at the next start.
bool BlackoutEnabled();
void SetBlackout(bool on);
}  // namespace fixes::introvideos
