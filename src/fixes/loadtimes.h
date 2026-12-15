#pragma once
// Load times: every load is logged with its duration and where the time went, and loading screens get the safe
// speed-ups (see loadtimes.cpp). Always on.
#include <cstdint>
#include <string>
#include <vector>

#include "loadtimeslogic.h"

namespace fixes::loadtimes {
// Fast start (always on): a load's frame-paced start (the loader waits about 110 frames before it unpacks) runs at
// 240 FPS instead of the loading cap. loadtimeslogic::StartBoost.
// DllMain, after savebackup::Install: file and Sleep import hooks (the game opens its archives before InitHooks runs).
// gameDir: the probe's flag file DS2Fix_loadtest may hold "unbuffered" (keep the game's unbuffered reads this run).
void InstallEarly(const std::wstring& gameDir);
// InitHooks, after framelimiter / gamestate / gametiming: the blocking load hook, the frame listener, the speed-up.
void Install();

// A load is under way (loading screen window or the map loader's request), as of the last frame. Game thread.
bool Active();
// What started the next load, for its log line ("Restart from checkpoint", "checkpoint reload"); kept for 10 s.
void NoteTrigger(const char* what);
// fixes/title: the press-any-key screen is drawn; the startup line ends there (game thread).
void NoteTitleScreen();
// fixes/title (game thread): the save list asked for its save (Save.loadGame) / the main menu is up. The load between is
// followed as "save load at the title" also when its loading screen window isn't seen (gamestate's window tracking
// comes in late in the startup, and Start in your last save picks the save before that).
void SetTitleLoad(bool on);
// Seconds since the process started. Any thread.
double SinceStart();

// Test probe (loadtest): streaming during the frame limiter's wait on loading screens, on or off (in memory; normal
// play has it on). Any thread.
void SetTestWaitStreaming(bool on);
bool WaitStreaming();
// F2 Testing "Loading: streaming every ms" (on): during a load the frame limiter's timer wakes every 0.25 ms so that
// streaming runs again (loadtimeslogic::WaitPollUs). SetTestWaitPollUs: dev `loadpoll=<us>` (test only). Any thread.
bool WaitPoll();
void SetWaitPoll(bool on);
void SetTestWaitPollUs(int us);
bool BufferedReads();  // the game's archive reads go through the Windows file cache this run

// The game's Sleep / SleepEx and WaitForSingleObject / WaitForMultipleObjectsEx calls (waits with a timeout of 0 are
// not counted) by call site (return address in the exe; the first 24 sites of each kind), totals: for the CPU probe
// (cputest). Timed only during loads and the startup (loadtimeslogic::TimeCalls), unless the probe asks for it
// outside loads too (SetTestTimeCalls). Any thread.
struct CallSite {
    uintptr_t at;
    bool wait;  // a wait (else a Sleep)
    bool main;  // seen first on the game thread
    uint32_t calls;
    int64_t qpcTicks;
};
std::vector<CallSite> CallSites();
void SetTestTimeCalls(bool always);  // cputest: time the calls outside loads too (in memory)
bool TestTimeCalls();

// Finished loads, oldest first (the last 64). Any thread.
std::vector<loadtimeslogic::Record> Records();
size_t RecordCount();  // loads finished since startup
}  // namespace fixes::loadtimes
