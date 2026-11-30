#pragma once
// Load times: every load is logged with its duration and where the time went, and loading screens get the safe
// speed-ups (see loadtimes.cpp). Always on.
#include <cstdint>
#include <string>
#include <vector>

#include "loadtimeslogic.h"

namespace fixes::loadtimes {
// DllMain, after savebackup::Install: file and Sleep import hooks (the game opens its archives before InitHooks runs).
// gameDir: the probe's flag file DS2Fix_loadtest may hold "unbuffered" (keep the game's unbuffered reads this run).
void InstallEarly(const std::wstring& gameDir);
// InitHooks, after framelimiter / gamestate / gametiming: the blocking load hook, the frame listener, the speed-up.
void Install();

// A load is under way (loading screen window or the map loader's request), as of the last frame. Game thread.
bool Active();
// What started the next load, for its log line ("Restart from checkpoint", "checkpoint reload"); kept for 10 s.
void NoteTrigger(const char* what);

// Test probe (loadtest): streaming during the frame limiter's wait on loading screens, on or off (in memory; normal
// play has it on). Any thread.
void SetTestWaitStreaming(bool on);
bool WaitStreaming();
bool BufferedReads();  // the game's archive reads go through the Windows file cache this run

// Finished loads, oldest first (the last 64). Any thread.
std::vector<loadtimeslogic::Record> Records();
size_t RecordCount();  // loads finished since startup
}  // namespace fixes::loadtimes
