#pragma once
// Load time measurement helpers with no Windows or game dependencies (unit-tested): the per-load counters, what a
// load was bound by, the log line, and the probe's averages. Used by src/fixes/loadtimes.cpp and src/loadtest.cpp.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace loadtimeslogic {

// Running totals since startup (seconds and counts); a load's share is the difference between two snapshots.
struct Counters {
    double limiterWait = 0;    // DS2Fix's frame limiter waiting for the next frame slot (streaming in the wait included)
    double waitStreaming = 0;  // streaming slices DS2Fix ran inside that wait (loading screens only)
    double slice = 0;          // the game's own streaming slice at the end of each frame
    double blocking = 0;       // the game's blocking load (frames held until queued packages are in)
    double mainSleep = 0;      // the game's own Sleep calls on its main thread
    double workerSleep = 0;    // the game's Sleep calls on its other threads (loader / streaming threads), without the
                               // idle heartbeat thread (it sleeps 100 ms in a loop whatever happens)
    double otherWait = 0;      // the game's other threads blocked in WaitForSingleObject / WaitForMultipleObjectsEx
                               // (loader threads waiting for the main thread's streaming step, the render thread, ...)
    double loaderCpu = 0;      // CPU time of the threads that read the archives (loader threads; decompression)
    double ioBusy = 0;         // wall time with at least one file read in flight
    double ioReadTime = 0;     // the reads' own times added up (overlapping reads count each)
    uint64_t reads = 0, bytes = 0, opens = 0;
    double unpack = 0;         // time in the game's inflate calls (zlib streams of the archives; all threads)
    uint64_t unpackOut = 0;    // bytes those calls unpacked
    uint64_t unpackCalls = 0, unpackNgCalls = 0;  // inflate calls, and of them calls on zlib-ng streams (fastunpack)
    uint64_t unpackWorkerCalls = 0;               // inflate calls off the game thread (the loader's)
};

inline Counters operator-(const Counters& a, const Counters& b) {
    Counters r;
    r.limiterWait = a.limiterWait - b.limiterWait;
    r.waitStreaming = a.waitStreaming - b.waitStreaming;
    r.slice = a.slice - b.slice;
    r.blocking = a.blocking - b.blocking;
    r.mainSleep = a.mainSleep - b.mainSleep;
    r.workerSleep = a.workerSleep - b.workerSleep;
    r.otherWait = a.otherWait - b.otherWait;
    r.loaderCpu = a.loaderCpu - b.loaderCpu;
    r.ioBusy = a.ioBusy - b.ioBusy;
    r.ioReadTime = a.ioReadTime - b.ioReadTime;
    r.reads = a.reads - b.reads;
    r.bytes = a.bytes - b.bytes;
    r.opens = a.opens - b.opens;
    r.unpack = a.unpack - b.unpack;
    r.unpackOut = a.unpackOut - b.unpackOut;
    r.unpackCalls = a.unpackCalls - b.unpackCalls;
    r.unpackNgCalls = a.unpackNgCalls - b.unpackNgCalls;
    r.unpackWorkerCalls = a.unpackWorkerCalls - b.unpackWorkerCalls;
    return r;
}

struct FileShare {
    std::string name;
    uint64_t bytes = 0;
};

// One finished load. Times are seconds from the load's start; < 0 = never seen.
struct Record {
    std::string kind;          // "startup", "Restart from checkpoint", "level load (fast travel / area change)", ...
    std::string variant;       // probe only: which speed-ups were on ("" in normal play)
    double wall = 0;           // start to end
    uint64_t frames = 0;
    double maxFrameMs = 0;
    Counters d;
    double mapLoadFrom = -1, mapLoadTo = -1;  // the map loader's request (frame limiter "loading")
    double screenFrom = -1, screenTo = -1;    // a loading screen window in front
    double queueBusyTo = -1;                  // the streaming queue last had pending packages
    double firstRead = -1, firstUnpack = -1;  // the first file read / loader inflate call of the load (per frame)
    double boostFps = 0;                      // the start ran at this cap until firstUnpack (StartBoost; 0 = no)
    int pollUs = 0;                           // the frame limiter's timer woke this often for the streaming (WaitPollUs)
    bool cutOff = false;                      // ended by the time limit, not by the game
    std::vector<FileShare> files;             // most read files, largest first
};

