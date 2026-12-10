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
#include "timing.h"

namespace minimaptest {
namespace {
namespace ml = minimaplogic;
namespace mm = fixes::minimap;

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
};

enum class Step { WaitStart, Settle, Phase, Resize, Done };
Step g_step = Step::WaitStart;
double g_delay = 5, g_hold = 3, g_t = 0, g_last = 0;
std::vector<Size> g_sizes;     // [0] = start size (filled at the first sample)
size_t g_sizeIdx = 0;
int g_phase = 0;               // 0 = game (fix off), 1 = fixed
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
    }
    a.clip = clip, a.ring = ring;
    a.scale = m.sx;
    a.nx = (ring.x - clip.x) / m.sx, a.ny = (ring.y - clip.y) / m.sy, a.nr = ring.r / m.sx, a.clipR = clip.r / m.sx;
    a.how = vr ? "visibleRect" : "assumed ShowAll";
    std::memcpy(a.base, s.base, sizeof a.base);
}

void StartPhase(int phase) {
    g_phase = phase;
    mm::SetMarkerFix(phase == 1);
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
    const char* name = g_phase == 0 ? "game" : "fixed";
    std::string sz = SizeName(z.w, z.h);
    if (a.samples == 0) {
        logger::Info("MinimapTest: {} {}: no minimap draw seen (minimap hidden or not in this area)", sz, name);
        g_results.push_back(sz + " " + name + ": no minimap draw");
        g_fail = true;
        return;
    }
    logger::Info("MinimapTest: {} {}: {} draws ({} with DS2Fix's placement); minimap clip at {:.0f},{:.0f} r {:.0f} px; "
                 "markers' ring at {:.0f},{:.0f} r {:.0f} px = offset {:+.1f},{:+.1f} r {:.1f} stage units (clip r "
                 "{:.1f}; {}, {:.3f} px/unit); canvas base {:.2f} {:.2f} {:.1f} / {:.2f} {:.2f} {:.1f}",
                 sz, name, a.samples, a.corrected, a.clip.x, a.clip.y, a.clip.r, a.ring.x, a.ring.y, a.ring.r, a.nx, a.ny,
                 a.nr, a.clipR, a.how, a.scale, a.base[0], a.base[1], a.base[2], a.base[3], a.base[4], a.base[5]);
    logger::Info("MinimapTest: {} {}: {} marker draws, {} outside the minimap{}{}; ring outside the clip in {} of {} draws",
                 sz, name, a.markers, a.outside, a.outside ? std::format(" (worst {:.0f} px, first at {})", a.worst, a.firstOut) : "",
                 a.markers ? "" : " (no markers drawn: nothing on the map in range or on the ring)", a.ringOut, a.samples);
    if (a.staleGame)
        logger::Info("MinimapTest: {} {}: the game's own values were kept from another size in {} of {} draws (a live "
                     "resolution change doesn't redo its minimap init)",
                     sz, name, a.staleGame, a.samples);
    // Baseline: the game's own placement at a 16:9-or-narrower size, made for that size.
    if (g_phase == 0 && !wide && !g_haveBase && a.staleGame == 0) {
        g_haveBase = true;
        g_bx = a.nx, g_by = a.ny, g_br = a.nr;
        logger::Info("MinimapTest: baseline (the game at {}): offset {:+.1f},{:+.1f} r {:.1f} stage units", sz, g_bx, g_by, g_br);
    }
    bool matches = !g_haveBase || (std::fabs(a.nx - g_bx) <= 2 && std::fabs(a.ny - g_by) <= 2 &&
                                   std::fabs(a.nr / std::max(g_br, 1e-6) - 1) <= 0.03);
    std::string verdict;
    if (g_phase == 1) {
        bool ok = a.outside == 0 && matches && (g_haveBase || a.ringOut == 0);
        // 16:9 and narrower: exactly what the game gives at this size when started fresh (after a live resolution
        // change the game itself still has the start size's values; those are the ones that would be wrong).
        if (!wide && a.notFresh > 0) {
            ok = false;
            verdict = std::format("differs from the game's placement for {} started fresh in {} of {} draws", sz,
                                  a.notFresh, a.samples);
        }
        if (wide) g_wideTested = true;
        if (!ok) {
            g_fail = true;
            if (verdict.empty())
                verdict = std::format("{} markers outside, ring {}", a.outside, matches ? "at the baseline" : "NOT at the baseline");
        } else {
            verdict = wide ? "on the minimap"
                           : (a.corrected ? "the game's placement for this size started fresh (its own values were kept "
                                            "from the start size)"
                                          : "unchanged (the game's own placement)");
        }
        g_results.push_back(sz + " fixed: " + verdict);
    } else {
        g_results.push_back(std::format("{} game: {} of {} marker draws outside{}", sz, a.outside, a.markers,
                                        matches ? "" : ", ring off the minimap"));
    }
    logger::Info("MinimapTest: {} {}: {}", sz, name, g_phase == 1 ? (verdict.empty() ? "ok" : verdict) : (matches ? "ring at the baseline" : "ring NOT at the baseline"));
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
                logger::Info("MinimapTest: SHOT minimap_{}_{}", SizeName(z.w, z.h), g_phase == 0 ? "game" : "fixed");
            }
            if (g_t < 1.0 + g_hold) return;
            EndPhase();
            if (g_phase == 0) {
                StartPhase(1);
                return;
            }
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
    mm::SetSampling(true);
    fixes::hud::AddUpdateListener(&OnHudUpdate);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("MinimapTest: probe on (delay {:.0f} s, {:.0f} s per phase, {} live size(s) after the start size)", g_delay,
                 g_hold, g_sizes.size());
}
}  // namespace minimaptest
