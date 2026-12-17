// HUD layout preset probe (see hudtest.h).
#include "hudtest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "hudpresetlogic.h"
#include "hudstartlogic.h"
#include "log.h"
#include "minimapmovelogic.h"
#include "probedelay.h"
#include "timing.h"

namespace hudtest {
namespace {
namespace hp = hudpresets;
using fixes::hud::MeasuredRect;
constexpr int kRects = fixes::hud::kMeasuredRects;
constexpr const wchar_t* kSuffix[3] = {L"X", L"Y", L"Scale"};
constexpr double kInsideTolerance = 2;  // px
constexpr double kAnchorTolerance = 2;  // px: a part's anchor when it is scaled
constexpr double kDockTolerance = 4;    // px: the potion slots under the health bar
constexpr double kTestScales[] = {50, 100, 150};
constexpr int kScaleSteps = static_cast<int>(std::size(kTestScales));

enum class Step { WaitGameplay, Apply, Hold, Measure, Shot, Done };
Step g_step = Step::WaitGameplay;
double g_delay = 0, g_hold = 2, g_timeout = 600;
double g_start = 0, g_stepAt = 0;
timing::Sustain g_steady;
int g_level = 0;
bool g_scalePhase = false;  // after the presets: every part at kTestScales[g_scaleStep]
int g_scaleStep = 0;
int g_side = 0;            // [HUDLayout] HealthSide ("HUD corner") of this round: hudpresets::Corner, Top left first
bool g_showAll = false;    // "showall=1": every HUD part forced on screen, a SHOT line per preset and side
double g_shotHold = 2;     // "shot=<s>": how long each SHOT layout is held
uint64_t g_requestFrame = 0;
float g_values[hp::kParts][3];
bool g_outsideInOriginal[kRects] = {};
bool g_fail = false, g_finished = false;
int g_judged = 0, g_skipped = 0;
std::string g_failures;
int g_lastW = 0, g_lastH = 0;  // screen of the last measurement (the result line)

std::string N(const wchar_t* w) {
    std::string s;
    for (; *w; ++w) s += static_cast<char>(*w);
    return s;
}

hp::Part PartOf(const MeasuredRect& r) {
    hp::Part part;
    part.valid = true;
    part.def = {r.dl, r.dt, r.dr, r.db};
    part.px = r.px;
    part.py = r.py;
    part.unit = r.unit;
    return part;
}

hp::Part Beside(hp::Part p, int w, int h) {
    p.def = hp::BesideHealth(p.def, fixes::hud::HealthDrift(w, h));
    return p;
}

// Where part `i` should be with layouts `l` (pixels, unmirrored): Place, or for the potion slots docked under the health
// bars (hudpresets::PlaceDocked).
// In a bottom corner (judged as drawn, not mirrored back): hudpresets::PlaceCorner from the measured game's places.
hp::Rect Expected(const MeasuredRect (&m)[fixes::hud::kMeasuredRects], int i, const hp::Layout (&l)[hp::kParts], int w, int h) {
    if (hp::CornerBottom(g_side)) {
        hp::Part parts[hp::kParts];
        for (int p = 0; p < hp::kParts; ++p) parts[p] = PartOf(m[p]), parts[p].valid = m[p].valid;
        parts[0].drift = fixes::hud::HealthDrift(w, h);
        hp::CornerScene sc;
        sc.corner = g_side;
        sc.w = w;
        sc.h = h;
        sc.haveHealth = m[0].valid;
        sc.health = parts[0].def;
        sc.havePotions = m[1].valid;
        sc.potions = parts[1].def;
        const MeasuredRect& mm = m[fixes::hud::kMinimapRect];
        sc.haveMinimap = mm.valid && mm.r > mm.l;
        sc.minimap = {mm.l, mm.t, mm.r, mm.b};
        const MeasuredRect& bm = m[fixes::hud::kBarsRect];
        sc.haveBars = bm.valid && bm.dr > bm.dl;
        sc.bars = {bm.dl, bm.dt, bm.dr, bm.db};
        return hp::PlaceCorner(i, parts, l, sc);
    }
    int lead = hp::kLeader[i];
    if (lead >= 0 && m[lead].valid) 
        return hp::PlaceDocked(Beside(PartOf(m[i]), w, h), l[i], PartOf(m[lead]), l[lead], w, h);
    return hp::Place(PartOf(m[i]), l[i], w, h);
}

std::string RectText(double l, double t, double r, double b) {
    return std::format("{:.0f},{:.0f} - {:.0f},{:.0f} ({:.0f}x{:.0f})", l, t, r, b, r - l, b - t);
}

void Fail(const std::string& why) {
    g_fail = true;
    if (g_failures.size() < 600) g_failures += (g_failures.empty() ? "" : "; ") + why;
}

void SetOverrides() {
    for (int p = 0; p < hp::kParts; ++p)
        for (int c = 0; c < 3; ++c)
            config::SetOverride(L"HUDLayout", (std::wstring(hp::kPartKeys[p]) + kSuffix[c]).c_str(),
                                std::format(L"{}", g_values[p][c]));
    // The steps run with the preset at Custom: the minimap's place with this preset (minimapmove::CornerShift) as X.
    MeasuredRect m[kRects];
    int w = 0, h = 0;
    uint64_t frame = 0;
    double x = !g_scalePhase && minimapmove::InCorner(g_level) && fixes::hud::Measured(m, w, h, frame)
                   ? minimapmove::CornerShift(w, h) : 0;
    config::SetOverride(L"HUDLayout", L"MinimapX", std::format(L"{}", x));
}

void SetSide(int side) {
    g_side = side;
    config::SetOverride(L"HUDLayout", L"HealthSide", hp::kCornerNames[side]);
}

std::string StepName() {
    return g_scalePhase ? std::format("{} Scale {:.0f}%", hp::kCornerTags[g_side], kTestScales[g_scaleStep])
                        : std::format("{} {}", N(hp::kNames[g_level]), hp::kCornerTags[g_side]);
}

void Finish(const char* verdict, const std::string& why) {
    if (g_finished) return;
    g_finished = true;
    g_step = Step::Done;
    config::ClearOverride(L"HUDLayout", L"HealthSide");
    if (g_showAll) fixes::hud::SetShowAll(false);
    for (int p = 0; p < hp::kParts; ++p)
        for (int c = 0; c < 3; ++c) config::ClearOverride(L"HUDLayout", (std::wstring(hp::kPartKeys[p]) + kSuffix[c]).c_str());
    config::ClearOverride(L"HUDLayout", L"MinimapX");
    config::ClearOverride(L"HUDLayout", L"Preset");
    fixes::hud::Reload();
    fixes::hud::RequestMeasure();
    logger::Info("HudTest: RESULT {} {}", verdict, why);
}

// The gilt and the gem counter (the two pieces of Souls) stay one row: the gem counter's bottom-left keeps the game's
// offset to the gilt counter's bottom-left, scaled with Souls. `scale` = the Souls Scale in effect.
void JudgeRow(const MeasuredRect (&m)[kRects], double scale, const std::string& step) {
    const MeasuredRect &g = m[fixes::hud::kGiltRect], &b = m[fixes::hud::kBoatmanRect];
    if (!g.valid || !b.valid) {
        logger::Info("HudTest: {} gilt / gem counter row: {} not measured (not drawn yet?): not judged", step,
                     g.valid ? "gem counter" : "gilt counter");
        ++g_skipped;
        return;
    }
    double k = scale / 100.0;
    double ex = k * (b.dl - g.dl), ey = k * (b.db - g.db);
    double gx = b.l - g.l, gy = b.b - g.b;
    bool ok = std::fabs(gx - ex) <= kDockTolerance && std::fabs(gy - ey) <= kDockTolerance;
    logger::Info("HudTest: {} gem counter offset to the gilt counter {:.0f},{:.0f} (game's {:.0f},{:.0f} x {:.0f}% = "
                 "{:.0f},{:.0f}; gilt {}, gem {}): {}",
                 step, gx, gy, b.dl - g.dl, b.db - g.db, scale, ex, ey, RectText(g.l, g.t, g.r, g.b),
                 RectText(b.l, b.t, b.r, b.b), ok ? "one row OK" : "ROW BROKEN");
    ++g_judged;
    if (!ok) Fail(std::format("{} gem counter not in a row with the gilt counter ({:.0f},{:.0f} vs {:.0f},{:.0f})", step, gx,
                              gy, ex, ey));
}

// HealthSide = Right: Health, Potions and Gear are placed as the exact mirror image of their unmirrored layout
// (hudpresets::PlaceSide), so their drawn rects mirrored back are judged with the same checks as on the left.
void Unmirror(MeasuredRect (&m)[kRects], int w) {
    for (int i = 0; i < hp::kParts; ++i)
        if (m[i].valid && m[i].mirrored) {
            double l = w - m[i].r, r = w - m[i].l;
            m[i].l = l;
            m[i].r = r;
        }
}

// No two visible HUD parts cover each other more than in the game's own layout: the six movable parts, the ammo pips
// and the Splitter prompt's text (they follow the gear icon), the combo counter's glyphs (follow the health bars; not
// measured before the first combo) and the minimap, pairwise, as drawn (hudpresets::Clear, kOverlapTolerance px). The game's layout is the Original step with
// the health bars on the left (measured first): its overlap of the pair is allowed (the reference), grown with the
// larger of the two parts' scales above 100% but never less than the game's own; a larger overlap fails. Judged in every preset on both sides (pairs with a part hidden or not measured are not judged); in
// the Scale steps only Health, Potions and Gear on the right (every part at 150% is not a layout anyone uses).
constexpr double kOverlapTolerance = 4;  // px
constexpr int kOverlapRects[] = {0, 1, 2, 3, 4, 5, fixes::hud::kAmmoRect, fixes::hud::kPromptRect, fixes::hud::kComboRect,
                                 fixes::hud::kMinimapRect, fixes::hud::kOverheatRect};
MeasuredRect g_ref[kRects];  // the game's layout (Original, health bars left)

double ScaleOf(const MeasuredRect (&m)[kRects], int i) {
    if (i < hp::kParts) return m[i].scale;
    if (i == fixes::hud::kAmmoRect || i == fixes::hud::kPromptRect || i == fixes::hud::kOverheatRect)
        return m[2].scale;  // follow the gear icon
    if (i == fixes::hud::kComboRect) return m[0].scale;                                 // follows the health bars
    return 100;
}

void JudgeOverlaps(const MeasuredRect (&m)[kRects], const std::string& step) {
    bool reference = !g_scalePhase && g_level == hp::kOriginal && g_side == 0;
    if (reference)
        for (int i = 0; i < kRects; ++i) g_ref[i] = m[i];
    int n = static_cast<int>(std::size(kOverlapRects));
    for (int ia = 0; ia < n; ++ia)
        for (int ib = ia + 1; ib < n; ++ib) {
            int a = kOverlapRects[ia], b = kOverlapRects[ib];
            const MeasuredRect &A = m[a], &B = m[b];
            if (!A.valid || !B.valid) continue;
            hp::Rect ra{A.l, A.t, A.r, A.b}, rb{B.l, B.t, B.r, B.b};
            double ow = hp::Overlap(ra.l, ra.r, rb.l, rb.r), oh = hp::Overlap(ra.t, ra.b, rb.t, rb.b);
            const MeasuredRect &GA = g_ref[a], &GB = g_ref[b];
            bool haveRef = GA.valid && GB.valid;
            hp::Rect ga, gb;
            if (haveRef) ga = {GA.l, GA.t, GA.r, GA.b}, gb = {GB.l, GB.t, GB.r, GB.b};
            // The pips and the overheat meter on the gear icon's other side (HUD corner Top right, the bottom
            // corners) sit at the mirror image of their place about the icon art's centre (hud.cpp
            // ApplyGearFollowers), not about the icon movie's lopsided content: their allowed overlap is the game's
            // overlap with them mirrored the same way (hudpresets::FollowerRef). Judged against the unmirrored rect
            // this failed every such step by 82 px with the layout right (regression suite 2026-12-08: 125x64 vs
            // 43x64; mirrored about the art the game's overlap is exactly 125).
            // The combo counter's glyphs animate (each glyph pulses: 289x166 to 356x255 px at the same scale over one
            // combo; regression suite 2026-12-08), so the reference step's glyphs are not the ones measured now: its
            // game's rect is these glyphs at the game's place (MeasuredRect d*, fixes::hud ComboAtRest).
            if (haveRef && a == fixes::hud::kComboRect && A.dr > A.dl) ga = {A.dl, A.dt, A.dr, A.db};
            if (haveRef && b == fixes::hud::kComboRect && B.dr > B.dl) gb = {B.dl, B.dt, B.dr, B.db};
            // A part and the minimap: the game's places of both (the Original step has the minimap in the corner on a
            // wide screen, away from the button prompts it overlaps in the game's layout).
            if (haveRef && b == fixes::hud::kMinimapRect && a < hp::kParts && B.dr > B.dl)
                ga = {A.dl, A.dt, A.dr, A.db}, gb = {B.dl, B.dt, B.dr, B.db};
            if (haveRef && a == 2 && (b == fixes::hud::kAmmoRect || b == fixes::hud::kOverheatRect)) {
                bool refLeft = GB.l + GB.r < GA.l + GA.r, nowLeft = B.l + B.r < A.l + A.r;
                gb = hp::FollowerRef(gb, GA.artC, refLeft != nowLeft);
            }
            // The game's own overlap of the pair is always allowed (grown with a larger part, never shrunk with a
            // smaller one); anything larger fails.
            double k = std::max({1.0, ScaleOf(m, a) / 100.0, ScaleOf(m, b) / 100.0});
            bool ok = hp::Clear(ra, rb, ga, gb, k, kOverlapTolerance);
            bool shown = A.visible && B.visible;
            bool judged = !reference && shown && haveRef && (!g_scalePhase || (g_side == 1 && a <= 2 && b <= 2));
            if (judged) ++g_judged;
            if (ow <= kOverlapTolerance || oh <= kOverlapTolerance) continue;  // apart: not logged
            double gw = hp::Overlap(ga.l, ga.r, gb.l, gb.r), gh = hp::Overlap(ga.t, ga.b, gb.t, gb.b);
            logger::Info("HudTest: {} {} / {}: overlap {:.0f}x{:.0f} (game's layout {:.0f}x{:.0f}, x {:.0f}%): {}", step, A.name,
                         B.name, ow, oh, gw, gh, k * 100,
                         reference          ? "game's layout (reference)"
                         : !haveRef         ? "not in the game's layout: not judged"
                         : !shown           ? (ok ? "OK (a part hidden: not judged)" : "overlap (a part hidden: not judged)")
                         : !judged          ? (ok ? "OK (not judged in this step)" : "overlap (not judged in this step)")
                         : ok               ? "OK"
                                            : "OVERLAP");
            if (judged && !ok) Fail(std::format("{} {} and {} overlap ({:.0f}x{:.0f})", step, A.name, B.name, ow, oh));
        }
}

// Judge one preset from the measurement taken after it was applied.
void Judge(const MeasuredRect (&m)[kRects], int w, int h) {
    std::string preset = StepName();
    bool original = g_level == hp::kOriginal && !hp::CornerBottom(g_side);  // bottom corners: judged like a preset
    for (int i = 0; i < kRects; ++i) {
        const MeasuredRect& r = m[i];
        std::string label = r.name && *r.name ? r.name : "?";
        if (!r.valid) {
            logger::Info("HudTest: {} {}: not measured", preset, label);
            if (i == 0 || i == 2) Fail(std::format("{} {} not measured (HUD hidden?)", preset, label));
            continue;
        }
        bool inside = hp::Inside({r.l, r.t, r.r, r.b}, w, h, kInsideTolerance);
        std::string verdict;
        if (original) {
            g_outsideInOriginal[i] = !inside;
            verdict = inside ? "inside (reference)" : "OUTSIDE in the game's own layout (reference: not judged)";
        } else if (g_outsideInOriginal[i]) {
            verdict = inside ? "inside (outside in the game's layout: not judged)" : "outside, as in the game's layout: not judged";
            ++g_skipped;
        } else {
            ++g_judged;
            verdict = inside ? "inside OK" : "OUTSIDE the screen";
            if (!inside) Fail(std::format("{} {} outside the screen", preset, label));
        }
        std::string expected;
        if (i < hp::kParts) {
            hp::Layout ls[hp::kParts];
            for (int p = 0; p < hp::kParts; ++p) ls[p] = {g_values[p][0], g_values[p][1], g_values[p][2]};
            hp::Rect e = Expected(m, i, ls, w, h);
            bool applied = std::fabs(r.x - g_values[i][0]) < 0.01 && std::fabs(r.y - g_values[i][1]) < 0.01 &&
                           std::fabs(r.scale - g_values[i][2]) < 0.01;
            double tol = 3 + 0.02 * std::max(e.w(), e.h());
            bool where = std::fabs(e.l - r.l) <= tol && std::fabs(e.t - r.t) <= tol && std::fabs(e.r - r.r) <= tol &&
                         std::fabs(e.b - r.b) <= tol;
            expected = std::format(", game's place {}, expected {} {}{}", RectText(r.dl, r.dt, r.dr, r.db),
                                   RectText(e.l, e.t, e.r, e.b), where ? "(matches)" : "(MISMATCH)",
                                   applied ? "" : " (values in effect differ: NOT APPLIED)");
            if (!applied) Fail(std::format("{} {} values not in effect", preset, label));
            else if (!where) Fail(std::format("{} {} not where the preset logic put it", preset, label));
        }
        logger::Info("HudTest: {} {}: drawn {}{}{}: {}", preset, label, RectText(r.l, r.t, r.r, r.b),
                     r.visible ? "" : " (hidden clip)", expected, verdict);
    }
    // The potion slots stay docked under the health bar: the game's offset to it, scaled with it.
    const MeasuredRect &hp_ = m[0], &po = m[1];
    if (hp_.valid && po.valid && !hp::CornerBottom(g_side)) {
        double k = g_values[0][2] / 100.0;
        double ex = k * (po.dl - hp_.dl), ey = k * (po.dt - hp_.dt);
        double gx = po.l - hp_.l, gy = po.t - hp_.t;
        bool ok = std::fabs(gx - ex) <= kDockTolerance && std::fabs(gy - ey) <= kDockTolerance;
        logger::Info("HudTest: {} Potions offset to Health {:.0f},{:.0f} (game's {:.0f},{:.0f} x {:.0f}% = {:.0f},{:.0f}): {}",
                     preset, gx, gy, po.dl - hp_.dl, po.dt - hp_.dt, k * 100, ex, ey, ok ? "docked OK" : "NOT DOCKED");
        ++g_judged;
        if (!ok) Fail(std::format("{} Potions not docked under Health ({:.0f},{:.0f} vs {:.0f},{:.0f})", preset, gx, gy, ex, ey));
    }
    JudgeRow(m, g_values[hp::kParts - 1][2], preset);
}

double At(double lo, double hi, hp::Anchor a) { return a == hp::kStart ? lo : a == hp::kEnd ? hi : (lo + hi) / 2; }
const char* AnchorName(hp::Anchor x, hp::Anchor y) {
    static const char* names[3][3] = {{"top-left", "top", "top-right"},
                                      {"left", "centre", "right"},
                                      {"bottom-left", "bottom", "bottom-right"}};
    return names[y][x];
}

// Judge one Scale step: every movable part's anchor kept and the part on screen.
void JudgeScale(const MeasuredRect (&m)[kRects], int w, int h) {
    double scale = kTestScales[g_scaleStep];
    std::string step = StepName();
    for (int i = 0; i < hp::kParts; ++i) {
        const MeasuredRect& r = m[i];
        std::string label = r.name && *r.name ? r.name : "?";
        if (!r.valid) {
            logger::Info("HudTest: {} {}: not measured", step, label);
            if (i == 0 || i == 2) Fail(std::format("{} {} not measured (HUD hidden?)", step, label));
            continue;
        }
        bool applied = std::fabs(r.x) < 0.01 && std::fabs(r.y) < 0.01 && std::fabs(r.scale - scale) < 0.01;
        if (!applied) {
            Fail(std::format("{} {} values not in effect", step, label));
            continue;
        }
        if (hp::kLeader[i] >= 0) {  // the potion slots: docked under the health bars at their scale, not anchored
            hp::Layout ls[hp::kParts];
            for (auto& l : ls) l = {0, 0, scale};
            hp::Rect e = Expected(m, i, ls, w, h);
            bool where = std::fabs(e.l - r.l) <= kDockTolerance && std::fabs(e.t - r.t) <= kDockTolerance &&
                         std::fabs(e.r - r.r) <= kDockTolerance && std::fabs(e.b - r.b) <= kDockTolerance;
            bool inside = hp::Inside({r.l, r.t, r.r, r.b}, w, h, kInsideTolerance);
            ++g_judged;
            if (!where) Fail(std::format("{} {} not docked under Health", step, label));
            if (!inside) Fail(std::format("{} {} outside the screen", step, label));
            logger::Info("HudTest: {} {}: drawn {}, docked under Health at {}: {}, {}", step, label,
                         RectText(r.l, r.t, r.r, r.b), RectText(e.l, e.t, e.r, e.b), where ? "docked OK" : "NOT DOCKED",
                         inside ? "inside OK" : "OUTSIDE the screen");
            continue;
        }
        hp::Part part = PartOf(r);
        hp::Anchor axk = hp::AnchorOf(r.dl, r.dr, w), ayk = hp::AnchorOf(r.dt, r.db, h);
        // Where the anchor should be: the game's anchor, or where the clamp moved the part when it no longer fits.
        bool fits = hp::Inside(hp::PlaceFree(part, {0, 0, scale}), w, h);
        hp::Rect e = hp::Place(part, {0, 0, scale}, w, h);
        double ex = fits ? r.px : At(e.l, e.r, axk), ey = fits ? r.py : At(e.t, e.b, ayk);
        double gx = At(r.l, r.r, axk), gy = At(r.t, r.b, ayk);
        bool kept = std::fabs(gx - ex) <= kAnchorTolerance && std::fabs(gy - ey) <= kAnchorTolerance;
        bool inside = hp::Inside({r.l, r.t, r.r, r.b}, w, h, kInsideTolerance);
        bool judgeInside = !g_outsideInOriginal[i];
        ++g_judged;
        if (!kept) Fail(std::format("{} {} anchor moved ({:.0f},{:.0f} vs {:.0f},{:.0f})", step, label, gx, gy, ex, ey));
        if (judgeInside && !inside) Fail(std::format("{} {} outside the screen", step, label));
        logger::Info("HudTest: {} {}: drawn {}, game's place {}, anchor {} {:.0f},{:.0f} (expected {:.0f},{:.0f}{}): {}, {}",
                     step, label, RectText(r.l, r.t, r.r, r.b), RectText(r.dl, r.dt, r.dr, r.db), AnchorName(axk, ayk), gx,
                     gy, ex, ey, fits ? "" : ", clamped on screen", kept ? "anchor kept OK" : "ANCHOR MOVED",
                     !judgeInside ? "outside in the game's layout: not judged"
                                  : inside ? "inside OK" : "OUTSIDE the screen");
    }
    JudgeRow(m, scale, step);
}

void Conclude() {
    int w = g_lastW, h = g_lastH;
    if (g_fail) Finish("FAIL", g_failures);
    else
        Finish("PASS", std::format("{} presets in the 4 HUD corners and {} scales in the top corners, at {}x{}: {} checks "
                                   "passed (inside the screen, where the logic put them, potions docked, gilt and gem "
                                   "counters in one row, no overlaps beyond the game's own, anchors kept){}",
                                   static_cast<int>(hp::kCount), kScaleSteps, w, h, g_judged,
                                   g_skipped ? std::format(" ({} not judged: outside in the game's layout)", g_skipped)
                                             : std::string()));
}

// After a preset step: the next preset; after the last one the Scale steps (top corners), the next corner (bottom
// corners: presets only), or the result.
void NextPreset(double now) {
    g_step = Step::Apply;
    g_stepAt = now;
    if (++g_level < hp::kCount) return;
    if (!hp::CornerBottom(g_side)) {
        g_scalePhase = true;
        g_scaleStep = 0;
        return;
    }
    if (g_side == hp::kBottomLeft) {
        SetSide(hp::kBottomRight);
        g_level = hp::kOriginal;
        return;
    }
    Conclude();
}

void OnTick() {
    if (g_finished) return;
    double now = timing::Seconds();
    if (g_start == 0) g_start = now;
    switch (g_step) {
        case Step::WaitGameplay: {
            bool ready = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading() && fixes::hud::ActiveGearRoot();
            if (!g_steady.Update(ready, now, 30, 2.0 + g_delay)) {
                if (now - g_start > g_delay + g_timeout) Finish("SKIP", "no gameplay with the HUD up in time");
                return;
            }
            config::SetOverride(L"HUDLayout", L"Preset", L"Custom");  // no re-apply by fixes::hud meanwhile
            SetSide(0);
            if (g_showAll) fixes::hud::SetShowAll(true);
            fixes::hud::RequestMeasure();
            g_level = hp::kOriginal;
            g_step = Step::Apply;
            g_stepAt = now;
            logger::Info("HudTest: in gameplay, cycling the presets ({:.0f} s each)", g_hold);
            return;
        }
        case Step::Apply: {
            if (g_scalePhase) {
                for (auto& v : g_values) v[0] = 0, v[1] = 0, v[2] = static_cast<float>(kTestScales[g_scaleStep]);
                logger::Info("HudTest: every part at Scale {:.0f}%", kTestScales[g_scaleStep]);
                SetOverrides();
                fixes::hud::Reload();
                g_step = Step::Hold;
                g_stepAt = now;
                return;
            }
            if (g_level == hp::kOriginal) {
                for (auto& v : g_values) v[0] = 0, v[1] = 0, v[2] = 100;
            } else if (!fixes::hud::PresetLayout(g_level, g_values)) {
                if (now - g_stepAt > 30) Finish("FAIL", "the HUD parts were never measured (HUD hidden or not updating?)");
                return;
            }
            std::string text;
            for (int p = 0; p < hp::kParts; ++p)
                text += std::format("{}{} X {} Y {} Scale {}", p ? ", " : "", N(hp::kPartKeys[p]), g_values[p][0],
                                    g_values[p][1], g_values[p][2]);
            logger::Info("HudTest: preset {}: {}", StepName(), text);
            SetOverrides();
            fixes::hud::Reload();
            g_step = Step::Hold;
            g_stepAt = now;
            return;
        }
        case Step::Hold:
            if (now - g_stepAt < g_hold) return;
            g_requestFrame = fixes::framelimiter::Frame();
            fixes::hud::RequestMeasure();
            g_step = Step::Measure;
            g_stepAt = now;
            return;
        case Step::Measure: {
            MeasuredRect m[kRects];
            int w = 0, h = 0;
            uint64_t frame = 0;
            if (!fixes::hud::Measured(m, w, h, frame) || frame <= g_requestFrame) {
                if (now - g_stepAt > 30) Finish("FAIL", "no new HUD measurement (HUD not updating: menu open?)");
                return;
            }
            if (g_level == hp::kOriginal && !g_scalePhase)
                logger::Info("HudTest: screen {}x{} (aspect {:.3f}; 16:9 = 1.778), health bars {}", w, h,
                             h > 0 ? double(w) / h : 0.0, hp::kCornerTags[g_side]);
            g_lastW = w;
            g_lastH = h;
            JudgeOverlaps(m, StepName());
            if (!hp::CornerBottom(g_side)) Unmirror(m, w);
            if (g_scalePhase) {
                JudgeScale(m, w, h);
                if (++g_scaleStep < kScaleSteps) {
                    g_step = Step::Apply;
                    g_stepAt = now;
                    return;
                }
                if (g_side < hp::kBottomLeft) {  // Top right next, then the bottom corners (presets only)
                    SetSide(g_side == hp::kTopLeft ? hp::kTopRight : hp::kBottomLeft);
                    g_scalePhase = false;
                    g_level = hp::kOriginal;
                    g_step = Step::Apply;
                    g_stepAt = now;
                    return;
                }
            } else {
                Judge(m, w, h);
                if (g_showAll) {  // the layout is in effect: the test session takes its screenshot now
                    logger::Info("HudTest: SHOT Corner_{}_{}", hp::kCornerTags[g_side], N(hp::kNames[g_level]));
                    g_step = Step::Shot;
                    g_stepAt = now;
                    return;
                }
                NextPreset(now);
                return;
            }
            Conclude();
            return;
        }
        case Step::Shot:
            if (now - g_stepAt < g_shotHold) return;
            NextPreset(now);
            return;
        case Step::Done: return;
    }
}

// ---- HudStartTest: the first frames after a world entry or a screen change (hudstartlogic.h, see hudtest.h) ----
namespace start {
constexpr uint64_t kWindow = 150;  // frames recorded per episode
constexpr int kMovies = 8;         // fixes::hud::DrawTrace::movie
constexpr const char* kMovieNames[kMovies] = {"Health", "-", "Gear", "-", "-", "Souls", "hudcanvas", "Gem counter"};
// hudcanvas clips the layout moves (ApplyLayout, the gear followers, the Splitter prompt, the combo counter).
constexpr const char* kClips[] = {"_root.gearmenu",          "_root.bosshealth",      "_root.cinemaHelper",
                                  "_root.gunPipsContainer", "_root.hudGunOverheat", "_root.splitterprompt",
                                  "_root.hudcombo"};
constexpr int kClipN = static_cast<int>(std::size(kClips));
struct Mov {
    bool seen = false, held = false;
    int l = 0, t = 0, w = 0, h = 0, dl = 0, dt = 0, dw = 0, dh = 0;
    int bw = 0, bh = 0;
};
constexpr int kSplitterClip = 5;  // in kClips: its art is faded out until the game shows it
using ClipRec = hudstart::ClipFrame;
struct FrameRec {
    bool update = false;
    Mov mov[kMovies];
    ClipRec clip[kClipN];
};
std::mutex g_mutex;
std::vector<FrameRec> g_recs;  // the current episode, index = frame - g_epStart
bool g_active = false, g_wasInWorld = false, g_reported = false;
uint64_t g_epStart = 0;
int g_epW = 0, g_epH = 0, g_lastW = 0, g_lastH = 0;
std::string g_epWhy;
int g_episodes = 0, g_wrongEpisodes = 0, g_judged = 0;
int g_judgedW = 0, g_judgedH = 0;  // screen of the last episode of 30+ frames
bool g_sawLoad = false;            // a loading screen since then
std::string g_summary;
double g_firstWorld = 0, g_reportAfter = 420;
unsigned long g_drawThread = 0, g_updateThread = 0;

FrameRec* At(uint64_t frame) {
    if (!g_active || frame < g_epStart || frame - g_epStart >= kWindow) return nullptr;
    size_t i = static_cast<size_t>(frame - g_epStart);
    if (i >= g_recs.size()) g_recs.resize(i + 1);
    return &g_recs[i];
}

bool Near(int a, int b) { return std::abs(a - b) <= 1; }
bool SameBox(const Mov& a, const Mov& b) { return Near(a.l, b.l) && Near(a.t, b.t) && Near(a.w, b.w) && Near(a.h, b.h); }
bool SameDef(const Mov& a, const Mov& b) { return Near(a.dl, b.dl) && Near(a.dt, b.dt) && Near(a.dw, b.dw) && Near(a.dh, b.dh); }

// Judges the recorded episode: every frame drawn on screen (not held) must show each movie / clip where it is at the
// end of the window (the finished layout). Under g_mutex.
void Judge() {
    if (!g_active) return;
    g_active = false;
    size_t n = g_recs.size();
    if (n < 30) {
        logger::Info("HudStartTest: episode {} ({}) ended after {} frames: not judged", g_episodes, g_epWhy, n);
        return;
    }
    Mov refM[kMovies];
    ClipRec refC[kClipN];
    bool haveM[kMovies] = {}, haveC[kClipN] = {};
    for (size_t i = n; i-- > 0;) {
        for (int m = 0; m < kMovies; ++m)
            if (!haveM[m] && g_recs[i].mov[m].seen) refM[m] = g_recs[i].mov[m], haveM[m] = true;
        for (int c = 0; c < kClipN; ++c)
            if (!haveC[c] && g_recs[i].update && hudstart::ClipHasPlace(g_recs[i].clip[c])) refC[c] = g_recs[i].clip[c], haveC[c] = true;
    }
    // Settled: the last 20 recorded frames already show the reference (else the window ended mid-change).
    bool settled = true;
    for (size_t i = n - std::min<size_t>(n, 20); i < n; ++i) {
        const FrameRec& r = g_recs[i];
        for (int m = 0; m < kMovies; ++m)
            if (r.mov[m].seen && !r.mov[m].held && haveM[m] && !SameBox(r.mov[m], refM[m])) settled = false;
        for (int c = 0; c < kClipN; ++c)
            if (r.update && hudstart::ClipHasPlace(r.clip[c]) && haveC[c] && !r.clip[c].samePlace(refC[c])) settled = false;
    }
    int held = 0, wrong = 0, firstShown = -1, settledAt = 0;
    std::string firstWrong;
    for (size_t i = 0; i < n; ++i) {
        const FrameRec& r = g_recs[i];
        bool shown = false, anyHeld = false, bad = false, differs = false;
        std::string why;
        for (int m = 0; m < kMovies; ++m) {
            const Mov& v = r.mov[m];
            if (!v.seen) continue;
            anyHeld = anyHeld || v.held;
            bool off = haveM[m] && SameDef(v, refM[m]) && !SameBox(v, refM[m]);
            // A part's movie drawn on screen with its set-up viewport (the whole buffer: not the part's place).
            bool setup = m != fixes::hud::kTraceMain && v.dl <= 0 && v.dt <= 0 && v.dw >= v.bw && v.dh >= v.bh;
            differs = differs || off || setup;
            if (v.held) continue;
            shown = true;
            if (setup) {
                bad = true;
                if (why.empty())
                    why = std::format("{} drawn with its set-up viewport {},{} {}x{} on {}x{}", kMovieNames[m], v.dl, v.dt,
                                      v.dw, v.dh, v.bw, v.bh);
            }
            if (off) {
                bad = true;
                if (why.empty())
                    why = std::format("{} {},{} {}x{} (finished layout {},{} {}x{})", kMovieNames[m], v.l, v.t, v.w, v.h,
                                      refM[m].l, refM[m].t, refM[m].w, refM[m].h);
            }
        }
        bool canvasShown = r.mov[fixes::hud::kTraceMain].seen && !r.mov[fixes::hud::kTraceMain].held;
        for (int c = 0; c < kClipN && r.update; ++c) {
            const ClipRec& v = r.clip[c];
            if (haveC[c] && hudstart::ClipHasPlace(v) && !v.samePlace(refC[c])) differs = true;
            const hudstart::ClipVerdict verdict = hudstart::JudgeClip(v, haveC[c] ? &refC[c] : nullptr);
            if (!canvasShown || verdict == hudstart::ClipVerdict::Fine) continue;
            bad = true;
            if (why.empty() && verdict == hudstart::ClipVerdict::ShownWhileHidden)
                why = std::format("{} shown at x {:.1f} y {:.1f} although it is to be hidden", kClips[c], v.x, v.y);
            if (why.empty())
                why = std::format("{} x {:.1f} y {:.1f} scale {:.1f} (finished layout x {:.1f} y {:.1f} scale {:.1f})",
                                  kClips[c], v.x, v.y, v.sx, refC[c].x, refC[c].y, refC[c].sx);
        }
        if (anyHeld) ++held;
        if (shown && firstShown < 0) firstShown = static_cast<int>(i);
        if (differs) settledAt = static_cast<int>(i) + 1;
        if (bad) {
            ++wrong;
            if (firstWrong.empty()) firstWrong = std::format("frame +{}: {}", i, why);
        }
    }
    // What started it: world entries, loads / travels, resolution changes and menu windows (a menu closing or opening,
    // e.g. the pause menu: the hudcanvas movie drawn once at another size, no load, same screen). All are judged; menu
    // windows were INFO only until the gear icon's 2 px after-menu move was fixed (hudpresets::GearContent).
    bool entry = g_epWhy.find("world entry") != std::string::npos;
    bool resized = g_judgedW && (g_epW != g_judgedW || g_epH != g_judgedH);
    if (!entry) g_epWhy = resized ? "resolution change" : g_sawLoad ? "load or travel" : "menu window";
    bool scored = true;
    g_judgedW = g_epW;
    g_judgedH = g_epH;
    g_sawLoad = false;
    if (scored) {
        ++g_judged;
        if (wrong) ++g_wrongEpisodes;
    }
    std::string line = std::format("episode {} ({} on {}x{}): {} frame(s) held off screen, first shown at frame +{}, "
                                   "layout final from frame +{}, {} frame(s) shown in a wrong layout{}{}",
                                   g_episodes, g_epWhy, g_epW, g_epH, held, firstShown, settledAt, wrong,
                                   firstWrong.empty() ? "" : ", first: " + firstWrong,
                                   settled ? "" : " (the window ended while still changing)");
    logger::Info("HudStartTest: {}{}", scored ? "" : "INFO (not judged) ", line);
    if (!scored) return;
    if (g_summary.size() < 700)
        g_summary += std::format("{}{}: held {}, wrong {}", g_summary.empty() ? "" : "; ", g_epWhy, held, wrong);
}

void Begin(uint64_t frame, const char* why, int w, int h) {
    Judge();
    g_active = true;
    g_epStart = frame;
    g_epW = w;
    g_epH = h;
    g_epWhy = why;
    g_recs.clear();
    ++g_episodes;
}

void OnDraw(const fixes::hud::DrawTrace& d) {
    std::lock_guard lock(g_mutex);
    if (g_reported || d.movie < 0 || d.movie >= kMovies) return;
    if (!g_drawThread) g_drawThread = d.thread;
    if (d.movie == fixes::hud::kTraceMain) {
        if (g_lastW && (d.bufferWidth != g_lastW || d.bufferHeight != g_lastH))
            Begin(d.frame, "screen change", d.bufferWidth, d.bufferHeight);
        g_lastW = d.bufferWidth;
        g_lastH = d.bufferHeight;
        if (g_active && !g_epW) g_epW = d.bufferWidth, g_epH = d.bufferHeight;
    }
    FrameRec* r = At(d.frame);
    if (!r) return;
    r->mov[d.movie] = {true,       d.held,      d.left,      d.top,          d.width,         d.height,
                       d.defLeft,  d.defTop,    d.defWidth,  d.defHeight,    d.bufferWidth,   d.bufferHeight};
}

void OnTickStart() {
    if (fixes::framelimiter::Loading()) {
        std::lock_guard lock(g_mutex);
        g_sawLoad = true;
    }
}

void OnUpdate(void*, void* movie) {
    std::lock_guard lock(g_mutex);
    if (g_reported) return;
    if (!g_updateThread) g_updateThread = GetCurrentThreadId();
    uint64_t frame = fixes::framelimiter::Frame();
    bool inWorld = fixes::hud::ActiveGearRoot() != nullptr;
    if (inWorld && !g_wasInWorld) {
        if (g_firstWorld == 0) {
            g_firstWorld = timing::Seconds();
            logger::Info("HudStartTest: first HUD update in the world; draw thread {}, update thread {}", g_drawThread,
                         g_updateThread);
        }
        Begin(frame, g_episodes ? "world entry" : "first world entry", g_lastW, g_lastH);
    }
    g_wasInWorld = inWorld;
    if (g_active && frame - g_epStart >= kWindow) Judge();
    if (FrameRec* r = At(frame); r && movie) {
        void* root = *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + 0x18);
        r->update = true;
        for (int c = 0; c < kClipN && root; ++c) {
            ClipRec& k = r->clip[c];
            std::string p = kClips[c];
            double v = 1;
            k.have = gfx::GetNumber(root, (p + "._x").c_str(), k.x) && gfx::GetNumber(root, (p + "._y").c_str(), k.y) &&
                     gfx::GetNumber(root, (p + "._xscale").c_str(), k.sx) &&
                     gfx::GetNumber(root, (p + "._yscale").c_str(), k.sy);
            k.visible = !gfx::GetNumber(root, (p + "._visible").c_str(), v) || v != 0;
            if (c == kSplitterClip) {
                if (!gfx::GetNumber(root, (p + ".internal_mc._alpha").c_str(), k.artAlpha)) k.artAlpha = 100;
                k.wantHidden = fixes::hud::SplitterPromptHidden();
            }
        }
    }
    if (g_firstWorld > 0 && timing::Seconds() - g_firstWorld > g_reportAfter) {
        Judge();
        g_reported = true;
        fixes::hud::SetDrawTrace(nullptr);
        const char* verdict = g_wrongEpisodes ? "FAIL" : g_judged ? "PASS" : "SKIP";
        logger::Info("HudStartTest: RESULT {} {} episode(s) judged, {} with a frame in a wrong layout: {}", verdict,
                     g_judged, g_wrongEpisodes, g_summary.empty() ? "none" : g_summary);
    }
}
}  // namespace start

double Option(const char* buf, const char* key, double lo, double hi, double def) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double n = std::atof(s + std::strlen(key));
    return n >= lo && n <= hi ? n : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_hudtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (!probedelay::Read("HudTest", buf, g_delay)) return;
    g_hold = Option(buf, "hold=", 1, 30, 2);
    g_timeout = Option(buf, "timeout=", 30, 3600, 600);
    g_showAll = Option(buf, "showall=", 0, 1, 0) != 0;
    g_shotHold = Option(buf, "shot=", 1, 30, 2);
    fixes::framelimiter::AddTickListener(&OnTick);
    start::g_reportAfter = Option(buf, "startcheck=", 10, 3600, 420);
    fixes::hud::SetDrawTrace(&start::OnDraw);
    fixes::hud::AddUpdateListener(&start::OnUpdate);
    fixes::framelimiter::AddTickListener(&start::OnTickStart);
    logger::Info("HudStartTest: probe on: every world entry and screen change judged, RESULT {:.0f} s after the first "
                 "world entry", start::g_reportAfter);
    logger::Info("HudTest: probe on: delay {:.0f} s, hold {:.0f} s per preset, timeout {:.0f} s{}", g_delay, g_hold, g_timeout,
                 g_showAll ? std::format(", every HUD part shown, SHOT lines held {:.0f} s", g_shotHold) : std::string());
}
}  // namespace hudtest
