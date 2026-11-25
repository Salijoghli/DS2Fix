#include "log.h"

#include <windows.h>
#include <cstdio>
#include <mutex>

namespace logger {
static FILE* g_file = nullptr;
static std::mutex g_mutex;

void Init(const std::wstring& path) {
    _wfopen_s(&g_file, path.c_str(), L"w");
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
