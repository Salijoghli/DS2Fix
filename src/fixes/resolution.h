#pragma once
#include <string>

namespace fixes::resolution {
// DllMain: reads the Video Resolution from the game's options file and hooks the game's SteamAPI_Init import, from
// where the startup hook is installed (see resolution.cpp). Not tied to [Borderless]: the game ignores the option at
// startup in exclusive fullscreen too.
void InstallEarly(const std::wstring& gameDir);
// InitHooks: installs the startup hook if SteamAPI_Init didn't (too late for this start then; logged).
void Install();
// For the resolution probe: the size the game had at startup, the size wanted (options file / test override, 0 if
// none) and whether it was changed. False before the game's startup got there.
bool StartupInfo(int& gameW, int& gameH, int& wantW, int& wantH, bool& applied);
}  // namespace fixes::resolution
