#pragma once
// World map icon sizes and the collectibles' overlap spread (fixes/collectibles.cpp draws, fixes/worldmap.cpp reads
// the game's values). Pure logic, unit tested in tests/test_mapicons.cpp.
//
// The full map's quad drawer (0x140919E94, icon pass) draws a map icon `size` map icon units square as a quad
// centred on its projected position, size * IconScreenSizeScale^2 / viewport width clip units across (clip x spans
// 2), i.e. size * scale^2 / 2 screen PIXELS whatever the resolution; IconScreenSizeScale is MapParams +0x30, the
// viewport the renderer's (the same one the view function takes the aspect from). The full map is orthographic and
// shows view width world units across the viewport, so one map icon unit is view width * scale^2 / (2 * viewport
// width) world units. The collectibles once took map icon units as 1280 across the screen: at 2560 px and scale 1
// four times too big, so items three icons apart on screen were taken as overlapping and pulled onto a circle two
// icons wide around their middle, a fixed distance on screen that the map art under them did not keep when zooming.
// Even at the right size, a spread measured on screen changes with the zoom (groups form and break up as items come
// closer on screen, and the offset is a fixed number of pixels while the map scales), so icons still jumped a little.
// SpreadAtGameZoom therefore measures it once, at the map's own scale (MapParams ViewWidth, without any zoom): the
// groups and the offsets are fixed in world units, the same at every zoom and pan, so an icon never moves against
// the map. Zoomed in, spread icons sit further apart on screen; zoomed out, they may overlap again.
//
// Resolution: a fixed pixel size made the icons half their 1080p share of the screen at 4K ("veeeery tiny", a player
// at 2160p). DS2Fix scales IconScreenSizeScale in the quad drawer (worldmap.cpp, full map only) by
// sqrt(ResolutionFactor), so an icon is ResolutionFactor times its pixel size: the share of the screen it has at
// 1080p (viewport height / 1080, never below 1), at any resolution and right after a resolution change (read each
// draw). Everything that measures icons (the spread, the log) uses that scaled value.

#include <cmath>
#include <cstddef>
#include <vector>

namespace mapiconlogic {
constexpr float kStageWidth = 1280.0f;  // the fallback: map icon units as the map movie's stage units

constexpr float kRefHeight = 1080.0f;  // icons keep the share of the screen they have at this viewport height

// How much bigger than the game's fixed pixel size icons are drawn at a viewport `vpH` pixels high: vpH / 1080,
// never below 1 (nothing changes at 1080p and below); 1 for an unknown height.
inline float ResolutionFactor(float vpH) {
    if (!(vpH > 0) || !std::isfinite(vpH)) return 1.0f;
    return vpH > kRefHeight ? vpH / kRefHeight : 1.0f;
}

// The IconScreenSizeScale DS2Fix gives the quad drawer: the size goes with the scale squared.
inline float ScaledIconScale(float scale, float vpH) { return scale * std::sqrt(ResolutionFactor(vpH)); }

// Screen pixels across of an icon `units` map icon units square.
inline float IconPixels(float units, float scale) { return units * scale * scale * 0.5f; }

// World units per map icon unit on the full map; 0 without a view. Without the game's icon scale or viewport width
// it falls back to the stage guess (1280 units across).
inline float WorldPerUnit(float viewWidth, float scale, float viewportW) {
    if (!(viewWidth > 0) || !std::isfinite(viewWidth)) return 0;
    if (!(scale > 0) || !(viewportW > 0) || !std::isfinite(scale) || !std::isfinite(viewportW))
        return viewWidth / kStageWidth;
    return viewWidth * scale * scale / (2.0f * viewportW);
}

// Items (anything with float x, y in world units) that lie closer than nearDist to each other (chained, in order)
// are put on a circle of `radius` around their middle, the first one on the left, so they don't cover each other.
// Groups of more than 8 (a dense field, zoomed out) and single items stay on their spots.
template <class T>
void Spread(std::vector<T>& items, float nearDist, float radius) {
    if (items.size() < 2 || !(nearDist > 0)) return;
    std::vector<int> group(items.size(), -1);
    for (size_t i = 0; i < items.size(); ++i) {
        if (group[i] >= 0) continue;
        group[i] = static_cast<int>(i);
        std::vector<size_t> members{i};
        for (size_t m = 0; m < members.size(); ++m)  // everything chained to the group
            for (size_t j = i + 1; j < items.size(); ++j)
                if (group[j] < 0 && std::fabs(items[j].x - items[members[m]].x) < nearDist &&
                    std::fabs(items[j].y - items[members[m]].y) < nearDist) {
                    group[j] = static_cast<int>(i);
                    members.push_back(j);
                }
        if (members.size() < 2 || members.size() > 8) continue;
        float cx = 0, cy = 0;
        for (size_t m : members) {
            cx += items[m].x;
            cy += items[m].y;
        }
        cx /= members.size();
        cy /= members.size();
        for (size_t k = 0; k < members.size(); ++k) {
            float a = 3.14159265f * (1.0f + 2.0f * k / members.size());  // first one to the left
            items[members[k]].x = cx + radius * std::cos(a);
            items[members[k]].y = cy + radius * std::sin(a);
        }
    }
}

// The class of a map region's room meshes among its tiles that carry a room number: the most frequent one, icons
// left out (chests, doors and vendors have a room too, and outnumber the rooms on the Forge Lands map: 19 to
// 18). -1 = none. `tiles`: anything with .vtbl, .room and .icon.
template <class T>
int RoomMeshTile(const T* tiles, int n) {
    int best = -1, bestCount = 0;
    for (int i = 0; i < n; ++i) {
        if (tiles[i].room <= 0 || tiles[i].icon || (best >= 0 && tiles[i].vtbl == tiles[best].vtbl)) continue;
        int c = 0;
        for (int j = 0; j < n; ++j) c += tiles[j].vtbl == tiles[i].vtbl && tiles[j].room > 0;
        if (c > bestCount) {
            bestCount = c;
            best = i;
        }
    }
    return best;
}

// The collectibles' spread: items closer than `nearFrac` of an icon `markerUnits` wide, at the map's own scale
// (refViewWidth = MapParams ViewWidth world units across the viewport, scale = IconScreenSizeScale, vpW = viewport
// width in pixels), go on a circle of `radiusFrac` of that icon around their middle. Nothing here depends on the
// zoom: the result is the same world positions at every zoom. False (nothing moved) without the game's values.
template <class T>
bool SpreadAtGameZoom(std::vector<T>& items, float refViewWidth, float scale, float vpW, float markerUnits,
                      float nearFrac, float radiusFrac) {
    if (!(scale > 0) || !(vpW > 0)) return false;
    float per = WorldPerUnit(refViewWidth, scale, vpW);
    if (!(per > 0)) return false;
    Spread(items, markerUnits * nearFrac * per, markerUnits * radiusFrac * per);
    return true;
}
}  // namespace mapiconlogic
