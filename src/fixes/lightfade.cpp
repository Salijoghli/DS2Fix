// Lights switching on and off with the camera direction.
//
// Every frame each light component submits itself to the view (0x1408BF930). Before it stores the light's colour
// it computes an intensity factor (xmm6, multiplied into the colour at 0x1408C0134 / 0x1408C019A) from the light's
// LOD settings ([[light+0x30]+0x10]+0x50..0x5C, overridable per light):
//   - distance fade: d = the light origin's depth along the camera's view axis (not its distance), then
//       d <= near -> 1,  near < d < far -> (far - d) / (far - near),  d >= far -> 1 again (no fade at all)
//   - screen-size fade (0x1408C0041): the fraction of the screen covered by the light's bounding box, projected
//     corner by corner (0x1407EB474, no clipping, so corners behind the camera give garbage), and only inside a
//     (min, max) band the factor is replaced by 0..1; outside the band the distance factor is kept.
// Both are discontinuous: a light whose origin sits just inside `far` along the view axis is almost black, and
// turning the camera a little moves it past `far` (or sideways, changing its depth a lot) and it jumps to full
// brightness. Large lights that light whole cliffs therefore pop between lit and dark as the camera turns.
//
// Fix: keep the factor at 1 (the brightness the game already uses for most lights, including all lights past
// `far`), so a light's brightness no longer depends on where the camera points. The hook sits on the instruction
// right after the factor is final (0x1408C00E9, the join point of all the fade paths).

#include "fixes/lightfade.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <unordered_map>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::lightfade {
namespace {
SafetyHookMid g_hook;
std::atomic<bool> g_enabled{false};
std::atomic<uint32_t> g_submissions{0}, g_fadedTotal{0};  // for GetTestState
std::atomic<float> g_lowestEver{1.0f};
std::atomic<bool> g_testFadeAll{false};

// Diagnostics: how often the game faded a light, reported every few seconds (a few times per session).
int g_faded = 0;
float g_lowest = 1.0f;
ULONGLONG g_lastReport = 0;
int g_reports = 0;
constexpr int kMaxReports = 8;

// Test only (dev lightwatch): each light's factor as it reaches the colour, compared with the same light's previous one
// if that was at most kWatchGapMs ago. A step of kWatchStep or more between two frames is a light that pops.
constexpr ULONGLONG kWatchGapMs = 50;
constexpr float kWatchStep = 0.25f;
struct Watched {
    float last = 1, from = 1, to = 1;  // from / to: its biggest step
    ULONGLONG at = 0;
    int steps = 0;
};
std::atomic<bool> g_watch{false};
std::mutex g_watchMutex;
std::unordered_map<uintptr_t, Watched> g_watched;
int g_watchFaded = 0;

void WatchLight(uintptr_t light, float f) {
    if (f != f) return;
    ULONGLONG now = GetTickCount64();
    std::lock_guard lock(g_watchMutex);
    Watched& w = g_watched[light];
    if (f < 0.999f) ++g_watchFaded;
    if (w.at && now - w.at <= kWatchGapMs && std::fabs(f - w.last) >= kWatchStep) {
        ++w.steps;
        if (std::fabs(f - w.last) > std::fabs(w.to - w.from)) w.from = w.last, w.to = f;
    }
    w.last = f;
    w.at = now;
}

void OnFadeFinal(SafetyHookContext& ctx) {
    float f = ctx.xmm6.f32[0];
    g_submissions.fetch_add(1, std::memory_order_relaxed);
    if (f < 0.999f && f == f) {  // f == f: skip NaN
        g_fadedTotal.fetch_add(1, std::memory_order_relaxed);
        if (f < g_lowestEver.load(std::memory_order_relaxed)) g_lowestEver.store(f, std::memory_order_relaxed);
        ++g_faded;
        if (f < g_lowest) g_lowest = f;
    }
    if (g_enabled.load(std::memory_order_relaxed)) ctx.xmm6.f32[0] = 1.0f;
    else if (g_testFadeAll.load(std::memory_order_relaxed)) ctx.xmm6.f32[0] = 0.0f;
    if (g_watch.load(std::memory_order_relaxed)) WatchLight(ctx.rsi, ctx.xmm6.f32[0]);

    if (g_faded && g_reports < kMaxReports) {
        ULONGLONG now = GetTickCount64();
        if (now - g_lastReport >= 5000) {
            g_lastReport = now;
            ++g_reports;
            logger::Info("Lighting: the game faded {} light submission(s) since the last report (lowest x{:.2f}); {}",
                         g_faded, g_lowest,
                         g_enabled.load() ? "kept at full brightness" : "left as is (StableLights = 0)");
            g_faded = 0;
            g_lowest = 1.0f;
        }
    }
}

void LoadSettings() { g_enabled = config::GetBool(L"Lighting", L"StableLights", false); }
}  // namespace

void Reload() { LoadSettings(); }

void SetTestFadeAll(bool on) { g_testFadeAll = on; }

std::string TestWatch(bool restart) {
    std::lock_guard lock(g_watchMutex);
    std::vector<std::pair<uintptr_t, Watched>> popped;
    int steps = 0;
    for (const auto& [light, w] : g_watched)
        if (w.steps) popped.push_back({light, w}), steps += w.steps;
    std::sort(popped.begin(), popped.end(), [](const auto& a, const auto& b) {
        return std::fabs(a.second.to - a.second.from) > std::fabs(b.second.to - b.second.from);
    });
    char b[160];
    std::snprintf(b, sizeof b, "%zu lights, %d faded submissions, %zu lights popped, %d pops", g_watched.size(),
                  g_watchFaded, popped.size(), steps);
    std::string out = b;
    for (size_t i = 0; i < popped.size() && i < 6; ++i) {
        std::snprintf(b, sizeof b, "; %llx %.2f->%.2f (%d)", static_cast<unsigned long long>(popped[i].first),
                      popped[i].second.from, popped[i].second.to, popped[i].second.steps);
        out += b;
    }
    if (restart) {
        g_watched.clear();
        g_watchFaded = 0;
        g_watch = true;
    }
    return out;
}

TestState GetTestState() {
    return {static_cast<bool>(g_hook), g_enabled.load(), g_submissions.load(std::memory_order_relaxed),
            g_fadedTotal.load(std::memory_order_relaxed), g_lowestEver.load(std::memory_order_relaxed)};
}

void Install() {
    // Always hooked (pass-through when off, still counting fades) so the menu can switch it live.
    LoadSettings();
    uintptr_t at = memory::Resolve(patches::kLightFade);
    if (!at) {
        logger::Write("Lighting: NOT applied (light submit code not found), lights unchanged");
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnFadeFinal);
    if (!g_hook) {
        logger::Info("Lighting: failed to hook {:#x}, lights unchanged", at);
        return;
    }
    logger::Info("Lighting: hooked at {:#x}, stable lights {}", at, g_enabled.load() ? "on" : "off");
}
}  // namespace fixes::lightfade
