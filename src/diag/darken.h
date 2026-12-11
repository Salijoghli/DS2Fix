#pragma once
// Screen darkening detector (always on): every frame the back buffer is shrunk to 32x18 on the GPU and copied to
// system memory behind an event query; it is read a frame or more later (never waited for) and its average brightness
// and its 32x18 tiles go to darkenlogic::Detector. A sudden step that holds (with the camera barely moving, or turning
// when most tiles changed together), or a dark state that stays for seconds at one spot, with the player in gameplay
// (no menu, loading screen, cutscene, photo mode or F2 menu), is logged once as a "Darkening:" line: the brightness
// before / after, the camera and its turn per frame, the tiles' share, Death's place, the ambient light volumes the
// camera is inside (fixes/envvolume) and whether that fix changed their draws, the frame rate. The last few go into
// the problem report's summary.txt.
#include <string>
#include <vector>

namespace diag::darken {
// DllMain (diag::InstallEarly): the Present / reset listener.
void Install();
// The last few "Darkening:" lines of this run (newest last), for summary.txt. Any thread.
std::vector<std::string> RecentEvents();
// The Perf line's part: the check's CPU cost per frame over the last minute (resets). Any thread.
std::string MinuteText();
}  // namespace diag::darken
