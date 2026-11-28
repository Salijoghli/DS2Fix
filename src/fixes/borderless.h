#pragma once
struct HWND__;

namespace fixes::borderless {
// Must run before the game creates its window or its DXGI factory, i.e. from DllMain.
void Install();
// The game's main window if borderless is on and the window was created (else null). For the graphics self-test.
HWND__* Window();
}
