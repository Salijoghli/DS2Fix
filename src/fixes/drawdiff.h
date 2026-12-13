#pragma once
#include <string>

// Diagnostic (dev drawdiff=<lines>): logs the draw calls that appear in or vanish from a frame compared with the frame
// before (key: render target, shaders, buffers, start / count), big draws only. For things that vanish as the camera
// turns (cave wall, 2026-12-13): which pass loses the draw.
namespace fixes::drawdiff {
void Install();  // before the device exists
std::string Arm(int lines, int minPrims);
}
