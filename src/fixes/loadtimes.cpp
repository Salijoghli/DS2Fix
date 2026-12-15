// Load times: measured for every load, and the safe speed-ups for loading screens. Always on.
//
// How the game loads (Darksiders2.exe): loader / streaming threads read the archives (media\*.upak, worlds.bin, ...)
// with overlapped ReadFileEx (engine file open 0x14078A268: GENERIC_READ, FILE_FLAG_OVERLAPPED | NO_BUFFERING |
// SEQUENTIAL_SCAN) and hand work to the main thread: they post a request to the streaming manager (singleton
// 0x141EEC2D0, +0x168 / +0x170 and +0x180 / +0x188) and block (WaitForSingleObject, INFINITE) until the main thread's
// streaming slice (0x1409F10C8) has run it. The main thread runs that slice once per frame, at the end of Game::Tick,
// with a budget of max(5, 20 - ms spent in the tick); it also finishes loaded packages there. Some loads hold the
// frame in the blocking load (0x1409F173C: slice(1000 ms) + Sleep(10) until no package is pending).
// So a loading screen moves at the frame rate: each loader-thread request waits up to a frame for the main thread.
// DS2Fix's frame limiter holds loading screens at 60 fps (a vanilla hang above ~120 fps).
//
// Measurement (always on, cheap: counters and a few hooks):
//   - a load is under way while a loading screen window is in front (ui_core/loadingscreen*, gamestate's window
//     tracking) or the map loader has a request (framelimiter's "loading", level loads / fast travel); it ends after
//     3 frames without either. Startup is measured from the process start to the title screen.
//   - per load: wall time, frames and the longest one; the main thread's streaming time (the game's slice, the slices
//     DS2Fix runs in the frame limiter's wait, the blocking load), the game's Sleep calls (main thread / other
//     threads, by call site), the frame limiter's wait; file reads (count, bytes, time with a read in flight, each
//     read's time; ReadFileEx completions are wrapped), files opened and the most read files; when the streaming
//     queue (+0x154 pending packages) emptied; what the load was bound by (loadtimeslogic::Bound).
//   - "LoadTimes:" lines in DS2Fix.log, one per load (and one with files / Sleep call sites).
// Speed-ups (no downside found, so no settings; the probe DS2Fix_loadtest turns the first off and on in memory):
//   - streaming in the frame limiter's wait: while a load is under way the limiter's 1 ms sleeps run the game's
//     streaming slice (1 ms budget) instead, so loader-thread requests are served within ~1 ms rather than once per
//     frame. The loading screen itself still renders at the 60 fps cap (no high-fps hang). Only when the game ran its
//     own slice in the last frame (it skips it while the device isn't ready). Restart from checkpoint: 6.25 s -> 2.6 s.
//     Since the limiter waits on a timer (v0.7.1) it ran the slice once at the start of each wait and then slept to the
//     slot, so during a load the timer wakes every 0.25 ms instead (framelimiter::SetWaitPoll, loadtimeslogic::
//     WaitPollUs; F2 Testing "Loading: streaming every ms", dev sw=loadpoll / loadpoll=<us>). 2026-12-15: travels
//     3.1-3.4 s -> 2.1-2.6 s, Restart from checkpoint 2.4 s -> 1.8-1.9 s.
//     Every loading screen is paced at that cap (framelimiter::SetLoadActive), also the ones the map loader doesn't
//     run: with the gameplay cap off, a Restart from checkpoint (pause count already 0) had no wait to stream in.
//   - buffered archive reads: the game opens its archives with FILE_FLAG_NO_BUFFERING, which bypasses the Windows
//     file cache, so a reload (death, Restart from checkpoint, fast travel back) reads everything from the disk again.
//     DS2Fix drops that flag for read-only opens; the data and the reads are the same, Windows can keep what was read
//     in its standby memory (given back to programs when they need it). Set at startup (the archives stay open); the
//     probe's flag content "unbuffered" keeps the game's flag for a comparison run.
//   - fast start: a travel's or restart's loader waits ~110 frames before it unpacks anything
//     (frame-counted: 1.7-1.9 s at 60 FPS); from a load's start, while a loading screen is in front and until the first
//     inflate call off the game thread (at most 4 s), loading frames are paced at 240 FPS (loadtimeslogic::StartBoost,
//     framelimiter::SetLoadBoost). Travels 5.3-5.6 s -> 3.3-3.4 s together with fastunpack (docs/development.md, How
//     the faster loads work).
// Tried and dropped (titletest, run 30): the title load (the save loaded behind the main menu) without a frame cap. It
// looked frame-paced (4.86 s, 282 frames, main thread idle 79% in the limiter's wait) but uncapped it took longer:
// 5.36 s / 728 frames against 4.37 s / 258 frames at the 60 fps loading cap.
// No minimum loading screen time was found: the LoadingScreen movie only shows tip text; the queue-empty phase vs the
// end of the load in the log line shows any wait after streaming finished.
// Tried and dropped (loadtest, Restart from checkpoint, +0% each): keeping the game's whole streaming slice during
// loads instead of gametiming's shortened one, and a 1 ms poll in the blocking load instead of its Sleep(10) (restarts
// don't use the blocking load; startup spends 0.03 s in it).
// Not worth shortening: the "thread 0x140a175dc" Sleep. Its function (0x140A175A8, patch loadtimes.idleHeartbeat) is
// an idle heartbeat, while (obj->running) { EnterCriticalSection(0x141FEE4B0); LeaveCriticalSection(same); Sleep(100); },
// with no work in the loop and nothing waiting on it (checked again for the title load, 2026-12-02: no event, flag or
// queue; the other users of that critical section only take it briefly), so its Sleep time is just the load's wall
// time at 10 calls a second, not a wait the load is behind. Waking it more often would only add lock traffic. It is
// left out of the "loader threads Sleep" total and labelled in the call site list.
// Where the other threads do wait is measured instead: WaitForSingleObject / WaitForMultipleObjectsEx by call site
// (thread or main; polls with a 0 timeout are not counted), and the CPU time of the threads that read the archives
// (loader threads: reading and unpacking), so a load line shows whether the loader threads were busy (CPU), blocked
// (waits, e.g. on the main thread's streaming step) or idle.

