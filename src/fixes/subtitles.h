#pragma once
#include <cstdint>

// Accessibility > Subtitles ([Subtitles] in DS2Fix.ini): subtitle size, a background box behind them and the speaker's
// name in front of a line. Also [Subtitles] HideShade (shown under Accessibility > Vision): hides the game's dark
// shade over the bottom of the screen while a line is up (the HUD control CutsceneShadow). The game's subtitles
// (dialogue, in-game scenes and the video cutscenes) are one Scaleform movie, ui_Subtitles; see fixes/subtitles.cpp
// and subtitlelogic.h.
namespace fixes::subtitles {
void Install();
void Reload();       // re-read the settings (menu)
bool BackgroundOn(); // [Subtitles] Background (the opacity row is greyed out without it)
// The subtitle line's text on screen (pixels, on a bufferWidth x bufferHeight screen) as last drawn, and when
// (timing::Ms). False when no line has been drawn yet. Game thread (fixes/hud.cpp keeps the button prompts off it).
bool LineOnScreen(double& l, double& t, double& r, double& b, int& bufferWidth, int& bufferHeight, uint64_t& ms);
}  // namespace fixes::subtitles
