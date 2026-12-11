#pragma once
// Who the game waited on in a slow frame (always on). A helper thread sleeps until the current frame has run for
// stalllogic::TriggerMs (3x the usual frame time, 25-45 ms); if the frame is still running then, it samples the main
// thread's stack (the watchdog's capture: suspended only while registers and the stack top are copied) every 4 ms,
// up to 64 times, and names each sample by module and function (stalllogic::Classify). When the main thread only
// waits on the render thread, the render thread is sampled too. The long frame line (fixes/gametiming) gets
// "waiting in: ..." and the Perf line a per-minute "stalls: N, mostly in ...". Outside long frames the thread wakes
// about once per frame to read two numbers. Not on loading screens.
#include <string>

namespace diag::stall {
// DllMain (diag::InstallEarly): starts the sampler thread.
void Install();
// perf::EndFrame (game thread, start of every Game::Tick): the frame before has ended.
void OnFrameStart(bool loading);
// The game is closing (diag::OnExit): no more samples.
void Stop();
// The frame that just ended: "waiting in: X 80%, Y 20% (12 samples)", "" if it wasn't sampled. Game thread.
std::string LastFrameText();
// The Perf line's part: stalls in the last minute, what they waited in, the sampler's own cost (resets). Any thread.
std::string MinuteText();
}  // namespace diag::stall
