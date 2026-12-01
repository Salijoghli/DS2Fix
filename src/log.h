#pragma once
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace logger {
// Opens DS2Fix.log after rotating the previous runs (DS2Fix.log -> DS2Fix.1.log ... DS2Fix.4.log, the oldest dropped),
// so the run that crashed or froze is still there after a restart.
void Init(const std::wstring& path);
std::wstring Path();  // the current log ("" before Init)

// Every line gets a "[HH:MM:SS.mmm] " time; when the date changes a "---- YYYY-MM-DD ----" line is written first.
// Each line is handed to Windows at once (it survives a crash or a freeze of the game); warnings, errors and the
// periodic health line also commit the file to disk (Commit), so they survive a system crash too.
enum class Level {
    Auto,     // Info / Write: counted as a warning when the text reports a failure (diaglogic::Classify)
    Plain,    // never counted (summary lines that mention "errors")
    Warning,  // "WARNING: " prefix
    Error,    // "ERROR: " prefix
};
void Log(Level level, const std::string& line);
inline void Write(const std::string& line) { Log(Level::Auto, line); }
// No time stamp, never counted: the header block at the top of the log.
void WriteRaw(const std::string& line);
// FlushFileBuffers: the log is on disk, not only in the system's cache. The crash handler and the watchdog call it.
void Commit();

namespace detail {
// std::vformat, compiled once in log.cpp: std::format's formatting engine is an inline function, and every file that
// formats a line would otherwise compile it again with full optimisation (about 1.5 s per file). The format string is
// still checked at compile time by std::format_string in the functions below.
std::string VFormat(std::string_view fmt, std::format_args args);
}  // namespace detail

template <class... Args>
void Info(std::format_string<Args...> fmt, Args&&... args) {
    Log(Level::Auto, detail::VFormat(fmt.get(), std::make_format_args(args...)));
}
template <class... Args>
void Plain(std::format_string<Args...> fmt, Args&&... args) {
    Log(Level::Plain, detail::VFormat(fmt.get(), std::make_format_args(args...)));
}
template <class... Args>
void Warn(std::format_string<Args...> fmt, Args&&... args) {
    Log(Level::Warning, detail::VFormat(fmt.get(), std::make_format_args(args...)));
}
template <class... Args>
void Error(std::format_string<Args...> fmt, Args&&... args) {
    Log(Level::Error, detail::VFormat(fmt.get(), std::make_format_args(args...)));
}

// [Debug] VerboseLog: chatty lines (every render target the game creates, ...) only when it is on.
void SetVerbose(bool on);
bool VerboseOn();
template <class... Args>
void Verbose(std::format_string<Args...> fmt, Args&&... args) {
    if (VerboseOn()) Log(Level::Auto, detail::VFormat(fmt.get(), std::make_format_args(args...)));
}

// Warnings and errors of this run, with the first few lines of each (time stamp included).
struct Counts {
    int warnings = 0, errors = 0;
    std::vector<std::string> firstWarnings, firstErrors;
};
Counts GetCounts();
// "3 warnings, 0 errors this run" and, below it, the first few of each (each line starts with two spaces).
std::vector<std::string> SummaryLines();
}  // namespace logger