#include "fixes/loadtimes.h"

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <deque>
#include <format>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "diag/diag.h"
#include "fixes/fastunpack.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gametiming.h"
#include "iat.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::loadtimes {
namespace {
namespace ll = loadtimeslogic;

LARGE_INTEGER g_freq{};
int64_t Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}
double Sec(int64_t ticks) { return g_freq.QuadPart ? static_cast<double>(ticks) / g_freq.QuadPart : 0.0; }

// ---- speed-up switch (probe only; on in normal play)
std::atomic<bool> g_waitStreaming{true};
std::atomic<bool> g_testMode{false};
bool g_boosting = false;               // game thread
std::atomic<bool> g_poll{true};       // F2 Testing "Loading: streaming every ms" (loadtimeslogic::WaitPollUs)
std::atomic<int> g_pollUs{ll::kWaitPollUs};
bool g_buffered = true;  // decided in InstallEarly

// ---- counters
std::atomic<int64_t> g_waitStreamTicks{0}, g_blockingTicks{0}, g_mainSleepTicks{0}, g_workerSleepTicks{0};
std::atomic<int64_t> g_ioBusyTicks{0}, g_ioReadTicks{0};
std::atomic<uint64_t> g_reads{0}, g_bytes{0}, g_opens{0};
std::atomic<DWORD> g_gameThread{0};

// ---- files: handle -> name slot, bytes per name
constexpr int kFiles = 64;  // the last slot collects every other file
struct FileSlot {
    char name[64];
    std::atomic<uint64_t> bytes;
};
FileSlot g_files[kFiles];
int g_fileCount = 0;
constexpr int kHandles = 512;
struct HandleSlot {
    HANDLE h;
    int file;
};
HandleSlot g_handles[kHandles];
SRWLOCK g_fileLock = SRWLOCK_INIT;

int FileSlotFor(const std::string& path) {  // under g_fileLock (exclusive)
    std::string name = ll::BaseName(path);
    for (int i = 0; i < g_fileCount; ++i)
        if (_stricmp(g_files[i].name, name.c_str()) == 0) return i;
    if (g_fileCount >= kFiles - 1) return kFiles - 1;
    strncpy_s(g_files[g_fileCount].name, name.c_str(), _TRUNCATE);
    return g_fileCount++;
}

void RememberFile(HANDLE h, const std::string& path) {
    AcquireSRWLockExclusive(&g_fileLock);
    int file = FileSlotFor(path);
    size_t at = (reinterpret_cast<uintptr_t>(h) >> 2) % kHandles;
    for (int i = 0; i < kHandles; ++i, at = (at + 1) % kHandles)
        if (!g_handles[at].h || g_handles[at].h == h) {
            g_handles[at] = {h, file};
            break;
        }
    ReleaseSRWLockExclusive(&g_fileLock);
}

int FileOf(HANDLE h) {
    int file = kFiles - 1;
    AcquireSRWLockShared(&g_fileLock);
    size_t at = (reinterpret_cast<uintptr_t>(h) >> 2) % kHandles;
    for (int i = 0; i < kHandles; ++i, at = (at + 1) % kHandles) {
        if (g_handles[at].h == h) {
            file = g_handles[at].file;
            break;
        }
        if (!g_handles[at].h) break;
    }
    ReleaseSRWLockShared(&g_fileLock);
    return file;
}

std::string Narrow(const wchar_t* w) {
    std::string s;
    for (; w && *w; ++w) s += *w < 128 ? static_cast<char>(*w) : '?';
    return s;
}

// ---- reads in flight (union of their times = disk busy)
SRWLOCK g_ioLock = SRWLOCK_INIT;
int g_inFlight = 0;
int64_t g_busySince = 0;

void IoBegin(int64_t t) {  // under g_ioLock
    if (g_inFlight++ == 0) g_busySince = t;
}
void IoEnd(int64_t t) {  // under g_ioLock
    if (g_inFlight > 0 && --g_inFlight == 0 && t > g_busySince) g_ioBusyTicks.fetch_add(t - g_busySince);
}

struct Pending {
    LPOVERLAPPED ov;
    LPOVERLAPPED_COMPLETION_ROUTINE cb;
    int64_t start;
};
constexpr int kPending = 2048;
Pending g_pending[kPending];
std::atomic<LPOVERLAPPED_COMPLETION_ROUTINE> g_lastCb{nullptr};  // fallback (the engine has one completion routine)

size_t Slot(LPOVERLAPPED ov) { return (reinterpret_cast<uintptr_t>(ov) >> 4) % kPending; }

bool AddPending(LPOVERLAPPED ov, LPOVERLAPPED_COMPLETION_ROUTINE cb, int64_t t) {
    bool ok = false;
    AcquireSRWLockExclusive(&g_ioLock);
    size_t at = Slot(ov);
    for (int i = 0; i < kPending; ++i, at = (at + 1) % kPending)
        if (!g_pending[at].ov) {
            g_pending[at] = {ov, cb, t};
            IoBegin(t);
            ok = true;
            break;
        }
    ReleaseSRWLockExclusive(&g_ioLock);
    return ok;
}

