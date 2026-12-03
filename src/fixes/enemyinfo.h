#pragma once
// Boss name at the top of the screen ([HUD] BossName, enemyinfologic.h). See enemyinfo.cpp.
#include <cstdint>
#include <string>

namespace fixes::enemyinfo {
bool AlignToRow();          // F2 Dev > Testing: boss name lined up with the health / gear row (off: top centre)
void SetAlignToRow(bool on);
void Install();  // after fixes::hud (HUD update listener)
void Reload();   // re-read [HUD] BossName (menu)

// For the enemyinfotest probe: the state as of the last HUD update (game thread writes, any thread reads).
struct Status {
    uint64_t frame = 0;          // framelimiter frame (0 = none yet)
    bool installed = false;      // boss manager and name lookup found
    int nameMode = 0;            // enemyinfo::NameMode
    bool bossRegistered = false; // the boss manager has a boss
    bool bossAlive = false;      // ... alive and in the world
    bool bossBar = false;        // the boss health bar is on screen
    double barTop = -1, barBottom = -1;  // its bounds (HUD stage units; -1 = not read)
    std::string name;            // the boss's name ("" = none)
    bool labelWanted = false;    // decided: the label is on screen
    double labelY = 0;           // decided: its y (field top, HUD stage units)
    double labelScale = 1;       // decided: its scale (the lined-up part's [HUDLayout] Scale)
    double alignCentre = -1;     // decided: the stage y it is centred on (-1 = none: plain top)
    std::string aligned;         // "health" / "gear" / "none": the top-row part it lines up with
    bool moved = false;          // moved off that line to keep clear of another part / the boss bar
    double labelCx = 640;        // decided: the text's centre x (stage units)
    double gapL = -1, gapR = -1; // the gap between the health bars and the gear icon it's centred in (-1 = none)
    bool gearLastKnown = false;  // the gear icon wasn't drawn: its last place was used
    bool labelFound = false;     // the label's text field exists in the HUD movie (read back)
    bool labelVisible = false;   // its _visible (read back)
    std::string labelText;       // its text (read back)
    double labelWidth = 0;       // its textWidth (read back; 0 = nothing laid out)
    double labelReadY = 0;       // its _y (read back)
    double labelReadScale = 0;   // its _yscale (read back, percent)
    double labelReadX = 0;       // its _x (read back)
    double labelReadCx = 0;      // the text's centre x on the stage (read back: getLineMetrics, else the box's middle)
    bool lineMetrics = false;    // labelReadCx came from getLineMetrics
    std::string fmtFont;         // its text format now (read back): font, size, colour
    double fmtSize = 0, fmtColor = -1;
    std::string font;            // font the label uses ("" = it failed the glyph check)
    double glyphRatio = 0;       // glyph check: textWidth MMMMMMMM / iiiiiiii (about 1 = boxes)
};
bool Last(Status& out);
// The regular lock-on target (the focus reticle's +0x1C8 while that reticle is on screen) as of the last HUD update,
// nullptr if none. For gearscroll's lock-on wheel. Any thread.
void* LockedTarget();
// The boss the boss manager has now (script registerBoss): false if none. alive = health above 0 and in a world; name
// = its display name ("" if unknown). Game thread (the dev toolkit's boss command, during the HUD update).
bool RegisteredBoss(void*& boss, bool& alive, std::string& name);
// Probe: read the label back after every HUD update (costs a few movie reads). Any thread.
void SetProbe(bool on);
}  // namespace fixes::enemyinfo