// The main thread's idle time: frame limiter waits (minus the streaming done in them) and the game's own Sleeps.
inline double MainIdle(const Record& r) {
    double idle = (r.d.limiterWait - r.d.waitStreaming) + r.d.mainSleep;
    return std::clamp(idle, 0.0, r.wall);
}

inline int Percent(double part, double whole) {
    if (whole <= 0) return 0;
    return static_cast<int>(std::clamp(part / whole, 0.0, 1.0) * 100.0 + 0.5);
}

// What held the load up, from where the main thread's time went and how busy the disk was.
//   CPU-bound     the main thread worked at least 80% of the time (loading work, not waiting)
//   I/O-bound     reads were in flight at least 60% of the time and the main thread was idle at least 25%
//   frame-paced   the main thread was idle at least 30% in the frame limiter / Sleep while the disk was mostly idle:
//                 the loader threads wait for the main thread's once-per-frame streaming step
//   mixed         none of these
inline std::string Bound(const Record& r) {
    if (r.wall <= 0) return "too short to tell";
    double idle = MainIdle(r);
    int busy = Percent(r.wall - idle, r.wall), disk = Percent(r.d.ioBusy, r.wall), idleP = Percent(idle, r.wall);
    char b[160];
    if (busy >= 80)
        std::snprintf(b, sizeof b, "CPU-bound (main thread busy %d%%, disk busy %d%%)", busy, disk);
    else if (disk >= 60 && idleP >= 25)
        std::snprintf(b, sizeof b, "I/O-bound (disk busy %d%%, main thread idle %d%%)", disk, idleP);
    else if (idleP >= 30)
        std::snprintf(b, sizeof b, "frame-paced (main thread idle %d%% waiting for the next frame, disk busy %d%%)",
                      idleP, disk);
    else
        std::snprintf(b, sizeof b, "mixed (main thread busy %d%%, disk busy %d%%)", busy, disk);
    return b;
}

inline std::string Secs(double s) {
    char b[32];
    std::snprintf(b, sizeof b, "%.2f s", s);
    return b;
}

inline std::string Megabytes(uint64_t bytes) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    return b;
}

inline std::string Span(double from, double to) {
    if (from < 0) return "-";
    char b[48];
    std::snprintf(b, sizeof b, "%.2f-%.2f s", from, to < from ? from : to);
    return b;
}

// The start of a load is paced by frames, not time: after a travel or restart the game's loader waits about 110
// frames before it starts unpacking the new area (measured 2026-12-11: 3.7 s at 30 FPS, 1.7-1.9 s at 60, 1.0 s at 120,
// 0.4 s uncapped; nothing runs meanwhile, the main thread only draws the loading screen). So that stretch runs at a
// higher cap: from the load's start while a loading screen is up, until the loader's first unpack, at most kBoostMax
// seconds. Then the normal loading cap (60) again.
inline constexpr double kBoostFps = 240.0;
inline constexpr double kBoostMax = 4.0;
inline bool StartBoost(bool loadOn, bool screen, double firstUnpack, double sinceStart) {
    return loadOn && screen && firstUnpack < 0 && sinceStart < kBoostMax;
}
// The cap for that stretch: kBoostFps; none (0) when the player's MaxFps holds loading screens under 60 (a cap
// chosen for a weak or hot PC is kept). A MaxFps of 60 or more only paces gameplay, so the stretch still gets the boost.
inline double BoostCap(double loadingCap) { return loadingCap > 0 && loadingCap < 60.0 ? 0.0 : kBoostFps; }

