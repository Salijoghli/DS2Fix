#include "config.h"

#include <windows.h>
#include <cwchar>
#include <format>

namespace config {
static std::wstring g_ini;

void Init(const std::wstring& iniPath) { g_ini = iniPath; }

static std::wstring GetString(const wchar_t* section, const wchar_t* key) {
    wchar_t buf[256]{};
    GetPrivateProfileStringW(section, key, L"", buf, 256, g_ini.c_str());
    // strip inline comments
    if (auto* c = std::wcschr(buf, L';')) *c = 0;
    std::wstring s(buf);
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    return s;
}

bool GetBool(const wchar_t* section, const wchar_t* key, bool def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    return s == L"1" || _wcsicmp(s.c_str(), L"true") == 0 || _wcsicmp(s.c_str(), L"on") == 0;
}

float GetFloat(const wchar_t* section, const wchar_t* key, float def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    return static_cast<float>(_wtof(s.c_str()));
}

int GetKey(const wchar_t* section, const wchar_t* key, int def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    return static_cast<int>(std::wcstol(s.c_str(), nullptr, 0));
}

void SetFloat(const wchar_t* section, const wchar_t* key, float value) {
    WritePrivateProfileStringW(section, key, std::format(L"{:.3f}", value).c_str(), g_ini.c_str());
}
}  // namespace config
