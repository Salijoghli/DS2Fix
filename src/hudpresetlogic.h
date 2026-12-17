#pragma once
// HUD layout presets ([HUDLayout] Preset): one choice that sets X / Y / Scale of every movable HUD part at once.
// Pure, unit tested (tests/test_hudpresets.cpp) without a game; fixes/hud.cpp measures each part on screen and
// settings.cpp writes the result through the normal settings::Write path.
//
// The presets are not fixed numbers: the game places its parts in pixels that depend on the resolution and the
// aspect ratio, so a preset is a rule applied to where the game itself puts each part right now (the "default rect":
// the part's visible content as the game draws it, in pixels), on the current screen:
//   Original  every part where the game puts it (X 0, Y 0, Scale 100). The minimap: see minimapmovelogic.h.
//   Compact   80% size, and half as far from the screen edges it sits at.
//   Centered  parts outside the centred 16:9 area (ultrawide screens) are pulled in, keeping their distance from
//             the edge, now the edge of that area; same size. On 16:9 and narrower screens nothing moves.
//   Large     125% size (TV / readability), same distance from the edges; never larger than the screen.
// Each part is anchored to the screen edges nearest to it (left / right third, top / bottom third; the middle third
// keeps the part's centre), and its Scale is applied about that anchor (ScaleAnchor), in the game too. Parts that
// belong together (potions under the health bar) move as a group (kLeader, PlaceDocked). A part can also be made of several
// pieces the game draws separately (Souls: the gilt and the gem / Boatman coin counters, one row): its rect is their
// union (Union), so they share one anchor and one scale. Every result is kept inside the screen.

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace hudpresets {

enum Level { kOriginal, kCompact, kCentered, kLarge, kCount };
constexpr int kCustom = kCount;  // the player moved or scaled a part himself

// Ini text of each level, then Custom (Choice values of [HUDLayout] Preset, in menu order).
inline constexpr const wchar_t* kNames[kCount + 1] = {L"Original", L"Compact", L"Centered", L"Large", L"Custom"};
inline constexpr int kDefault = kCompact;

// The movable parts, in [HUDLayout] order: ini keys <Part>X, <Part>Y, <Part>Scale.
constexpr int kParts = 6;
inline constexpr const wchar_t* kPartKeys[kParts] = {L"Health", L"Potions", L"ActiveGear", L"BossHealth", L"ButtonPrompts",
                                                     L"Souls"};

constexpr double kCompactScale = 80, kLargeScale = 125;
constexpr double kCompactMargin = 0.5;  // Compact: this much of the distance to the anchored edge is kept
constexpr double kXRange = 1280, kYRange = 720, kScaleMin = 10, kScaleMax = 400;  // the settings' ranges

inline int Index(const wchar_t* name) {
    for (int i = 0; i <= kCount; ++i)
        if (_wcsicmp(kNames[i], name) == 0) return i;
    return -1;
}

// The preset in use from the [HUDLayout] Preset line (`line`, "" = missing) and whether every part is at the game's
// place (X 0, Y 0, Scale 100). A missing line is the default preset (worked out for the screen at first start, as if
// picked), unless a part was moved (an ini from before the line existed): Custom. A line left at Original with a part
// moved is Custom; unknown text is Original (Custom with a part moved).
inline int LineLevel(const wchar_t* line, bool partsDefault) {
    if (!line || !*line) return partsDefault ? kDefault : kCustom;
    int level = Index(line);
    if (level < 0 || level == kOriginal) return partsDefault ? kOriginal : kCustom;
    return level;
}

// The minimap's keys (MinimapX / Y / Scale, minimapmovelogic.h): not one of the preset parts above (every preset leaves
// them at X 0, Y 0, Scale 100; the screen's corner on wide screens needs no values), used only with Custom.
inline constexpr const wchar_t* kMinimapKey = L"Minimap";

// A [HUDLayout] key that a preset sets (<Part>X / Y / Scale, the minimap's too).
inline bool IsMember(const wchar_t* section, const wchar_t* key) {
    if (_wcsicmp(section, L"HUDLayout") != 0) return false;
    auto is = [&](const wchar_t* p) {
        size_t n = std::wcslen(p);
        if (_wcsnicmp(key, p, n) != 0) return false;
        const wchar_t* rest = key + n;
        return _wcsicmp(rest, L"X") == 0 || _wcsicmp(rest, L"Y") == 0 || _wcsicmp(rest, L"Scale") == 0;
    };
    for (auto* p : kPartKeys)
        if (is(p)) return true;
    return is(kMinimapKey);
}

struct Rect {
    double l = 0, t = 0, r = 0, b = 0;
    double w() const { return r - l; }
    double h() const { return b - t; }
};

// Two measured rects the same within `tol` on every edge.
inline bool Near(const Rect& a, const Rect& b, double tol) {
    return std::fabs(a.l - b.l) <= tol && std::fabs(a.t - b.t) <= tol && std::fabs(a.r - b.r) <= tol &&
           std::fabs(a.b - b.b) <= tol;
}

// A part's measured content, kept steady: a different measurement replaces it only once it has been measured the
// same (within `tol`) for `hold` seconds in a row. A short animation caught by a measure (the gear icon's ink flash
// after a gear use, which reaches the movie's stage edges) doesn't move the part, its box or what follows the box.
// The first measurement is taken at once.
struct SteadyRect {
    Rect cur, cand;
    bool have = false, haveCand = false;
    double candSince = 0;
    // One measurement at time `now` (seconds). True when `cur` changed.
    bool Step(const Rect& m, double now, double hold = 2.0, double tol = 0.5) {
        if (!have) {
            cur = m;
            have = true;
            haveCand = false;
            return true;
        }
        if (Near(m, cur, tol)) {
            haveCand = false;
            return false;
        }
        if (!haveCand || !Near(m, cand, tol)) {
            cand = m;
            haveCand = true;
            candSince = now;
            return false;
        }
        if (now - candSince < hold) return false;
        cur = m;
        haveCand = false;
        return true;
    }
};

// One part, measured in pixels: `def` = its visible content where the game puts it (no DS2Fix move), (px, py) = the
// point its Scale is applied about (ScaleAnchor of `def`), `unit` = pixels per HUD unit of its X / Y.
struct Part {
    bool valid = false;
    Rect def;
    double px = 0, py = 0;
    double unit = 1;
    double drift = 0;  // the health part only: HealthDrift
};

struct Layout {
    double x = 0, y = 0, scale = 100;  // [HUDLayout] <Part>X / Y / Scale
};

// Smallest rect holding both (a part made of several pieces: Souls = gilt counter + gem counter).
inline Rect Union(const Rect& a, const Rect& b) {
    return {std::min(a.l, b.l), std::min(a.t, b.t), std::max(a.r, b.r), std::max(a.b, b.b)};
}

// The gear icon movie's content (HudActiveGear: _root = activeDisplay {iconSecondary, iconGear} + ruinControl), the
// anchor the HUD layout scales the gear box about. getBounds of _root is not steady: clips drawn at alpha 0 still
// count, and some take other poses for a few seconds after a menu closes (measured in game 2026-12-14: the hidden
// secondary icon reaching out to 76.8,92.9, and after other pause menus the content at 84.7,0 instead of 91,4), which
// moved the gear box 2 px (y 57 -> 55 at 1440p). The icon art itself (iconGear.iconMC.iconMCSub, 143,48..207,112 in
// every pose) never moves, so the content is that art with the margins the gear icon and the Ruin bar have around it
// at rest (91,4..318.4,276.3: iconGear 91,4..318.4,143 + ruinControl 108.8,119.8..257.2,276.3). `whole` (the old
// measure) only when the art can't be measured.
constexpr double kGearArtL = 52, kGearArtT = 44, kGearArtR = 111.4, kGearArtB = 164.3;
inline Rect GearContent(const Rect& whole, bool artMeasured, const Rect& art) {
    if (!artMeasured) return whole;
    return {art.l - kGearArtL, art.t - kGearArtT, art.r + kGearArtR, art.b + kGearArtB};
}

inline bool Inside(const Rect& r, double w, double h, double tolerance = 0) {
    return r.l >= -tolerance && r.t >= -tolerance && r.r <= w + tolerance && r.b <= h + tolerance;
}

enum Anchor { kStart, kMiddle, kEnd };
inline Anchor AnchorOf(double lo, double hi, double size) {
    double c = (lo + hi) / 2;
    return c < size / 3 ? kStart : c > size * 2 / 3 ? kEnd : kMiddle;
}

// The point a part is scaled about, so that scaling keeps it where it is: the point of its content nearest the
// screen edge or corner it sits at (left / right third -> that edge, middle third -> the centre; same for top /
// bottom). Health (top-left) scales about its content's top-left, the gear icon about its top-right, and so on.
inline double AnchorPoint(double lo, double hi, double size) {
    switch (AnchorOf(lo, hi, size)) {
        case kStart: return lo;
        case kEnd: return hi;
        default: return (lo + hi) / 2;
    }
}
inline void ScaleAnchor(const Rect& def, double w, double h, double& ax, double& ay) {
    ax = AnchorPoint(def.l, def.r, w);
    ay = AnchorPoint(def.t, def.b, h);
}

// Where the part's content goes with this layout before it is kept on screen (pixels): scaled about (px, py), then
// moved by X / Y.
inline Rect PlaceFree(const Part& p, const Layout& l) {
    double s = l.scale / 100.0;
    double left = p.px + l.x * p.unit + s * (p.def.l - p.px);
    double top = p.py + l.y * p.unit + s * (p.def.t - p.py);
    return {left, top, left + s * p.def.w(), top + s * p.def.h()};
}

// Shift that keeps content [lo, hi] inside [regLo, regHi] on one axis; content larger than that keeps the edge
// (or the centre) it is anchored to.
inline double KeepInShift(double lo, double hi, double regLo, double regHi, Anchor a) {
    double n = hi - lo;
    if (n > regHi - regLo) {
        if (a == kStart) return regLo - lo;
        if (a == kEnd) return regHi - hi;
        return (regLo + regHi) / 2 - (lo + hi) / 2;
    }
    return std::clamp(lo, regLo, regHi - n) - lo;
}

// Where the part's content ends up on a w x h screen (pixels): PlaceFree, then kept inside the screen (or as far
// outside it as the game itself draws the part), so neither Scale nor X / Y can push a part off screen.
inline Rect Place(const Part& p, const Layout& l, double w, double h) {
    Rect r = PlaceFree(p, l);
    double sx = KeepInShift(r.l, r.r, std::min(0.0, p.def.l), std::max(w, p.def.r), AnchorOf(p.def.l, p.def.r, w));
    double sy = KeepInShift(r.t, r.b, std::min(0.0, p.def.t), std::max(h, p.def.b), AnchorOf(p.def.t, p.def.b, h));
    return {r.l + sx, r.t + sy, r.r + sx, r.b + sy};
}

// Button prompts kept off the subtitles (fixes/hud.cpp; the "Skip" prompt in a cutscene with subtitles). The
// subtitle line sits at the bottom centre and the prompts bottom right; in the game's layout they don't meet, but a
// layout can put the prompts on the line (Compact moves them down: v0.6 report 2026-12-08, the "Skip" over the line).
// While a line is up the prompts are moved out of its way, straight up or down, nothing else changes.
//
// The area the subtitles took during the current run of lines (pixels): every line's text rect joined since the run
// began, so the prompts don't jump with each line; the run ends `hold` seconds after the last line left.
struct SubtitleZone {
    Rect r;
    bool have = false;
    double lastSeen = 0;
    // One HUD update at `now` (seconds): `shown` = a line is up, at `line`.
    void Step(bool shown, const Rect& line, double now, double hold = 1.0) {
        if (shown && line.w() > 0 && line.h() > 0) {
            r = have ? Union(r, line) : line;
            have = true;
            lastSeen = now;
        } else if (have && now - lastSeen > hold) {
            have = false;
        }
    }
};

// Content `p` (pixels) moved so it keeps `gap` clear of `zone` on a screen `h` high: unchanged when they don't meet;
// else moved straight up above the zone or down below it, whichever is the shorter move that stays on screen; when
// neither fits, to the screen edge on the side with more room (the least overlap there is).
inline Rect KeepOff(const Rect& p, const Rect& zone, double h, double gap) {
    bool meetX = p.l < zone.r + gap && p.r > zone.l - gap;
    bool meetY = p.t < zone.b + gap && p.b > zone.t - gap;
    if (!meetX || !meetY) return p;
    double up = zone.t - gap - p.b;    // <= 0
    double down = zone.b + gap - p.t;  // >= 0
    bool upFits = p.t + up >= 0, downFits = p.b + down <= h;
    double dy;
    if (upFits && downFits) dy = -up <= down ? up : down;
    else if (upFits) dy = up;
    else if (downFits) dy = down;
    else dy = zone.t >= h - zone.b ? -p.t : h - p.b;
    return {p.l, p.t + dy, p.r, p.b + dy};
}

// [HUDLayout] HealthSide, shown as "HUD corner": the corner of the health cluster (health medallion and bars, potions,
// combo counter; the gilt / gem row next to it in the bottom corners). Top left = the game's layout; Top right = its
// mirror image (art flipped in fixes/hud.cpp, the potions docked under the bars, the gear icon at the top-left); the
// bottom corners: see CornerDef below. "Left" / "Right" (the setting's older values) read as Top left / Top right.
enum Corner { kTopLeft, kTopRight, kBottomLeft, kBottomRight, kCorners };
inline constexpr const wchar_t* kCornerNames[kCorners] = {L"Top left", L"Top right", L"Bottom left", L"Bottom right"};
inline constexpr const char* kCornerTags[kCorners] = {"TopLeft", "TopRight", "BottomLeft", "BottomRight"};  // logs, SHOT
inline int CornerIndex(const wchar_t* text) {
    for (int i = 0; i < kCorners; ++i)
        if (_wcsicmp(kCornerNames[i], text) == 0) return i;
    if (_wcsicmp(text, L"Left") == 0) return kTopLeft;
    if (_wcsicmp(text, L"Right") == 0) return kTopRight;
    return -1;
}
inline bool CornerRight(int c) { return c == kTopRight || c == kBottomRight; }
inline bool CornerBottom(int c) { return c == kBottomLeft || c == kBottomRight; }
// Parts placed as the mirror image of the game's place with HealthSide = Right: Health, Potions, ActiveGear.
inline bool MirroredWithHealth(int part) { return part >= 0 && part <= 2; }

// Mirror image of a rect / a part on a w wide screen (about the screen's vertical centre line).
inline Rect Mirror(const Rect& r, double w) { return {w - r.r, r.t, w - r.l, r.b}; }
inline Part Mirror(const Part& p, double w) {
    Part m = p;
    m.def = Mirror(p.def, w);
    m.px = w - p.px;
    return m;
}

// Where a part's content ends up with its [HUDLayout] values, mirrored (HealthSide = Right) or not. A mirrored part is
// placed as the mirror image of the game's place and its X counts the other way (+ = toward the screen centre), so
// the result is exactly the mirror image of the unmirrored one and a preset's values fit both sides unchanged.
inline Rect PlaceSide(const Part& p, const Layout& l, double w, double h, bool mirrored) {
    if (!mirrored) return Place(p, l, w, h);
    return Place(Mirror(p, w), {-l.x, l.y, l.scale}, w, h);
}

// Where one piece of a part goes (pixels): `piece` is where the game puts it, `def` the whole part's rect (Union of
// its pieces) and `placed` = Place of the part with Scale `scale`. Every piece gets the part's scale and shift, so the
// pieces keep their offsets to each other (scaled).
inline Rect PlacePiece(const Rect& def, const Rect& placed, double scale, const Rect& piece) {
    double k = scale / 100.0;
    double l = placed.l + k * (piece.l - def.l), t = placed.t + k * (piece.t - def.t);
    return {l, t, l + k * piece.w(), t + k * piece.h()};
}

// New low edge on one axis for content [lo, hi] that becomes `n` long, on a screen [0, size]. `marginMul` scales
// the distance to the anchored edge; [regLo, regHi] is the area the part must sit in (the whole screen, or the
// centred 16:9 area for Centered), only used when the part is outside it.
inline double AxisPlace(double lo, double hi, double n, double size, double marginMul, double regLo, double regHi) {
    Anchor a = AnchorOf(lo, hi, size);
    double newLo;
    bool inRegion = lo >= regLo - 0.5 && hi <= regHi + 0.5;
    if (a == kMiddle) newLo = (lo + hi) / 2 - n / 2;
    else if (a == kStart) newLo = (inRegion ? 0 : regLo) + std::max(lo, 0.0) * marginMul;
    else newLo = (inRegion ? size : regHi) - std::max(size - hi, 0.0) * marginMul - n;
    if (n >= size) return (size - n) / 2;
    return std::clamp(newLo, 0.0, size - n);
}

// The layout of preset `level` for one part on a w x h pixel screen. Original (or a part that could not be
// measured) = the game's own layout. `maxScale` caps the preset's scale (KeepClear tries smaller ones).
inline Layout Compute(int level, const Part& p, double w, double h, double maxScale = kScaleMax) {
    Layout out;
    if (!p.valid || level <= kOriginal || level >= kCount || w <= 0 || h <= 0 || p.unit <= 0 || p.def.w() <= 0 ||
        p.def.h() <= 0)
        return out;
    double s = level == kCompact ? kCompactScale : level == kLarge ? kLargeScale : 100;
    s = std::min({s, maxScale, std::floor(100.0 * w / p.def.w()), std::floor(100.0 * h / p.def.h())});  // never larger than the screen
    s = std::clamp(s, kScaleMin, kScaleMax);
    double nw = p.def.w() * s / 100, nh = p.def.h() * s / 100;
    double marginMul = level == kCompact ? kCompactMargin : 1.0;
    double regW = level == kCentered ? std::min(w, h * 16.0 / 9.0) : w;
    double regLo = (w - regW) / 2, regHi = regLo + regW;
    if (level == kCentered && p.def.l >= regLo - 0.5 && p.def.r <= regHi + 0.5) return out;  // already in the area
    double left = AxisPlace(p.def.l, p.def.r, nw, w, marginMul, regLo, regHi);
    double top = level == kCentered ? std::clamp(p.def.t, 0.0, std::max(0.0, h - nh))
                                    : AxisPlace(p.def.t, p.def.b, nh, h, marginMul, 0, h);
    // left = px + x * unit + s * (def.l - px)  ->  x
    double k = s / 100;
    double xf = (left - p.px - k * (p.def.l - p.px)) / p.unit;
    double yf = (top - p.py - k * (p.def.t - p.py)) / p.unit;
    // Whole units, rounded toward the inside of the screen when plain rounding would put an edge just outside.
    out.scale = s;
    out.x = std::round(xf);
    out.y = std::round(yf);
    Rect r = PlaceFree(p, out);
    if (r.l < 0) out.x = std::ceil(xf);
    else if (r.r > w) out.x = std::floor(xf);
    if (r.t < 0) out.y = std::ceil(yf);
    else if (r.b > h) out.y = std::floor(yf);
    out.x = std::clamp(out.x, -kXRange, kXRange);
    out.y = std::clamp(out.y, -kYRange, kYRange);
    if (out.x == 0) out.x = 0;  // no "-0" in the ini
    if (out.y == 0) out.y = 0;
    return out;
}

// Parts that belong together: the potion slots sit under the health bar (as the game puts them; they are a separate
// clip in the HUD movie, not part of the health movie). They are docked to it wherever it goes (PlaceDocked): their
// place is worked out from the health bar's final rect, its scale and its side, and their own X / Y / Scale only move
// and size them from there. Index of the part each one follows, -1 = placed on its own. (The ammo pips and the Soul
// Splitter prompt follow the gear icon's box in fixes/hud.cpp whatever moves it.)
inline constexpr int kLeader[kParts] = {-1, 0, -1, -1, -1, -1};

// Where a docked part's content ends up (pixels, unmirrored): the game's offset from its leader's content, scaled with
// the leader's Scale, from where the leader ends up (Place); then moved by its own X / Y and sized by its own Scale
// (about that docked top-left corner), and kept inside the screen like any part.
inline Rect PlaceDocked(const Part& f, const Layout& fl, const Part& lead, const Layout& leadLayout, double w, double h) {
    Rect lr = Place(lead, leadLayout, w, h);
    double kl = leadLayout.scale / 100.0, kf = fl.scale / 100.0;
    double left = lr.l + kl * (f.def.l - lead.def.l) + fl.x * f.unit;
    double top = lr.t + kl * (f.def.t - lead.def.t) + fl.y * f.unit;
    Rect r{left, top, left + kf * f.def.w(), top + kf * f.def.h()};
    double sx = KeepInShift(r.l, r.r, std::min(0.0, f.def.l), std::max(w, f.def.r), AnchorOf(f.def.l, f.def.r, w));
    double sy = KeepInShift(r.t, r.b, std::min(0.0, f.def.t), std::max(h, f.def.b), AnchorOf(f.def.t, f.def.b, h));
    return {r.l + sx, r.t + sy, r.r + sx, r.b + sy};
}

// PlaceDocked with HealthSide = Right (`mirrored`): the mirror image of the whole group (leader and follower), so the
// potion slots sit under the mirrored health bar with the mirror image of the game's offset. Their art is not flipped.
inline Rect PlaceDockedSide(const Part& f, const Layout& fl, const Part& lead, const Layout& leadLayout, double w, double h,
                            bool mirrored) {
    Rect r = PlaceDocked(f, fl, lead, leadLayout, w, h);
    return mirrored ? Mirror(r, w) : r;
}

// On a screen wider than 16:9 the clips of the health group (potion slots, combo counter) drift away from the health
// part: they stay in the middle 16:9 area, the health movie's box is placed from the left edge. How far (pixels) beside
// their 16:9 distance: `originL` = where the health movie's stage starts (pixels; kHealthLeft units at 16:9: its box at
// -84 of 2560). Docked parts take it back (BesideHealth, Part::drift of the health part).
inline constexpr double kHealthLeft = -42;
inline double HealthDrift(double originL, double w, double h) {
    const double room = (w - h * 16 / 9) / 2;
    return room < 1 ? 0.0 : std::max(0.0, room - originL + kHealthLeft * h / 720);
}
// The same for the gear icon: on a wide screen the game gives its movie a wider box (4:3 at 21:9; the icon, a square stage,
// is drawn in its middle) further right, while the ammo pips, the overheat meter and the Soul Splitter prompt stay where
// they are at 16:9. How far (hudcanvas stage units) the icon's square is right of its 16:9 place, from the game's box.
inline constexpr double kGearLeft = 941.5;
inline double GearDrift(double boxL, double boxW, double boxH, double w, double h) {
    if ((w - h * 16 / 9) / 2 < 1) return 0;
    return std::max(0.0, boxL + std::max(0.0, boxW - boxH) / 2 - kGearLeft);
}
inline Rect BesideHealth(const Rect& f, double drift) { return {f.l - drift, f.t, f.r - drift, f.b}; }
inline Part BesideHealth(Part f, const Part& lead) {
    f.def = BesideHealth(f.def, lead.drift);
    return f;
}

// A follower's layout in a preset: the leader's scale, no move of its own (PlaceDocked keeps it under the leader).
inline Layout Follow(const Layout& leadLayout) { return {0, 0, leadLayout.scale}; }

// Where part `i` ends up with layouts `l` (pixels, unmirrored): Place, or PlaceDocked under its leader.
inline Rect PlaceAny(int i, const Part (&parts)[kParts], const Layout (&l)[kParts], double w, double h) {
    int lead = kLeader[i];
    if (lead >= 0 && parts[lead].valid) return PlaceDocked(BesideHealth(parts[i], parts[lead]), l[i], parts[lead], l[lead], w, h);
    return Place(parts[i], l[i], w, h);
}

// ---- overlaps ----
inline double Overlap(double l1, double r1, double l2, double r2) { return std::max(0.0, std::min(r1, r2) - std::max(l1, l2)); }

// Two HUD parts don't cover each other more than in the game's own layout: `a` / `b` where they are drawn, `ga` / `gb`
// where the game draws them (their overlap there, e.g. the potion slots inside the health part's rect, is allowed,
// grown by `k` = the larger of their scales / 100), `tol` pixels of slack. Rects only touching are clear.
inline bool Clear(const Rect& a, const Rect& b, const Rect& ga, const Rect& gb, double k, double tol = 0) {
    double ow = Overlap(a.l, a.r, b.l, b.r), oh = Overlap(a.t, a.b, b.t, b.b);
    if (ow <= tol || oh <= tol) return true;
    return ow <= k * Overlap(ga.l, ga.r, gb.l, gb.r) + tol && oh <= k * Overlap(ga.t, ga.b, gb.t, gb.b) + tol;
}

// The HUD's other visible clips, which have no [HUDLayout] values of their own: the combo counter (follows Health),
// the ammo pips and the Soul Splitter prompt's text (follow Gear), the minimap. `def` = where the game puts it
// (pixels), `lead` = the part it follows (it moves and scales with it like a docked part, PlaceDocked), -1 = none: it
// is drawn at `at` (`placed`; the minimap, minimapmove::DrawnAt) or where the game puts it. The presets keep the parts
// clear of these too.
struct Extra {
    bool valid = false;
    Rect def;
    int lead = -1;
    bool placed = false;
    Rect at;
    const Rect& Drawn() const { return placed ? at : def; }
};
constexpr int kMaxExtras = 8;

// Every visible piece with preset layouts `l` (pixels, unmirrored: the health group and the gear group swap sides as
// a whole with HealthSide = Right, a mirror image that keeps the same overlaps): the parts, then the extras. `group`:
// the part whose Scale sizes it (-1: fixed); `scale` its scale.
struct Pieces {
    int n = 0;
    Rect r[kParts + kMaxExtras], def[kParts + kMaxExtras];
    double scale[kParts + kMaxExtras] = {};
    int group[kParts + kMaxExtras] = {};
};
inline void PlaceAll(const Part (&parts)[kParts], const Layout (&l)[kParts], const Extra* extras, int nExtras, double w,
                     double h, Pieces& out) {
    out.n = 0;
    for (int i = 0; i < kParts; ++i) {
        if (!parts[i].valid || parts[i].def.w() <= 0 || parts[i].def.h() <= 0) continue;
        int g = kLeader[i] >= 0 && parts[kLeader[i]].valid ? kLeader[i] : i;
        out.r[out.n] = PlaceAny(i, parts, l, w, h);
        out.def[out.n] = parts[i].def;
        out.scale[out.n] = l[i].scale;
        out.group[out.n++] = g;
    }
    for (int e = 0; e < nExtras && e < kMaxExtras; ++e) {
        const Extra& x = extras[e];
        if (!x.valid || x.def.w() <= 0 || x.def.h() <= 0) continue;
        int g = x.lead >= 0 && x.lead < kParts && parts[x.lead].valid ? x.lead : -1;
        if (x.lead >= 0 && g < 0) continue;  // its leader was not measured: where it goes is not known
        Part f;
        f.valid = true;
        f.def = g == 0 ? BesideHealth(x.def, parts[0].drift) : x.def;
        f.unit = 1;
        ScaleAnchor(f.def, w, h, f.px, f.py);
        out.r[out.n] = g >= 0 ? PlaceDocked(f, {0, 0, l[g].scale}, parts[g], l[g], w, h) : x.Drawn();
        out.def[out.n] = x.def;
        out.scale[out.n] = g >= 0 ? l[g].scale : 100;
        out.group[out.n++] = g;
    }
}

// The first two pieces (not of the same group, neither in group `skip`) that cover each other more than in the game's
// layout (Clear); false if none.
inline bool FindConflict(const Pieces& p, int skip, int& a, int& b) {
    for (a = 0; a < p.n; ++a)
        for (b = a + 1; b < p.n; ++b) {
            if (p.group[a] == skip || p.group[b] == skip || (p.group[a] >= 0 && p.group[a] == p.group[b])) continue;
            if (!Clear(p.r[a], p.r[b], p.def[a], p.def[b], std::max(p.scale[a], p.scale[b]) / 100.0)) return true;
        }
    return false;
}

// The boss health bar sits bottom middle, between the gilt / gem row (bottom left) and the button prompts (bottom
// right). Large grows all three toward each other, and the gem counter ran into the bar's frame. KeepClear: if the bar
// covers another piece more than in the game's layout (Clear), it is moved up (away from its edge) just enough to be
// clear; when that takes more than its own height, a smaller scale (in 5% steps, down to 100% or the preset's own
// scale if smaller) is tried, and the first one that clears with a move of at most its height wins (else the one
// with the smallest move).
constexpr int kBossPart = 3;
inline void KeepClear(int level, const Part (&parts)[kParts], const Extra* extras, int nExtras, double w, double h,
                      Layout (&out)[kParts]) {
    const int i = kBossPart;
    const Part& p = parts[i];
    if (!p.valid || p.unit <= 0 || p.def.w() <= 0 || p.def.h() <= 0) return;
    auto clear = [&](const Layout& l) {
        Layout ls[kParts];
        for (int j = 0; j < kParts; ++j) ls[j] = out[j];
        ls[i] = l;
        Pieces pc;
        PlaceAll(parts, ls, extras, nExtras, w, h, pc);
        Rect r = Place(p, l, w, h);
        for (int j = 0; j < pc.n; ++j) {
            if (pc.group[j] == i) continue;
            if (!Clear(r, pc.r[j], p.def, pc.def[j], std::max(l.scale, pc.scale[j]) / 100.0)) return false;
        }
        return true;
    };
    double dir = AnchorOf(p.def.t, p.def.b, h) == kStart ? 1 : -1;  // away from the edge it sits at
    int maxSteps = static_cast<int>(std::ceil(h / p.unit));
    double s0 = out[i].scale, sMin = std::min(s0, 100.0);
    Layout best = out[i];
    double bestMove = -1;
    for (double s = s0;; s = std::max(sMin, s - 5)) {
        Layout l = s == s0 ? out[i] : Compute(level, p, w, h, s);
        double y0 = l.y;
        int n = 0;
        for (; n <= maxSteps; ++n) {
            l.y = y0 + dir * n;
            if (std::fabs(l.y) > kYRange || !Inside(PlaceFree(p, l), w, h, 0.5)) {
                n = maxSteps + 1;  // at the screen edge and still not clear
                break;
            }
            if (clear(l)) break;
        }
        if (n <= maxSteps) {
            double move = n * p.unit;
            if (move <= Place(p, l, w, h).h()) {
                out[i] = l;
                return;
            }
            if (bestMove < 0 || move < bestMove) best = l, bestMove = move;
        }
        if (s <= sMin) break;
    }
    if (bestMove >= 0) out[i] = best;
}

// Parts that grow into each other (Large on a narrow screen: the health bars and the gear icon with its ammo pips and
// Splitter prompt along the top edge): both groups are scaled back in 5% steps, not below 100% (there they are where
// the game puts them, as far apart as in its layout), until they are clear. The boss bar is left to KeepClear.
inline void ShrinkApart(int level, const Part (&parts)[kParts], const Extra* extras, int nExtras, double w, double h,
                        Layout (&out)[kParts]) {
    for (int iter = 0; iter < 200; ++iter) {
        Pieces pc;
        PlaceAll(parts, out, extras, nExtras, w, h, pc);
        int a, b;
        if (!FindConflict(pc, kBossPart, a, b)) return;
        bool shrunk = false;
        for (int g : {pc.group[a], pc.group[b]}) {
            if (g < 0 || out[g].scale <= 100) continue;
            out[g] = Compute(level, parts[g], w, h, std::max(100.0, out[g].scale - 5));
            for (int f = 0; f < kParts; ++f)
                if (kLeader[f] == g && parts[f].valid) out[f] = Follow(out[g]);
            shrunk = true;
        }
        if (!shrunk) return;
    }
}

// A part a preset moved into a clip that isn't one of its parts (the minimap) further than the game's own layout has it there
// (Centered on an ultrawide screen pulled the button prompts left over the minimap: 513x75 px against the game's
// 485x75): its X / Y are taken back toward the game's place (0) one unit at a time until it is clear (Clear). If no
// step clears it, the preset's own place stays. Followers move with their leader, the boss bar is KeepClear's.
inline void KeepOffFixed(const Part (&parts)[kParts], const Extra* extras, int nExtras, double w, double h,
                         Layout (&out)[kParts]) {
    for (int i = 0; i < kParts; ++i) {
        if (i == kBossPart || kLeader[i] >= 0 || !parts[i].valid || (out[i].x == 0 && out[i].y == 0)) continue;
        auto clear = [&](const Layout& l) {
            Layout ls[kParts];
            for (int j = 0; j < kParts; ++j) ls[j] = out[j];
            ls[i] = l;
            Pieces pc;
            PlaceAll(parts, ls, extras, nExtras, w, h, pc);
            for (int a = 0; a < pc.n; ++a) {
                if (pc.group[a] != i) continue;
                for (int b = 0; b < pc.n; ++b)
                    if (pc.group[b] < 0 &&
                        !Clear(pc.r[a], pc.r[b], pc.def[a], pc.def[b], std::max(pc.scale[a], pc.scale[b]) / 100.0))
                        return false;
            }
            return true;
        };
        if (clear(out[i])) continue;
        Layout l = out[i];
        int steps = static_cast<int>(std::max(std::fabs(l.x), std::fabs(l.y)));
        for (int n = 1; n <= steps; ++n) {
            auto toward0 = [](double v) { return v > 0 ? std::max(0.0, v - 1) : std::min(0.0, v + 1); };
            l.x = toward0(l.x);
            l.y = toward0(l.y);
            if (clear(l)) {
                if (l.x == 0) l.x = 0;
                if (l.y == 0) l.y = 0;
                out[i] = l;
                break;
            }
        }
    }
}

// The gear icon and the health part on the same edge (the top, as the game has them) stay in line with each other as
// in the game's layout: each preset places them on its own (Compact halves each one's own edge distance, Large keeps
// it), so their art drifted apart vertically. The gear icon's Y is set so its top keeps the game's offset to the
// health part's top, scaled with the gear icon's Scale (both parts the same scale in every preset: the same look as
// the game's, smaller or larger). Kept on screen; nothing done when they sit on different edges.
inline void AlignGear(const Part (&parts)[kParts], double w, double h, Layout (&out)[kParts]) {
    const Part &hp = parts[0], &g = parts[2];
    if (!hp.valid || !g.valid || g.unit <= 0) return;
    Anchor ah = AnchorOf(hp.def.t, hp.def.b, h), ag = AnchorOf(g.def.t, g.def.b, h);
    if (ah != ag || ah == kMiddle) return;
    double k = out[2].scale / 100.0;
    Rect hr = Place(hp, out[0], w, h), gr = Place(g, out[2], w, h);
    double target = ah == kStart ? hr.t + k * (g.def.t - hp.def.t) : hr.b + k * (g.def.b - hp.def.b);
    double now = ah == kStart ? gr.t : gr.b;
    Layout l = out[2];
    l.y = std::clamp(std::round(l.y + (target - now) / g.unit), -kYRange, kYRange);
    if (l.y == 0) l.y = 0;
    if (Inside(PlaceFree(g, l), w, h, 0.5)) out[2] = l;
}

// Every part's layout for preset `level`: Compute, then the followers placed with their leaders, then parts that grew
// into each other scaled back (ShrinkApart), the gear icon in line with the health part (AlignGear), parts kept off
// the minimap (KeepOffFixed) and the boss bar kept clear of the others (KeepClear). `extras`: the HUD's other clips,
// kept clear of too.
inline void ComputeAll(int level, const Part (&parts)[kParts], double w, double h, Layout (&out)[kParts],
                       const Extra* extras = nullptr, int nExtras = 0) {
    for (int i = 0; i < kParts; ++i) out[i] = Compute(level, parts[i], w, h);
    if (level <= kOriginal || level >= kCount) return;
    for (int i = 0; i < kParts; ++i) {
        int lead = kLeader[i];
        const Part& f = parts[i];
        if (lead < 0 || !f.valid || !parts[lead].valid || f.unit <= 0 || f.def.w() <= 0 || f.def.h() <= 0) continue;
        out[i] = Follow(out[lead]);
    }
    ShrinkApart(level, parts, extras, nExtras, w, h, out);
    AlignGear(parts, w, h, out);
    KeepOffFixed(parts, extras, nExtras, w, h, out);
    KeepClear(level, parts, extras, nExtras, w, h, out);
}

// ---- HUD corner: the bottom corners ----
// The cluster goes to a bottom corner: the health part flipped to the bottom edge (only its place: the art stays
// upright, mirrored on the right as with Top right), the potion slots right on top of the bars (same side offset as in
// the game), the combo counter above them, the gilt / gem row beside the bars toward the middle, on their bottom line.
// The button prompts and the boss bar go to the top edge (their place flipped; the boss bar close to the edge, above
// the gear icon's ammo pips and overheat meter), the gear icon with its ammo pips and Splitter prompt to the top-left
// corner (mirrored, as with Top right). The minimap stays, so with Bottom right the cluster sits at the bottom edge left
// of where it is drawn (the medallion next to it, the bars growing toward the middle, their bottom no lower than the
// minimap's).
// Each part gets a "corner place" (CornerDef: where the game would put it in that corner) and the presets and the
// [HUDLayout] values work from there exactly as from the game's place; a part placed as a mirror image counts its X
// toward the middle (CornerMirrorX), as with Top right. Top left / Top right keep the code paths above unchanged.
constexpr double kCornerGap = 4;      // HUD units (pixels at 720p) between the stacked parts
constexpr double kBossTopMargin = 8;  // HUD units: the boss bar's distance to the top edge in the bottom corners

// Where the game puts the parts the corner places depend on (pixels; have* false = not measured). `bars`: the health,
// wrath and XP bars inside the health part (HudHealth HealthControl_mc.HealthBar_mc + wrathBar_mc); not measured: an
// estimate from the health part (BarsOf).
struct CornerScene {
    int corner = kTopLeft;
    double w = 0, h = 0;
    Rect health, potions, minimap, bars;
    bool haveHealth = false, havePotions = false, haveMinimap = false, haveBars = false;
};

// Part i's X counts toward the screen middle (placed as the mirror image of its place): the health group on the right,
// the gear icon whenever it is at the top-left.
inline bool CornerMirrorX(int corner, int i) {
    if (i == 2) return corner != kTopLeft;
    if (i == 0 || i == 1) return CornerRight(corner);
    return false;
}

inline Rect FlipV(const Rect& r, double h) { return {r.l, h - r.b, r.r, h - r.t}; }
inline Rect Moved(const Rect& r, double dx, double dy) { return {r.l + dx, r.t + dy, r.r + dx, r.b + dy}; }

// The bars where the game puts them (pixels): measured, or where they sit in the health part at 2560x1440 (part
// 34,-50 - 1116,374, bars about 339,90 - 921,243).
inline Rect BarsOf(const CornerScene& s) {
    if (s.haveBars && s.bars.w() > 0 && s.bars.h() > 0) return s.bars;
    const Rect& r = s.health;
    return {r.l + 0.28 * r.w(), r.t + 0.33 * r.h(), r.l + 0.82 * r.w(), r.t + 0.69 * r.h()};
}

// Where a piece of the health part's art (pixels where the game puts it) is when the part is at `placed` (same size):
// the art is upright, mirrored on the right.
inline Rect InHealth(const CornerScene& s, const Rect& placed, const Rect& piece) {
    const Rect& g = s.health;
    double t = placed.t + (piece.t - g.t);
    if (CornerRight(s.corner)) {
        double l = placed.l + (g.r - piece.r);
        return {l, t, l + piece.w(), t + piece.h()};
    }
    double l = placed.l + (piece.l - g.l);
    return {l, t, l + piece.w(), t + piece.h()};
}

// The health part's corner place.
inline Rect CornerHealth(const CornerScene& s) {
    Rect r = CornerRight(s.corner) ? Mirror(s.health, s.w) : s.health;
    if (!CornerBottom(s.corner)) return r;
    r = FlipV(r, s.h);
    double gap = kCornerGap * s.h / 720.0;
    if (s.corner == kBottomRight && s.haveMinimap && Overlap(r.l, r.r, s.minimap.l, s.minimap.r) > 0) {
        r = Moved(r, s.minimap.l - gap - r.r, 0);  // left of the minimap, the medallion next to it
        Rect bars = InHealth(s, r, BarsOf(s));
        if (bars.b > s.minimap.b) r = Moved(r, 0, s.minimap.b - bars.b);  // bars no lower than the minimap's bottom
    }
    return r;
}

// The bars' corner place.
inline Rect CornerBars(const CornerScene& s) { return InHealth(s, CornerHealth(s), BarsOf(s)); }

// The potion slots' corner place in a bottom corner: their game's side offset in the health part, right on the bars.
inline Rect CornerPotions(const CornerScene& s, const Rect& game) {
    Rect hp = CornerHealth(s);
    Rect x = InHealth(s, hp, game);
    double b = CornerBars(s).t - kCornerGap * s.h / 720.0;
    return {x.l, b - game.h(), x.r, b};
}

// The combo counter's corner place (it follows the health part): in a bottom corner above the potion slots.
inline Rect CornerCombo(const CornerScene& s, const Rect& game) {
    Rect x = CornerRight(s.corner) ? Mirror(game, s.w) : game;
    if (!CornerBottom(s.corner)) return x;
    x = InHealth(s, CornerHealth(s), game);
    double top = s.havePotions ? CornerPotions(s, s.potions).t : CornerBars(s).t;
    double b = top - kCornerGap * s.h / 720.0;
    return {x.l, b - game.h(), x.r, b};
}

// The gilt / gem row (w x h) beside the health part `hp` toward the middle, on the bars' bottom line; if that runs into
// the minimap (16:10 and narrower), above the minimap instead. `k`: the parts' scale (the gap grows with it).
inline Rect SoulsBeside(const CornerScene& s, const Rect& hp, const Rect& bars, double w, double h, double k) {
    double gap = kCornerGap * s.h / 720.0 * k;
    double l = CornerRight(s.corner) ? hp.l - gap - w : hp.r + gap;
    Rect r{l, bars.b - h, l + w, bars.b};
    if (s.haveMinimap && Overlap(r.l, r.r, s.minimap.l, s.minimap.r) > 0 && Overlap(r.t, r.b, s.minimap.t, s.minimap.b) > 0)
        r = Moved(r, 0, s.minimap.t - gap - r.b);
    return r;
}

// Part i's corner place (pixels), from `game` = where the game puts it. Needs s.health for the health group and Souls.
inline Rect CornerDef(const CornerScene& s, int i, const Rect& game) {
    bool bottom = CornerBottom(s.corner);
    switch (i) {
        case 0: return CornerHealth(s);
        case 1: return bottom ? CornerPotions(s, game) : CornerRight(s.corner) ? Mirror(game, s.w) : game;
        case 2: return CornerMirrorX(s.corner, 2) ? Mirror(game, s.w) : game;
        case 3: {
            if (!bottom) return game;
            Rect r = FlipV(game, s.h);
            return Moved(r, 0, kBossTopMargin * s.h / 720.0 - r.t);
        }
        case 4: return bottom ? FlipV(game, s.h) : game;
        case 5: return bottom && s.haveHealth ? SoulsBeside(s, CornerHealth(s), CornerBars(s), game.w(), game.h(), 1) : game;
        default: return game;
    }
}

// A part at its corner place: its scale anchor recomputed there (ScaleAnchor), the same units.
inline Part CornerPart(const CornerScene& s, int i, const Part& game) {
    Part p = game;
    p.def = CornerDef(s, i, game.def);
    ScaleAnchor(p.def, s.w, s.h, p.px, p.py);
    return p;
}

// The [HUDLayout] values of part i in the corner place's terms (X toward the middle for a mirrored part) and back.
inline Layout CornerValues(int corner, int i, const Layout& l) {
    return CornerMirrorX(corner, i) ? Layout{-l.x, l.y, l.scale} : l;
}

// The scene of a set of measured parts and extras: the health part, the potion slots, the minimap (the extra that
// follows nothing).
inline CornerScene SceneOf(int corner, const Part (&parts)[kParts], const Extra* extras, int nExtras, double w, double h,
                           const Rect* bars = nullptr) {
    CornerScene s;
    if (bars) s.haveBars = true, s.bars = *bars;
    s.corner = corner;
    s.w = w;
    s.h = h;
    s.haveHealth = parts[0].valid;
    s.health = parts[0].def;
    s.havePotions = parts[1].valid;
    s.potions = parts[1].def;
    for (int e = 0; e < nExtras; ++e)
        if (extras[e].valid && extras[e].lead < 0) s.haveMinimap = true, s.minimap = extras[e].Drawn();
    return s;
}

// Every part and extra at its corner place (bottom corners): the parts, and the extras (combo counter: CornerCombo;
// those following the gear icon: mirrored with it; the minimap: where it is).
inline void CornerScenePieces(const CornerScene& s, const Part (&parts)[kParts], const Extra* extras, int nExtras,
                              Part (&vp)[kParts], Extra* vx) {
    for (int i = 0; i < kParts; ++i) vp[i] = parts[i].valid ? CornerPart(s, i, parts[i]) : parts[i];
    for (int e = 0; e < nExtras; ++e) {
        vx[e] = extras[e];
        if (!extras[e].valid) continue;
        if (extras[e].lead == 0) vx[e].def = CornerCombo(s, extras[e].def);
        else if (extras[e].lead == 2 && CornerMirrorX(s.corner, 2)) vx[e].def = Mirror(extras[e].def, s.w);
    }
}

// Every part's layout for preset `level` with the cluster in `corner` ([HUDLayout] values, as written to the ini).
// Top left / Top right: ComputeAll (the values fit both sides). Bottom corners: ComputeAll on the corner places, the
// values then turned into the [HUDLayout] terms (CornerValues).
inline void ComputeCorner(int level, int corner, const Part (&parts)[kParts], double w, double h, Layout (&out)[kParts],
                          const Extra* extras = nullptr, int nExtras = 0, const Rect* bars = nullptr) {
    if (!CornerBottom(corner)) return ComputeAll(level, parts, w, h, out, extras, nExtras);
    CornerScene s = SceneOf(corner, parts, extras, nExtras, w, h, bars);
    Part vp[kParts];
    Extra vx[kMaxExtras];
    int n = std::min(nExtras, kMaxExtras);
    CornerScenePieces(s, parts, extras, n, vp, vx);
    ComputeAll(level, vp, w, h, out, vx, n);
    // The gilt / gem row stays beside the bars (on their bottom line) wherever the preset put them (Centered on 21:9 pulled the bars in to
    // the 16:9 area but not the row already inside it, and they covered each other): moved to the bars' side again,
    // on their bottom line, at its own scale.
    const int souls = kParts - 1;
    if (level > kOriginal && level < kCount && vp[0].valid && vp[souls].valid && vp[souls].unit > 0) {
        Rect hp = Place(vp[0], out[0], w, h), sr = Place(vp[souls], out[souls], w, h);
        Rect bars = PlacePiece(vp[0].def, hp, out[0].scale, CornerBars(s));
        Rect want = SoulsBeside(s, hp, bars, sr.w(), sr.h(), out[0].scale / 100.0);
        out[souls].x = std::round(out[souls].x + (want.l - sr.l) / vp[souls].unit);
        out[souls].y = std::round(out[souls].y + (want.t - sr.t) / vp[souls].unit);
        out[souls].x = std::clamp(out[souls].x, -kXRange, kXRange);
        out[souls].y = std::clamp(out[souls].y, -kYRange, kYRange);
    }
    for (int i = 0; i < kParts; ++i) {
        out[i] = CornerValues(corner, i, out[i]);
        if (out[i].x == 0) out[i].x = 0;  // no "-0" in the ini
    }
}

// Where part i ends up (pixels) with [HUDLayout] values `l` and the cluster in s.corner: as DS2Fix draws it (Place, or
// PlaceDocked under the health part; mirrored as the corner says).
inline Rect PlaceCorner(int i, const Part (&parts)[kParts], const Layout (&l)[kParts], const CornerScene& s) {
    int corner = s.corner, lead = kLeader[i];
    if (!CornerBottom(corner)) {
        bool m = i == 2 ? CornerMirrorX(corner, 2) : CornerRight(corner) && MirroredWithHealth(i);
        if (lead >= 0 && parts[lead].valid) 
            return PlaceDockedSide(BesideHealth(parts[i], parts[lead]), l[i], parts[lead], l[lead], s.w, s.h, m);
        return PlaceSide(parts[i], l[i], s.w, s.h, m);
    }
    Part p = CornerPart(s, i, lead == 0 && parts[0].valid ? BesideHealth(parts[i], parts[0]) : parts[i]);
    Layout li = CornerValues(corner, i, l[i]);
    if (lead >= 0 && parts[lead].valid)
        return PlaceDocked(p, li, CornerPart(s, lead, parts[lead]), CornerValues(corner, lead, l[lead]), s.w, s.h);
    return Place(p, li, s.w, s.h);
}

// An extra (combo counter, gear followers, minimap) placed with the cluster in s.corner (pixels): following its
// leader at the leader's scale; the minimap where it is.
inline Rect PlaceCornerExtra(const Extra& x, const Part (&parts)[kParts], const Layout (&l)[kParts], const CornerScene& s) {
    if (x.lead < 0 || x.lead >= kParts || !parts[x.lead].valid) return x.Drawn();
    int corner = s.corner, g = x.lead;
    Part f;
    f.valid = true;
    const Rect own = g == 0 ? BesideHealth(x.def, parts[0].drift) : x.def;
    f.def = own;
    f.unit = 1;
    ScaleAnchor(f.def, s.w, s.h, f.px, f.py);
    if (!CornerBottom(corner)) {
        bool m = g == 0 ? CornerRight(corner) : CornerMirrorX(corner, 2);
        return PlaceDockedSide(f, {0, 0, l[g].scale}, parts[g], l[g], s.w, s.h, m);
    }
    f.def = g == 0 ? CornerCombo(s, own) : CornerMirrorX(corner, 2) ? Mirror(x.def, s.w) : x.def;
    ScaleAnchor(f.def, s.w, s.h, f.px, f.py);
    return PlaceDocked(f, {0, 0, l[g].scale}, CornerPart(s, g, parts[g]), CornerValues(corner, g, l[g]), s.w, s.h);
}

// The Soul Splitter prompt's text with HealthSide = Right, on one axis (hudcanvas stage units): the game right-aligns it
// under the gear icon at the top-right; with the icon at the top-left it is the mirror image, its left end where the
// mirror image of its right end is. `x0` = the prompt's origin under the gear box mirrored back (the game's side),
// [a, b] = its text in its own units, `f` = its scale, `sum` = left + right screen edge (mirror line x = sum / 2).
// Returns the origin that puts the text there.
inline double MirrorTextOrigin(double x0, double a, double b, double f, double sum) { return sum - x0 - f * (a + b); }

// A clip beside the gear icon (the gun ammo pips, the overheat meter) when the icon is at the top-left: its content
// spans [lo, hi] about its origin at the original size and sits at `baseX` in the game's layout, beside the icon art
// centred at `cDef`; with the icon art now centred at `cNow` and everything scaled by `k`, it goes to the mirror image
// of its place about the icon's centre (same distance from the icon, scaled, on the other side). Returns its origin x.
inline double MirrorBeside(double baseX, double lo, double hi, double cDef, double cNow, double k) {
    return cNow + k * (cDef - (baseX + hi)) - k * lo;
}

// The game's rect `f` of a clip that follows the gear icon (ammo pips, overheat meter), as it is placed on the icon's
// other side (MirrorBeside: the mirror image about the icon art's centre `artC`), for judging its overlap with the gear
// icon's content: that content is lopsided about the art (ink frame, Ruin bar), so beside the icon's other side the
// pips cover more of the content's box than in the game's layout while sitting at the game's distance from the art.
// `onOtherSide`: the follower is now on the other side of the icon than in the game's layout.
inline Rect FollowerRef(const Rect& f, double artC, bool onOtherSide) {
    if (!onOtherSide || artC <= 0) return f;
    return {2 * artC - f.r, f.t, 2 * artC - f.l, f.b};
}

// How far `a` (a clip under / beside `b`, e.g. the Soul Splitter prompt's text under the gear icon) has to move
// sideways, in direction `dir` (+1 right, -1 left), so the two cover each other no more than in the game's layout
// (Clear with `ga` / `gb` = their game's rects, `k` = scale), plus `gap` once a move is needed; 0 if they are clear.
inline double ClearAside(const Rect& a, const Rect& b, const Rect& ga, const Rect& gb, double k, double gap, int dir) {
    if (Clear(a, b, ga, gb, k, 0.5)) return 0;
    double oh = Overlap(a.t, a.b, b.t, b.b);
    double allowed = oh <= k * Overlap(ga.t, ga.b, gb.t, gb.b) ? k * Overlap(ga.l, ga.r, gb.l, gb.r) : 0;
    double d = dir > 0 ? b.r - allowed - a.l : a.r - (b.l + allowed);
    return std::max(0.0, d) + gap;
}

// Shift that keeps [lo, hi] at least `margin` inside [regLo, regHi] (centred if it does not fit).
inline double MarginShift(double lo, double hi, double regLo, double regHi, double margin) {
    return KeepInShift(lo, hi, regLo + margin, regHi - margin, kMiddle);
}

}  // namespace hudpresets