// After the start, a loader thread posts request after request to the main thread's streaming step and waits for each
// (0x1409FA11E: mgr+0x170 / +0x168, then the event +0x178). The frame limiter's wait runs that step ("streaming in the
// frame limiter's wait"), but its timer wait (since v0.7.1) ran it only once at the start of each wait and then slept
// to the next frame, so each request waited up to a frame again. While a load runs with that streaming on, the timer
// wakes every kWaitPollUs so the step runs again (0 = off). Measured 2026-12-15 (60 FPS, DX9 and Vulkan): travels
// 3.1-3.4 s -> 2.1-2.6 s, another world 2.4-2.7 s -> 1.5-1.7 s, Restart from checkpoint 2.4 s -> 1.8-1.9 s; 1000 us
// gave about 0.15 s less of that, 240 FPS loading screens (the other way to serve the requests sooner) less still.
inline constexpr int kWaitPollUs = 250;
inline int WaitPollUs(bool loadOn, bool waitStreaming, bool pollOn, int us) {
    return loadOn && waitStreaming && pollOn && us > 0 ? us : 0;
}

// Which inflate unpacked a load's streams: zlib-ng (fastunpack), the game's own zlib, or some of each (switched
// during the load, or streams opened before the switch).
inline const char* UnpackedBy(uint64_t calls, uint64_t ngCalls) {
    if (ngCalls == 0) return "the game's zlib";
    return ngCalls >= calls ? "zlib-ng" : "zlib-ng and the game's zlib";
}

// The main log line for a load (without the "LoadTimes: " prefix).
inline std::string Format(const Record& r) {
    std::string s = r.kind;
    if (!r.variant.empty()) s += " [" + r.variant + "]";
    char b[512];
    std::snprintf(b, sizeof b, " %s%s, %llu frames (longest %.0f ms)", Secs(r.wall).c_str(),
                  r.cutOff ? " (cut off)" : "", static_cast<unsigned long long>(r.frames), r.maxFrameMs);
    s += b;
    std::snprintf(b, sizeof b,
                  " | main thread: streaming %s (in the frame limiter's wait %s), blocking load %s, game Sleep %s, "
                  "frame limiter waited %s",
                  Secs(r.d.slice + r.d.waitStreaming).c_str(), Secs(r.d.waitStreaming).c_str(),
                  Secs(r.d.blocking).c_str(), Secs(r.d.mainSleep).c_str(), Secs(r.d.limiterWait).c_str());
    s += b;
    double avgRead = r.d.reads ? r.d.ioReadTime * 1000.0 / static_cast<double>(r.d.reads) : 0.0;
    std::snprintf(b, sizeof b, " | disk: %llu reads, %s, busy %s (avg read %.1f ms), %llu files opened",
                  static_cast<unsigned long long>(r.d.reads), Megabytes(r.d.bytes).c_str(),
                  Secs(std::min(r.d.ioBusy, r.wall)).c_str(), avgRead, static_cast<unsigned long long>(r.d.opens));
    s += b;
    std::snprintf(b, sizeof b, " | loader threads: Sleep %s, CPU %s; other threads waited %s",
                  Secs(r.d.workerSleep).c_str(), Secs(r.d.loaderCpu).c_str(), Secs(r.d.otherWait).c_str());
    s += b;
    if (r.d.unpackCalls) {
        std::snprintf(b, sizeof b, " | unpacking: %s in %s (%s)", Megabytes(r.d.unpackOut).c_str(),
                      Secs(r.d.unpack).c_str(), UnpackedBy(r.d.unpackCalls, r.d.unpackNgCalls));
        s += b;
    }
    std::string phases = " | phases: map loader " + Span(r.mapLoadFrom, r.mapLoadTo) + ", loading screen " +
                         Span(r.screenFrom, r.screenTo);
    if (r.queueBusyTo >= 0) {
        std::snprintf(b, sizeof b, ", streaming queue empty from %.2f s", r.queueBusyTo);
        phases += b;
    }
    if (r.firstRead >= 0) {
        std::snprintf(b, sizeof b, ", first read %.2f s", r.firstRead);
        phases += b;
    }
    if (r.firstUnpack >= 0) {
        std::snprintf(b, sizeof b, ", first unpack %.2f s", r.firstUnpack);
        phases += b;
    }
    if (r.boostFps > 0) {
        std::snprintf(b, sizeof b, " (start at %.0f FPS)", r.boostFps);
        phases += b;
    }
    if (r.pollUs > 0) {
        std::snprintf(b, sizeof b, ", streaming every %.2g ms in the wait", r.pollUs / 1000.0);
        phases += b;
    }
    s += phases;
    s += " | " + Bound(r);
    return s;
}

