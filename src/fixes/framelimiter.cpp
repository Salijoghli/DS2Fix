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

#include "inlinehook.h"

#include "config.h"
#include "diag/perf.h"
#include "fixes/gamestate.h"
#include "menu/menu.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "pacelogic.h"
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
std::atomic<int> g_waitPollUs{0};  // timer wait: wake this often for the wait work (loadtimes, loading screens)

// High-resolution waitable timer for the wait (pacelogic::Method::Timer); nullptr = not available (before Windows 10
// 1803), the Sleep(1) + spin wait then. F2 Testing can switch back to the old wait (g_timerWanted).
HANDLE g_timer = nullptr;
std::atomic<bool> g_timerWanted{true};
std::atomic<int> g_timerSpinUs{0};  // timer method: final spin (test probes)
pacelogic::Schedule g_sched;
std::atomic<bool> g_pauseMenuCap{true};  // F2 Testing: the pause menu at pacelogic::kPauseMenuFps

// Wait measurements for the CPU probe (cputest): off unless it asks.
std::atomic<bool> g_statsOn{false};
SRWLOCK g_statsLock = SRWLOCK_INIT;
pacelogic::Stats g_stats;
bool g_statsTimer = false;  // the last frame's method

// Waits until the next frame slot for `fps` (pacelogic: Sleep(1) steps + a 2 ms spin, or one high-resolution timer
// wait). A wait-work callback (SetWaitWork) may use the sleeping / timer part instead.
void Pace(double fps) {
    if (fps <= 0) {
        g_sched.Off();
        return;
    }
    const int64_t freq = g_freq.QuadPart;
    const int64_t period = static_cast<int64_t>(freq / fps);
    const bool timer = g_timer && g_timerWanted.load(std::memory_order_relaxed);
    const auto method = timer ? pacelogic::Method::Timer : pacelogic::Method::SleepSpin;
    const int64_t spin = pacelogic::SpinTicks(method, freq, g_timerSpinUs.load(std::memory_order_relaxed));
    const int64_t minTimer = pacelogic::MinTimerTicks(freq);
    const bool stats = g_statsOn.load(std::memory_order_relaxed);
    ULONG64 c0 = 0;
    if (stats) QueryThreadCycleTime(GetCurrentThread(), &c0);
    int64_t now = Now();
    const int64_t start = now;
    const int64_t target = g_sched.Begin(now, period);
    auto work = g_waitWork.load(std::memory_order_relaxed);
    const int64_t poll = work ? freq * g_waitPollUs.load(std::memory_order_relaxed) / 1000000 : 0;
    for (;;) {
        pacelogic::Step st = pacelogic::Next(now, target, method, spin, minTimer);
        if (st.kind == pacelogic::Kind::Done) break;
        if (st.kind == pacelogic::Kind::Spin) {
            YieldProcessor();
        } else if (work && work(st.until)) {
            // the wait work used the time
        } else if (st.kind == pacelogic::Kind::Sleep1) {
            Sleep(1);
        } else {
            LARGE_INTEGER due;
            const int64_t wake = pacelogic::TimerWake(now, st.until, poll);
            due.QuadPart = pacelogic::DueTime100ns(now, wake, freq);
            if (SetWaitableTimerEx(g_timer, &due, 0, nullptr, nullptr, nullptr, 0))
                WaitForSingleObject(g_timer, static_cast<DWORD>((wake - now) * 1000 / freq) + 50);
            else
                Sleep(1);
        }
        now = Now();
    }
    g_sched.End(period);
    if (now > start) g_waitTicks.fetch_add(now - start, std::memory_order_relaxed);
    if (stats) {
        ULONG64 c1 = 0;
        QueryThreadCycleTime(GetCurrentThread(), &c1);
        AcquireSRWLockExclusive(&g_statsLock);
        g_stats.Add(now, target, period, now - start, c1 - c0);
        g_statsTimer = timer;
        ReleaseSRWLockExclusive(&g_statsLock);
    }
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
std::atomic<double> g_loadBoost{0};  // loadtimes: a load's frame-paced start runs at this cap (0 = none)
std::atomic<uint64_t> g_frame{0};
std::atomic<double> g_testCap{-1.0};  // test probes: gameplay cap override (< 0: none)
std::atomic<double> g_testSafe{-1.0};  // test probes: loading / paused cap override (< 0: none)
// 36 call sites register here (fixes and test probes); a full list used to drop the newest listener silently.
struct TickListener {
    void (*fn)();
    const char* site;  // registration file (no path) and line
    int line;
};
TickListener g_tickListeners[256] = {};  // was 64: full with the 0.7 features, a 65th silently pushed one out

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

// Time scale for local test tools (test sessions only): the game clock runs at `scale` times the wall clock from the moment it is
// set; the offset it built up stays when it goes back to 1 (no jump back).
std::atomic<double> g_testScale{1.0};
double g_lastRealTime = -1, g_timeOffset = 0;
bool g_scaleUsed = false;

void OnGameTime(safetyhook::Context& ctx) {
    {
        const double real = ctx.xmm0.f32[0], scale = g_testScale.load(std::memory_order_relaxed);
        if (scale != 1.0) g_scaleUsed = true;
        if (g_scaleUsed && g_lastRealTime >= 0 && real >= g_lastRealTime) g_timeOffset += (scale - 1.0) * (real - g_lastRealTime);
        g_lastRealTime = real;
        if (g_scaleUsed) ctx.xmm0.f32[0] = static_cast<float>(real + g_timeOffset);
    }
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
        double cap = s == State::Gameplay ? (testCap >= 0 ? testCap : g_maxFps) : g_safeFps;
        double boost = g_loadBoost.load(std::memory_order_relaxed);
        if (s != State::Gameplay && boost > 0 && g_safeFps > 0) cap = boost;
        if (s == State::Paused) {
            const char* w = gamestate::ActiveWindowName();
            bool pauseMenu = w && _stricmp(w, "ui_core/pausemenu") == 0;
            cap = pacelogic::PausedCap(cap, g_pauseMenuCap.load(std::memory_order_relaxed), pauseMenu, ::menu::IsOpen());
        }
        double testSafe = g_testSafe.load(std::memory_order_relaxed);
        if (s != State::Gameplay && testSafe >= 0) cap = testSafe;
        Pace(cap);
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
void SetTestTimeScale(double s) { g_testScale = s > 0 && s <= 10 ? s : 1.0; }
double TestTimeScale() { return g_testScale.load(); }
bool TimeHooked() { return static_cast<bool>(g_timeHook); }
bool Frozen() { return g_freezeHeld; }
uint32_t TimeHeldFrames() { return g_timeHeldFrames.load(std::memory_order_relaxed); }
double GameplayCap() { return g_maxFps; }
void SetTestGameplayCap(double fps) {
    g_testCap = fps;
    logger::Info("FrameLimiter: test gameplay cap {}", fps < 0 ? std::string("back to the setting") : fps > 0 ? std::format("{:g} fps", fps) : std::string("off"));
}
void SetTestSafeCap(double fps) {
    g_testSafe = fps;
    logger::Info("FrameLimiter: test loading / paused cap {}", fps < 0 ? std::string("back to the shipped caps") : fps > 0 ? std::format("{:g} fps", fps) : std::string("off"));
}
bool Loading() { return g_loading; }
void SetLoadActive(bool on) { g_loadActive.store(on, std::memory_order_relaxed); }
bool LoadActive() { return g_loadActive.load(std::memory_order_relaxed); }
void SetLoadBoost(double fps) { g_loadBoost.store(fps, std::memory_order_relaxed); }
double LoadingCap() { return g_safeFps; }
void SetWaitWork(bool (*fn)(int64_t untilQpc)) { g_waitWork = fn; }
void SetWaitPoll(int us) { g_waitPollUs.store(us > 0 ? us : 0, std::memory_order_relaxed); }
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
    logger::Write("FrameLimiter: tick listener list full (" + std::to_string(std::size(g_tickListeners)) + "), a listener was NOT added");
}

void Reload() { LoadSettings(); }

bool TimerWait() { return g_timer && g_timerWanted.load(std::memory_order_relaxed); }
bool TimerAvailable() { return g_timer != nullptr; }
void SetTimerWait(bool on) {
    if (g_timerWanted.exchange(on) != on)
        logger::Info("FrameLimiter: wait {}", on ? (g_timer ? "high-resolution timer" : "Sleep(1) + spin (no timer)")
                                                 : "Sleep(1) + 2 ms spin (the old wait)");
}
bool PauseMenuCap() { return g_pauseMenuCap.load(std::memory_order_relaxed); }
void SetPauseMenuCap(bool on) {
    if (g_pauseMenuCap.exchange(on) != on)
        logger::Info("FrameLimiter: pause menu at {}", on ? std::format("{:g} fps", pacelogic::kPauseMenuFps) : std::string("the paused cap"));
}
void SetTestTimerSpin(int us) { g_timerSpinUs = us < 0 ? 0 : us > 2000 ? 2000 : us; }
int TestTimerSpin() { return g_timerSpinUs.load(std::memory_order_relaxed); }
void SetPaceStats(bool on) { g_statsOn = on; }
PaceStats TakePaceStats() {
    AcquireSRWLockExclusive(&g_statsLock);
    pacelogic::Stats s = g_stats;
    g_stats.Reset();
    bool timer = g_statsTimer;
    ReleaseSRWLockExclusive(&g_statsLock);
    PaceStats r;
    double perMs = static_cast<double>(g_freq.QuadPart) / 1000.0;
    r.frames = s.frames;
    r.timer = timer;
    if (s.frames && perMs > 0) {
        double n = static_cast<double>(s.frames);
        r.waitMs = s.waitTicks / perMs / n;
        r.cycles = static_cast<double>(s.cycles) / n;
        r.lateUs = s.lateSum / perMs * 1000.0 / n;
        r.lateMaxUs = s.lateMax / perMs * 1000.0;
        r.intervalMs = s.Mean() / perMs;
        r.intervalSdMs = s.Sd() / perMs;
        r.longIntervals = s.longIntervals;
    }
    return r;
}

void Install() {
    LoadSettings();
    QueryPerformanceFrequency(&g_freq);
    g_timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!g_timer) logger::Info("FrameLimiter: no high-resolution timer (before Windows 10 1803), waits with Sleep(1) + spin");

    uintptr_t addr = memory::Resolve(patches::kGameTick);
    if (!addr) {
        logger::Info("FrameLimiter: NOT applied");
        return;
    }
    hooks::Inline(g_hook, reinterpret_cast<void*>(addr), reinterpret_cast<void*>(&TickDetour));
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
