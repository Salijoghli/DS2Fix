#pragma once

namespace fixes::borderless {
// Must run before the game creates its window or its DXGI factory, i.e. from DllMain.
void Install();
}
