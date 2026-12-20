#pragma once
#include <cstdint>
#include <source_location>

namespace fixes::framelimiter {
void Install();
void Reload();  // re-read settings (menu)
double GameplayCap();  // the gameplay cap in use, 0 = none (graphics self-test)
// Test probes only: gameplay cap override in fps (0 = uncapped), < 0 = back to [FrameLimiter] MaxFps. Any thread.
void SetTestGameplayCap(double fps);
// Test probes only: loading / paused cap override in fps (0 = uncapped; also replaces the fast start and the pause menu's
// 30), < 0 = back to the shipped caps. For reproducing the high-FPS menu / loading freeze (dev command safecap=). Any thread.
void SetTestSafeCap(double fps);
bool Paused();  // game paused (pause menu, radial menu, ...) as of the last frame
// Camera editor: hold one pause count of DS2Fix's own (the world stops, rendering goes on), taken / given back at the
// start of the next frame; given back by itself when a loading screen starts. Frozen(): the count is held. Any thread.
// While the count is held, the game time the shaders animate with (rain on surfaces, water, animated materials) is held
// too (it runs on in the game's own pause); TimeHeldFrames counts the frames it was held (checks).
void SetFreeze(bool on);
bool Frozen();
// Local test tools (test sessions): the game clock (Game +0x38, what Game::Tick hands the world) at `scale` x the wall clock
// (0 < scale <= 10; 1 = normal). TimeHooked: the clock hook is in.
void SetTestTimeScale(double scale);
double TestTimeScale();
bool TimeHooked();
uint32_t TimeHeldFrames();
bool Loading(); // loading screen (level load / fast travel) as of the last frame
// loadtimes, from its tick listener: a load is under way (any loading screen). Such frames are paced at the
// loading cap even when the map loader isn't running (Restart from checkpoint, death reloads).
void SetLoadActive(bool on);
// loadtimes, from its tick listener: the cap for loading / paused frames during a load's frame-paced start (0 = the
// normal loading cap). See loadtimeslogic::StartBoost.
void SetLoadBoost(double fps);
double LoadingCap();  // the normal loading / paused cap (60, or the player's MaxFps when lower)
bool LoadActive();  // that flag (any thread)
// Frames started since the hook was installed (counted at the start of Game::Tick, before the tick listeners run).
// For "did X happen this frame / last frame" checks; any thread.
uint64_t Frame();
// Called on the game thread at the start of every frame (up to 256 listeners). Each call is timed; the slowest of a
// frame is named by its registration site in the long frame line (diag/perf).
void AddTickListener(void (*fn)(), std::source_location site = std::source_location::current());
// Work for the frame limiter's wait (one callback; loadtimes). Called on the game thread instead of each 1 ms sleep
// while the limiter waits for the next frame slot, with the QPC time the wait must be over by; returns false to sleep
// the 1 ms after all. nullptr = none.
void SetWaitWork(bool (*fn)(int64_t untilQpc));
// With the timer wait, the work above runs once at the start of the wait and the timer then sleeps to the slot. While
// `us` > 0 the timer wakes every `us` microseconds instead, so the work runs again (loadtimes sets it each frame for
// loading screens: the loader's requests to the main thread are served within ~1 ms, as with the Sleep(1) wait).
// 0 = off. Any thread.
void SetWaitPoll(int us);
// The wait: a high-resolution waitable timer, or the old Sleep(1) steps + 2 ms busy spin when the timer isn't
// available (before Windows 10 1803). SetTimerWait: test probes only (cputest's sleep / timer phases). Any thread.
bool TimerWait();
bool TimerAvailable();
void SetTimerWait(bool on);
// The pause menu window at 30 fps (pacelogic::PausedCap; always on). SetPauseMenuCap: test probes only (cputest
// pauseab). Any thread.
bool PauseMenuCap();
void SetPauseMenuCap(bool on);
// Test probes: the timer wait's final spin in microseconds (0 = none, the default; at most 2000).
void SetTestTimerSpin(int us);
int TestTimerSpin();
// Wait measurements (cputest): SetPaceStats(true) starts them; TakePaceStats returns the frames paced since the last
// call (averages per frame) and starts a new window. Any thread.
struct PaceStats {
    uint64_t frames = 0;
    bool timer = false;          // method of the last frame
    double waitMs = 0;           // wall time in the wait
    double cycles = 0;           // game thread CPU cycles in the wait
    double lateUs = 0, lateMaxUs = 0;  // wait end after the slot
    double intervalMs = 0, intervalSdMs = 0;  // between wait ends (frames slower than 1.5 periods left out)
    uint64_t longIntervals = 0;
};
void SetPaceStats(bool on);
PaceStats TakePaceStats();
// Seconds the limiter has waited for frame slots since startup (wait work included). Any thread.
double WaitSeconds();
}