// Removes the entry (backward-shift deletion keeps the probe chains intact); returns its routine, null if not found.
LPOVERLAPPED_COMPLETION_ROUTINE TakePending(LPOVERLAPPED ov, int64_t t) {
    LPOVERLAPPED_COMPLETION_ROUTINE cb = nullptr;
    AcquireSRWLockExclusive(&g_ioLock);
    size_t at = Slot(ov);
    for (int i = 0; i < kPending; ++i, at = (at + 1) % kPending) {
        if (!g_pending[at].ov) break;
        if (g_pending[at].ov != ov) continue;
        cb = g_pending[at].cb;
        if (t > g_pending[at].start) g_ioReadTicks.fetch_add(t - g_pending[at].start);
        IoEnd(t);
        size_t hole = at, next = (at + 1) % kPending;
        while (g_pending[next].ov) {
            size_t home = Slot(g_pending[next].ov);
            // Move next into the hole if its home is not in (hole, next] (cyclically).
            bool between = hole <= next ? (home > hole && home <= next) : (home > hole || home <= next);
            if (!between) {
                g_pending[hole] = g_pending[next];
                hole = next;
            }
            next = (next + 1) % kPending;
        }
        g_pending[hole] = {};
        break;
    }
    ReleaseSRWLockExclusive(&g_ioLock);
    return cb;
}

// ---- import hooks
using Sleep_t = void(WINAPI*)(DWORD);
using ReadFile_t = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
using ReadFileEx_t = BOOL(WINAPI*)(HANDLE, LPVOID, DWORD, LPOVERLAPPED, LPOVERLAPPED_COMPLETION_ROUTINE);
using CreateFileW_t = HANDLE(WINAPI*)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CreateFileA_t = HANDLE(WINAPI*)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using SleepEx_t = DWORD(WINAPI*)(DWORD, BOOL);
using WaitOne_t = DWORD(WINAPI*)(HANDLE, DWORD);
using WaitMany_t = DWORD(WINAPI*)(DWORD, const HANDLE*, BOOL, DWORD, BOOL);
Sleep_t g_sleep = nullptr;
SleepEx_t g_sleepEx = nullptr;
WaitOne_t g_waitOne = nullptr;
WaitMany_t g_waitMany = nullptr;
std::atomic<void*> g_heartbeatRet{nullptr};  // return address of the idle heartbeat's Sleep (patch loadtimes.idleHeartbeat)
ReadFile_t g_readFile = nullptr;
ReadFileEx_t g_readFileEx = nullptr;
CreateFileW_t g_createW = nullptr;
CreateFileA_t g_createA = nullptr;
std::atomic<int> g_bufferedFiles{0};

// Sleep and wait call sites (return addresses in the exe), for the per-load breakdown.
constexpr int kSites = 24;
struct SleepSite {
    std::atomic<void*> at;
    std::atomic<bool> main;
    std::atomic<int64_t> ticks;
    std::atomic<uint32_t> calls;
};
SleepSite g_sites[kSites];      // Sleep / SleepEx
SleepSite g_waitSites[kSites];  // WaitForSingleObject / WaitForMultipleObjectsEx
std::atomic<int64_t> g_otherWaitTicks{0};
std::atomic<bool> g_timeCalls{true};    // the hooks below time the calls (loadtimeslogic::TimeCalls; set on the game thread)
std::atomic<bool> g_probeCalls{false};  // cputest wants them timed outside loads too

void NoteSite(SleepSite (&sites)[kSites], void* ret, bool main, int64_t ticks) {
    for (auto& s : sites) {
        void* cur = s.at.load(std::memory_order_relaxed);
        if (!cur) {
            void* expected = nullptr;
            if (!s.at.compare_exchange_strong(expected, ret) && expected != ret) continue;
            s.main = main;
        } else if (cur != ret) {
            continue;
        }
        s.ticks.fetch_add(ticks, std::memory_order_relaxed);
        s.calls.fetch_add(1, std::memory_order_relaxed);
        return;
    }
}

void NoteSleep(void* ret, int64_t dt) {
    bool main = GetCurrentThreadId() == g_gameThread.load(std::memory_order_relaxed);
    if (main) g_mainSleepTicks.fetch_add(dt, std::memory_order_relaxed);
    else if (ret != g_heartbeatRet.load(std::memory_order_relaxed))
        g_workerSleepTicks.fetch_add(dt, std::memory_order_relaxed);
    NoteSite(g_sites, ret, main, dt);
}

void WINAPI HookSleep(DWORD ms) {
    if (!g_timeCalls.load(std::memory_order_relaxed)) return g_sleep(ms);
    void* ret = _ReturnAddress();
    int64_t t0 = Now();
    g_sleep(ms);
    NoteSleep(ret, Now() - t0);
}

DWORD WINAPI HookSleepEx(DWORD ms, BOOL alertable) {
    if (!g_timeCalls.load(std::memory_order_relaxed)) return g_sleepEx(ms, alertable);
    void* ret = _ReturnAddress();
    int64_t t0 = Now();
    DWORD r = g_sleepEx(ms, alertable);
    NoteSleep(ret, Now() - t0);
    return r;
}

void NoteWait(void* ret, int64_t dt) {
    bool main = GetCurrentThreadId() == g_gameThread.load(std::memory_order_relaxed);
    if (!main) g_otherWaitTicks.fetch_add(dt, std::memory_order_relaxed);
    NoteSite(g_waitSites, ret, main, dt);
}

