#include "config.h"

#include <windows.h>
#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <atomic>
#include <format>
#include <mutex>
#include <string>
#include <string_view>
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
    bool weak = false;  // from a MemoryWrites write: a real write of the key drops it
};
std::mutex g_overrideMutex;
std::vector<Override> g_overrides;
std::atomic<bool> g_haveOverrides{false};  // keeps the normal path to a single load
thread_local int t_memoryWrites = 0;        // MemoryWrites objects alive on this thread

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

static void PutOverride(const wchar_t* section, const wchar_t* key, const std::wstring& value, bool weak) {
    std::lock_guard lock(g_overrideMutex);
    for (auto& o : g_overrides)
        if (_wcsicmp(o.section.c_str(), section) == 0 && _wcsicmp(o.key.c_str(), key) == 0) {
            o.value = value;
            o.weak = weak;
            return;
        }
    g_overrides.push_back({section, key, value, weak});
    g_haveOverrides.store(true, std::memory_order_release);
}

void SetOverride(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
    PutOverride(section, key, value, false);
}

MemoryWrites::MemoryWrites() { ++t_memoryWrites; }
MemoryWrites::~MemoryWrites() { --t_memoryWrites; }

// A real write of a key: a MemoryWrites value of it no longer counts (the player's change wins).
static void DropWeakOverride(const wchar_t* section, const wchar_t* key) {
    if (!g_haveOverrides.load(std::memory_order_acquire)) return;
    std::lock_guard lock(g_overrideMutex);
    for (size_t i = 0; i < g_overrides.size(); ++i)
        if (g_overrides[i].weak && _wcsicmp(g_overrides[i].section.c_str(), section) == 0 &&
            _wcsicmp(g_overrides[i].key.c_str(), key) == 0) {
            g_overrides.erase(g_overrides.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    g_haveOverrides.store(!g_overrides.empty(), std::memory_order_release);
}

void ClearOverrides() {
    std::lock_guard lock(g_overrideMutex);
    g_overrides.clear();
    g_haveOverrides.store(false, std::memory_order_release);
}

void ClearOverride(const wchar_t* section, const wchar_t* key) {
    std::lock_guard lock(g_overrideMutex);
    for (size_t i = 0; i < g_overrides.size(); ++i)
        if (_wcsicmp(g_overrides[i].section.c_str(), section) == 0 && _wcsicmp(g_overrides[i].key.c_str(), key) == 0) {
            g_overrides.erase(g_overrides.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    g_haveOverrides.store(!g_overrides.empty(), std::memory_order_release);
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
    {L"Escape", VK_ESCAPE},      {L"CapsLock", VK_CAPITAL},   {L"Pause", VK_PAUSE},
    {L"ScrollLock", VK_SCROLL},  {L"NumLock", VK_NUMLOCK},    {L"Comma", VK_OEM_COMMA},
    {L"Period", VK_OEM_PERIOD},  {L"Slash", VK_OEM_2},        {L"Backquote", VK_OEM_3},
    {L"Semicolon", VK_OEM_1},    {L"Quote", VK_OEM_7},        {L"Backslash", VK_OEM_5},
    {L"LeftWindows", VK_LWIN},   {L"RightWindows", VK_RWIN},  {L"Apps", VK_APPS},
};

// How the menus show a key (KeyLabel), where it differs from its ini name.
constexpr NamedKey kKeyLabels[] = {
    {L"Page Up", VK_PRIOR},          {L"Page Down", VK_NEXT},           {L"Numpad +", VK_ADD},
    {L"Numpad -", VK_SUBTRACT},      {L"Numpad *", VK_MULTIPLY},        {L"Numpad /", VK_DIVIDE},
    {L"Numpad .", VK_DECIMAL},       {L"-", VK_OEM_MINUS},              {L"=", VK_OEM_PLUS},
    {L"[", VK_OEM_4},                {L"]", VK_OEM_6},                  {L"Middle mouse", VK_MBUTTON},
    {L"Mouse 4", VK_XBUTTON1},       {L"Mouse 5", VK_XBUTTON2},         {L"Caps Lock", VK_CAPITAL},
    {L"Scroll Lock", VK_SCROLL},     {L"Num Lock", VK_NUMLOCK},         {L",", VK_OEM_COMMA},
    {L".", VK_OEM_PERIOD},           {L"/", VK_OEM_2},                  {L"`", VK_OEM_3},
    {L";", VK_OEM_1},                {L"'", VK_OEM_7},                  {L"\\", VK_OEM_5},
    {L"Left Windows", VK_LWIN},      {L"Right Windows", VK_RWIN},       {L"Menu key", VK_APPS},
    {L"Print Screen", VK_SNAPSHOT},  {L"Alt", VK_MENU},                 {L"Shift", VK_SHIFT},
    {L"Ctrl", VK_CONTROL},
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

bool KeyBindable(int vk) {
    switch (vk) {
        case VK_LWIN: case VK_RWIN: case VK_APPS:   // Windows' own (Start menu, Win+... shortcuts, context menu)
        case VK_MENU: case VK_LMENU: case VK_RMENU:  // Alt (Alt+Tab, Alt+F4, Alt+Enter)
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        case VK_LBUTTON: case VK_RBUTTON:
            return false;
        default: return vk > 0 && vk < 256;
    }
}

int GetKey(const wchar_t* section, const wchar_t* key, int def) {
    auto s = GetString(section, key);
    if (s.empty()) return def;
    if (auto vk = ParseKey(s)) {
        if (KeyBindable(*vk)) return *vk;
        // A Windows / Alt / modifier key (caught by accident in a key row): never a DS2Fix key. Logged once per key.
        static std::mutex m;
        static std::vector<std::wstring> logged;
        std::lock_guard lock(m);
        std::wstring id = std::wstring(section) + L"." + key;
        if (std::find(logged.begin(), logged.end(), id) == logged.end()) {
            logged.push_back(id);
            logger::Info("Config: [{}] {} = {} ({}) can't be a DS2Fix key (Windows and Alt keys belong to Windows), "
                         "using {}",
                         Narrow(section), Narrow(key), Narrow(s), Narrow(KeyLabel(*vk)),
                         def ? Narrow(KeyLabel(def)) : std::string("none"));
        }
        return def;
    }
    Warn(section, key, s, "see the key names listed in the ini");
    return def;
}

// Writes a value keeping the file's formatting: an existing "Key = value ; comment" line keeps its spacing and comment
// and only the value changes (WritePrivateProfileString would rewrite it as "Key =value"). A missing key, a UTF-16
// file or a non-ASCII value go through WritePrivateProfileString (which adds the key to its section).
static std::mutex g_writeMutex;

static void WriteValue(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
    if (t_memoryWrites > 0) return PutOverride(section, key, value, true);
    DropWeakOverride(section, key);
    std::lock_guard lock(g_writeMutex);
    bool ascii = true;
    for (wchar_t c : value) ascii &= c >= 32 && c < 127;
    std::string text;
    if (ascii) {
        HANDLE f = CreateFileW(g_ini.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER size{};
            if (GetFileSizeEx(f, &size) && size.QuadPart < (1 << 22)) {
                text.resize(static_cast<size_t>(size.QuadPart));
                DWORD got = 0;
                if (!ReadFile(f, text.data(), static_cast<DWORD>(text.size()), &got, nullptr) || got != text.size())
                    text.clear();
            }
            CloseHandle(f);
        }
    }
    bool utf16 = text.size() >= 2 && static_cast<unsigned char>(text[0]) == 0xFF &&
                 static_cast<unsigned char>(text[1]) == 0xFE;
    if (!text.empty() && !utf16) {
        auto trim = [](std::string_view v) {
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1);
            while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.remove_suffix(1);
            return v;
        };
        auto iequals = [](std::string_view a, const wchar_t* b) {
            size_t n = std::wcslen(b);
            if (a.size() != n) return false;
            for (size_t i = 0; i < n; ++i)
                if (std::towlower(static_cast<unsigned char>(a[i])) != std::towlower(b[i])) return false;
            return true;
        };
        bool inSection = false;
        size_t pos = 0;
        while (pos < text.size()) {
            size_t end = text.find('\n', pos);
            if (end == std::string::npos) end = text.size();
            std::string_view line(text.data() + pos, end - pos);
            std::string_view t = trim(line);
            if (!t.empty() && t.front() == '[') {
                size_t close = t.find(']');
                inSection = close != std::string_view::npos && iequals(trim(t.substr(1, close - 1)), section);
            } else if (inSection && !t.empty() && t.front() != ';' && t.front() != '#') {
                size_t eq = line.find('=');
                if (eq != std::string_view::npos && iequals(trim(line.substr(0, eq)), key)) {
                    // Value: after '=' and its spaces, up to the comment's spaces (or the line end / its \r).
                    size_t v0 = eq + 1;
                    while (v0 < line.size() && (line[v0] == ' ' || line[v0] == '\t')) ++v0;
                    size_t v1 = line.find(';', v0);
                    if (v1 == std::string_view::npos) v1 = line.size();
                    while (v1 > v0 && (line[v1 - 1] == ' ' || line[v1 - 1] == '\t' || line[v1 - 1] == '\r')) --v1;
                    std::string narrow(value.begin(), value.end());
                    if (line.substr(v0, v1 - v0) == narrow) return;  // unchanged
                    text.replace(pos + v0, v1 - v0, narrow);
                    HANDLE f = CreateFileW(g_ini.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                                           FILE_ATTRIBUTE_NORMAL, nullptr);
                    DWORD put = 0;
                    bool ok = f != INVALID_HANDLE_VALUE &&
                              WriteFile(f, text.data(), static_cast<DWORD>(text.size()), &put, nullptr) &&
                              put == text.size();
                    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
                    if (ok) return;
                    logger::Info("Config: writing [{}] {} in place failed, writing it the Windows way", Narrow(section),
                                 Narrow(key));
                    break;
                }
            }
            pos = end + 1;
        }
    }
    WritePrivateProfileStringW(section, key, value.c_str(), g_ini.c_str());
}

void SetFloat(const wchar_t* section, const wchar_t* key, float value) {
    std::wstring v = std::format(L"{:.3f}", value);
    while (v.size() > 1 && v.back() == L'0' && v[v.size() - 2] != L'.') v.pop_back();  // 1.250 -> 1.25, 1.000 -> 1.0
    WriteValue(section, key, v);
}

void SetBool(const wchar_t* section, const wchar_t* key, bool value) { WriteValue(section, key, value ? L"1" : L"0"); }

void SetInt(const wchar_t* section, const wchar_t* key, int value) { WriteValue(section, key, std::to_wstring(value)); }

void SetString(const wchar_t* section, const wchar_t* key, const std::wstring& value) {
    WriteValue(section, key, value);
}

void RemoveKey(const wchar_t* section, const wchar_t* key) {
    if (t_memoryWrites > 0) return PutOverride(section, key, L"", true);  // empty reads as missing: the default
    DropWeakOverride(section, key);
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

std::wstring KeyLabel(int vk) {
    if (vk <= 0) return L"None";
    for (auto& k : kKeyLabels)
        if (k.vk == vk) return k.name;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return L"Numpad " + std::to_wstring(vk - VK_NUMPAD0);
    std::wstring name = KeyName(vk);
    if (name.size() < 2 || name[0] != L'0') return name;  // a named key
    // No name of ours: Windows' name for the key on this keyboard layout, else "Key 0x..".
    if (UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC)) {
        wchar_t buf[64] = {};
        if (GetKeyNameTextW(static_cast<LONG>(scan << 16), buf, 64) > 0) return buf;
    }
    return L"Key " + name;
}
}  // namespace config
