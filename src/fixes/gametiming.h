#pragma once
#include <cstdint>

namespace fixes::gametiming {
// 1 ms timer resolution, streaming slice limited to the frame time at high fps, long-frame log. Always on.
void Install();
// For the graphics self-test: whether the streaming slice is hooked, how many slices ran and how many were shortened,
// and the smoothed frame work time.
struct TestState {
    bool hooked;
    uint32_t slices, shortened;
    double workMs;
};
TestState GetTestState();
// The streaming manager (null until the game creates it) and its slice function `slice(manager, budget ms)`, which
// hands queued loader-thread requests to the main thread and finishes loaded packages until the budget is used up
// (null if the pattern wasn't found). SliceCount: the game's end-of-frame slices run so far (any thread).
void* StreamManager();
using SliceFn = void(__fastcall*)(void* manager, uint32_t budgetMs);
SliceFn SliceFunction();
uint32_t SliceCount();
// Seconds spent in the game's end-of-frame streaming slice since startup (load time lines). Any thread.
double SliceSeconds();
}