DWORD WINAPI HookWaitOne(HANDLE h, DWORD ms) {
    if (ms == 0 || !g_timeCalls.load(std::memory_order_relaxed)) return g_waitOne(h, ms);  // ms 0: a poll, not a wait
    void* ret = _ReturnAddress();
    int64_t t0 = Now();
    DWORD r = g_waitOne(h, ms);
    NoteWait(ret, Now() - t0);
    return r;
}

DWORD WINAPI HookWaitMany(DWORD n, const HANDLE* hs, BOOL all, DWORD ms, BOOL alertable) {
    if (ms == 0 || !g_timeCalls.load(std::memory_order_relaxed)) return g_waitMany(n, hs, all, ms, alertable);
    void* ret = _ReturnAddress();
    int64_t t0 = Now();
    DWORD r = g_waitMany(n, hs, all, ms, alertable);
    NoteWait(ret, Now() - t0);
    return r;
}

// ---- the threads that read the archives (loader threads), for their CPU time
constexpr int kReaders = 16;
std::atomic<DWORD> g_readerIds[kReaders];
HANDLE g_readerHandles[kReaders];
std::atomic<int> g_readerCount{0};
SRWLOCK g_readerLock = SRWLOCK_INIT;

void NoteReader() {
    DWORD id = GetCurrentThreadId();
    if (id == g_gameThread.load(std::memory_order_relaxed)) return;
    int n = g_readerCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i)
        if (g_readerIds[i].load(std::memory_order_relaxed) == id) return;
    if (n >= kReaders) return;
    AcquireSRWLockExclusive(&g_readerLock);
    n = g_readerCount.load(std::memory_order_relaxed);
    bool known = false;
    for (int i = 0; i < n && !known; ++i) known = g_readerIds[i].load(std::memory_order_relaxed) == id;
    if (!known && n < kReaders)
        if (HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, id)) {
            g_readerHandles[n] = h;
            g_readerIds[n].store(id, std::memory_order_relaxed);
            g_readerCount.store(n + 1, std::memory_order_release);
        }
    ReleaseSRWLockExclusive(&g_readerLock);
}

