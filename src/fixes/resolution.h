#pragma once
#include <string>

namespace fixes::resolution {
// DllMain: reads the Video Resolution from the game's options file and hooks the game's SteamAPI_Init import, from
// where the startup hook is installed (see resolution.cpp). Not tied to [Borderless]: the game ignores the option at
// startup in exclusive fullscreen too.
// First of all (DllMain): Windows tells the game real pixels, whatever its display scaling.
void RealPixels();
void InstallEarly(const std::wstring& gameDir);
// The options file the game reads (Steam's folder for the app and the signed-in account, else Documents), "" if none.
// Registry and file lookups only (DllMain-safe). For the log header and the problem report.
std::wstring OptionsFile(const std::wstring& gameDir);
// InitHooks: installs the startup hook if SteamAPI_Init didn't (too late for this start then; logged), and the live
// change hooks (setDisplayResolution, the options file writer).
void Install();
// The game's options object (+0x40 width, +0x44 height, +0x48 Fullscreen, +0x49 VSync), once the startup hook or
// the options writer saw it; else null.
void* OptionsObject();
// For the resolution probe: the size the game had at startup, the size wanted (options file / test override, 0 if
// none) and whether it was changed. False before the game's startup got there.
bool StartupInfo(int& gameW, int& gameH, int& wantW, int& wantH, bool& applied);

// Probe: changes the resolution the way the options screen's slider does (the game's setDisplayResolution, through
// DS2Fix's hook), so it applies live after the slider settle time. The size is not saved to the options file (the
// file keeps the size the options object had before the probe's first change). Game thread only; false if the
// hook is missing or called off the game thread.
// later (test only): the request is applied that many seconds after the usual settle time (a level load started
// meanwhile must hold it until the load ends).
bool ProbeSetResolution(int w, int h, double later = 0);
// Probe: the sizes the game's own pictures have now (Death in the inventory, the two portal views: every texture, view and
// drawing area), in `text`; true when all are the size for this screen height (smallfix::PictureSize).
bool PicturesFit(int screenH, std::string& text);
struct LiveInfo {
    bool available = false;      // live changes hooked
    int requests = 0;            // setDisplayResolution calls seen (slider steps and the probe)
    int resets = 0;              // sizes applied with a device reset
    int lastW = 0, lastH = 0;    // the size after the last apply (or the back buffer when it did not apply)
    int keepW = 0, keepH = 0;    // the size the options file keeps while a test size is in effect (0 = none)
};
LiveInfo GetLiveInfo();
// The size a live change handed to the game and whose device reset hasn't come yet (false when none). Borderless gives
// that reset this back buffer size: the game resets with its window's client size, which borderless keeps at the
// monitor's, so a smaller size kept a monitor-sized back buffer with the picture in its top-left corner and the rest
// of it never drawn (garbage at the bottom). Any thread.
bool LiveTarget(int& w, int& h);
}  // namespace fixes::resolution
