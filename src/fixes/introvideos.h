#pragma once

namespace fixes::introvideos {
// Import hook on BinkOpen; must run before the first video opens, i.e. from DllMain.
void InstallEarly();
// Code hook for skipping with a key; runs on the hook thread.
void InstallHooks();
}  // namespace fixes::introvideos
