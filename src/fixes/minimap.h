#pragma once
#include <cstdint>

#include "minimaplogic.h"

// Minimap markers on wide screens (#20): above 16:9 the game drew quest markers, Dust, the waypoint and the other
// minimap icons too far right and on a ring too large, outside the minimap. DS2Fix places them for the minimap as the
// HUD movie shows it, at any aspect ratio; up to 16:9 the game's own numbers are used untouched. Always on. See
// minimap.cpp and minimaplogic.h.
namespace fixes::minimap {
void Install();

// Movable minimap ([HUDLayout] Minimap*, minimapmovelogic.h): fixes/hud.cpp moves the minimap clip by the hudcanvas
// stage transform p -> (tx, ty) + k p and gives the same transform here (identity: k 1, t 0 = the game's place); the
// markers' circle is moved with it, so they stay on the minimap. Any thread.
void SetMove(double k, double tx, double ty);
void GetMove(double& k, double& tx, double& ty);

// For the test probe (src/minimaptest.cpp): the marker placement on (default) / off to compare. Any thread.
void SetMarkerFix(bool on);
bool MarkerFix();

// ---- For the in-game check (src/minimaptest.cpp)
constexpr int kMaxMarkers = 48;
struct Marker {
    float x = 0, y = 0;       // on screen (window pixels)
    bool outOfRange = false;  // the game put it on the ring (its target is farther than the minimap shows)
};
struct Sample {
    uint64_t frame = 0;  // framelimiter frame of the draw (0 = none yet)
    int w = 0, h = 0;    // the window size the HUD gives the minimap (HudMinimap vtbl[0x348])
    bool corrected = false;           // this draw used DS2Fix's placement
    double moveK = 1, moveX = 0, moveY = 0;  // the minimap's move (SetMove) this draw used
    minimaplogic::Placement game;     // the game's values (+0x1A0, +0x1C4, +0x1C8, +0x1CC)
    minimaplogic::Placement used;     // the values the marker pass got
    minimaplogic::Fields fields;      // the HudMinimap fields as the game had them (properties and init values)
    float base[6] = {1, 0, 0, 0, 1, 0};  // the canvas' transform at the draw (row-major, first two rows)
    double cx = 0, cy = 0, ring = 0;  // the marker pass' circle on screen
    int markers = 0, dropped = 0;
    Marker m[kMaxMarkers];
    void* map = nullptr;  // the map object (DSMapManager) the markers belong to (null without a marker)
};
// While on, every minimap draw records a Sample (and its markers' places). Any thread.
void SetSampling(bool on);
// The last finished sample; false if none.
bool LastSample(Sample& out);
uint64_t Draws();           // minimap draws seen
uint64_t CorrectedDraws();  // of those, drawn with DS2Fix's placement
}  // namespace fixes::minimap