double ReaderCpu() {
    auto ft = [](const FILETIME& f) { return (static_cast<int64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    int64_t total = 0;
    int n = g_readerCount.load(std::memory_order_acquire);
    for (int i = 0; i < n; ++i) {
        FILETIME c{}, e{}, k{}, u{};
        if (GetThreadTimes(g_readerHandles[i], &c, &e, &k, &u)) total += ft(k) + ft(u);
    }
    return static_cast<double>(total) / 1e7;
}

void CountRead(HANDLE f, DWORD n) {
    diag::MainThreadBeat();  // the hang watchdog: a main thread reading files is busy, not hung
    g_reads.fetch_add(1, std::memory_order_relaxed);
    g_bytes.fetch_add(n, std::memory_order_relaxed);
    g_files[FileOf(f)].bytes.fetch_add(n, std::memory_order_relaxed);
}

BOOL WINAPI HookReadFile(HANDLE f, LPVOID buf, DWORD n, LPDWORD got, LPOVERLAPPED ov) {
    CountRead(f, n);
    NoteReader();
    if (ov) return g_readFile(f, buf, n, got, ov);  // overlapped: its time isn't seen here
    int64_t t0 = Now();
    AcquireSRWLockExclusive(&g_ioLock);
    IoBegin(t0);
    ReleaseSRWLockExclusive(&g_ioLock);
    BOOL ok = g_readFile(f, buf, n, got, ov);
    int64_t t1 = Now();
    AcquireSRWLockExclusive(&g_ioLock);
    IoEnd(t1);
    ReleaseSRWLockExclusive(&g_ioLock);
    g_ioReadTicks.fetch_add(t1 - t0, std::memory_order_relaxed);
    return ok;
}

VOID CALLBACK ReadDone(DWORD err, DWORD bytes, LPOVERLAPPED ov) {
    LPOVERLAPPED_COMPLETION_ROUTINE cb = TakePending(ov, Now());
    if (!cb) cb = g_lastCb.load(std::memory_order_relaxed);
    if (cb) cb(err, bytes, ov);
}

BOOL WINAPI HookReadFileEx(HANDLE f, LPVOID buf, DWORD n, LPOVERLAPPED ov, LPOVERLAPPED_COMPLETION_ROUTINE cb) {
    CountRead(f, n);
    NoteReader();
    if (!ov || !cb) return g_readFileEx(f, buf, n, ov, cb);
    g_lastCb.store(cb, std::memory_order_relaxed);
    // The completion runs on this thread once it waits alertably, so never before ReadFileEx returns.
    bool tracked = AddPending(ov, cb, Now());
    BOOL ok = g_readFileEx(f, buf, n, ov, tracked ? &ReadDone : cb);
    if (!ok && tracked) TakePending(ov, Now());  // failed: no completion will come
    return ok;
}

// Read-only opens that ask for FILE_FLAG_NO_BUFFERING (the engine's archive reads) go through the file cache.
DWORD BufferedFlags(DWORD access, DWORD disp, DWORD flags, const std::string& path) {
    if (!g_buffered || !(flags & FILE_FLAG_NO_BUFFERING) || !(access & GENERIC_READ) ||
        (access & (GENERIC_WRITE | GENERIC_ALL)) || disp != OPEN_EXISTING)
        return flags;
    if (g_bufferedFiles.fetch_add(1) < 8)
        logger::Info("LoadTimes: {} opened with buffered reads (the game asked for unbuffered ones)",
                     ll::BaseName(path));
    return flags & ~static_cast<DWORD>(FILE_FLAG_NO_BUFFERING);
}

HANDLE WINAPI HookCreateFileW(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                              DWORD flags, HANDLE tmpl) {
    diag::MainThreadBeat();
    std::string name = path ? Narrow(path) : std::string();
    if (path) flags = BufferedFlags(access, disp, flags, name);
    HANDLE h = g_createW(path, access, share, sa, disp, flags, tmpl);
    if (h != INVALID_HANDLE_VALUE && path && (access & GENERIC_READ)) {
        g_opens.fetch_add(1, std::memory_order_relaxed);
        RememberFile(h, name);
    }
    return h;
}

HANDLE WINAPI HookCreateFileA(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp,
                              DWORD flags, HANDLE tmpl) {
    diag::MainThreadBeat();
    std::string name = path ? path : "";
    if (path) flags = BufferedFlags(access, disp, flags, name);
    HANDLE h = g_createA(path, access, share, sa, disp, flags, tmpl);
    if (h != INVALID_HANDLE_VALUE && path && (access & GENERIC_READ)) {
        g_opens.fetch_add(1, std::memory_order_relaxed);
        RememberFile(h, name);
    }
    return h;
}

// ---- blocking load: timed
SafetyHookInline g_blockHook;

void BeginIfIdle(const char* why);  // the load state machine, below
constexpr const char* kBlockingKind = "blocking load (no loading screen)";

void __fastcall BlockingDetour(void* mgr) {
    if (GetCurrentThreadId() == g_gameThread.load(std::memory_order_relaxed)) BeginIfIdle(kBlockingKind);
    int64_t t0 = Now();
    g_blockHook.call<void>(mgr);
    g_blockingTicks.fetch_add(Now() - t0, std::memory_order_relaxed);
}

// ---- streaming in the frame limiter's wait
bool g_active = false;          // a load is under way (game thread)
bool g_sliceRanLastFrame = false;
uint32_t g_lastSliceCount = 0;

bool WaitWork(int64_t until) {
    if (!g_active || !g_sliceRanLastFrame || !g_waitStreaming.load(std::memory_order_relaxed)) return false;
    auto slice = gametiming::SliceFunction();
    void* mgr = gametiming::StreamManager();
    if (!slice || !mgr) return false;
    int64_t t0 = Now();
    if ((until - t0) * 1000 < g_freq.QuadPart) return false;  // under 1 ms left: let the limiter finish the wait
    slice(mgr, 1);
    int64_t dt = Now() - t0;
    g_waitStreamTicks.fetch_add(dt, std::memory_order_relaxed);
    return dt * 2000 >= g_freq.QuadPart;  // it worked for 0.5 ms or more: there is more, go on without sleeping
}

// ---- loads
ll::Counters Snapshot() {
    ll::Counters c;
    c.limiterWait = framelimiter::WaitSeconds();
    c.waitStreaming = Sec(g_waitStreamTicks.load());
    c.slice = gametiming::SliceSeconds();
    c.blocking = Sec(g_blockingTicks.load());
    c.mainSleep = Sec(g_mainSleepTicks.load());
    c.workerSleep = Sec(g_workerSleepTicks.load());
    c.otherWait = Sec(g_otherWaitTicks.load());
    c.loaderCpu = ReaderCpu();
    int64_t busy = g_ioBusyTicks.load();
    AcquireSRWLockShared(&g_ioLock);
    if (g_inFlight > 0) busy += Now() - g_busySince;  // a read in flight right now counts up to now
    ReleaseSRWLockShared(&g_ioLock);
    c.ioBusy = Sec(busy);
    c.ioReadTime = Sec(g_ioReadTicks.load());
    c.reads = g_reads.load();
    c.bytes = g_bytes.load();
    c.opens = g_opens.load();
    fastunpack::Totals u = fastunpack::Get();
    c.unpack = u.seconds;
    c.unpackOut = u.bytesOut;
    c.unpackCalls = u.calls;
    c.unpackNgCalls = u.ngCalls;
    c.unpackWorkerCalls = u.workerCalls;
    return c;
}

struct Load {
    bool on = false;
    int64_t start = 0;
    ll::Counters base;
    uint64_t fileBase[kFiles] = {};
    int64_t siteBase[kSites] = {};
    uint32_t siteCallsBase[kSites] = {};
    int64_t waitBase[kSites] = {};
    uint32_t waitCallsBase[kSites] = {};
    ll::Record rec;
    bool trigger = false;  // the kind came from NoteTrigger
    int quiet = 0;         // frames without a load signal
    int64_t quietSince = 0;
    ll::Counters quietSnap;
    bool queueBusy = false;
};
Load g_load;               // game thread
Load g_startup;            // process start to the title screen
int64_t g_processStart = 0;
double g_dllLoaded = 0;    // seconds after the process start
double g_firstFrame = -1;
int64_t g_lastFrame = 0;
std::string g_lastWindow;  // the last window in front that wasn't a loading screen

std::mutex g_triggerMutex;
std::string g_trigger;
int64_t g_triggerAt = 0;

std::mutex g_recordsMutex;
std::deque<ll::Record> g_records;
std::atomic<size_t> g_recordCount{0};

std::string Variant() {
    if (!g_testMode) return "";
    return g_waitStreaming ? "speed-ups on" : "speed-ups off";
}

void Begin(Load& l, int64_t start, const std::string& kind, bool trigger) {
    g_timeCalls.store(true, std::memory_order_relaxed);
    l = Load{};
    l.on = true;
    l.start = start;
    l.base = Snapshot();
    for (int i = 0; i < kFiles; ++i) l.fileBase[i] = g_files[i].bytes.load(std::memory_order_relaxed);
    for (int i = 0; i < kSites; ++i) {
        l.siteBase[i] = g_sites[i].ticks.load(std::memory_order_relaxed);
        l.siteCallsBase[i] = g_sites[i].calls.load(std::memory_order_relaxed);
        l.waitBase[i] = g_waitSites[i].ticks.load(std::memory_order_relaxed);
        l.waitCallsBase[i] = g_waitSites[i].calls.load(std::memory_order_relaxed);
    }
    l.rec.kind = kind;
    l.rec.variant = Variant();
    l.trigger = trigger;
}

std::string TakeTrigger(int64_t now) {
    std::lock_guard lock(g_triggerMutex);
    std::string t;
    if (!g_trigger.empty() && Sec(now - g_triggerAt) < 10.0) t = g_trigger;
    g_trigger.clear();
    return t;
}

std::atomic<bool> g_titleShown{false};          // fixes/title saw the press-any-key screen: the startup is over

std::atomic<bool> g_titleLoad{false};  // fixes/title: the title load runs (SetTitleLoad)
constexpr const char* kTitleKind = "save load at the title (behind the main menu)";
constexpr const char* kScreenKind = "loading screen (save load, death, ...)";
constexpr const char* kLevelKind = "level load (fast travel / area change)";

// The title's own loads first (the main menu's Continue also goes through loadContinueGame), then what DS2Fix saw
// start it (NoteTrigger), then the map loader, then the cause given (blocking load).
void BeginNow(int64_t now, const std::string& window, bool map, const char* why) {
    std::string trigger = TakeTrigger(now), kind;
    if (window.find("loadingscreenmainmenu") != std::string::npos) kind = "Continue (title to game)";
    else if (g_titleLoad.load() || ll::IsTitleScreen(g_lastWindow)) kind = kTitleKind;
    else if (!trigger.empty()) kind = trigger;
    else if (map) kind = kLevelKind;
    else kind = why ? why : kScreenKind;
    Begin(g_load, now, kind, !trigger.empty());
    g_active = true;
}

void BeginIfIdle(const char* why) {
    if (g_load.on || g_startup.on || !g_freq.QuadPart) return;
    BeginNow(Now(), gamestate::ActiveWindowName(), framelimiter::Loading(), why);
}

std::string SiteList(const SleepSite (&sites)[kSites], const int64_t (&base)[kSites],
                     const uint32_t (&callsBase)[kSites], double wall) {
    struct Row {
        void* at;
        bool main;
        int64_t ticks;
        uint32_t calls;
    };
    std::vector<Row> rows;
    for (int i = 0; i < kSites; ++i) {
        void* at = sites[i].at.load();
        if (!at) continue;
        int64_t t = sites[i].ticks.load() - base[i];
        uint32_t c = sites[i].calls.load() - callsBase[i];
        if (c) rows.push_back({at, sites[i].main.load(), t, c});
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.ticks > b.ticks; });
    std::string s;
    for (size_t i = 0; i < rows.size() && i < 4; ++i) {
        if (Sec(rows[i].ticks) < 0.01 && Sec(rows[i].ticks) < wall * 0.01) break;
        if (!s.empty()) s += ", ";
        uintptr_t rva = reinterpret_cast<uintptr_t>(rows[i].at) - memory::ModuleBase();
        s += std::format("{} {:#x} {:.2f} s ({} calls{})", rows[i].main ? "main" : "thread", 0x140000000 + rva,
                         Sec(rows[i].ticks), rows[i].calls,
                         rows[i].at == g_heartbeatRet.load() ? ", idle heartbeat, not a load wait" : "");
    }
    return s;
}

std::string SleepSites(const Load& l, double wall) { return SiteList(g_sites, l.siteBase, l.siteCallsBase, wall); }
std::string WaitSites(const Load& l, double wall) { return SiteList(g_waitSites, l.waitBase, l.waitCallsBase, wall); }

void Finish(Load& l, int64_t end, const ll::Counters& snap, bool cutOff) {
    l.on = false;
    l.rec.wall = Sec(end - l.start);
    l.rec.d = snap - l.base;
    l.rec.cutOff = cutOff;
    std::vector<ll::FileShare> files;
    for (int i = 0; i < kFiles; ++i) {
        uint64_t b = g_files[i].bytes.load(std::memory_order_relaxed) - l.fileBase[i];
        if (b) files.push_back({i == kFiles - 1 ? std::string("(other files)") : std::string(g_files[i].name), b});
    }
    l.rec.files = ll::TopFiles(files, 4);
    // A short blocking load in gameplay (the game finishing a few packages at once) is not worth a line.
    if (l.rec.kind == kBlockingKind && l.rec.wall < 0.25) return;
    logger::Info("LoadTimes: {}", ll::Format(l.rec));
    std::string sites = SleepSites(l, l.rec.wall), waits = WaitSites(l, l.rec.wall);
    if (!l.rec.files.empty() || !sites.empty() || !waits.empty())
        logger::Info("LoadTimes:   files read: {} | Sleep by call site: {} | waits by call site: {}",
                     l.rec.files.empty() ? std::string("none") : ll::FormatFiles(l.rec.files),
                     sites.empty() ? std::string("none") : sites, waits.empty() ? std::string("none") : waits);
    {
        std::lock_guard lock(g_recordsMutex);
        g_records.push_back(l.rec);
        if (g_records.size() > 64) g_records.pop_front();
    }
    g_recordCount.fetch_add(1);
}

int QueueCount() {
    void* mgr = gametiming::StreamManager();
    if (!mgr) return 0;
    __try {
        return *reinterpret_cast<const int*>(static_cast<const char*>(mgr) + 0x154);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void Track(Load& l, int64_t now, double frameMs, bool map, bool screen, int queue) {
    double t = Sec(now - l.start);
    ++l.rec.frames;
    if (l.rec.firstRead < 0 && g_reads.load(std::memory_order_relaxed) != l.base.reads) l.rec.firstRead = t;
    if (l.rec.firstUnpack < 0 && fastunpack::Get().workerCalls != l.base.unpackWorkerCalls) l.rec.firstUnpack = t;
    if (frameMs > l.rec.maxFrameMs) l.rec.maxFrameMs = frameMs;
    if (map) {
        if (l.rec.mapLoadFrom < 0) l.rec.mapLoadFrom = t;
        l.rec.mapLoadTo = t;
    }
    if (screen) {
        if (l.rec.screenFrom < 0) l.rec.screenFrom = t;
        l.rec.screenTo = t;
    }
    if (queue > 0) {
        l.queueBusy = true;
        l.rec.queueBusyTo = -1;
    } else if (l.queueBusy && l.rec.queueBusyTo < 0) {
        l.rec.queueBusyTo = t;
    }
}

// Game thread, start of every frame (after gamestate's listener: the window in front is this frame's).
void OnFrame() {
    int64_t now = Now();
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    fastunpack::SetGameThread(GetCurrentThreadId());
    double frameMs = g_lastFrame ? Sec(now - g_lastFrame) * 1000.0 : 0.0;
    g_lastFrame = now;
    if (g_firstFrame < 0) g_firstFrame = Sec(now - g_processStart);
    uint32_t slices = gametiming::SliceCount();
    g_sliceRanLastFrame = slices != g_lastSliceCount;
    g_lastSliceCount = slices;

    std::string window = gamestate::ActiveWindowName();
    bool map = framelimiter::Loading(), screen = ll::IsLoadingScreen(window);
    bool active = map || screen || g_titleLoad.load();
    int queue = QueueCount();

    if (g_startup.on) {
        Track(g_startup, now, frameMs, map, screen, queue);
        g_active = active;
        framelimiter::SetLoadActive(active);
        double t = Sec(now - g_startup.start);
        if (ll::IsTitleScreen(window) || g_titleShown.load() || t > 600) {
            char kind[160];
            std::snprintf(kind, sizeof kind, "startup (process start to the title screen; DS2Fix loaded at %.2f s, "
                          "first frame at %.2f s)", g_dllLoaded, g_firstFrame);
            g_startup.rec.kind = kind;
            Finish(g_startup, now, Snapshot(), t > 600);
        }
        if (!screen && !window.empty()) g_lastWindow = window;
        g_timeCalls.store(ll::TimeCalls(g_load.on, g_startup.on, g_probeCalls.load()), std::memory_order_relaxed);
        return;
    }

    if (!g_load.on && active) BeginNow(now, window, map, nullptr);
    if (g_load.on) {
        Track(g_load, now, frameMs, map, screen, queue);
        if (map && !g_load.trigger && (g_load.rec.kind == kScreenKind || g_load.rec.kind == kBlockingKind))
            g_load.rec.kind = kLevelKind;
        if (screen && g_load.rec.kind == kBlockingKind) g_load.rec.kind = kScreenKind;
        if (active) {
            g_load.quiet = 0;
        } else if (++g_load.quiet == 1) {
            g_load.quietSince = now;
            g_load.quietSnap = Snapshot();
        }
        bool boost = ll::StartBoost(g_load.on, screen, g_load.rec.firstUnpack, Sec(now - g_load.start));
        if (boost && !g_boosting) g_load.rec.boostFps = ll::BoostCap(framelimiter::LoadingCap());
        if (g_load.rec.boostFps <= 0) boost = false;
        if (boost != g_boosting) {
            g_boosting = boost;
            framelimiter::SetLoadBoost(boost ? g_load.rec.boostFps : 0);
        }
        if (g_load.quiet >= 3) Finish(g_load, g_load.quietSince, g_load.quietSnap, false);
        else if (Sec(now - g_load.start) > 300) Finish(g_load, now, Snapshot(), true);
    }
    if (!g_load.on && g_boosting) {
        g_boosting = false;
        framelimiter::SetLoadBoost(0);
    }
    g_active = g_load.on;
    {
        int poll = ll::WaitPollUs(g_load.on, g_waitStreaming.load(std::memory_order_relaxed),
                                  g_poll.load(std::memory_order_relaxed), g_pollUs.load(std::memory_order_relaxed));
        framelimiter::SetWaitPoll(poll);
        if (g_load.on && poll > 0) g_load.rec.pollUs = poll;
    }
    g_timeCalls.store(ll::TimeCalls(g_load.on, g_startup.on, g_probeCalls.load()), std::memory_order_relaxed);
    framelimiter::SetLoadActive(active);  // not a blocking load in gameplay: no loading screen, keep the gameplay cap
    if (!screen && !window.empty()) g_lastWindow = window;
}
}  // namespace

bool Active() { return g_active; }

std::vector<CallSite> CallSites() {
    std::vector<CallSite> r;
    auto add = [&](const SleepSite (&sites)[kSites], bool wait) {
        for (const auto& s : sites) {
            void* at = s.at.load(std::memory_order_relaxed);
            if (!at) continue;
            r.push_back({reinterpret_cast<uintptr_t>(at), wait, s.main.load(std::memory_order_relaxed),
                         s.calls.load(std::memory_order_relaxed), s.ticks.load(std::memory_order_relaxed)});
        }
    };
    add(g_sites, false);
    add(g_waitSites, true);
    return r;
}

void SetTestTimeCalls(bool always) {
    g_probeCalls = always;
    if (always) g_timeCalls = true;  // else from the next frame
}
bool TestTimeCalls() { return g_probeCalls.load(); }

void NoteTitleScreen() { g_titleShown = true; }
void SetTitleLoad(bool on) { g_titleLoad = on; }
double SinceStart() { return g_freq.QuadPart ? Sec(Now() - g_processStart) : 0.0; }

void NoteTrigger(const char* what) {
    std::lock_guard lock(g_triggerMutex);
    g_trigger = what ? what : "";
    g_triggerAt = Now();
}

void SetTestWaitStreaming(bool on) {
    g_testMode = true;
    g_waitStreaming = on;
    logger::Info("LoadTimes: test speed-up: streaming in the frame limiter's wait {}", on ? "on" : "off");
}

bool WaitStreaming() { return g_waitStreaming.load(); }

bool WaitPoll() { return g_poll.load(); }
void SetWaitPoll(bool on) {
    if (g_poll.exchange(on) != on) logger::Info("LoadTimes: streaming every {} us in the frame limiter's wait {}", g_pollUs.load(), on ? "on" : "off");
}
void SetTestWaitPollUs(int us) {
    g_pollUs = us > 0 ? us : ll::kWaitPollUs;
    logger::Info("LoadTimes: test: streaming every {} us in the frame limiter's wait", g_pollUs.load());
}

bool BufferedReads() { return g_buffered; }

std::vector<ll::Record> Records() {
    std::lock_guard lock(g_recordsMutex);
    return {g_records.begin(), g_records.end()};
}
size_t RecordCount() { return g_recordCount.load(); }

void InstallEarly(const std::wstring& gameDir) {
    QueryPerformanceFrequency(&g_freq);
    int64_t now = Now();
    // The process start on the QPC clock: its creation time vs now.
    FILETIME created{}, exited{}, kernel{}, user{}, sysNow{};
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    GetSystemTimePreciseAsFileTime(&sysNow);
    auto ft = [](const FILETIME& f) { return (static_cast<int64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    int64_t ago100ns = std::max<int64_t>(0, ft(sysNow) - ft(created));
    g_processStart = now - static_cast<int64_t>(static_cast<double>(ago100ns) / 1e7 * g_freq.QuadPart);
    g_dllLoaded = Sec(now - g_processStart);
    g_gameThread = GetCurrentThreadId();  // the exe loads us on its main thread; confirmed at the first frame
    Begin(g_startup, g_processStart, "startup", false);
    g_startup.base = ll::Counters{};  // everything since the process start

    // Probe comparison run: keep the game's unbuffered reads.
    std::wstring flag = gameDir + L"DS2Fix_loadtest";
    if (HANDLE f = CreateFileW(flag.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        f != INVALID_HANDLE_VALUE) {
        char buf[256]{};
        DWORD got = 0;
        ReadFile(f, buf, sizeof buf - 1, &got, nullptr);
        CloseHandle(f);
        if (std::strstr(buf, "unbuffered")) g_buffered = false;
    }

    iat::Hook("KERNEL32.dll", "Sleep", reinterpret_cast<void*>(&HookSleep), g_sleep);
    iat::Hook("KERNEL32.dll", "SleepEx", reinterpret_cast<void*>(&HookSleepEx), g_sleepEx);
    iat::Hook("KERNEL32.dll", "WaitForSingleObject", reinterpret_cast<void*>(&HookWaitOne), g_waitOne);
    iat::Hook("KERNEL32.dll", "WaitForMultipleObjectsEx", reinterpret_cast<void*>(&HookWaitMany), g_waitMany);
    iat::Hook("KERNEL32.dll", "ReadFile", reinterpret_cast<void*>(&HookReadFile), g_readFile);
    iat::Hook("KERNEL32.dll", "ReadFileEx", reinterpret_cast<void*>(&HookReadFileEx), g_readFileEx);
    iat::Hook("KERNEL32.dll", "CreateFileW", reinterpret_cast<void*>(&HookCreateFileW), g_createW);
    iat::Hook("KERNEL32.dll", "CreateFileA", reinterpret_cast<void*>(&HookCreateFileA), g_createA);
    logger::Info("LoadTimes: file, Sleep and wait imports {} (Sleep {}, SleepEx {}, WaitForSingleObject {}, "
                 "WaitForMultipleObjectsEx {}, ReadFile {}, ReadFileEx {}, CreateFileW {}, CreateFileA {}); archive "
                 "reads {}",
                 g_sleep && g_readFileEx && g_createW && g_waitOne && g_waitMany ? "hooked" : "partly hooked",
                 g_sleep ? "ok" : "MISSING", g_sleepEx ? "ok" : "MISSING", g_waitOne ? "ok" : "MISSING",
                 g_waitMany ? "ok" : "MISSING",
                 g_readFile ? "ok" : "MISSING", g_readFileEx ? "ok" : "MISSING", g_createW ? "ok" : "MISSING",
                 g_createA ? "ok" : "MISSING",
                 g_buffered ? "buffered (Windows file cache)" : "unbuffered as the game asks (DS2Fix_loadtest)");
}

void Install() {
    if (uintptr_t at = memory::Resolve(patches::kIdleHeartbeat)) g_heartbeatRet = reinterpret_cast<void*>(at);
    if (uintptr_t at = memory::Resolve(patches::kBlockingLoad)) {
        hooks::Inline(g_blockHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&BlockingDetour));
        if (!g_blockHook) logger::Info("LoadTimes: failed to hook the blocking load at {:#x}", at);
    }
    framelimiter::AddTickListener(OnFrame);
    framelimiter::SetWaitWork(WaitWork);
    bool slice = gametiming::SliceFunction() != nullptr;
    logger::Info("LoadTimes: installed (loads logged as \"LoadTimes:\" lines); loading screen speed-up: streaming in "
                 "the frame limiter's wait {}",
                 slice ? "on" : "NOT available (streaming slice not found)");
}
}  // namespace fixes::loadtimes
