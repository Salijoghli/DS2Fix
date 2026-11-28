#include "config.h"

#include <windows.h>
#include <cwchar>
#include <cwctype>
#include <atomic>
#include <format>
#include <mutex>
#include <vector>

#include "log.h"

namespace config {
static std::wstring g_ini;

void Init(const std::wstring& iniPath) { g_ini = iniPath; }

static std::string Narrow(const std::wstring& s) {
    std::string out;
    for (wchar_t c : s) out += (c < 128) ? static_cast<char>(c) : '?';
    return out;
}

static void Warn(const wchar_t* section, const wchar_t* key, const std::wstring& value, const char* expected) {
    logger::Info("Config: [{}] {} = \"{}\" is not valid ({}), using the default", Narrow(section), Narrow(key),
                 Narrow(value), expected);
}

namespace {
struct Override {
    std::wstring section, key, value;
};
std::mutex g_overrideMutex;
std::vector<Override> g_overrides;
std::atomic<bool> g_haveOverrides{false};  // keeps the normal path to a single load

bool FindOverride(const wchar_t* section, const wchar_t* key, std::wstring& out) {
    if (!g_haveOverrides.load(std::memory_order_acquire)) return false;
    std::lock_guard lock(g_overrideMutex);
    for (auto& o : g_overrides)
        if (_wcsicmp(o.section.c_str(), section) == 0 && _wcsicmp(o.key.c_str(), key) == 0) {
            out = o.value;
            return true;
        }
    return false;
}
}  // namespace

void SetOverride(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
    std::lock_guard lock(g_overrideMutex);
    for (auto& o : g_overrides)
        if (_wcsicmp(o.section.c_str(), section) == 0 && _wcsicmp(o.key.c_str(), key) == 0) {
            o.value = value;
            return;
        }
    g_overrides.push_back({section, key, value});
    g_haveOverrides.store(true, std::memory_order_release);
}

void ClearOverrides() {
    std::lock_guard lock(g_overrideMutex);
    g_overrides.clear();
    g_haveOverrides.store(false, std::memory_order_release);
}

std::wstring GetString(const wchar_t* section, const wchar_t* key) {
    if (std::wstring o; FindOverride(section, key, o)) return o;
    wchar_t buf[256]{};
    GetPrivateProfileStringW(section, key, L"", buf, 256, g_ini.c_str());
    if (auto* c = std::wcschr(buf, L';')) *c = 0;  // inline comment
    std::wstring s(buf);
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    return s;
}

static bool IEquals(const std::wstring& a, const wchar_t* b) { return _wcsicmp(a.c_str(), b) == 0; }

bool GetBool(const wchar_t* section, const wchar_t* key, bool def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    if (s == L"1" || IEquals(s, L"true") || IEquals(s, L"on") || IEquals(s, L"yes")) return true;
    if (s == L"0" || IEquals(s, L"false") || IEquals(s, L"off") || IEquals(s, L"no")) return false;
    Warn(section, key, s, "use 1 or 0");
    return def;
}

float GetFloat(const wchar_t* section, const wchar_t* key, float def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    wchar_t* end = nullptr;
    double v = std::wcstod(s.c_str(), &end);
    if (end == s.c_str() || *end != 0) {
        Warn(section, key, s, "expected a number like 1.5");
        return def;
    }
    return static_cast<float>(v);
}

int GetInt(const wchar_t* section, const wchar_t* key, int def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    wchar_t* end = nullptr;
    long v = std::wcstol(s.c_str(), &end, 0);
    if (end == s.c_str() || *end != 0) {
        Warn(section, key, s, "expected a whole number");
        return def;
    }
    return static_cast<int>(v);
}

namespace {
struct NamedKey {
    const wchar_t* name;
    int vk;
};
constexpr NamedKey kKeyNames[] = {
    {L"PageUp", VK_PRIOR},       {L"PageDown", VK_NEXT},      {L"Home", VK_HOME},
    {L"End", VK_END},            {L"Insert", VK_INSERT},      {L"Delete", VK_DELETE},
    {L"Backspace", VK_BACK},     {L"Tab", VK_TAB},            {L"Enter", VK_RETURN},
    {L"Space", VK_SPACE},        {L"Up", VK_UP},              {L"Down", VK_DOWN},
    {L"Left", VK_LEFT},          {L"Right", VK_RIGHT},        {L"NumpadPlus", VK_ADD},
    {L"NumpadMinus", VK_SUBTRACT}, {L"NumpadMultiply", VK_MULTIPLY}, {L"NumpadDivide", VK_DIVIDE},
    {L"NumpadDecimal", VK_DECIMAL}, {L"Minus", VK_OEM_MINUS}, {L"Plus", VK_OEM_PLUS},
    {L"Equals", VK_OEM_PLUS},    {L"LeftBracket", VK_OEM_4},  {L"RightBracket", VK_OEM_6},
    {L"MouseMiddle", VK_MBUTTON}, {L"Mouse4", VK_XBUTTON1},   {L"Mouse5", VK_XBUTTON2},
};
}  // namespace

std::optional<int> ParseKey(const std::wstring& s) {
    if (s.empty()) return std::nullopt;
    for (auto& k : kKeyNames)
        if (IEquals(s, k.name)) return k.vk;
    if (s.size() == 1 && iswalnum(s[0])) return static_cast<int>(towupper(s[0]));  // A-Z, 0-9
    if ((s[0] == L'F' || s[0] == L'f') && s.size() <= 3) {
        int n = _wtoi(s.c_str() + 1);
        if (n >= 1 && n <= 24 && std::to_wstring(n) == s.substr(1)) return VK_F1 + n - 1;
    }
    if (s.size() == 7 && _wcsnicmp(s.c_str(), L"Numpad", 6) == 0 && iswdigit(s[6])) return VK_NUMPAD0 + (s[6] - L'0');
    if (s.size() > 2 && s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {  // raw virtual-key code
        wchar_t* end = nullptr;
        long v = std::wcstol(s.c_str(), &end, 16);
        if (*end == 0 && v > 0 && v < 256) return static_cast<int>(v);
    }
    return std::nullopt;
}

int GetKey(const wchar_t* section, const wchar_t* key, int def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    if (auto vk = ParseKey(s)) return *vk;
    Warn(section, key, s, "see the key names listed in the ini");
    return def;
}

void SetFloat(const wchar_t* section, const wchar_t* key, float value) {
    std::wstring v = std::format(L"{:.3f}", value);
    while (v.size() > 1 && v.back() == L'0' && v[v.size() - 2] != L'.') v.pop_back();  // 1.250 -> 1.25, 1.000 -> 1.0
    WritePrivateProfileStringW(section, key, v.c_str(), g_ini.c_str());
}

void SetBool(const wchar_t* section, const wchar_t* key, bool value) {
    WritePrivateProfileStringW(section, key, value ? L"1" : L"0", g_ini.c_str());
}

void SetInt(const wchar_t* section, const wchar_t* key, int value) {
    WritePrivateProfileStringW(section, key, std::to_wstring(value).c_str(), g_ini.c_str());
}

void SetString(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
    WritePrivateProfileStringW(section, key, value.c_str(), g_ini.c_str());
}

void RemoveKey(const wchar_t* section, const wchar_t* key) {
    WritePrivateProfileStringW(section, key, nullptr, g_ini.c_str());
}

void SetKey(const wchar_t* section, const wchar_t* key, int vk) { SetString(section, key, KeyName(vk)); }

std::wstring KeyName(int vk) {
    if (vk <= 0) return L"";
    for (auto& k : kKeyNames)
        if (k.vk == vk) return k.name;
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::wstring(1, static_cast<wchar_t>(vk));
    if (vk >= VK_F1 && vk <= VK_F24) return L"F" + std::to_wstring(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return L"Numpad" + std::to_wstring(vk - VK_NUMPAD0);
    return std::format(L"{:#04x}", vk);
}
}  // namespace config
