// "The HUD stays hidden" probe (see hudhidetest.h).
#include "hudhidetest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <string>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "log.h"
#include "probedelay.h"
#include "timing.h"

namespace hudhidetest {
namespace {
namespace hud = fixes::hud;
constexpr double kPhaseSeconds = 4.0, kJudgeFrom = 1.0, kSampleEvery = 0.25;
constexpr int kBoss = 3, kPotions = 1;  // movable part rects (hud.h, hudpresets::kPartKeys order)

struct Judge {
    int rect;
    const char* name;
};
// Clips that must be hidden in the H and rows phases.
constexpr Judge kHidden[] = {{kBoss, "boss health bar"},
                             {kPotions, "potion slots"},
                             {hud::kAmmoRect, "ammo pips"},
                             {hud::kOverheatRect, "overheat meter"},
                             {hud::kPromptRect, "Soul Splitter prompt"}};
// Clips that show-all must put on screen in the shown phase (else nothing is proven).
constexpr Judge kShown[] = {{kBoss, "boss health bar"}, {hud::kAmmoRect, "ammo pips"}};
// The rows phase also sets Gilt and Minimap = Hidden: the gilt counter, the gem / Boatman coin counter beside it (the
// same row hides both; HudSouls controls) and the minimap must be hidden then. Each is judged only when the shown phase
// measured it visible (the Boatman counter exists only once the save has coins; gilt and minimap must be there).
struct RowJudge {
    int rect;
    const char* name;
    bool required;  // the shown phase must have it visible, else FAIL (nothing to judge)
};
constexpr RowJudge kRowHidden[] = {{hud::kGiltRect, "gilt counter", true},
                                   {hud::kBoatmanRect, "Boatman coin counter", false},
                                   {hud::kMinimapRect, "minimap", true}};

struct Phase {
    const char* name;
    bool hideAll, rows;
    bool expectHidden;
};
constexpr Phase kPhases[] = {{"shown", false, false, false}, {"H", true, false, true}, {"rows", false, true, true}};
constexpr int kPhaseCount = static_cast<int>(std::size(kPhases));
constexpr const wchar_t* kRowKeys[] = {L"BossHealth", L"GearIcon", L"Potions", L"Gilt", L"Minimap"};

enum class Step { WaitGameplay, Run, Done };
Step g_step = Step::WaitGameplay;
double g_delay = 0, g_timeout = 600, g_start = 0, g_phaseAt = 0, g_nextSample = 0;
timing::Sustain g_steady;
int g_phase = 0;
uint64_t g_askedFrame = 0, g_lastFrame = 0;
bool g_asked = false, g_shot = false, g_fail = false;
std::string g_failures;
int g_samples[kPhaseCount] = {};
int g_seen[kPhaseCount][hud::kMeasuredRects] = {};     // samples where the clip was measured
int g_visible[kPhaseCount][hud::kMeasuredRects] = {};  // ... and visible
int g_flagOff[kPhaseCount] = {};                       // H phase: samples without the hide-UI flag
bool g_rowJudged[std::size(kRowHidden)] = {};          // kRowHidden: visible in the shown phase, judged in rows
int g_rowsHidden = 0;

void Fail(const std::string& why) {
    g_fail = true;
    if (g_failures.size() < 700) g_failures += (g_failures.empty() ? "" : "; ") + why;
}

void SetPhase(const Phase& p) {
    config::SetOverride(L"HUD", L"HideAll", p.hideAll ? L"1" : L"0");
    for (auto k : kRowKeys) config::SetOverride(L"HUD", k, p.rows ? L"Hidden" : L"Auto");
    hud::Reload();
    logger::Info("HudHideTest: phase {} (HideAll {}, BossHealth / GearIcon / Potions / Gilt / Minimap {})", p.name,
                 p.hideAll ? 1 : 0, p.rows ? "Hidden" : "Auto");
}

void Restore() {
    config::ClearOverride(L"HUD", L"HideAll");
    for (auto k : kRowKeys) config::ClearOverride(L"HUD", k);
    hud::SetShowAll(false);
    hud::Reload();
}

void Finish(const char* verdict, const std::string& detail) {
    if (g_step != Step::WaitGameplay) Restore();
    g_step = Step::Done;
    logger::Info("HudHideTest: RESULT {} {}", verdict, detail);
}

void EndPhase() {
    const Phase& p = kPhases[g_phase];
    std::string line;
    for (int r = 0; r < hud::kMeasuredRects; ++r)
        if (g_seen[g_phase][r])
            line += std::format("{}{} {}/{}", line.empty() ? "" : ", ", r, g_visible[g_phase][r], g_seen[g_phase][r]);
    logger::Info("HudHideTest: phase {} done: {} samples; visible/measured per rect: {}", p.name, g_samples[g_phase], line);
    if (g_samples[g_phase] < 3) {
        Fail(std::format("{}: only {} samples (left gameplay?)", p.name, g_samples[g_phase]));
        return;
    }
    if (!p.expectHidden) {
        for (auto& j : kRowHidden) {
            bool shown = g_seen[g_phase][j.rect] && g_visible[g_phase][j.rect] == g_seen[g_phase][j.rect];
            g_rowJudged[&j - kRowHidden] = shown;
            if (!shown && j.required)
                Fail(std::format("shown: the {} was not visible ({}/{} samples): its row can't be judged", j.name,
                                 g_visible[g_phase][j.rect], g_seen[g_phase][j.rect]));
            else if (!shown)
                logger::Info("HudHideTest: the {} is not on screen here ({}/{} samples): its row is not judged", j.name,
                             g_visible[g_phase][j.rect], g_seen[g_phase][j.rect]);
        }
        for (auto& j : kShown)
            if (!g_seen[g_phase][j.rect] || g_visible[g_phase][j.rect] < g_seen[g_phase][j.rect])
                Fail(std::format("shown: show all did not show the {} ({}/{} samples): nothing to judge", j.name,
                                 g_visible[g_phase][j.rect], g_seen[g_phase][j.rect]));
        return;
    }
    for (auto& j : kHidden)
        if (g_visible[g_phase][j.rect])
            Fail(std::format("{}: the {} came back ({} of {} samples visible)", p.name, j.name, g_visible[g_phase][j.rect],
                             g_seen[g_phase][j.rect]));
    if (p.rows)
        for (auto& j : kRowHidden) {
            if (!g_rowJudged[&j - kRowHidden]) continue;
            if (!g_seen[g_phase][j.rect]) Fail(std::format("rows: the {} was not measured", j.name));
            else if (g_visible[g_phase][j.rect])
                Fail(std::format("rows: the {} stayed visible with its row Hidden ({} of {} samples)", j.name,
                                 g_visible[g_phase][j.rect], g_seen[g_phase][j.rect]));
            else ++g_rowsHidden;
        }
    if (g_flagOff[g_phase]) Fail(std::format("{}: hide-UI flag off in {} samples", p.name, g_flagOff[g_phase]));
}

void Sample() {
    hud::MeasuredRect rects[hud::kMeasuredRects];
    int w = 0, h = 0;
    uint64_t frame = 0;
    // Measured at or after the frame it was asked in (the HUD update can follow the tick in the same frame), once each.
    if (!hud::Measured(rects, w, h, frame) || frame < g_askedFrame || frame == g_lastFrame) return;
    g_lastFrame = frame;
    g_asked = false;
    if (!fixes::gamestate::InGameplay() || !hud::ActiveGearRoot()) return;
    ++g_samples[g_phase];
    for (int r = 0; r < hud::kMeasuredRects; ++r) {
        if (!rects[r].valid) continue;
        ++g_seen[g_phase][r];
        if (rects[r].visible) ++g_visible[g_phase][r];
    }
    if (kPhases[g_phase].hideAll && !hud::HiddenNow()) ++g_flagOff[g_phase];
}

void OnTick() {
    if (g_step == Step::Done) return;
    double now = timing::Seconds();
    if (g_start == 0) g_start = now;
    if (g_step == Step::WaitGameplay) {
        bool ready = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading() && hud::ActiveGearRoot();
        if (!g_steady.Update(ready, now, 30, 2.0 + g_delay)) {
            if (now - g_start > g_delay + g_timeout) Finish("SKIP", "no gameplay with the HUD up in time");
            return;
        }
        hud::SetShowAll(true);
        g_phase = 0;
        SetPhase(kPhases[0]);
        g_phaseAt = g_nextSample = now;
        g_shot = false;
        g_step = Step::Run;
        return;
    }
    double t = now - g_phaseAt;
    if (g_asked) Sample();
    if (!g_asked && t >= kJudgeFrom && now >= g_nextSample) {
        g_nextSample = now + kSampleEvery;
        g_askedFrame = fixes::framelimiter::Frame();
        g_asked = true;
        hud::RequestMeasure();
    }
    if (!g_shot && t >= 2.0) {
        g_shot = true;
        logger::Info("HudHideTest: SHOT hudhide_{}", kPhases[g_phase].name);
    }
    if (t < kPhaseSeconds) return;
    g_asked = false;
    EndPhase();
    if (++g_phase < kPhaseCount) {
        SetPhase(kPhases[g_phase]);
        g_phaseAt = g_nextSample = now;
        g_shot = false;
        return;
    }
    if (g_fail) Finish("FAIL", g_failures);
    else
        Finish("PASS", std::format("with every part forced on screen, H and the Hidden rows kept the boss bar, potion slots, "
                                   "ammo pips, overheat meter and Soul Splitter prompt hidden; the Gilt / Minimap rows hid "
                                   "{} of {} ({}{}{})", g_rowsHidden, std::size(kRowHidden),
                                   g_rowJudged[0] ? "gilt" : "", g_rowJudged[1] ? ", Boatman coins" : "",
                                   g_rowJudged[2] ? ", minimap" : ""));
}

double Option(const char* buf, const char* key, double lo, double hi, double def) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double n = std::atof(s + std::strlen(key));
    return n >= lo && n <= hi ? n : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_hudhidetest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (!probedelay::Read("HudHideTest", buf, g_delay)) return;
    g_timeout = Option(buf, "timeout=", 30, 3600, 600);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("HudHideTest: probe on: delay {:.0f} s, timeout {:.0f} s", g_delay, g_timeout);
}
}  // namespace hudhidetest
