#pragma once
// The way from the title into the game: followed and timed, and Start in your last save (see title.cpp).
#include <string>

namespace fixes::title {
// InitHooks, after menu::native (gfx hooks, the active save slot function) and hud (draw listener).
void Install();

// [IntroVideos] SkipTitle (off by default): after launch DS2Fix presses the key, picks the last save in the save list,
// accepts the autosave notification and chooses Continue itself; Shift or Esc held while the game starts gives the
// normal title. Read at start.
bool SkipTitleSetting();
void SetTestSkip(int on);  // probe: 0 / 1 for this run (before the title shows; also before Install)
std::string SkipState();   // "off", "stopped", "in gameplay", ... (game thread state, any thread)
// Skip title picks the save this long after DS2Fix's own startup (NoteHooksDone) is over (default 1 s), so its load
// doesn't share the CPU with the hook installs. Probe: seconds for this run (before the title shows).
void SetTestSettle(double seconds);
// dllmain, at the end of InitHooks: every hook is in. Any thread.
void NoteHooksDone();

// The way from launch to gameplay, for the log and the probe. Seconds since the process start, -1 = not yet.
struct Timeline {
    double pressAnyKey = -1;  // first draw of the press-any-key screen
    double keyPressed = -1;   // the screen's exit reached the game (the player's key press, after its animation)
    double saveList = -1;     // first draw of the save list (or its window in front)
    double hooksDone = -1;    // DS2Fix's hook installs over (NoteHooksDone)
    double popup = -1;        // first draw of the autosave notification (after the save list's pick)
    double picked = -1;       // the save was asked to load (Save.loadGame, after the notification)
    double mainMenu = -1;     // first draw of the main menu
    double gameplay = -1;     // first gameplay frame after the main menu
};
Timeline GetTimeline();  // any thread
}  // namespace fixes::title
