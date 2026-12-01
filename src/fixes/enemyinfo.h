#pragma once
// Boss name and level ([HUD] BossName / BossLevel, enemyinfologic.h). See enemyinfo.cpp.
#include <cstdint>
#include <string>

namespace fixes::enemyinfo {
void Install();  // after fixes::hud (HUD update listener)
void Reload();   // re-read [HUD] BossName / BossLevel (menu)

// F2 Dev > Testing: how close to the middle of the screen (degrees off the camera's axis) counts as looking at the
// boss. In memory only. Any thread.
void SetLookDegrees(float deg);
float LookDegrees();

// For the enemyinfotest probe: the state as of the last HUD update (game thread writes, any thread reads).
struct Status {
    uint64_t frame = 0;          // framelimiter frame (0 = none yet)
    bool installed = false;      // boss manager, World, reticle class and name lookup found
    int nameMode = 0, levelMode = 0;  // enemyinfo::NameMode / LevelMode
    bool bossRegistered = false; // the boss manager has a boss
    bool bossAlive = false;      // ... alive and in the world
    bool bossBar = false;        // the boss health bar is on screen
    double barTop = -1, barBottom = -1;  // its bounds (HUD stage units; -1 = not read)
    std::string name;            // the boss's name ("" = none)
    int level = 0;
    bool locked = false;         // locked on to the boss (its reticle on screen)
    bool reticleVisible = false; // the boss reticle control is visible (+0xF8 bit 0)
    float reticleOpacity = 0;    // its opacity (+0x50)
    float angle = 180;           // degrees off the middle of the screen
    bool looking = false;
    bool cameraOk = false;       // the camera matrix was read
    bool showLevel = false;      // decided: the level is in the label
    bool labelWanted = false;    // decided: the label is on screen
    double labelY = 0;           // decided: its y (top, or under a boss bar at the top)
    bool labelFound = false;     // the label's text field exists in the HUD movie (read back)
    bool labelVisible = false;   // its _visible (read back)
    std::string labelText;       // its text (read back)
    double labelWidth = 0;       // its textWidth (read back; 0 = nothing laid out)
    double labelReadY = 0;       // its _y (read back)
    std::string font;            // font the label uses ("" = none passed the glyph check)
    double glyphRatio = 0;       // glyph check: textWidth MMMMMMMM / iiiiiiii (about 1 = boxes)
};
bool Last(Status& out);
// The regular lock-on target (the focus reticle's +0x1C8 while that reticle is on screen) as of the last HUD update,
// nullptr if none. For gearscroll's lock-on wheel. Any thread.
void* LockedTarget();
// Probe: read the label back after every HUD update (costs a few movie reads). Any thread.
void SetProbe(bool on);
}  // namespace fixes::enemyinfo
