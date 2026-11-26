#include "log.h"

#include <windows.h>
#include <share.h>
#include <cstdio>
#include <mutex>

namespace logger {
static FILE* g_file = nullptr;
static std::mutex g_mutex;

void Init(const std::wstring& path) {
    // Deny writes only, so the log can be read (Notepad, tail) while the game is running.
    g_file = _wfsopen(path.c_str(), L"w", _SH_DENYWR);
}

void Write(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (!g_file) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(g_file, "[%02d:%02d:%02d.%03d] %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, line.c_str());
    std::fflush(g_file);
}
}  // namespace logger
