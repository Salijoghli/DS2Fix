#pragma once
// Where the minimap goes: the screen's corner on screens wider than 16:9 (presets Original, Compact, Large), or the
// player's own place ([HUDLayout] MinimapX / MinimapY / MinimapScale, preset Custom). Pure maths, unit tested
// (tests/test_minimapmove.cpp).
//
// On a wider screen the game leaves the minimap at the right edge of the middle 16:9 area (the stage below is shown
// whole and centred): 551 px from the screen's edge at 3440x1440, 111 at 2560x1440, while the health bars and the gear
// icon move out with the width. CornerShift moves it by the room beside the stage, so it keeps its 16:9 distance to
// the screen's real edges. Centered keeps it in the middle area; 16:9 and narrower screens have no such room: no move.
//
// The minimap picture is the hudcanvas clip _root.hudminimap (1280x720 stage, shown whole and centred: ShowAll); its
// markers are drawn by the engine in a circle of their own (HudMinimap's MapOffset / MapRadius / RadiusOffset, see
// minimaplogic.h). Moving the minimap is one transform of the hudcanvas stage, M(p) = (tx, ty) + k p, applied to both:
// the clip (_x / _y / _xscale / _yscale) in fixes/hud.cpp and the markers' circle (MapOffset -> M(MapOffset),
// MapRadius and RadiusOffset times k) in fixes/minimap.cpp. So the markers stay on the minimap's ring at any place,
// scale and screen shape.
//
// M is worked out as for the other HUD parts (hudpresetlogic.h): the minimap's content where the game puts it, in
// pixels, scaled about its anchor (hudpresets::ScaleAnchor: the bottom-right corner, where the game has it), moved by
// X / Y (1 unit = 1 hudcanvas stage unit, as for the other hudcanvas parts) and kept on screen (hudpresets::Place).
// X 0, Y 0, Scale 100 is the identity: the game's place, nothing written.
#include <algorithm>
#include <cmath>

#include "hudpresetlogic.h"
#include "minimaplogic.h"

namespace minimapmove {
constexpr double kStageW = 1280.0, kStageH = 720.0;

// Stage units -> stage units: p -> (tx, ty) + k p.
struct Xform {
    double k = 1, tx = 0, ty = 0;
    double X(double x) const { return tx + k * x; }
    double Y(double y) const { return ty + k * y; }
    bool Identity(double tol = 1e-6) const {
        return std::fabs(k - 1) <= tol && std::fabs(tx) <= tol && std::fabs(ty) <= tol;
    }
};

inline bool IsDefault(const hudpresets::Layout& l) { return l.x == 0 && l.y == 0 && l.scale == 100; }

// The presets that put the minimap in the screen's own corner on wide screens (hudpresets::Level).
inline bool InCorner(int level) {
    return level == hudpresets::kOriginal || level == hudpresets::kCompact || level == hudpresets::kLarge;
}

// The layout in use: the ini values while the preset is Custom, else the default (the presets only use InCorner).
inline hudpresets::Layout InUse(bool custom, const hudpresets::Layout& ini) {
    if (!custom) return {};
    hudpresets::Layout l = ini;
    if (!std::isfinite(l.x)) l.x = 0;
    if (!std::isfinite(l.y)) l.y = 0;
    l.scale = std::isfinite(l.scale) ? std::clamp(l.scale, hudpresets::kScaleMin, hudpresets::kScaleMax) : 100;
    return l;
}

// The hudcanvas stage shown whole and centred in a w x h window: scale and offset (pixels).
struct ShowAll {
    double s = 1, ox = 0, oy = 0;
};
inline ShowAll ShowAllOf(double w, double h) {
    ShowAll m;
    m.s = std::min(w / kStageW, h / kStageH);
    m.ox = (w - kStageW * m.s) / 2;
    m.oy = (h - kStageH * m.s) / 2;
    return m;
}
inline hudpresets::Rect ToPixels(const hudpresets::Rect& r, double w, double h) {
    ShowAll m = ShowAllOf(w, h);
    return {m.ox + m.s * r.l, m.oy + m.s * r.t, m.ox + m.s * r.r, m.oy + m.s * r.b};
}

// Stage units from the middle 16:9 area's right edge to the screen's (0 at 16:9 and narrower).
inline double CornerShift(double w, double h) {
    if (!(w > 0 && h > 0) || !minimaplogic::Wide(w, h)) return 0;
    ShowAll m = ShowAllOf(w, h);
    return m.ox / m.s;
}

// The transform for the minimap whose content where the game puts it is `def` (stage units), with layout `l` on a
// w x h window. The default layout: the screen's corner with `corner` (InCorner), else the game's place (identity).
inline Xform Compute(const hudpresets::Rect& def, const hudpresets::Layout& l, double w, double h, bool corner = false) {
    if (IsDefault(l)) {
        Xform x;
        if (corner) x.tx = CornerShift(w, h);
        return x;
    }
    if (!(w > 0 && h > 0) || !(def.w() > 0 && def.h() > 0)) return {};
    ShowAll m = ShowAllOf(w, h);
    hudpresets::Part p;
    p.valid = true;
    p.def = ToPixels(def, w, h);
    p.unit = m.s;
    hudpresets::ScaleAnchor(p.def, w, h, p.px, p.py);
    hudpresets::Rect n = hudpresets::Place(p, l, w, h);
    Xform x;
    x.k = l.scale / 100.0;
    x.tx = (n.l - m.ox) / m.s - x.k * def.l;
    x.ty = (n.t - m.oy) / m.s - x.k * def.t;
    return x;
}

// A rect through the transform (k > 0).
inline hudpresets::Rect Apply(const Xform& x, const hudpresets::Rect& r) { return {x.X(r.l), x.Y(r.t), x.X(r.r), x.Y(r.b)}; }

// A rect back through the transform: where the game has what is drawn at `r`.
inline hudpresets::Rect Undo(const Xform& x, const hudpresets::Rect& r) {
    return {(r.l - x.tx) / x.k, (r.t - x.ty) / x.k, (r.r - x.tx) / x.k, (r.b - x.ty) / x.k};
}

// Where the minimap is drawn on a w x h screen (pixels) with layout `l` / `corner`, from where the game had it
// (`def`, pixels) on a dw x dh one.
inline hudpresets::Rect DrawnAt(const hudpresets::Rect& def, double dw, double dh, const hudpresets::Layout& l, bool corner,
                                double w, double h) {
    ShowAll m = ShowAllOf(dw, dh);
    hudpresets::Rect s{(def.l - m.ox) / m.s, (def.t - m.oy) / m.s, (def.r - m.ox) / m.s, (def.b - m.oy) / m.s};
    return ToPixels(Apply(Compute(s, l, w, h, corner), s), w, h);
}

// The clip's transform (_x, _y, _xscale, _yscale) through M, from the one the game gave it.
struct ClipXform {
    double x = 0, y = 0, sx = 100, sy = 100;
};
inline ClipXform Apply(const Xform& m, const ClipXform& base) { return {m.X(base.x), m.Y(base.y), base.sx * m.k, base.sy * m.k}; }

// The game's marker circle in stage units (MapOffset, MapRadius, RadiusOffset * 1280) through M.
struct Circle {
    double offX = 0, offY = 0, mapRadius = 0, ro1280 = 0;
};
inline Circle Apply(const Xform& m, const Circle& c) { return {m.X(c.offX), m.Y(c.offY), c.mapRadius * m.k, c.ro1280 * m.k}; }
}  // namespace minimapmove
