// Resolution / borderless scaling probe (see restest.h).
//
// Runs from the frame tick (game thread). The Scaleform movies are read in the movie draw listener
// (hud::AddDrawListener) on the game thread, for one frame per cursor point, while the probe asks for a sample.

#include "restest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "d3d9hook.h"
#include "fixes/borderless.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/resolution.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "timing.h"

namespace restest {
namespace {
namespace bl = fixes::borderless;

constexpr double kSettle = 0.4;          // after moving the cursor, before reading the movies
constexpr double kWatchFor = 15 * 60.0;  // re-run on a back buffer size change for this long

enum class Phase { Wait, OpenPause, Points, SetCursor, Close, Watch, Done };

double g_delay = 0, g_t0 = -1, g_t = 0, g_watchUntil = 0;
Phase g_phase = Phase::Wait;
int g_run = 0;
bool g_openedPause = false;
bool g_escUp = false;
DWORD g_gameThread = 0;
bl::Status g_st;
int g_lastBbW = 0, g_lastBbH = 0;
double g_changedAt = -1;

// ---- cursor points (client pixels of the real window)
struct Point {
    int cx, cy;
    const char* what;
    bool bar;  // on a black bar, outside the picture: the movies keep their last pointer there (not checked)
};
Point g_points[8];
int g_pointCount = 0, g_point = 0;
bool g_pointSet = false;
bool g_warm = false;  // a first move before the checked points: a movie reports the mouse only after a move
int g_checks = 0, g_fails = 0;
int g_inPicture = 0;  // points inside the picture (the movie check counts these)
// Points inside the picture where at least one movie reported the pointer there. A menu built from several movies
// (options page + navigation bar) only feeds the movie under the pointer, so no single movie follows every point.
int g_covered = 0;

// ---- live resolution changes ("live=<w>x<h>,<w>x<h>": each, then back to the size of run 1)
struct Size {
    int w, h;
};
Size g_live[6];
int g_liveCount = 0, g_liveNext = 0;  // g_liveCount + 1 steps (the last one goes back)
Size g_startSize{0, 0};
Size g_liveAsked{0, 0};
double g_liveAt = -1;  // when the current change was asked for (-1 = none outstanding)
double g_runEnd = -1;  // when the last run finished
constexpr double kLiveWait = 12.0;
bool g_pendingDone = false;  // the last live change came: log the summary after its run

// ---- movie samples (draw listener, game thread)
struct Sample {
    void* root = nullptr;
    std::string url;
    bool mouse = false, vr = false;
    double mx = 0, my = 0;
    double vx = 0, vy = 0, vw = 0, vh = 0;  // Stage.visibleRect
    double sw = 0, sh = 0;                  // Stage.width / height
};
constexpr int kMaxMovies = 12;
struct Movie {
    void* root = nullptr;
    std::string url;
    int readable = 0, matched = 0, moved = 0;
    double lastX = -1e9, lastY = -1e9;
};
Movie g_movies[kMaxMovies];
int g_movieCount = 0;
bool g_sampling = false;
Sample g_samples[kMaxMovies];
int g_sampleCount = 0;

void SendVk(int vk, bool up) {
    INPUT in{};
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

bool Num(void* root, const char* path, double& v) { return gfx::GetNumber(root, path, v); }
bool StageNum(void* root, const char* member, double& v) {
    return Num(root, (std::string("Stage.") + member).c_str(), v) ||
           Num(root, (std::string("_global.Stage.") + member).c_str(), v);
}

void OnDraw(void* root) {
    if (!g_sampling || !root || GetCurrentThreadId() != g_gameThread) return;
    for (int i = 0; i < g_sampleCount; ++i)
        if (g_samples[i].root == root) return;
    if (g_sampleCount >= kMaxMovies) return;
    Sample& s = g_samples[g_sampleCount++];
    s = Sample{};
    s.root = root;
    if (!gfx::GetString(root, "_root._url", s.url)) gfx::GetString(root, "_url", s.url);
    if (auto slash = s.url.find_last_of("/\\"); slash != std::string::npos) s.url = s.url.substr(slash + 1);
    s.mouse = (Num(root, "_root._xmouse", s.mx) && Num(root, "_root._ymouse", s.my)) ||
              (Num(root, "_xmouse", s.mx) && Num(root, "_ymouse", s.my));
    s.vr = StageNum(root, "visibleRect.x", s.vx) && StageNum(root, "visibleRect.y", s.vy) &&
           StageNum(root, "visibleRect.width", s.vw) && StageNum(root, "visibleRect.height", s.vh) && s.vw > 0 &&
           s.vh > 0;
    StageNum(root, "width", s.sw);
    StageNum(root, "height", s.sh);
}

Movie& MovieOf(void* root, const std::string& url) {
    for (int i = 0; i < g_movieCount; ++i)
        if (g_movies[i].root == root) return g_movies[i];
    if (g_movieCount < kMaxMovies) {
        Movie& m = g_movies[g_movieCount++];
        m = Movie{};
        m.root = root;
        m.url = url;
        return m;
    }
    return g_movies[kMaxMovies - 1];
}

POINT Origin() {
    POINT o{0, 0};
    if (g_st.window) ClientToScreen(reinterpret_cast<HWND>(g_st.window), &o);
    return o;
}

// The back buffer pixel under client point c (independent of borderless's integer helpers: plain floating point).
double Expect(int c, int start, int len, int size) {
    double v = (c - start + 0.5) * size / static_cast<double>(len);
    return std::clamp(std::floor(v), 0.0, size - 1.0);
}

void Check(bool ok, const std::string& text) {
    ++g_checks;
    if (!ok) ++g_fails;
    logger::Info("ResTest: {} {}", ok ? "ok  " : "FAIL", text);
}

void LogState(const char* when) {
    g_st = bl::GetStatus();
    int hw = 0, hh = 0;
    uint64_t frame = 0;
    fixes::hud::MeasuredRect rects[fixes::hud::kMeasuredRects];
    bool hud = fixes::hud::Measured(rects, hw, hh, frame);
    logger::Info("ResTest: state ({}, run {}): game asked for a {}x{} client area; window {},{} {}x{}; real client {}x{}; "
                 "back buffer {}x{}; {}; Present dest {}; swap effect {} with {} back buffer(s); HUD Scaleform viewport {}",
                 when, g_run, g_st.askW, g_st.askH, g_st.winX, g_st.winY, g_st.winW, g_st.winH, g_st.clientW, g_st.clientH,
                 g_st.bbW, g_st.bbH,
                 !g_st.scaled ? std::string("native (back buffer = client)")
                 : g_st.fitted ? std::format("scaled, fitted at {},{} {}x{} (aspect kept)", g_st.fitX, g_st.fitY, g_st.fitW, g_st.fitH)
                               : std::string("scaled, stretched over the whole client (multisampling)"),
                 g_st.presentDest ? std::format("{},{}..{},{}", g_st.fitX, g_st.fitY, g_st.fitX + g_st.fitW, g_st.fitY + g_st.fitH)
                                  : std::string("none (whole client)"),
                 g_st.swapEffect, g_st.bufferCount, hud ? std::format("{}x{}", hw, hh) : std::string("not measured yet"));
    g_lastBbW = g_st.bbW;
    g_lastBbH = g_st.bbH;
    int gw = 0, gh = 0, ww = 0, wh = 0;
    bool applied = false;
    if (fixes::resolution::StartupInfo(gw, gh, ww, wh, applied))
        logger::Info("ResTest: startup (at launch): the game had {}x{}, the options file said {}, {}", gw, gh,
                     ww > 0 ? std::format("{}x{}", ww, wh) : std::string("nothing (not found / not read)"),
                     applied ? "DS2Fix put that in before the window was made" : "unchanged");
    else
        logger::Write("ResTest: startup: the startup resolution hook never ran (no options file, or installed too late)");
}

void BuildPoints() {
    g_pointCount = 0;
    const int x = g_st.fitX, y = g_st.fitY, w = g_st.fitW, h = g_st.fitH;
    auto add = [](int cx, int cy, const char* what) { g_points[g_pointCount++] = {cx, cy, what, false}; };
    add(x + w / 2, y + h / 2, "centre");
    add(x + w / 10, y + h / 10, "top left");
    add(x + w * 9 / 10, y + h / 10, "top right");
    add(x + w / 10, y + h * 9 / 10, "bottom left");
    add(x + w * 9 / 10, y + h * 8 / 10, "lower right");
    g_inPicture = g_pointCount;
    g_covered = 0;
    if (x > 0) add(x / 2, y + h / 2, "left bar");
    else if (y > 0) add(x + w / 2, y / 2, "top bar");
    for (int i = g_inPicture; i < g_pointCount; ++i) g_points[i].bar = true;
    g_point = 0;
    g_pointSet = false;
    g_warm = true;
    g_movieCount = 0;
}

// Puts the Windows cursor on the point and checks the game's GetCursorPos at once.
void SetPoint(const Point& p) {
    POINT o = Origin();
    SetCursorPos(o.x + p.cx, o.y + p.cy);  // DS2Fix's import: the real one
    POINT real{};
    input::CursorPos(real);
    long gx = 0, gy = 0;
    bl::GameGetCursorPos(gx, gy);
    double ex = Expect(real.x - o.x, g_st.fitX, g_st.fitW, g_st.bbW), ey = Expect(real.y - o.y, g_st.fitY, g_st.fitH, g_st.bbH);
    bool ok = std::abs(gx - o.x - ex) <= 1 && std::abs(gy - o.y - ey) <= 1;
    Check(ok, std::format("GetCursorPos {}: client {},{} -> game {},{} (back buffer pixels; want {:.0f},{:.0f})", p.what,
                          real.x - o.x, real.y - o.y, gx - o.x, gy - o.y, ex, ey));
}

// After kSettle: what the movies report for the point.
void ReadMovies(const Point& p) {
    double bx = Expect(p.cx, g_st.fitX, g_st.fitW, g_st.bbW), by = Expect(p.cy, g_st.fitY, g_st.fitH, g_st.bbH);
    bool any = false;
    for (int i = 0; i < g_sampleCount; ++i) {
        const Sample& s = g_samples[i];
        Movie& m = MovieOf(s.root, s.url);
        if (!s.mouse) continue;
        ++m.readable;
        bool moved = std::abs(s.mx - m.lastX) > 0.5 || std::abs(s.my - m.lastY) > 0.5;
        if (moved && m.lastX > -1e8) ++m.moved;
        m.lastX = s.mx, m.lastY = s.my;
        std::string want = "no Stage.visibleRect";
        if (s.vr) {
            // stage point of back buffer pixel (bx, by), for a movie drawn over the whole back buffer
            double sx = s.vx + (bx + 0.5) * s.vw / g_st.bbW, sy = s.vy + (by + 0.5) * s.vh / g_st.bbH;
            double tol = std::max(2.0, 0.01 * s.vw);
            bool match = std::abs(s.mx - sx) <= tol && std::abs(s.my - sy) <= tol;
            if (match && !p.bar) ++m.matched, any = true;
            want = p.bar ? std::format("on the bar (outside the picture: info only, the movie may keep its last "
                                       "pointer; the bar's game pixel maps to stage {:.1f},{:.1f})", sx, sy)
                         : std::format("want {:.1f},{:.1f} for a full-screen movie: {}", sx, sy, match ? "match" : "off");
        }
        logger::Info("ResTest: movie {} ({}) at {}: _xmouse/_ymouse {:.1f},{:.1f}; stage {:.0f}x{:.0f} visibleRect "
                     "{:.1f},{:.1f} {:.1f}x{:.1f}; {}",
                     s.url.empty() ? "?" : s.url, s.root, p.what, s.mx, s.my, s.sw, s.sh, s.vx, s.vy, s.vw, s.vh, want);
    }
    if (any) ++g_covered;
}

void Finish() {
    int followed = 0, readable = 0;
    for (int i = 0; i < g_movieCount; ++i) {
        const Movie& m = g_movies[i];
        if (!m.readable) continue;
        ++readable;
        bool all = m.matched == g_inPicture;
        if (all) ++followed;
        logger::Info("ResTest: movie {} ({}): matched {}/{} points in the picture, mouse moved {} times{}",
                     m.url.empty() ? "?" : m.url, m.root, m.matched, g_inPicture, m.moved,
                     m.moved == 0 ? " (not fed the mouse, or a viewport of its own)" : all ? " (follows the pointer)" : "");
    }
    bool movieOk = readable == 0 || followed > 0 || g_covered == g_inPicture;
    if (readable == 0) logger::Write("ResTest: Scaleform: no movie's _xmouse was readable (not checked)");
    else Check(movieOk, std::format("Scaleform: {} of {} readable movie(s) followed the pointer at every point; "
                                    "{} of {} points matched by some movie",
                                    followed, readable, g_covered, g_inPicture));
    logger::Info("ResTest: RESULT {} (run {}: {} checks, {} failed; back buffer {}x{} {})", g_fails ? "FAIL" : "PASS",
                 g_run, g_checks, g_fails, g_st.bbW, g_st.bbH, g_st.scaled ? "scaled" : "native");
}

void LiveDone() {
    auto li = fixes::resolution::GetLiveInfo();
    logger::Info("ResTest: live changes done: {} asked of the game, {} applied with a device reset; the options file "
                 "keeps {}",
                 li.requests, li.resets,
                 li.keepW > 0 ? std::format("{}x{}", li.keepW, li.keepH) : std::string("what the options object holds"));
}

// Watch phase, no size change seen this tick: asks for the next live size once the last run is done; logs a change
// that never came.
void LiveStep(double now) {
    if (g_liveCount == 0 || g_runEnd < 0) return;
    if (g_liveAt >= 0) {
        if (now - g_liveAt < kLiveWait) return;
        unsigned bw = 0, bh = 0;
        d3d9hook::BackBufferSize(bw, bh);
        logger::Info("ResTest: live change to {}x{}: no device reset after {:.0f} s (back buffer still {}x{})",
                     g_liveAsked.w, g_liveAsked.h, kLiveWait, bw, bh);
        logger::Info("ResTest: RESULT FAIL (live change to {}x{}: no device reset)", g_liveAsked.w, g_liveAsked.h);
        g_liveAt = -1;
        g_runEnd = now;
        if (g_liveNext > g_liveCount) LiveDone();
        return;
    }
    if (g_liveNext > g_liveCount) return;
    if (now - g_runEnd < 1.5 || !input::IsGameActive()) return;
    if (g_liveNext == g_liveCount && g_startSize.w <= 0) {
        g_liveNext = g_liveCount + 1;
        return;
    }
    Size target = g_liveNext < g_liveCount ? g_live[g_liveNext] : g_startSize;
    const char* what = g_liveNext < g_liveCount ? "" : " (back to the size of run 1)";
    ++g_liveNext;
    unsigned bw = 0, bh = 0;
    d3d9hook::BackBufferSize(bw, bh);
    if (static_cast<int>(bw) == target.w && static_cast<int>(bh) == target.h) {
        logger::Info("ResTest: live change to {}x{}{}: already that size, skipped", target.w, target.h, what);
    } else if (!fixes::resolution::ProbeSetResolution(target.w, target.h)) {
        logger::Info("ResTest: live change to {}x{}: setDisplayResolution not hooked (see Resolution: lines)", target.w,
                     target.h);
        logger::Info("ResTest: RESULT FAIL (live change to {}x{}: not available)", target.w, target.h);
        g_liveNext = g_liveCount + 1;
    } else {
        logger::Info("ResTest: live change to {}x{}{} asked for (the game's setDisplayResolution, as the options slider; "
                     "from {}x{})",
                     target.w, target.h, what, bw, bh);
        g_liveAsked = target;
        g_liveAt = now;
    }
    if (g_liveNext > g_liveCount && g_liveAt < 0) LiveDone();
}

void Start(double now) {
    ++g_run;
    g_checks = g_fails = 0;
    LogState(g_run == 1 ? "start" : "after a resolution change");
    if (g_run == 1) {
        unsigned bw = 0, bh = 0;
        if (d3d9hook::BackBufferSize(bw, bh)) g_startSize = {static_cast<int>(bw), static_cast<int>(bh)};
    }
    if (!g_st.window || g_st.bbW <= 0 || g_st.fitW <= 0) {
        logger::Write("ResTest: borderless off or no device: state only");
        logger::Info("ResTest: RESULT {} (run {}: state only)", g_st.window ? "FAIL" : "PASS", g_run);
        if (g_watchUntil <= 0) g_watchUntil = now + kWatchFor;
        g_runEnd = now;
        g_phase = Phase::Watch;
        return;
    }
    BuildPoints();
    g_openedPause = false;
    g_t = now;
    if (fixes::gamestate::InGameplay()) {
        SendVk(VK_ESCAPE, false);
        g_escUp = true;
        g_openedPause = true;
        g_phase = Phase::OpenPause;
        logger::Write("ResTest: gameplay: opening the pause menu (Esc)");
    } else {
        g_phase = Phase::Points;
    }
}

void OnTick() {
    g_gameThread = GetCurrentThreadId();
    double now = timing::Seconds();
    if (g_t0 < 0) g_t0 = now;
    if (g_escUp && now - g_t > 0.1) {
        SendVk(VK_ESCAPE, true);
        g_escUp = false;
    }
    switch (g_phase) {
        case Phase::Wait: {
            unsigned bw = 0, bh = 0;
            if (now - g_t0 < g_delay || !input::IsGameActive() || !d3d9hook::BackBufferSize(bw, bh)) return;
            if (now - g_t0 < g_delay + 2) return;  // a moment for the first frames
            Start(now);
            return;
        }
        case Phase::OpenPause:
            if (fixes::gamestate::InMenu() || now - g_t > 5) {
                if (!fixes::gamestate::InMenu()) logger::Write("ResTest: no menu came up; checking anyway");
                g_t = now;
                g_phase = Phase::Points;
            }
            return;
        case Phase::Points: {
            if (now - g_t < 0.5 && g_point == 0 && !g_pointSet) return;  // the menu settles
            if (!input::IsGameActive()) return;  // wait for the game in front
            if (g_warm) {  // the pointer may already sit on the first point (the game centres it): move it away first
                if (!g_pointSet) {
                    POINT o = Origin();
                    SetCursorPos(o.x + g_st.fitX + g_st.fitW / 3, o.y + g_st.fitY + g_st.fitH / 3);
                    g_pointSet = true;
                    g_t = now;
                    return;
                }
                if (now - g_t < kSettle) return;
                g_warm = false;
                g_pointSet = false;
                g_t = now;
                return;
            }
            const Point& p = g_points[g_point];
            if (!g_pointSet) {
                SetPoint(p);
                g_pointSet = true;
                g_t = now;
                return;
            }
            if (now - g_t < kSettle) return;
            if (!g_sampling) {  // sample the movies on the next frame's draws
                g_sampleCount = 0;
                g_sampling = true;
                return;
            }
            g_sampling = false;
            ReadMovies(p);
            g_pointSet = false;
            if (++g_point >= g_pointCount) g_phase = Phase::SetCursor;
            g_t = now;
            return;
        }
        case Phase::SetCursor: {
            POINT o = Origin();
            bl::GameSetCursorPos(o.x + g_st.bbW / 2, o.y + g_st.bbH / 2);  // as the game centres it
            POINT real{};
            input::CursorPos(real);
            double ex = g_st.fitX + (g_st.bbW / 2 + 0.5) * g_st.fitW / g_st.bbW;
            double ey = g_st.fitY + (g_st.bbH / 2 + 0.5) * g_st.fitH / g_st.bbH;
            bool ok = std::abs(real.x - o.x - ex) <= 1.01 && std::abs(real.y - o.y - ey) <= 1.01;
            Check(ok, std::format("SetCursorPos: game {},{} -> client {},{} (want {:.1f},{:.1f})", g_st.bbW / 2,
                                  g_st.bbH / 2, real.x - o.x, real.y - o.y, ex, ey));
            Finish();
            g_t = now;
            g_phase = Phase::Close;
            return;
        }
        case Phase::Close:
            if (g_openedPause && !g_escUp && now - g_t > 0.3) {
                SendVk(VK_ESCAPE, false);
                g_escUp = true;
                g_t = now;
                g_openedPause = false;
                logger::Write("ResTest: closing the pause menu (Esc)");
            }
            if (!g_openedPause && !g_escUp) {
                g_watchUntil = now + kWatchFor;
                g_runEnd = now;
                g_phase = Phase::Watch;
            }
            return;
        case Phase::Watch: {
            if (now > g_watchUntil) {
                logger::Write("ResTest: done watching");
                g_phase = Phase::Done;
                return;
            }
            unsigned bw = 0, bh = 0;
            if (!d3d9hook::BackBufferSize(bw, bh)) return;
            if (static_cast<int>(bw) != g_lastBbW || static_cast<int>(bh) != g_lastBbH) {
                if (g_changedAt < 0) {
                    logger::Info("ResTest: back buffer now {}x{} (was {}x{})", bw, bh, g_lastBbW, g_lastBbH);
                    g_changedAt = now;
                }
                if (now - g_changedAt < 1.5 || !input::IsGameActive()) return;
                g_changedAt = -1;
                if (g_liveAt >= 0) {
                    bl::Status st = bl::GetStatus();
                    bool asked = static_cast<int>(bw) == g_liveAsked.w && static_cast<int>(bh) == g_liveAsked.h;
                    logger::Info("ResTest: live change to {}x{}: device reset {}x{}{} {:.1f} s after asking; window "
                                 "{}x{}, the game asks for {}x{}; run {}",
                                 g_liveAsked.w, g_liveAsked.h, bw, bh, asked ? " (as asked)" : " (NOT the size asked for)",
                                 now - g_liveAt, st.winW, st.winH, st.askW, st.askH, g_run + 1);
                    g_liveAt = -1;
                    if (g_liveNext > g_liveCount) g_pendingDone = true;
                }
                Start(now);
                return;
            }
            if (g_pendingDone && g_runEnd >= 0 && g_phase == Phase::Watch) {
                g_pendingDone = false;
                LiveDone();
            }
            LiveStep(now);
            return;
        }
        case Phase::Done:
            return;
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_restest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_delay = d;
    }
    if (const char* s = std::strstr(buf, "live=")) {
        s += 5;
        int w = 0, h = 0, used = 0;
        while (g_liveCount < 6 && std::sscanf(s, "%dx%d%n", &w, &h, &used) == 2) {
            if (w >= 640 && h >= 480 && w <= 16384 && h <= 16384) g_live[g_liveCount++] = {w, h};
            s += used;
            if (*s != ',') break;
            ++s;
        }
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    fixes::hud::AddDrawListener(&OnDraw);
    std::string live;
    for (int i = 0; i < g_liveCount; ++i) live += std::format("{}{}x{}", i ? ", " : "", g_live[i].w, g_live[i].h);
    logger::Info("ResTest: probe on (state, cursor mapping, Scaleform mouse; re-runs on a resolution change){}{}",
                 g_delay > 0 ? std::format(" after {:.0f} s", g_delay) : std::string(),
                 g_liveCount ? std::format("; live changes to {}, then back", live) : std::string());
}
}  // namespace restest
