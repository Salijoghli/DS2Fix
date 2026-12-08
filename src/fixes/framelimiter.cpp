// Frame limiter with a lower cap on loading screens and while paused.
//
// Players on high-refresh monitors report the game getting stuck in menus and loading screens when the frame
// rate goes above ~120, and capping fixes it. The root cause wasn't found statically (the engine's own frame
// timing, loading budgets and Scaleform timers all handle tiny frame times), so we cap where it matters:
// 60 fps on loading screens and while paused (always on), MaxFps (default: uncapped) the rest of the time.
//
// Hook: Game::Tick(Game*) at 0x1409E5A5C runs once per frame on the main thread. With multithreaded rendering
// the main thread waits for the render thread each frame, so delaying Tick paces Present as well.
//
// State, read the same way the game does:
//   loading: req = game->[+0x20]->[+0x38]; req->state (+0x20) is 2 or 3   (Game::Tick 0x1409E5BEE)
//   paused:  game->pauseCount (+0x188) > 0                                 (script isPaused 0x140143074)
// Loads the map loader doesn't run (Restart from checkpoint, death reloads, Continue) only show the loading screen
// window: loadtimes reports those (SetLoadActive) and they are paced as loading too, so they get the 60 fps cap and
// its wait (where loadtimes streams) even with the gameplay cap off.

#include "fixes/framelimiter.h"

#include <windows.h>
#include <atomic>

#include <safetyhook.hpp>

#include "config.h"
#include "diag/perf.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "perflogic.h"

