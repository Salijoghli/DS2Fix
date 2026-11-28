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
}
