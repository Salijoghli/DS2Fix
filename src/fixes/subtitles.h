#pragma once
// Accessibility > Subtitles ([Subtitles] in DS2Fix.ini): subtitle size, a background box behind them and the speaker's
// name in front of a line. The game's subtitles (dialogue, in-game scenes and the video cutscenes) are one Scaleform
// movie, ui_Subtitles; see fixes/subtitles.cpp and subtitlelogic.h.
namespace fixes::subtitles {
void Install();
void Reload();       // re-read the settings (menu)
bool BackgroundOn(); // [Subtitles] Background (the opacity row is greyed out without it)
}  // namespace fixes::subtitles