namespace fixes::framelimiter {
namespace {
constexpr const wchar_t* kSection = L"FrameLimiter";
constexpr double kSafeFps = 60.0;  // loading screens and paused; well under the ~120 fps where freezes start

enum class State { Gameplay, Paused, Loading };
const char* Name(State s) { return s == State::Loading ? "loading" : s == State::Paused ? "paused" : "gameplay"; }

SafetyHookInline g_hook;
double g_maxFps = 0;   // gameplay cap, 0 = none
double g_safeFps = 60; // loading/paused cap, 0 = none
LARGE_INTEGER g_freq;
int64_t g_next = 0;  // QPC time the next frame may start

// Stats for the log: average fps per state stretch.
State g_state = State::Gameplay;
bool g_haveState = false;
int64_t g_stateStart = 0;
uint64_t g_stateFrames = 0;

template <class T>
T Read(uintptr_t addr) {
    return *reinterpret_cast<const T*>(addr);
}

State Detect(uintptr_t game) {
    if (uintptr_t loader = Read<uintptr_t>(game + 0x20)) {
        if (uintptr_t req = Read<uintptr_t>(loader + 0x38)) {
            uint32_t st = Read<uint32_t>(req + 0x20);
            if (st == 2 || st == 3) return State::Loading;
        }
    }
    if (Read<int32_t>(game + 0x188) > 0) return State::Paused;
    return State::Gameplay;
}

int64_t Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

std::atomic<int64_t> g_waitTicks{0};               // QPC ticks spent waiting in Pace (load time measurement)
std::atomic<bool (*)(int64_t)> g_waitWork{nullptr};  // work for the wait (loadtimes: streaming on loading screens)

// Waits until the next frame slot for `fps`. Sleeps in 1 ms steps (the game sets timeBeginPeriod(1)) and
// spins for the last stretch for accuracy. A wait-work callback (SetWaitWork) may use the sleeping part instead.
void Pace(double fps) {
    if (fps <= 0) {
        g_next = 0;
        return;
    }
    const int64_t period = static_cast<int64_t>(g_freq.QuadPart / fps);
    const int64_t spinWindow = g_freq.QuadPart * 2 / 1000;  // 2 ms
    int64_t now = Now();
    const int64_t start = now;
    // First frame, cap just enabled, or a frame ran long (hitch, alt-tab, a slow frame): restart the schedule instead
    // of running back-to-back uncapped frames to catch up, which shows as uneven frame pacing right after the slow
    // frame. Up to one period late is still caught up, so small jitter doesn't lower the average.
    if (g_next == 0 || now - g_next > period) g_next = now;
    auto work = g_waitWork.load(std::memory_order_relaxed);
    while (g_next - now > spinWindow) {
        if (!work || !work(g_next - spinWindow)) Sleep(1);
        now = Now();
    }
    while (now < g_next) {
        YieldProcessor();
        now = Now();
    }
    g_next += period;
    if (now > start) g_waitTicks.fetch_add(now - start, std::memory_order_relaxed);
}

void TrackState(State s, int64_t now) {
    if (!g_haveState) {
        g_haveState = true;
        g_state = s;
        g_stateStart = now;
        logger::Info("FrameLimiter: state {}", Name(s));
    }
    if (s != g_state) {
        double secs = static_cast<double>(now - g_stateStart) / g_freq.QuadPart;
        logger::Info("FrameLimiter: {} -> {} (was {:.1f} s at {:.1f} fps)", Name(g_state), Name(s), secs,
                     secs > 0 ? g_stateFrames / secs : 0.0);
        g_state = s;
        g_stateStart = now;
        g_stateFrames = 0;
    }
    ++g_stateFrames;
}

std::atomic<bool> g_paused{false}, g_loading{false}, g_loadActive{false};
std::atomic<uint64_t> g_frame{0};
std::atomic<double> g_testCap{-1.0};  // test probes: gameplay cap override (< 0: none)
// 36 call sites register here (fixes and test probes); a full list used to drop the newest listener silently.
struct TickListener {
    void (*fn)();
    const char* site;  // registration file (no path) and line
    int line;
};
TickListener g_tickListeners[64] = {};

// Camera editor freeze: one pause count of DS2Fix's own, as the game's SetPaused (0x1409E7B44) adds one (pause menu,
// focus loss), so Game::Tick stops updating the world while it keeps rendering. Taken and given back here, at the start
// of a frame on the game thread; given back early when a loading screen starts (the level's state is rebuilt there).
std::atomic<bool> g_freezeWant{false}, g_freezeHeld{false};

void UpdateFreeze(uintptr_t game) {
    bool want = g_freezeWant.load(std::memory_order_relaxed), held = g_freezeHeld.load(std::memory_order_relaxed);
    if (want && held && Detect(game) == State::Loading) {
        want = false;
        g_freezeWant = false;
        logger::Write("FrameLimiter: loading screen, the camera editor's freeze is given back");
    }
    if (want == held) return;
    auto& count = *reinterpret_cast<int32_t*>(game + 0x188);
    int32_t before = count;
    if (want) ++count;
    else if (count > 0) --count;  // never below 0 (something reset the count meanwhile)
    g_freezeHeld = want;
    logger::Info("FrameLimiter: world {} for the camera editor (pause count {} -> {})", want ? "frozen" : "running again",
                 before, count);
}

// Frozen world, shader time: the game time (Game +0x38, seconds of wall clock since start) runs on while paused, and
// it is what the shaders animate with (gTime: rain running down walls, water, scrolling materials). While the freeze
// is held the frame's game time stays at the value of the frame before the freeze; when it is given back the game's
// own clock is used again (the same jump the game makes after its own pause menu).
SafetyHookMid g_timeHook;
float g_heldTime = 0;
bool g_timeHeld = false;
std::atomic<uint32_t> g_timeHeldFrames{0};

void OnGameTime(safetyhook::Context& ctx) {
    if (!g_freezeHeld.load(std::memory_order_relaxed)) {
        g_timeHeld = false;
        return;
    }
    if (!g_timeHeld) {
        g_heldTime = Read<float>(ctx.rbx + 0x38);  // the last frame's time (still in Game +0x38)
        g_timeHeld = true;
    }
    ctx.xmm0.f32[0] = g_heldTime;
    g_timeHeldFrames.fetch_add(1, std::memory_order_relaxed);
}

void __fastcall TickDetour(void* game) {
    diag::perf::EndFrame();  // the frame that just ended (read by the tick listeners: gametiming's long frame line)
    UpdateFreeze(reinterpret_cast<uintptr_t>(game));
    State s = Detect(reinterpret_cast<uintptr_t>(game));
    g_paused = s == State::Paused;
    g_loading = s == State::Loading;
    g_frame.fetch_add(1, std::memory_order_relaxed);
    {
        diag::perf::CpuScope scope(diag::perf::kOurTick);
        for (const auto& l : g_tickListeners) {
            if (!l.fn) continue;
            int64_t t0 = diag::perf::Qpc(), g0 = diag::perf::GameCallTicks();
            l.fn();
            diag::perf::NoteListener(l.site, l.line,
                                     perflogic::OwnTicks(diag::perf::Qpc() - t0, diag::perf::GameCallTicks() - g0));
        }
    }
    // After the listeners: loadtimes has just decided whether this frame is part of a load.
    if (s == State::Gameplay && g_loadActive.load(std::memory_order_relaxed)) s = State::Loading;
    TrackState(s, Now());
    double testCap = g_testCap.load(std::memory_order_relaxed);
    {
        diag::perf::CpuScope scope(diag::perf::kLimiterWait);
        Pace(s == State::Gameplay ? (testCap >= 0 ? testCap : g_maxFps) : g_safeFps);
    }
    diag::perf::CpuScope scope(diag::perf::kGameTick);
    g_hook.call<void>(game);
}
void LoadSettings() {
    // The loading/paused cap is the fix itself, so it is always on and not configurable. Only the optional
    // gameplay cap is exposed in the ini.
    double maxFps = config::GetFloat(kSection, L"MaxFps", 0.0f);
    if (maxFps < 0) maxFps = 0;
    if (maxFps > 0 && maxFps < 15) maxFps = 15;
    g_maxFps = maxFps;
    // Never let loading/paused run faster than the player's own gameplay cap.
    g_safeFps = (maxFps > 0 && maxFps < kSafeFps) ? maxFps : kSafeFps;
}
}  // namespace

bool Paused() { return g_paused; }
void SetFreeze(bool on) { g_freezeWant = on; }
bool Frozen() { return g_freezeHeld; }
uint32_t TimeHeldFrames() { return g_timeHeldFrames.load(std::memory_order_relaxed); }
double GameplayCap() { return g_maxFps; }
void SetTestGameplayCap(double fps) {
    g_testCap = fps;
    logger::Info("FrameLimiter: test gameplay cap {}", fps < 0 ? std::string("back to the setting") : fps > 0 ? std::format("{:g} fps", fps) : std::string("off"));
}
bool Loading() { return g_loading; }
void SetLoadActive(bool on) { g_loadActive.store(on, std::memory_order_relaxed); }
void SetWaitWork(bool (*fn)(int64_t untilQpc)) { g_waitWork = fn; }
double WaitSeconds() {
    return g_freq.QuadPart ? static_cast<double>(g_waitTicks.load(std::memory_order_relaxed)) / g_freq.QuadPart : 0.0;
}
uint64_t Frame() { return g_frame.load(std::memory_order_relaxed); }
void AddTickListener(void (*fn)(), std::source_location site) {
    for (auto& slot : g_tickListeners)
        if (!slot.fn) {
            slot.site = perflogic::BaseName(site.file_name());
            slot.line = static_cast<int>(site.line());
            slot.fn = fn;  // last: the game thread may already be going through the list
            return;
        }
    logger::Write("FrameLimiter: tick listener list full, a listener was NOT added");
}

void Reload() { LoadSettings(); }

void Install() {
    LoadSettings();
    QueryPerformanceFrequency(&g_freq);

    uintptr_t addr = memory::Resolve(patches::kGameTick);
    if (!addr) {
        logger::Info("FrameLimiter: NOT applied");
        return;
    }
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(addr), reinterpret_cast<void*>(&TickDetour));
    if (!g_hook) {
        logger::Info("FrameLimiter: failed to hook {:#x}", addr);
        return;
    }
    if (uintptr_t t = memory::Resolve(patches::kGameTime))
        g_timeHook = safetyhook::create_mid(reinterpret_cast<void*>(t), &OnGameTime);
    if (!g_timeHook) logger::Write("FrameLimiter: game time hook MISSING (a frozen world keeps its shader time running)");
    logger::Info("FrameLimiter: hooked at {:#x}, gameplay cap {}, loading/paused cap {}", addr,
                 g_maxFps > 0 ? std::format("{:g} fps", g_maxFps) : std::string("off"),
                 g_safeFps > 0 ? std::format("{:g} fps", g_safeFps) : std::string("off"));
}
}  // namespace fixes::framelimiter
