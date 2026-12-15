#pragma once
// CPU use per thread (the 2026-12 heat report: a laptop running hot with the game). Inactive unless the flag file
// DS2Fix_cputest is in the game folder at launch: then it deletes the flag file and, once gameplay has been seen (plus
// `delay=<s>`, default 5), logs ("CpuTest:") every `win=<s>` seconds (default 10) the CPU each thread of the game used
// in that window: cycles (QueryThreadCycleTime, as % of one core), user / kernel time and context switches per second
// (NtQuerySystemInformation), the thread's start address (module + address; the exe's at its 0x140000000 base) and
// name, and its role where DS2Fix knows it (game thread, render thread, Present thread, DS2Fix's own). With each window
// the screens seen in it (limiter state and gamestate's reason / menu window, sampled every 20 frames), how far Death
// moved, and the frame limiter's wait measurements (pacelogic::Stats: fps, wall time and CPU cycles in the wait,
// lateness against the slot, frame interval and its spread). No sampling profiler: one system query per window.
//
// Limiter phases first: `phases=<list>` (default "sleep,timer"; items sleep = Sleep(1) + 2 ms spin, timer = the
// high-resolution timer wait, timer<N> = the timer with an N us final spin), `phase=<s>` each (default 70), then a
// summary per phase and the switch back to the timer wait without spin. The player should stand still during them.
// Each window also lists the game's busiest Sleep / wait call sites (fixes::loadtimes' import hooks: calls per second and
// time per call). `pauseab=<n>`: after the phases, the pause menu cap switch (framelimiter::SetPauseMenuCap) flips every
// n windows, so the pause menu can be measured with and without it in one launch; it is on again at the end.
// The call sites need loadtimes to time the game's calls outside loads, which it doesn't do otherwise: on during the
// probe (`calls=0`: off, no call site list); `callsab=<n>` flips that every n windows (its cost, A/B in one launch).
// Each window also gives the game tick, Present and limiter wait per frame (diag::perf, frames outside loads).
// `stillab=<n>` flips the pause menu still picture switch (fixes::pausestill) every n windows the same way. Each window
// also gives the GPU load (nvml, NVIDIA only) and the still picture's counters. `profile=1`: a sampling profiler (every
// ~1 ms the game thread and the two busiest other exe threads are suspended, their stacks unwound with the modules'
// unwind data) logs per window each thread's top functions, inclusive and self.
// `parts=1`: per window DS2Fix's CPU time per listener and per HUD update step (diag::perf part profile, ms per frame
// and calls per frame), with DS2Fix's tick / HUD / Present / render totals and the GPU shadow map time in every window.
// `eyeab=<n>` flips the sun cascade shadow camera fix (shadows::SetTestGameEye) every n windows, `drawab=<n>` flips
// [Graphics] DrawDistance between its setting and 1 (drawdistance::SetTestScale): their cost, A/B in one launch.
// `hudab=<n>` flips the draw listeners' movie probe skip (hud::SetTestNoProbeSkip, probeskiplogic.h).
// Ends after `total=<s>` (default 900) with "CpuTest: RESULT PASS" (or SKIP when gameplay never came).
#include <string>

namespace cputest {
void Install(const std::wstring& gameDir);  // after fixes::framelimiter and fixes::gamestate
}  // namespace cputest
