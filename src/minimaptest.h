#pragma once
// Probe for the minimap markers on wide screens (src/fixes/minimap.cpp, #20). Inactive unless the flag file
// DS2Fix_minimaptest is in the game folder at launch: then it deletes the flag file and, once Death is in gameplay
// with the minimap drawn (plus "delay=<s>", default 5), runs at the start size and then at each "sizes=" size
// (default 2560x1080,3840x1080,1920x1200: 21:9, 32:9, 16:10; "sizes=none" for the start size only; a size larger
// than the monitor becomes the largest of its shape that fits, minimaplogic::FitToMonitor), changed live
// through the options screen's own call (fixes/resolution.cpp, never saved), then back to the start size. At each size:
//   game   the fix off (the game's own marker placement), "hold=<s>" (default 3) of minimap draws;
//   fixed  the fix on, the same.
// Every minimap draw is compared with the minimap clip as the movie draws it: the clip's getBounds (_root.hudminimap)
// through Stage.visibleRect (ShowAll if unreadable) to window pixels, against the marker pass' circle and every
// marker's place on screen (read in the game's icon draw). Per phase one line: the clip's circle, the markers' ring,
// their offset from the clip in stage units (the same at every size when the markers follow the minimap), how many
// markers lay outside the clip's circle (and by how much). "SHOT minimap_<W>x<H>_<game|fixed>" lines for screenshots.
// "MinimapTest: RESULT PASS|FAIL|SKIP": PASS when, at every size, the fixed phase has no marker outside and its ring
// sits where it sits at the start size (16:9: the baseline, offset within 2 stage units, size within 3 %), and at the
// 16:9-or-narrower sizes the values used are exactly the game's for that size started fresh (minimaplogic::FreshGame:
// at the start size the game's own; after a live change the game keeps its start size's values, which the fix
// replaces, so there "with DS2Fix's placement" draws are expected and logged as such). The size at launch can be set
// with "res=<w>x<h>" (fixes/resolution.cpp reads it). Unless a waypoint is set (or "waypoint=0"), it places DS2Fix's
// waypoint 30000 units east of Death first, so at least one marker sits on the minimap's ring (its edge), and clears it
// at the end. Movable minimap ([HUDLayout] Minimap*, minimapmovelogic.h): "moves=x:y:scale,..." (e.g.
// "moves=-600:-200:100,0:0:150,-1000:-400:60") adds one phase per move at every size after "fixed": the preset set to
// Custom and MinimapX / Y / Scale to the values (config overrides, never saved), "SHOT minimap_<W>x<H>_move<n>". A
// move phase passes when the clip's bounds are where minimapmovelogic puts the fixed phase's clip (within 1 stage
// unit), the marker pass used the same move in every draw, the markers' ring sits on the clip at the baseline's offset
// and size times the scale, and no marker lies outside the clip's circle. The fixed phase also checks the minimap's place with
// the ini's preset: in the screen's corner on a wide screen (minimapmove::CornerShift; Centered: the game's place), never
// moved at 16:9 and narrower. "presets=1": the same for Original, Centered and Large, one phase each after "fixed"
// (overrides, "SHOT minimap_<W>x<H>_<Preset>"). Zero cost without the flag file.
#include <string>

namespace minimaptest {
// After fixes::minimap, fixes::hud and fixes::resolution.
void Install(const std::wstring& gameDir);
}  // namespace minimaptest
