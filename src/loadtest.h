#pragma once
// Load time probe. Inactive unless the flag file DS2Fix_loadtest is in the game folder at launch: then it deletes the
// flag file and, after "delay=<s>" (default 0) and steady gameplay (3 s, up to 15 min), reloads the last checkpoint
// with DS2Fix's "Restart from checkpoint" again and again, with the loading screen speed-up (fixes/loadtimes:
// streaming in the frame limiter's wait) off and on, and logs "LoadTest:" lines:
//   1. one warm-up restart (speed-up on; fills the file cache so the order of the runs doesn't matter), not counted;
//   2. "runs=<N>" rounds (default 2), each with every variant in "variants=" (default off,on):
//        off    speed-up off (the game's own loading with DS2Fix's 60 fps loading cap, as before)
//        on     speed-up on (normal play)
//      A restart: wait for 2 s of gameplay, arm the pause menu's test mode (menu::native::ArmTestRestart: Restart row
//      and Yes preselected), Esc (pause menu), Space (Restart from checkpoint), Space (Yes), then wait for the load's
//      "LoadTimes:" record (kind "Restart from checkpoint", up to 3 min). Each run logs its duration and phases.
//   3. "LoadTest: RESULT PASS|FAIL" with each variant's average load time and its change against "off", plus the
//      average disk / main thread figures. PASS = every restart loaded and came back to gameplay; the timings are
//      the measurement, not a pass condition. The speed-up is on again afterwards.
// "unbuffered" in the flag file keeps the game's unbuffered archive reads for this launch (fixes/loadtimes
// InstallEarly reads it before the game opens its archives): run once with and once without it to compare the file
// cache. Keys are sent with input::Send: the game window must be in front, or a test session (also in the background). Restarting reloads the last checkpoint, so
// progress since then is lost: use a test save. Zero cost without the flag file.
#include <string>

namespace loadtest {
void Install(const std::wstring& gameDir);
}  // namespace loadtest
