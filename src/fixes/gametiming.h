#pragma once

namespace fixes::gametiming {
// 1 ms timer resolution, streaming slice limited to the frame time at high fps, long-frame log. Always on.
void Install();
}
