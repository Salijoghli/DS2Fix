#pragma once
// "Mod Settings" and "Restart from checkpoint" entries in the game's own pause menu, "Mod Settings" in the title menu
// (see docs/native-mod-menu.md).

#include <string>

namespace menu::native {
void Install(const std::wstring& gameDir);  // gameDir: test flag file DS2Fix_pausetest
// Test probe (pausetest.cpp): fn(root, rows) runs on the game thread each time the pause menu list is set up with
// DS2Fix's rows and drawn (Callback_ShowDialog done), before the movie's next draw. One listener.
void SetPauseShownListener(void (*fn)(void* root, int rows));
// Test probes (loadtest): the next pause menu preselects "Restart from checkpoint", and Yes in its confirmation. Any
// thread.
void ArmTestRestart();
}
