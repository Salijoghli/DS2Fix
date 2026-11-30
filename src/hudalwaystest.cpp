// HUD always-show probe (see hudalwaystest.h).
#include "hudalwaystest.h"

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
#include "timing.h"

namespace hudalwaystest {
namespace {
namespace hud = fixes::hud;
constexpr const wchar_t* kKeys[hud::kAlwaysParts] = {L"AlwaysShowHealth", L"AlwaysShowPotions", L"AlwaysShowGilt"};
constexpr const char* kNames[hud::kAlwaysParts] = {"health bars", "potion slots", "gilt counter"};
constexpr double kSampleEvery = 0.5, kJudgeFrom = 3.0, kShownAlpha = 95, kHiddenAlpha = 5;

struct Phase {
    const char* name;
    bool on[hud::kAlwaysParts];
    double seconds;
    bool judge[hud::kAlwaysParts];  // must stay shown from kJudgeFrom on
};
constexpr Phase kPhases[] = {
    {"off", {false, false, false}, 10, {false, false, false}},
    {"all on", {true, true, true}, 10, {true, true, true}},
    {"potions only", {false, true, false}, 10, {false, true, false}},
    {"off again", {false, false, false}, 12, {false, false, false}},
};
constexpr int kPhaseCount = static_cast<int>(std::size(kPhases));

enum class Step { WaitGameplay, Run, Done };
Step g_step = Step::WaitGameplay;
double g_delay = 0, g_timeout = 600;
double g_start = 0, g_phaseAt = 0, g_nextSample = 0;
timing::Sustain g_steady;
int g_phase = 0;
uint64_t g_lastFrame = 0;
bool g_finished = false, g_fail = false;
std::string g_failures, g_notJudged;
// Per phase and part: samples judged / shown / not judged (gate closed), shown at the phase's last sample.
int g_judged[kPhaseCount][hud::kAlwaysParts] = {}, g_shownCount[kPhaseCount][hud::kAlwaysParts] = {};
int g_gateClosed[kPhaseCount] = {}, g_samples[kPhaseCount] = {};
int g_gameHidden[kPhaseCount][hud::kAlwaysParts] = {};  // potion slots hidden by the game (forceGearHide)
bool g_endShown[kPhaseCount][hud::kAlwaysParts] = {}, g_endHidden[kPhaseCount][hud::kAlwaysParts] = {};

void Fail(const std::string& why) {
    g_fail = true;
    if (g_failures.size() < 600) g_failures += (g_failures.empty() ? "" : "; ") + why;
}

void SetPhaseOverrides(const Phase& p) {
    for (int i = 0; i < hud::kAlwaysParts; ++i) config::SetOverride(L"HUD", kKeys[i], p.on[i] ? L"1" : L"0");
    hud::Reload();
}

void Finish(const char* verdict, const std::string& why) {
    if (g_finished) return;
    g_finished = true;
    g_step = Step::Done;
    for (auto k : kKeys) config::ClearOverride(L"HUD", k);
    config::ClearOverride(L"HUD", L"HideAll");
    config::ClearOverride(L"HUD", L"HideSouls");
    hud::Reload();
    hud::SetAlwaysShowSampling(false);
    logger::Info("HudAlwaysTest: RESULT {} {}", verdict, why);
}

bool Shown(const hud::AlwaysShowPart& p) { return p.found && p.visible && p.alpha >= kShownAlpha; }
bool Hidden(const hud::AlwaysShowPart& p) { return p.found && (!p.visible || p.alpha <= kHiddenAlpha); }

void Sample(double t) {
    hud::AlwaysShowSample s;
    if (!hud::AlwaysShowLast(s) || s.frame == g_lastFrame) return;  // no HUD update since the last one
    g_lastFrame = s.frame;
    const Phase& ph = kPhases[g_phase];
    ++g_samples[g_phase];
    const auto& h = s.parts[hud::kAlwaysHealth];
    const auto& p = s.parts[hud::kAlwaysPotions];
    const auto& g = s.parts[hud::kAlwaysGilt];
    auto part = [](const hud::AlwaysShowPart& x) {
        return x.found ? std::format("a={:.0f} v={}", x.alpha, x.visible ? 1 : 0) : std::string("not found");
    };
    std::string giltPart = part(g);
    if (!g.found) giltPart += std::format(" (id {}, control vtable {:#x})", s.giltId, s.giltVtbl);
    logger::Info("HudAlwaysTest: {} t={:.1f} gate={} | health {} bar={} | potions {} stay={} forceHide={} (forced {}) | "
                 "gilt {} state={} forceShow={}",
                 ph.name, t, s.gate ? 1 : 0, part(h), h.state, part(p), p.state, p.extra, s.gearForced, giltPart, g.state,
                 g.extra);
    for (int i = 0; i < hud::kAlwaysParts; ++i) {
        g_endShown[g_phase][i] = Shown(s.parts[i]);
        g_endHidden[g_phase][i] = Hidden(s.parts[i]);
    }
    if (!s.gate) {
        ++g_gateClosed[g_phase];
        return;
    }
    if (t < kJudgeFrom) return;
    for (int i = 0; i < hud::kAlwaysParts; ++i) {
        if (!ph.judge[i]) continue;
        if (i == hud::kAlwaysPotions && p.extra == 1) {  // the game hides the slots itself (e.g. none owned)
            ++g_gameHidden[g_phase][i];
            continue;
        }
        ++g_judged[g_phase][i];
        if (Shown(s.parts[i])) ++g_shownCount[g_phase][i];
    }
}

void EndPhase() {
    const Phase& ph = kPhases[g_phase];
    for (int i = 0; i < hud::kAlwaysParts; ++i) {
        if (ph.judge[i] && g_phase > 0 && g_endShown[0][i]) {
            // Still up at the end of "off": something else keeps it shown (e.g. the Earth gun's counters), so staying
            // up now proves nothing either way.
            logger::Info("HudAlwaysTest: {}: {} not judged: it did not fade out in \"off\" either (the game keeps it up)",
                         ph.name, kNames[i]);
            if (g_notJudged.find(kNames[i]) == std::string::npos)
                g_notJudged += std::string(g_notJudged.empty() ? "" : ", ") + kNames[i];
        } else if (ph.judge[i]) {
            int j = g_judged[g_phase][i], ok = g_shownCount[g_phase][i];
            logger::Info("HudAlwaysTest: {}: {} shown in {}/{} judged samples{}", ph.name, kNames[i], ok, j,
                         g_gameHidden[g_phase][i] ? std::format(" ({} not judged: the game hides the slots)", g_gameHidden[g_phase][i])
                                                  : std::string());
            if (j == 0 && g_gameHidden[g_phase][i] == 0) Fail(std::format("{}: {} never judged", ph.name, kNames[i]));
            else if (ok < j) Fail(std::format("{}: {} not shown in {} of {} samples", ph.name, kNames[i], j - ok, j));
        } else {
            logger::Info("HudAlwaysTest: {}: {} at the end: {}", ph.name, kNames[i],
                         g_endShown[g_phase][i] ? "shown" : g_endHidden[g_phase][i] ? "faded out" : "partly faded / not found");
        }
    }
    if (g_samples[g_phase] > 0 && g_gateClosed[g_phase] * 2 > g_samples[g_phase])
        Fail(std::format("{}: {} of {} samples outside gameplay or with the HUD hidden", ph.name, g_gateClosed[g_phase],
                         g_samples[g_phase]));
}

void OnTick() {
    if (g_finished) return;
    double now = timing::Seconds();
    if (g_start == 0) g_start = now;
    switch (g_step) {
        case Step::WaitGameplay: {
            bool ready = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading() && hud::ActiveGearRoot();
            if (!g_steady.Update(ready, now, 30, 2.0 + g_delay)) {
                if (now - g_start > g_timeout) Finish("SKIP", "no gameplay with the HUD up in time");
                return;
            }
            config::SetOverride(L"HUD", L"HideAll", L"0");  // hide wins over always-show: hold the hides off
            config::SetOverride(L"HUD", L"HideSouls", L"0");
            hud::SetAlwaysShowSampling(true);
            g_phase = 0;
            SetPhaseOverrides(kPhases[0]);
            g_phaseAt = now;
            g_nextSample = now;
            g_step = Step::Run;
            logger::Info("HudAlwaysTest: in gameplay, {} idle phases; don't touch the controls", kPhaseCount);
            return;
        }
        case Step::Run: {
            double t = now - g_phaseAt;
            if (now >= g_nextSample) {
                g_nextSample = now + kSampleEvery;
                Sample(t);
            }
            if (t < kPhases[g_phase].seconds) return;
            EndPhase();
            if (++g_phase < kPhaseCount) {
                SetPhaseOverrides(kPhases[g_phase]);
                g_phaseAt = now;
                g_nextSample = now;
                logger::Info("HudAlwaysTest: phase {}", kPhases[g_phase].name);
                return;
            }
            // Turning the options off must hand the parts back to the game's fade.
            for (int i = 0; i < hud::kAlwaysParts; ++i)
                if (g_endHidden[0][i] && g_endShown[kPhaseCount - 1][i])
                    Fail(std::format("{} faded out in \"off\" but is still shown at the end of \"off again\"", kNames[i]));
            if (g_fail) Finish("FAIL", g_failures);
            else if (g_notJudged.empty())
                Finish("PASS", "health bars, potion slots and gilt counter stayed on screen while on, faded as the game does while off");
            else
                Finish("PASS", std::format("the parts that fade stayed on screen while on and faded while off; not judged "
                                           "(the game kept them up while off): {}", g_notJudged));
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
    std::wstring flag = gameDir + L"DS2Fix_hudalwaystest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_delay = Option(buf, "delay=", 0, 600, 0);
    g_timeout = Option(buf, "timeout=", 30, 3600, 600);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("HudAlwaysTest: probe on: delay {:.0f} s, timeout {:.0f} s", g_delay, g_timeout);
}
}  // namespace hudalwaystest
