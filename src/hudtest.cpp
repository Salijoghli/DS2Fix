// HUD layout preset probe (see hudtest.h).
#include "hudtest.h"

#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "hudpresetlogic.h"
#include "log.h"
#include "timing.h"

namespace hudtest {
namespace {
namespace hp = hudpresets;
using fixes::hud::MeasuredRect;
constexpr int kRects = fixes::hud::kMeasuredRects;
constexpr const wchar_t* kSuffix[3] = {L"X", L"Y", L"Scale"};
constexpr double kInsideTolerance = 2;  // px

enum class Step { WaitGameplay, Apply, Hold, Measure, Done };
Step g_step = Step::WaitGameplay;
double g_delay = 0, g_hold = 2, g_timeout = 600;
double g_start = 0, g_stepAt = 0;
timing::Sustain g_steady;
int g_level = 0;
uint64_t g_requestFrame = 0;
float g_values[hp::kParts][3];
bool g_outsideInOriginal[kRects] = {};
bool g_fail = false, g_finished = false;
int g_judged = 0, g_skipped = 0;
std::string g_failures;

std::string N(const wchar_t* w) {
    std::string s;
    for (; *w; ++w) s += static_cast<char>(*w);
    return s;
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
}

void Finish(const char* verdict, const std::string& why) {
    if (g_finished) return;
    g_finished = true;
    g_step = Step::Done;
    for (int p = 0; p < hp::kParts; ++p)
        for (int c = 0; c < 3; ++c) config::ClearOverride(L"HUDLayout", (std::wstring(hp::kPartKeys[p]) + kSuffix[c]).c_str());
    config::ClearOverride(L"HUDLayout", L"Preset");
    fixes::hud::Reload();
    fixes::hud::RequestMeasure();
    logger::Info("HudTest: RESULT {} {}", verdict, why);
}

// Judge one preset from the measurement taken after it was applied.
void Judge(const MeasuredRect (&m)[kRects], int w, int h) {
    std::string preset = N(hp::kNames[g_level]);
    bool original = g_level == hp::kOriginal;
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
            hp::Part part;
            part.valid = true;
            part.def = {r.dl, r.dt, r.dr, r.db};
            part.px = r.px;
            part.py = r.py;
            part.unit = r.unit;
            hp::Layout l{g_values[i][0], g_values[i][1], g_values[i][2]};
            hp::Rect e = hp::Place(part, l);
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
}

void OnTick() {
    if (g_finished) return;
    double now = timing::Seconds();
    if (g_start == 0) g_start = now;
    switch (g_step) {
        case Step::WaitGameplay: {
            bool ready = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading() && fixes::hud::ActiveGearRoot();
            if (!g_steady.Update(ready, now, 30, 2.0 + g_delay)) {
                if (now - g_start > g_timeout) Finish("SKIP", "no gameplay with the HUD up in time");
                return;
            }
            config::SetOverride(L"HUDLayout", L"Preset", L"Custom");  // no re-apply by fixes::hud meanwhile
            fixes::hud::RequestMeasure();
            g_level = hp::kOriginal;
            g_step = Step::Apply;
            g_stepAt = now;
            logger::Info("HudTest: in gameplay, cycling the presets ({:.0f} s each)", g_hold);
            return;
        }
        case Step::Apply: {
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
            logger::Info("HudTest: preset {}: {}", N(hp::kNames[g_level]), text);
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
            if (g_level == hp::kOriginal)
                logger::Info("HudTest: screen {}x{} (aspect {:.3f}; 16:9 = 1.778)", w, h, h > 0 ? double(w) / h : 0.0);
            Judge(m, w, h);
            if (++g_level < hp::kCount) {
                g_step = Step::Apply;
                g_stepAt = now;
                return;
            }
            int bw = w, bh = h;
            if (g_fail) Finish("FAIL", g_failures);
            else
                Finish("PASS", std::format("{} presets at {}x{}: {} rects inside the screen and where the logic put them"
                                           "{}",
                                           static_cast<int>(hp::kCount), bw, bh, g_judged,
                                           g_skipped ? std::format(" ({} not judged: outside in the game's layout)", g_skipped)
                                                     : std::string()));
            return;
        }
        case Step::Done: return;
    }
}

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
    g_delay = Option(buf, "delay=", 0, 600, 0);
    g_hold = Option(buf, "hold=", 1, 30, 2);
    g_timeout = Option(buf, "timeout=", 30, 3600, 600);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("HudTest: probe on: delay {:.0f} s, hold {:.0f} s per preset, timeout {:.0f} s", g_delay, g_hold, g_timeout);
}
}  // namespace hudtest
