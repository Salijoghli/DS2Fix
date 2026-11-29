#pragma once
// Skip in-game scenes the game gives no skip for (camera pans to a door, boss intros, ...). See cutsceneskip.cpp.

namespace fixes::cutsceneskip {
void Install();
void Reload();  // re-read settings (menu)

// ---- for the in-game check (cutscenetest.cpp); game thread

// The scene currently playing that DS2Fix may skip (main scene, not flagged Skippable by the game).
struct Current {
    bool active = false;
    const char* name = "";  // the cinematic object's name, "" if unknown
    float time = 0, length = 0;
    unsigned serial = 0;  // counts up with every new scene
};
Current Now();

// Skips the current scene at its next update, exactly as the skip key does.
void RequestSkip();

struct Event {
    enum Kind { Skipped, Stopped, ModuleDone } kind;
    const char* name;    // scene (Skipped / Stopped) or the CinematicModule's CinematicName (ModuleDone)
    const char* reason;  // Skipped: "key", "skip prompt", "test"
    float time, length;  // Skipped: scene time when skipped, its length
    int steps;           // Skipped: fast-forward steps
    int fired, muted;    // Skipped: triggers fired / muted on the way
    bool reachedEnd;     // Skipped: the director reached its end
    bool skipped;        // ModuleDone: what the module was told (false = a normal finish, output onCinematicComplete)
};
// One listener (the test probe); called on the game thread right when it happens.
void SetListener(void (*fn)(const Event&));
}  // namespace fixes::cutsceneskip
