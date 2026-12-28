#pragma once
#include <cstddef>
// Skip in-game scenes the game gives no skip for (camera pans to a door, boss intros, ...). See cutsceneskip.cpp.

namespace fixes::cutsceneskip {
void Install();
void Reload();  // re-read settings (menu)

// ---- for the in-game check; game thread

// The scene currently playing that DS2Fix may skip (main scene, not flagged Skippable by the game).
struct Current {
    bool active = false;
    const char* name = "";  // the cinematic object's name, "" if unknown
    float time = 0, length = 0;
    float skipFrom = 0;   // a skip asked for earlier is held until this scene time (cutscenetimed.h; 0 = none)
    bool noSkip = false;  // not skippable (its script's timed steps run to its end)
    unsigned serial = 0;  // counts up with every new scene
};
Current Now();

// Skips the current scene at its next update, exactly as the skip key does.
void RequestSkip();
// A character's move state ("" unreadable), out of a scripted one (both ends of a shared move are freed one by one), and control for the player,
// which such a move switches off. Game thread.
std::string MoveState(void* chr);
bool FreeCharacter(void* chr, const char* state = nullptr);  // the state he goes on in: null = Death's own
bool GiveControl();
// While on, the game's own Skippable scenes (which RequestSkip leaves alone) are skipped as they start, the way their prompt does
// it. For the start of a boss rematch. Any thread.
void SkipGameScenes(bool on);

// The game's own Skippable scenes (story cutscenes, the pre-rendered video scenes) with both options on: a keyboard
// press the game's prompt check missed shows the prompt; its confirm counts from Enter / Space / a click only. Always
// on; test only: dev sw=gamekeys=0 switches it off for comparisons. Any thread.
bool GameKeys();
void SetGameKeys(bool on);

// Esc / Start pressed in any scene and released after it ended don't reach the game (no pause menu). On by default;
// F2 Dev > Testing switches it until it is confirmed in game. Any thread.
bool EndGuard();
void SetEndGuard(bool on);
void SetTestStuckScene(bool on);  // dev sw=scenestuck: off = a scene stuck at its end stays (the game's way)
// Esc / Start presses and releases kept from the game by that guard so far (probe).
unsigned EndGuardKept();
// The skip prompt's key picture on keyboard / mouse is the left click (the HUD movie's UI_CANCEL picture, chosen when
// the HUD loads; the menus' Back keeps Esc).
// UI_CANCEL picture lookups seen so far (probe / log).
unsigned ClickPictures();

// Control back after a skip (cutscenelogic::AfterSkip): until the skipped scene's natural end, a scripted walk /
// cinematic idle on Death with control on is ended ("Idle - Move"), and control switched off after the skip is given
// back at that end. Always on.
// Test only (dev cutlate=1): skips run no delays and wait for no hold, so a late script step is left after the skip.
void SetTestLateSkip(bool on);

struct AfterSkipInfo {
    bool watching = false;      // the watch after the last skip still runs
    bool held = false;          // Death was in a scripted hold state at the last look
    unsigned resets = 0;        // move states ended so far (all skips)
    unsigned controlGiven = 0;  // control given back so far (all skips)
};
AfterSkipInfo AfterSkipNow();

// Scenes stuck at their end (#19): a main scene that sits at its end still running for 5 s with no popup or menu up is
// finished by DS2Fix as a normal finish. Any thread.
struct StuckInfo {
    unsigned finished = 0;  // scenes finished that way so far
    unsigned told = 0;      // ... whose CinematicModule then got a normal finish (onCinematicComplete)
    const char* name = "";  // the last one
    bool holding = false;   // the probe holds a scene at its end now
};
StuckInfo StuckNow();  // game thread
// Probe only (game thread): the next main scene that ends is held at its end as if stuck (its normal end kept back),
// so the finish above can be seen working.
void HoldNextSceneAtEnd();

struct Event {
    enum Kind { Skipped, Stopped, ModuleDone } kind;
    const char* name;    // scene (Skipped / Stopped) or the CinematicModule's CinematicName (ModuleDone)
    const char* reason;  // Skipped: "key", "Enter", "click", "skip prompt", "test"
    float time, length;  // Skipped: scene time when skipped, its length
    int steps;           // Skipped: fast-forward steps
    int fired, muted;    // Skipped: triggers fired / muted on the way
    bool reachedEnd;     // Skipped: the director reached its end
    bool skipped;        // ModuleDone: what the module was told (false = a normal finish, output onCinematicComplete)
};
// The ride (a Bird flying the player along a path, ridelist.h) seen last.
struct Ride {
    bool active = false;    // its flight updated in the last 0.5 s
    const char* name = "";  // its path
    float dist = 0, length = 0, skipTo = 0;
    bool rider = false;     // the player is on board
    bool skipped = false;   // skipped (jumped to skipTo)
    float skippedFrom = 0;
    double seen = 0;
    unsigned serial = 0;    // counts up with every new ride
};
Ride RideNow();
// Jumps the current ride at its next update, as Space / a click do (when skippable).
void RequestRideSkip();
// The ride skip is off until confirmed in game; the probe (rideprobe, DS2Fix_ridetest) switches it on.
void EnableRideSkip(bool on);

// Story videos (the video player of the new game / NG+ opening; cutscenelogic::VideoKeys). Game thread.
struct Video {
    bool active = false;      // one updated in the last 0.5 s
    float time = 0;
    bool shown = false, confirmed = false;  // the game's skip prompt at its last update
    unsigned serial = 0;      // counts up with every new video scene
    unsigned skips = 0;       // skips (or, dry run, skips that would have been made) so far
    const char* lastSkip = "";
};
Video VideoNow();
// Test only (dev sw=videokeys / sw=cutvanilla, videokeystest): 0 = DS2Fix's keys in videos, 1 = as before them, 2 = none
// of DS2Fix's scene input / prompt handling (the game's own behaviour). Any thread.
void SetVideoTestMode(int mode);
int VideoTestMode();
// Probe only: a skip is logged ("WOULD BE SKIPPED") and the prompt taken down instead of skipping; HideVideoPrompt takes
// the prompt down at the next update. Any thread.
void SetVideoDryRun(bool on);
void HideVideoPrompt();

// One listener (the test probe); called on the game thread right when it happens.
void SetListener(void (*fn)(const Event&));

// One listener (barrier.cpp): a scene of cutscenetimed::kWalks finished (its CinematicModule fires output 1,
// onCinematicComplete), right before its script runs. Game thread.
void SetWalkSceneDoneListener(void (*fn)(const char* scene));

// The file of the external image a movie is loading ("ui_hud/!button_cancel-nopack.dds"), looked for on the stack from rsp
// on: for hooks in the texture replacement (kUiCancelPicture, kButtonPicture). False if not found.
bool ImageFileOnStack(uintptr_t rsp, char* out, size_t cap);

// Probes (swingtest): a character's current move state name (the state desc's Name, e.g. "GhostHook - Zip") into out;
// "" if none, "?" if unreadable. Game thread.
void MoveStateNameOf(void* character, char* out, size_t cap);
}  // namespace fixes::cutsceneskip