// "media.upak 120.4 MB, maps.upak 30.2 MB" for the most read files (up to `top`).
inline std::string FormatFiles(const std::vector<FileShare>& files, size_t top = 4) {
    std::string s;
    for (size_t i = 0; i < files.size() && i < top; ++i) {
        if (!s.empty()) s += ", ";
        s += files[i].name + " " + Megabytes(files[i].bytes);
    }
    return s;
}

// The files with the most bytes, largest first, zero entries dropped.
inline std::vector<FileShare> TopFiles(std::vector<FileShare> files, size_t top) {
    files.erase(std::remove_if(files.begin(), files.end(), [](const FileShare& f) { return f.bytes == 0; }),
                files.end());
    std::stable_sort(files.begin(), files.end(), [](const FileShare& a, const FileShare& b) { return a.bytes > b.bytes; });
    if (files.size() > top) files.resize(top);
    return files;
}

inline double Average(const std::vector<double>& v) {
    if (v.empty()) return 0;
    double sum = 0;
    for (double x : v) sum += x;
    return sum / static_cast<double>(v.size());
}

// Change from `base` to `x` in percent (negative = faster); 0 when there is no base.
inline int Change(double base, double x) {
    if (base <= 0) return 0;
    double c = (x - base) / base * 100.0;
    return static_cast<int>(c < 0 ? c - 0.5 : c + 0.5);
}

// The file name part of a path ("C:\\g\\media\\maps.upak" -> "maps.upak").
inline std::string BaseName(const std::string& path) {
    size_t at = path.find_last_of("\\/");
    return at == std::string::npos ? path : path.substr(at + 1);
}

// A window name that is one of the game's loading screens (ui_core/loadingscreen, ui_core/loadingscreenmainmenu,
// ui_core/loadingscreen_white, ui_core/loadingscreen_loadgame, ui_dlc/dlc_loadingscreen).
// The Sleep / wait import hooks time the game's calls only while a load (or the startup) is followed, or the CPU probe
// lists the call sites; outside loads that bookkeeping served nobody (~90,000 calls a second in gameplay).
inline bool TimeCalls(bool loadOn, bool startupOn, bool probe) { return loadOn || startupOn || probe; }

inline bool IsLoadingScreen(const std::string& window) { return window.find("loadingscreen") != std::string::npos; }
// The title screens: the start screen ("press any key", ui_shell/startmenu*) and the main menu (ui_shell/mainmenu).
inline bool IsTitleScreen(const std::string& window) {
    return window.rfind("ui_shell/startmenu", 0) == 0 || window.rfind("ui_shell/mainmenu", 0) == 0;
}

// Loads that belong to getting from the title into the game: the save loaded behind the main menu (after the save
// list's pick) and Continue.
inline bool IsTitleLoadKind(const std::string& kind) {
    return kind.rfind("save load at the title", 0) == 0 || kind.rfind("Continue (title to game)", 0) == 0;
}

}  // namespace loadtimeslogic
