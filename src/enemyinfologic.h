#pragma once
// Decisions of the boss name display (src/fixes/enemyinfo.cpp), kept pure for the unit tests.
//
// The game shows no name for a boss anywhere (its health bar has none, its lock-on reticle no text). Regular enemies
// keep the game's own display (name and level on the lock-on reticle, while locked on); DS2Fix doesn't touch it.
// [HUD] BossName  Game: as the game (no boss name).
//                 Top: the name of the boss whose health bar is on screen, at the top centre of the screen, in the
//                 lock-on reticle's name style.
#include <algorithm>
#include <cwchar>

namespace enemyinfo {

enum class NameMode { Game, Top };
inline constexpr const wchar_t* kNameChoices[] = {L"Game", L"Top"};

inline bool SameText(const wchar_t* a, const wchar_t* b) {
    if (!a || !b) return false;
    for (; *a && *b; ++a, ++b) {
        wchar_t x = *a >= L'A' && *a <= L'Z' ? *a + 32 : *a, y = *b >= L'A' && *b <= L'Z' ? *b + 32 : *b;
        if (x != y) return false;
    }
    return *a == *b;
}
// Game = the game's own behaviour; anything else (Top, a missing key, unknown text) = Top, the default.
inline NameMode ParseName(const wchar_t* s) { return SameText(s, L"Game") ? NameMode::Game : NameMode::Top; }

// The lock-on reticle's name text (reticule_focus.swf txtName, DefineEditText 15): font $MenuFontMedium, 30 px,
// #FF0000, centred, no filters, the name as the game has it. In the reticle movie mcCharInfo is scaled 2x and the
// movie is drawn small: "The Swarm" covers about 92 HUD stage units on screen (run28 screenshot, 2560x1440), which is
// $MenuFontMedium at about 21 in the HUD movie (1280 x 720 stage); the boss name is larger (review in game: 21 * 1.28, then bigger again: 34).
// The label is also scaled with the HUD part it lines up with (Compact smaller, Large bigger; see PlaceLabel).
inline constexpr const char* kReticleFont = "$MenuFontMedium";
inline constexpr double kReticleNameColor = 0xFF0000;
inline constexpr double kNameSize = 34;

// Locked on: a lock-on reticle is on screen (visible, not faded out); it can keep a target while hidden.
inline bool ReticleOn(bool visible, float opacity) { return visible && opacity > 0.01f; }

// The boss name is on screen: Top, plain gameplay (no menu, dialogue, cutscene, loading), HUD not hidden (DS2Fix's
// HideAll / toggle key), a registered boss that is alive and has a name, and its health bar on screen (the bar is what
// says "this is the boss fight"; Hide boss health hides the name too).
inline bool ShowLabel(NameMode n, bool inGameplay, bool hudHidden, bool haveBoss, bool bossBarShown) {
    return n == NameMode::Top && inGameplay && !hudHidden && haveBoss && bossBarShown;
}

// Where the label goes. The HUD movie (hudcanvas) has a 1280 x 720 stage drawn ShowAll over the whole screen (W x H
// pixels): scale min(W / 1280, H / 720), centred, so on 16:10 / 21:9 the stage has room above / beside it.
inline constexpr double kStageW = 1280, kStageH = 720;
inline constexpr double kLabelTop = 10, kLabelHeight = 44, kLabelGap = 4;  // field height at scale 1 (stage units)

struct PxRect {  // on screen, pixels (hud::Measured)
    bool valid = false;
    double l = 0, t = 0, r = 0, b = 0;
};
struct StageRect {
    double l = 0, t = 0, r = 0, b = 0;
    bool Overlaps(const StageRect& o) const { return l < o.r && o.l < r && t < o.b && o.t < b; }
};
struct StageMap {
    double s = 1, ox = 0, oy = 0;  // pixel = stage * s + offset
    StageMap(double w, double h) {
        s = w > 0 && h > 0 ? std::min(w / kStageW, h / kStageH) : 1;
        ox = (w - kStageW * s) / 2;
        oy = (h - kStageH * s) / 2;
    }
    StageRect ToStage(const PxRect& p) const { return {(p.l - ox) / s, (p.t - oy) / s, (p.r - ox) / s, (p.b - oy) / s}; }
    double TopVisible() const { return -oy / s; }  // stage y of the screen's top edge (< 0 on 16:10)
};

enum class AlignedTo { None, Health, Gear };
inline const char* AlignedName(AlignedTo a) {
    return a == AlignedTo::Health ? "health" : a == AlignedTo::Gear ? "gear" : "none";
}
struct Placement {
    double y = kLabelTop;   // field top, stage units
    double cx = kStageW / 2;  // field centre x, stage units: between the health part and the gear icon when both are
                              // on the top row (review in game: same gap to each), else the stage centre
    double scale = 1;       // field scale (1 = kNameSize)
    double centre = -1;     // stage y it was lined up with (-1 = none: plain top)
    AlignedTo aligned = AlignedTo::None;
    bool moved = false;     // moved off the line to keep clear of another HUD part / the boss bar
    double gapL = -1, gapR = -1;  // the gap between the health bars and the gear icon it is centred in (-1 = none)
};

// The label's place: vertically centred on the top HUD row: the health part's centre line when health is at the top
// (top corners), else the gear icon's (bottom corners: the gear icon sits at the top). Scaled like that part
// (its [HUDLayout] Scale, from the preset or Custom; 50..200 %). Horizontally centred in the gap between the health
// part and the gear icon when both are on the top row, else on the stage; `textW` wide at
// scale 1. If that place overlaps one of `avoid` (health, potions, gear icon, minimap, ...: on screen, pixels) or the
// boss bar (stage units; bottom corners put it at the top), it goes right under the lowest one it hits, repeatedly,
// until clear. Plain top (kLabelTop) when neither part is known at the top.
// `healthBars`: the bars inside the health part (their visible end is the gap's health side; nullptr / invalid = the
// health part's own edge).
inline Placement PlaceLabel(double screenW, double screenH, const PxRect& health, double healthScale, const PxRect& gear,
                            double gearScale, const PxRect* avoid, int nAvoid, const StageRect* bossBar, double textW,
                            const PxRect* healthBars = nullptr) {
    StageMap m(screenW, screenH);
    Placement p;
    auto top = [&](const PxRect& r) { return r.valid && (r.t + r.b) / 2 < screenH / 2; };
    double partScale = 100;
    if (top(health)) {
        p.aligned = AlignedTo::Health;
        StageRect s = m.ToStage(health);
        p.centre = (s.t + s.b) / 2;
        partScale = healthScale;
    } else if (top(gear)) {
        p.aligned = AlignedTo::Gear;
        StageRect s = m.ToStage(gear);
        p.centre = (s.t + s.b) / 2;
        partScale = gearScale;
    }
    p.scale = std::clamp(partScale > 0 ? partScale / 100 : 1.0, 0.5, 2.0);
    if (top(health) && top(gear)) {  // centred in the gap between the two (the side nearer each other)
        StageRect hs = m.ToStage(healthBars && healthBars->valid ? *healthBars : health), gs = m.ToStage(gear);
        bool left = (hs.l + hs.r) / 2 <= (gs.l + gs.r) / 2;  // health on the left of the gear icon
        double gapL = left ? hs.r : gs.r, gapR = left ? gs.l : hs.l;
        if (gapR > gapL) {
            p.cx = (gapL + gapR) / 2;
            p.gapL = gapL, p.gapR = gapR;
        }
    }
    double h = kLabelHeight * p.scale, w = std::max(textW, 1.0) * p.scale;
    p.y = p.centre >= 0 ? p.centre - h / 2 : kLabelTop;
    p.y = std::max(p.y, m.TopVisible() + 2);
    StageRect obs[24];
    int n = 0;
    for (int i = 0; i < nAvoid && n < 23; ++i)
        if (avoid[i].valid) obs[n++] = m.ToStage(avoid[i]);
    if (bossBar) obs[n++] = *bossBar;
    for (int pass = 0; pass < n + 1; ++pass) {
        StageRect me{p.cx - w / 2, p.y, p.cx + w / 2, p.y + h};
        double below = -1;
        for (int i = 0; i < n; ++i)
            if (me.Overlaps(obs[i])) below = std::max(below, obs[i].b);
        if (below < 0) break;
        p.y = below + kLabelGap;
        p.moved = true;
    }
    return p;
}

// Glyph check of the label's font: textWidth of "MMMMMMMM" (wide) against "iiiiiiii" (narrow) in that font. A font the
// movie has draws M about 3 times as wide as i; one it doesn't have draws the same box for both (ratio about 1).
inline bool GlyphsDrawn(double widthWide, double widthNarrow) {
    return widthNarrow > 0 && widthWide >= 1.5 * widthNarrow;
}

}  // namespace enemyinfo
