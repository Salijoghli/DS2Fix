#include "log.h"

#include <windows.h>
#include <io.h>
#include <share.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>

#include "diaglogic.h"

// The logger's statics are built before and destroyed after every other file's (the library init segment), so
// static destructors elsewhere can still log and ExitMarker below writes the last line of a clean exit.
#pragma warning(disable : 4073)
#pragma init_seg(lib)

namespace logger {
static FILE* g_file = nullptr;
static std::wstring g_path;
// Timed: a writer never waits forever (a thread that died or froze holding the lock must not block the crash handler,
// the watchdog or the exit summary).
static std::timed_mutex g_mutex;
static std::atomic<bool> g_verbose{false};
static int g_lastDay = -1;
static Counts g_counts;
constexpr size_t kFirst = 5;

void Init(const std::wstring& path) {
    g_path = path;
    std::wstring stem = path, ext;
    if (auto dot = path.find_last_of(L'.'); dot != std::wstring::npos && dot > path.find_last_of(L"\\/") + 0)
        stem = path.substr(0, dot), ext = path.substr(dot);
    auto plan = diaglogic::RotationPlan(stem, ext, diaglogic::kKeepLogs);
    DeleteFileW(plan.remove.c_str());
    for (auto& [from, to] : plan.renames) MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
    // Deny writes only, so the log can be read (Notepad, tail) while the game is running.
    g_file = _wfsopen(path.c_str(), L"w", _SH_DENYWR);
}

std::wstring Path() { return g_path; }

std::string detail::VFormat(std::string_view fmt, std::format_args args) { return std::vformat(fmt, args); }

static bool Lock(std::unique_lock<std::timed_mutex>& lock) {
    lock = std::unique_lock(g_mutex, std::defer_lock);
    return lock.try_lock_for(std::chrono::seconds(2));
}

void Commit() {
    std::unique_lock<std::timed_mutex> lock;
    if (!Lock(lock) || !g_file) return;
    std::fflush(g_file);
    FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(g_file))));
}

void Log(Level level, const std::string& text) {
    std::string line = level == Level::Warning ? "WARNING: " + text : level == Level::Error ? "ERROR: " + text : text;
    diaglogic::Level kind = level == Level::Plain     ? diaglogic::Level::Info
                            : level == Level::Warning ? diaglogic::Level::Warning
                            : level == Level::Error   ? diaglogic::Level::Error
                                                      : diaglogic::Classify(line);
    std::unique_lock<std::timed_mutex> lock;
    if (!Lock(lock) || !g_file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    if (t.wDay != g_lastDay) {
        if (g_lastDay >= 0)
            std::fprintf(g_file, "[%02d:%02d:%02d.%03d] ---- %04d-%02d-%02d ----\n", t.wHour, t.wMinute, t.wSecond,
                         t.wMilliseconds, t.wYear, t.wMonth, t.wDay);
        g_lastDay = t.wDay;
    }
    char stamp[24];
    std::snprintf(stamp, sizeof stamp, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    std::fprintf(g_file, "%s%s\n", stamp, line.c_str());
    std::fflush(g_file);
    if (kind == diaglogic::Level::Info) return;
    auto& n = kind == diaglogic::Level::Error ? g_counts.errors : g_counts.warnings;
    auto& first = kind == diaglogic::Level::Error ? g_counts.firstErrors : g_counts.firstWarnings;
    ++n;
    if (first.size() < kFirst) first.push_back(stamp + line.substr(0, 300));
    FlushFileBuffers(reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(g_file))));
}

void WriteRaw(const std::string& line) {
    std::unique_lock<std::timed_mutex> lock;
    if (!Lock(lock) || !g_file) return;
    if (g_lastDay < 0) {
        SYSTEMTIME t;
        GetLocalTime(&t);
        g_lastDay = t.wDay;
    }
    std::fprintf(g_file, "%s\n", line.c_str());
    std::fflush(g_file);
}

void SetVerbose(bool on) { g_verbose = on; }
bool VerboseOn() { return g_verbose; }

Counts GetCounts() {
    std::unique_lock<std::timed_mutex> lock;
    if (!Lock(lock)) return {};
    return g_counts;
}

std::vector<std::string> SummaryLines() {
    Counts c = GetCounts();
    std::vector<std::string> v;
    v.push_back(std::format("{} warning{}, {} error{} this run", c.warnings, c.warnings == 1 ? "" : "s", c.errors,
                            c.errors == 1 ? "" : "s"));
    for (auto& e : c.firstErrors) v.push_back("  error:   " + e);
    for (auto& w : c.firstWarnings) v.push_back("  warning: " + w);
    if (c.errors > static_cast<int>(c.firstErrors.size()) || c.warnings > static_cast<int>(c.firstWarnings.size()))
        v.push_back(std::format("  (only the first {} of each are listed)", kFirst));
    return v;
}
// Defined last, so destroyed first of this file's statics but after every other file's: DS2Fix's static teardown
// at exit (hooks put back, threads, buffers) is over without a crash. tools/exitcheck.ps1 and the smoke test check
// for it after "the game is closing".
static struct ExitMarker {
    ~ExitMarker() {
        Plain("DS2Fix: closed cleanly");
        Commit();
    }
} g_exitMarker;
}  // namespace logger
