// Minimap markers on wide screens: test probe (see minimaptest.h).
#include "minimaptest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "config.h"
#include "fixes/borderless.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/minimap.h"
#include "fixes/resolution.h"
#include "fixes/waypoint.h"
#include "gfx.h"
#include "log.h"
#include "minimaplogic.h"
#include "minimapmovelogic.h"
#include "timing.h"

namespace minimaptest {
namespace {
namespace ml = minimaplogic;
namespace mm = fixes::minimap;
namespace mv = minimapmove;

struct Size {
    int w = 0, h = 0;
};

// One phase (a size, fix off or on): what the minimap draws looked like.
struct Acc {
    int samples = 0, markers = 0, outside = 0, ringOut = 0;
    double worst = 0;           // farthest a marker lay outside the clip's circle (px)
    int corrected = 0;          // samples drawn with DS2Fix's placement
    bool sameAsGame = true;     // every sample used the game's own values
    int notFresh = 0;           // samples whose values differ from the game's for this size started fresh
    int staleGame = 0;          // samples where the game's own values were not those (kept from another size)
    ml::Circle clip, ring;      // last sample: the clip's circle and the markers' ring (px)
    double nx = 0, ny = 0, nr = 0, clipR = 0;  // last: ring centre - clip centre and ring radius (stage units)
    double scale = 0;           // last: stage units -> px
    const char* how = "";       // how stage units were mapped
    float base[6] = {};
    std::string firstOut;
    double cl = 0, ct = 0, cr = 0, cb = 0;  // last: the clip's bounds (stage units)
    double clipX = 0, clipY = 0, clipSX = 0;  // last: the clip's _x / _y / _xscale as read back
    double moveK = 1, moveX = 0, moveY = 0;   // last: the move the marker pass used
    int movedDraws = 0;                       // draws with a move (not the identity)
    // Each marker's distance from the markers' ring centre / the ring radius: out of range (on the ring) and in range.
    int onRing = 0, inRange = 0;
    double ringLo = 1e9, ringHi = -1e9, inLo = 1e9, inHi = -1e9;
};

enum class Step { WaitStart, Settle, Phase, Resize, Done };
Step g_step = Step::WaitStart;
double g_delay = 5, g_hold = 3, g_t = 0, g_last = 0;
std::vector<Size> g_sizes;     // [0] = start size (filled at the first sample)
size_t g_sizeIdx = 0;
int g_phase = 0;               // 0 = game (fix off), 1 = fixed, 2.. = fixed with the minimap moved (g_moves)
std::vector<hudpresets::Layout> g_moves;  // "moves=x:y:scale,...": [HUDLayout] Minimap* values tried at every size
std::vector<int> g_presets;               // "presets=1": the presets besides the ini's, one phase each after "fixed"
int FirstMove() { return 2 + static_cast<int>(g_presets.size()); }  // phase of g_moves[0]
bool g_haveDefClip = false;    // this size's fixed phase: the clip where the game puts it (stage units)
hudpresets::Rect g_defClip;
double g_bclip = 0;            // baseline clip radius (stage units)
bool g_shot = false;
bool g_haveBase = false;       // baseline from a 16:9-or-narrower game phase
double g_bx = 0, g_by = 0, g_br = 0;
std::vector<std::string> g_results;
bool g_fail = false, g_wideTested = false;
uint64_t g_lastFrame = 0;
bool g_wantWaypoint = true, g_setWaypoint = false;  // "waypoint=0": don't place one

std::mutex g_accMutex;
Acc g_acc;           // current phase (g_accMutex)
bool g_collect = false;

bool Wide(int w, int h) { return ml::Wide(w, h); }

std::string SizeName(int w, int h) { return std::format("{}x{}", w, h); }

// HUD update (game thread): one sample per new minimap draw.
void OnHudUpdate(void*, void* movie) {
    {
        std::lock_guard lock(g_accMutex);
        if (!g_collect) return;
    }
    mm::Sample s;
    if (!movie || !mm::LastSample(s) || s.frame == g_lastFrame || s.w <= 0 || s.h <= 0) return;
    g_lastFrame = s.frame;
    double l, t, r, b;
    if (!fixes::hud::ClipStageBounds(movie, "_root.hudminimap", l, t, r, b)) return;
    void* root = *reinterpret_cast<void**>(static_cast<uint8_t*>(movie) + 0x18);
    double vx = 0, vy = 0, vw = 0, vh = 0;
    bool vr = root && gfx::GetNumber(root, "Stage.visibleRect.x", vx) && gfx::GetNumber(root, "Stage.visibleRect.y", vy) &&
              gfx::GetNumber(root, "Stage.visibleRect.width", vw) &&
              gfx::GetNumber(root, "Stage.visibleRect.height", vh) && vw > 0 && vh > 0;
    ml::StageMap m = vr ? ml::FromVisibleRect(vx, vy, vw, vh, s.w, s.h) : ml::ShowAll(s.w, s.h);
    ml::Circle clip{m.X((l + r) / 2), m.Y((t + b) / 2), std::min((r - l) * m.sx, (b - t) * m.sy) / 2};
    ml::Circle ring{s.cx, s.cy, s.ring};
    double tol = 0.03 * clip.r + 2;
    std::lock_guard lock(g_accMutex);
    Acc& a = g_acc;
    ++a.samples;
    if (s.corrected) ++a.corrected;
    if (ml::Differs(s.used, s.game, 1e-4)) a.sameAsGame = false;
    ml::Placement fresh;
    if (ml::FreshGame(s.fields, static_cast<float>(s.w), static_cast<float>(s.h), fresh)) {
        if (ml::Differs(s.used, fresh)) ++a.notFresh;
        if (ml::Differs(s.game, fresh)) ++a.staleGame;
    } else {
        ++a.notFresh;
    }
    if (std::hypot(ring.x - clip.x, ring.y - clip.y) + ring.r > clip.r + tol) ++a.ringOut;
    for (int i = 0; i < s.markers; ++i) {
        ++a.markers;
        double d = std::hypot(s.m[i].x - clip.x, s.m[i].y - clip.y) - clip.r;
        if (d > tol) {
            ++a.outside;
            if (a.firstOut.empty())
                a.firstOut = std::format("({:.0f},{:.0f}){}", s.m[i].x, s.m[i].y, s.m[i].outOfRange ? " on the ring" : "");
        }
        a.worst = std::max(a.worst, d);
        if (ring.r > 1) {
            double q = std::hypot(s.m[i].x - ring.x, s.m[i].y - ring.y) / ring.r;
            if (s.m[i].outOfRange) {
                ++a.onRing;
                a.ringLo = std::min(a.ringLo, q), a.ringHi = std::max(a.ringHi, q);
            } else {
                ++a.inRange;
                a.inLo = std::min(a.inLo, q), a.inHi = std::max(a.inHi, q);
            }
        }
    }
    a.clip = clip, a.ring = ring;
    a.scale = m.sx;
    a.nx = (ring.x - clip.x) / m.sx, a.ny = (ring.y - clip.y) / m.sy, a.nr = ring.r / m.sx, a.clipR = clip.r / m.sx;
    a.how = vr ? "visibleRect" : "assumed ShowAll";
    std::memcpy(a.base, s.base, sizeof a.base);
    a.cl = l, a.ct = t, a.cr = r, a.cb = b;
    if (root) {
        gfx::GetNumber(root, "_root.hudminimap._x", a.clipX);
        gfx::GetNumber(root, "_root.hudminimap._y", a.clipY);
        gfx::GetNumber(root, "_root.hudminimap._xscale", a.clipSX);
    }
    a.moveK = s.moveK, a.moveX = s.moveX, a.moveY = s.moveY;
    if (!(s.moveK == 1 && s.moveX == 0 && s.moveY == 0)) ++a.movedDraws;
}

// The preset of a phase before the moves (hudpresets::Level): the ini's (a missing line: the default), or the phase's.
int PresetOf(int phase) {
    if (phase >= 2) return g_presets[phase - 2];
    std::wstring line = config::GetString(L"HUDLayout", L"Preset");
    int level = hudpresets::Index(line.c_str());
    return level < 0 ? hudpresets::kDefault : level;
}

// A preset phase: the line overridden; Original with every part at the game's place (else it counts as Custom).
void SetPreset(int level) {
    config::SetOverride(L"HUDLayout", L"Preset", hudpresets::kNames[level]);
    for (auto* part : hudpresets::kPartKeys)
        for (const wchar_t* c : {L"X", L"Y", L"Scale"}) {
            std::wstring key = std::wstring(part) + c;
            if (level == hudpresets::kOriginal) config::SetOverride(L"HUDLayout", key.c_str(), *c == L'S' ? L"100" : L"0");
            else config::ClearOverride(L"HUDLayout", key.c_str());
        }
    fixes::hud::Reload();
}

// [HUDLayout] Minimap* for a move phase (Preset Custom: the minimap moves only then); none = the ini again.
void SetMove(const hudpresets::Layout* l) {
    if (l) {
        config::SetOverride(L"HUDLayout", L"Preset", L"Custom");
        config::SetOverride(L"HUDLayout", L"MinimapX", std::format(L"{}", l->x));
        config::SetOverride(L"HUDLayout", L"MinimapY", std::format(L"{}", l->y));
        config::SetOverride(L"HUDLayout", L"MinimapScale", std::format(L"{}", l->scale));
    } else {
        for (auto* part : hudpresets::kPartKeys)
            for (const wchar_t* c : {L"X", L"Y", L"Scale"}) config::ClearOverride(L"HUDLayout", (std::wstring(part) + c).c_str());
        for (const wchar_t* k : {L"Preset", L"MinimapX", L"MinimapY", L"MinimapScale"}) config::ClearOverride(L"HUDLayout", k);
    }
    fixes::hud::Reload();
}

std::string PhaseName(int phase) {
    if (phase == 0) return "game";
    if (phase == 1) return "fixed";
    if (phase < FirstMove()) {
        std::string n = "preset ";
        for (const wchar_t* c = hudpresets::kNames[g_presets[phase - 2]]; *c; ++c) n += static_cast<char>(*c);
        return n;
    }
    const hudpresets::Layout& l = g_moves[phase - FirstMove()];
    return std::format("moved {:.0f},{:.0f} {:.0f}%", l.x, l.y, l.scale);
}

void StartPhase(int phase) {
    bool wasMove = g_phase >= 2;
    g_phase = phase;
    mm::SetMarkerFix(phase != 0);
    if (wasMove) SetMove(nullptr);
    if (phase >= FirstMove()) SetMove(&g_moves[phase - FirstMove()]);
    else if (phase >= 2) SetPreset(g_presets[phase - 2]);
    std::lock_guard lock(g_accMutex);
    g_acc = Acc{};
    g_collect = false;  // collecting starts after a short settle (StepPhase)
    g_t = 0;
    g_shot = false;
}

// Ends the phase: logs it and checks it.
void EndPhase() {
    Acc a;
    {
        std::lock_guard lock(g_accMutex);
        g_collect = false;
        a = g_acc;
    }
    const Size& z = g_sizes[g_sizeIdx];
    bool wide = Wide(z.w, z.h);
    std::string nameS = PhaseName(g_phase);
    const char* name = nameS.c_str();
    std::string sz = SizeName(z.w, z.h);
    if (a.samples == 0) {
        logger::Info("MinimapTest: {} {}: no minimap draw seen (minimap hidden or not in this area)", sz, name);
        g_results.push_back(sz + " " + name + ": no minimap draw");
        g_fail = true;
        return;
    }
    logger::Info("MinimapTest: {} {}: {} draws ({} with DS2Fix's placement); minimap clip at {:.0f},{:.0f} r {:.0f} px; "
                 "markers' ring at {:.0f},{:.0f} r {:.0f} px = offset {:+.1f},{:+.1f} r {:.1f} stage units (clip r "
                 "{:.1f}; {}, {:.3f} px/unit); canvas base {:.2f} {:.2f} {:.1f} / {:.2f} {:.2f} {:.1f}; clip bounds "
                 "{:.1f},{:.1f} - {:.1f},{:.1f} stage units, _x {:.1f} _y {:.1f} _xscale {:.1f}; marker move k {:.3f} t "
                 "{:.1f},{:.1f} ({} draws moved)",
                 sz, name, a.samples, a.corrected, a.clip.x, a.clip.y, a.clip.r, a.ring.x, a.ring.y, a.ring.r, a.nx, a.ny,
                 a.nr, a.clipR, a.how, a.scale, a.base[0], a.base[1], a.base[2], a.base[3], a.base[4], a.base[5], a.cl,
                 a.ct, a.cr, a.cb, a.clipX, a.clipY, a.clipSX, a.moveK, a.moveX, a.moveY, a.movedDraws);
    logger::Info("MinimapTest: {} {}: {} marker draws, {} outside the minimap{}{}; ring outside the clip in {} of {} draws",
                 sz, name, a.markers, a.outside, a.outside ? std::format(" (worst {:.0f} px, first at {})", a.worst, a.firstOut) : "",
                 a.markers ? "" : " (no markers drawn: nothing on the map in range or on the ring)", a.ringOut, a.samples);
    logger::Info("MinimapTest: {} {}: markers / ring radius: {} on the ring {}, {} in range {}", sz, name, a.onRing,
                 a.onRing ? std::format("{:.3f}..{:.3f}", a.ringLo, a.ringHi) : std::string("-"), a.inRange,
                 a.inRange ? std::format("{:.3f}..{:.3f}", a.inLo, a.inHi) : std::string("-"));
    // Markers out of range sit on the ring wherever the minimap is (5 % for the icon's own centre).
    bool ringMarkersOk = a.onRing == 0 || (a.ringLo >= 0.95 && a.ringHi <= 1.05);
    if (a.staleGame)
        logger::Info("MinimapTest: {} {}: the game's own values were kept from another size in {} of {} draws (a live "
                     "resolution change doesn't redo its minimap init)",
                     sz, name, a.staleGame, a.samples);
    // Baseline: the game's own placement at a 16:9-or-narrower size, made for that size.
    if (g_phase == 0 && !wide && !g_haveBase && a.staleGame == 0) {
        g_haveBase = true;
        g_bx = a.nx, g_by = a.ny, g_br = a.nr, g_bclip = a.clipR;
        logger::Info("MinimapTest: baseline (the game at {}): offset {:+.1f},{:+.1f} r {:.1f} stage units", sz, g_bx, g_by, g_br);
    }
    bool matches = !g_haveBase || (std::fabs(a.nx - g_bx) <= 2 && std::fabs(a.ny - g_by) <= 2 &&
                                   std::fabs(a.nr / std::max(g_br, 1e-6) - 1) <= 0.03);
    std::string verdict;
    if (g_phase >= FirstMove()) {
        // Moved: the clip where minimapmovelogic puts it (from this size's fixed phase), the markers' ring on it at the
        // baseline's offset and size times the scale, no marker outside, and the marker pass given the same move.
        const hudpresets::Layout& l = g_moves[g_phase - FirstMove()];
        std::string why;
        if (!g_haveDefClip) {
            why = "no default clip measured at this size";
        } else {
            mv::Xform x = mv::Compute(g_defClip, l, z.w, z.h);
            hudpresets::Rect want = mv::Apply(x, g_defClip);
            double k = x.k;
            bool clipOk = std::fabs(a.cl - want.l) <= 1 && std::fabs(a.ct - want.t) <= 1 && std::fabs(a.cr - want.r) <= 1 &&
                          std::fabs(a.cb - want.b) <= 1;
            bool moveOk = std::fabs(a.moveK - k) <= 1e-3 && std::fabs(a.moveX - x.tx) <= 0.05 &&
                          std::fabs(a.moveY - x.ty) <= 0.05 && a.movedDraws == a.samples && a.corrected == a.samples;
            bool ringOk = !g_haveBase || (std::fabs(a.nx / k - g_bx) <= 2 && std::fabs(a.ny / k - g_by) <= 2 &&
                                          std::fabs(a.nr / k / std::max(g_br, 1e-6) - 1) <= 0.03);
            bool sizeOk = g_bclip <= 0 || std::fabs(a.clipR / k / g_bclip - 1) <= 0.02;
            logger::Info("MinimapTest: {} {}: clip expected {:.1f},{:.1f} - {:.1f},{:.1f} (k {:.3f}, t {:.1f},{:.1f}) {}; "
                         "ring offset / k {:+.1f},{:+.1f} r {:.1f} (baseline {:+.1f},{:+.1f} r {:.1f}) {}; clip r / k {:.1f} "
                         "(baseline {:.1f}) {}; marker move {}",
                         sz, name, want.l, want.t, want.r, want.b, k, x.tx, x.ty, clipOk ? "ok" : "MISMATCH", a.nx / k,
                         a.ny / k, a.nr / k, g_bx, g_by, g_br, ringOk ? "ok" : "MISMATCH", a.clipR / k, g_bclip,
                         sizeOk ? "ok" : "MISMATCH", moveOk ? "ok" : "MISMATCH");
            if (!clipOk) why += "clip not where expected; ";
            if (!moveOk) why += "markers not given the clip's move; ";
            if (!ringOk) why += "ring off the clip; ";
            if (!sizeOk) why += "clip size wrong; ";
            if (a.outside) why += std::format("{} markers outside (worst {:.0f} px); ", a.outside, a.worst);
            if (a.ringOut) why += std::format("ring outside the clip in {} draws; ", a.ringOut);
            if (!ringMarkersOk) why += std::format("markers out of range off the ring ({:.3f}..{:.3f}); ", a.ringLo, a.ringHi);
        }
        if (!why.empty()) g_fail = true;
        verdict = why.empty() ? std::format("on the moved minimap ({} marker draws)", a.markers) : why;
        g_results.push_back(sz + " " + nameS + ": " + verdict);
    } else if (g_phase >= 1) {
        bool ok = a.outside == 0 && matches && (g_haveBase || a.ringOut == 0) && ringMarkersOk;
        // 16:9 and narrower: exactly what the game gives at this size when started fresh (after a live resolution
        // change the game itself still has the start size's values; those are the ones that would be wrong).
        if (!wide && a.notFresh > 0) {
            ok = false;
            verdict = std::format("differs from the game's placement for {} started fresh in {} of {} draws", sz,
                                  a.notFresh, a.samples);
        }
        if (wide) g_wideTested = true;
        // The preset's place: the screen's corner on a wide screen (minimapmove::InCorner), else the game's, no move.
        const int level = PresetOf(g_phase);
        const double shift = mv::InCorner(level) ? mv::CornerShift(z.w, z.h) : 0;
        if (g_phase == 1 && level != hudpresets::kCustom) {
            g_haveDefClip = true;
            g_defClip = mv::Undo({a.moveK, a.moveX, a.moveY}, {a.cl, a.ct, a.cr, a.cb});
        }
        if (level != hudpresets::kCustom && g_haveDefClip) {
            const bool moveOk = a.moveK == 1 && std::fabs(a.moveX - shift) <= 0.05 && a.moveY == 0 &&
                                a.movedDraws == (shift != 0 ? a.samples : 0);
            const bool clipOk = std::fabs(a.cl - g_defClip.l - shift) <= 1 && std::fabs(a.cr - g_defClip.r - shift) <= 1 &&
                                std::fabs(a.ct - g_defClip.t) <= 1 && std::fabs(a.cb - g_defClip.b) <= 1;
            const double s = a.scale;
            logger::Info("MinimapTest: {} {}: preset place: shift {:.1f} stage units (expected {:.1f}) {}, clip {}; its right "
                         "end {:.0f} px from the screen's right edge, the bottom {:.0f} px from the bottom",
                         sz, name, a.moveX, shift, moveOk ? "ok" : "MISMATCH", clipOk ? "ok" : "MISMATCH",
                         z.w - ((z.w - 1280 * s) / 2 + a.cr * s), z.h - ((z.h - 720 * s) / 2 + a.cb * s));
            if (!moveOk || !clipOk) {
                ok = false;
                verdict = std::format("the minimap is not where the preset puts it (shift {:.1f}, expected {:.1f})", a.moveX, shift);
            }
        }
        if (!ok) {
            g_fail = true;
            if (verdict.empty())
                verdict = std::format("{} markers outside, ring {}{}", a.outside, matches ? "at the baseline" : "NOT at the baseline", ringMarkersOk ? "" : ", markers out of range off the ring");
        } else {
            verdict = wide ? "on the minimap"
                           : (a.corrected ? "the game's placement for this size started fresh (its own values were kept "
                                            "from the start size)"
                                          : "unchanged (the game's own placement)");
        }
        g_results.push_back(sz + " " + nameS + ": " + verdict);
    } else {
        g_results.push_back(std::format("{} game: {} of {} marker draws outside{}", sz, a.outside, a.markers,
                                        matches ? "" : ", ring off the minimap"));
    }
    logger::Info("MinimapTest: {} {}: {}", sz, name, g_phase >= 1 ? (verdict.empty() ? "ok" : verdict) : (matches ? "ring at the baseline" : "ring NOT at the baseline"));
}

// A marker that is surely on the minimap's ring: DS2Fix's waypoint 30000 units east of Death (unless one is set).
void PlaceWaypoint(const mm::Sample& s) {
    void* map = nullptr;
    float x = 0, y = 0;
    if (!g_wantWaypoint || fixes::waypoint::Get(map, x, y)) return;
    std::string world;
    float p[3];
    if (!s.map || !fixes::devtools::Where(world, p)) {
        logger::Info("MinimapTest: no waypoint placed ({}); only the game's markers are checked",
                     s.map ? "Death's position unknown" : "no marker drawn yet, map object unknown");
        return;
    }
    fixes::waypoint::Set(s.map, p[0] + 30000.f, p[1]);
    g_setWaypoint = true;
    logger::Info("MinimapTest: waypoint placed 30000 units east of Death ({:.0f},{:.0f}), on the minimap's ring",
                 p[0] + 30000.f, p[1]);
}

void Finish() {
    if (g_phase >= 2) SetMove(nullptr);
    g_phase = 0;
    if (g_setWaypoint) fixes::waypoint::Clear();
    mm::SetMarkerFix(true);
    mm::SetSampling(false);
    std::string all;
    for (auto& r : g_results) all += (all.empty() ? "" : "; ") + r;
    const char* verdict = g_fail ? "FAIL" : (g_wideTested ? "PASS" : "SKIP");
    if (!g_fail && !g_wideTested) all += " (no size wider than 16:9 was tested)";
    logger::Info("MinimapTest: RESULT {} {}", verdict, all);
    g_step = Step::Done;
}

// Only sizes the monitor holds (minimaplogic::FitToMonitor): a size larger than the screen gave a strange back buffer
// and a garbage frame at the switch. Each keeps its shape (21:9, 32:9, 16:10 coverage stays), duplicates go.
void FitSizes() {
    HWND wnd = fixes::borderless::Window();
    MONITORINFO mi{sizeof mi};
    int monW = 0, monH = 0;
    if (wnd && GetMonitorInfoW(MonitorFromWindow(wnd, MONITOR_DEFAULTTONEAREST), &mi)) {
        monW = mi.rcMonitor.right - mi.rcMonitor.left;
        monH = mi.rcMonitor.bottom - mi.rcMonitor.top;
    }
    std::vector<Size> fit;
    for (const Size& z : g_sizes) {
        ml::FitSize f = ml::FitToMonitor(z.w, z.h, monW, monH);
        if (f.changed)
            logger::Info("MinimapTest: {} is larger than the {}x{} monitor: {} instead (same shape)", SizeName(z.w, z.h),
                         monW, monH, SizeName(f.w, f.h));
        bool dup = false;
        for (const Size& y : fit) dup = dup || (y.w == f.w && y.h == f.h);
        if (!dup) fit.push_back({f.w, f.h});
    }
    if (!monW) logger::Info("MinimapTest: monitor size unknown, the sizes as asked");
    g_sizes = fit;
}

bool RequestSize(const Size& z) {
    bool ok = fixes::resolution::ProbeSetResolution(z.w, z.h);
    logger::Info("MinimapTest: live change to {} {}", SizeName(z.w, z.h), ok ? "asked for" : "NOT possible (no hook / not the game thread)");
    return ok;
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    double dt = g_last > 0 ? std::min(now - g_last, 0.25) : 0;
    g_last = now;
    if (!fixes::gamestate::InGameplay() || fixes::framelimiter::Loading()) return;
    g_t += dt;
    mm::Sample s;
    bool have = mm::LastSample(s) && s.frame + 120 > fixes::framelimiter::Frame();  // drawn in the last ~2 s
    switch (g_step) {
        case Step::WaitStart:
            if (!have) {
                if (g_t > 300) {
                    logger::Info("MinimapTest: RESULT SKIP the minimap was not drawn within 300 s of gameplay");
                    g_step = Step::Done;
                    mm::SetSampling(false);
                }
                return;
            }
            if (g_t < g_delay) return;
            PlaceWaypoint(s);
            FitSizes();
            g_sizes.insert(g_sizes.begin(), Size{s.w, s.h});
            logger::Info("MinimapTest: start size {}, then {} more", SizeName(s.w, s.h), g_sizes.size() - 1);
            g_sizeIdx = 0;
            StartPhase(0);
            g_step = Step::Phase;
            return;
        case Step::Phase: {
            const Size& z = g_sizes[g_sizeIdx];
            if (g_t >= 1.0) {
                std::lock_guard lock(g_accMutex);
                g_collect = true;
            }
            if (!g_shot && g_t >= 1.5) {
                g_shot = true;
                logger::Info("MinimapTest: SHOT minimap_{}_{}", SizeName(z.w, z.h),
                             g_phase == 0 ? std::string("game") : g_phase == 1 ? std::string("fixed")
                             : g_phase < FirstMove() ? PhaseName(g_phase).substr(7) : std::format("move{}", g_phase - FirstMove() + 1));
            }
            if (g_t < 1.0 + g_hold) return;
            EndPhase();
            if (g_phase < FirstMove() - 1 + static_cast<int>(g_moves.size())) {
                StartPhase(g_phase + 1);
                return;
            }
            if (g_phase >= 2) {
                SetMove(nullptr);
                g_phase = 1;
            }
            g_haveDefClip = false;
            // Next size, or back to the start size.
            ++g_sizeIdx;
            if (g_sizeIdx >= g_sizes.size()) {
                if (g_sizes.size() > 1 && (s.w != g_sizes[0].w || s.h != g_sizes[0].h)) RequestSize(g_sizes[0]);
                return Finish();
            }
            mm::SetMarkerFix(true);
            if (!RequestSize(g_sizes[g_sizeIdx])) {
                g_results.push_back(SizeName(g_sizes[g_sizeIdx].w, g_sizes[g_sizeIdx].h) + ": live change not possible");
                g_fail = true;
                return Finish();
            }
            g_step = Step::Resize;
            g_t = 0;
            return;
        }
        case Step::Resize: {
            const Size& z = g_sizes[g_sizeIdx];
            if (have && s.w == z.w && s.h == z.h) {
                g_step = Step::Settle;
                g_t = 0;
                logger::Info("MinimapTest: now at {}", SizeName(z.w, z.h));
                return;
            }
            if (g_t > 20) {
                logger::Info("MinimapTest: {}: the minimap never drew at that size within 20 s (last {}x{})",
                             SizeName(z.w, z.h), s.w, s.h);
                g_results.push_back(SizeName(z.w, z.h) + ": no resize");
                g_fail = true;
                RequestSize(g_sizes[0]);
                return Finish();
            }
            return;
        }
        case Step::Settle:
            if (g_t < 2.0) return;
            StartPhase(0);
            g_step = Step::Phase;
            return;
        case Step::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_minimaptest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[512]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        int n = std::atoi(s + 6);
        if (n >= 0 && n <= 3600) g_delay = n;
    }
    if (std::strstr(buf, "waypoint=0")) g_wantWaypoint = false;
    if (const char* s = std::strstr(buf, "hold=")) {
        int n = std::atoi(s + 5);
        if (n >= 1 && n <= 60) g_hold = n;
    }
    std::string sizes = "2560x1080,3840x1080,1920x1200";
    if (const char* s = std::strstr(buf, "sizes=")) {
        const char* e = s + 6;
        while (*e && *e != ' ' && *e != '\r' && *e != '\n' && *e != ';') ++e;
        sizes.assign(s + 6, e);
    }
    for (size_t i = 0; i < sizes.size();) {
        size_t j = sizes.find(',', i);
        if (j == std::string::npos) j = sizes.size();
        int w = 0, h = 0;
        if (std::sscanf(sizes.substr(i, j - i).c_str(), "%dx%d", &w, &h) == 2 && w >= 640 && h >= 480 && w <= 8192 && h <= 4320)
            g_sizes.push_back({w, h});
        i = j + 1;
    }
    if (const char* s = std::strstr(buf, "moves=")) {
        const char* e = s + 6;
        while (*e && *e != ' ' && *e != '\r' && *e != '\n' && *e != ';') ++e;
        std::string list(s + 6, e);
        for (size_t i = 0; i < list.size();) {
            size_t j = list.find(',', i);
            if (j == std::string::npos) j = list.size();
            double x = 0, y = 0, sc = 100;
            if (std::sscanf(list.substr(i, j - i).c_str(), "%lf:%lf:%lf", &x, &y, &sc) == 3 && sc >= 10 && sc <= 400 &&
                std::fabs(x) <= 1280 && std::fabs(y) <= 720 && g_moves.size() < 8)
                g_moves.push_back({x, y, sc});
            i = j + 1;
        }
    }
    if (std::strstr(buf, "presets=1")) g_presets = {hudpresets::kOriginal, hudpresets::kCentered, hudpresets::kLarge};
    mm::SetSampling(true);
    fixes::hud::AddUpdateListener(&OnHudUpdate);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("MinimapTest: probe on (delay {:.0f} s, {:.0f} s per phase, {} live size(s) after the start size, {} "
                 "minimap move(s) per size)",
                 g_delay, g_hold, g_sizes.size(), g_moves.size());
}
}  // namespace minimaptest
