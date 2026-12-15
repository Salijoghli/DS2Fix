#pragma once
// Movable minimap ([HUDLayout] MinimapX / MinimapY / MinimapScale; used while the HUD layout preset is Custom, every
// preset puts the minimap where the game does). Pure maths, unit tested (tests/test_minimapmove.cpp).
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

// The layout in use: the ini values while the preset is Custom, else the game's place (presets don't move it).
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

// The transform for the minimap whose content where the game puts it is `def` (stage units), with layout `l` on a
// w x h window. Identity for the default layout or when nothing is known.
inline Xform Compute(const hudpresets::Rect& def, const hudpresets::Layout& l, double w, double h) {
    if (IsDefault(l) || !(w > 0 && h > 0) || !(def.w() > 0 && def.h() > 0)) return {};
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
