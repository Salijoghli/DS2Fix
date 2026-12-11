// "Other software in the game" for the problem report (see softwarelogic.h): DLLs and ASI plugins in the game folder
// named from their version resource or content, overlays and hooks loaded into the game, overlay programs running.
// Runs on the report's worker thread (reads a few files, takes a process snapshot); nothing is cached.

#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

#include "diag/diag.h"
#include "diag/internal.h"
#include "fixes/renderer.h"
#include "softwarelogic.h"

namespace diag {
namespace {
namespace sl = softwarelogic;

std::string LowerName(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 0x80 ? static_cast<char>(towlower(c)) : '?';
    return s;
}

// The file's version resource, read as data (no code of it runs). False if it has none.
bool ReadVersion(const std::wstring& path, sl::VersionInfo& vi) {
    HMODULE h = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!h) return false;
    bool ok = false;
    if (HRSRC r = FindResourceW(h, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(16)))  // RT_VERSION
        if (HGLOBAL g = LoadResource(h, r))
            if (const void* p = LockResource(g)) ok = sl::ParseVersion(static_cast<const uint8_t*>(p), SizeofResource(h, r), vi);
    FreeLibrary(h);
    return ok;
}

// A known product's marker in the file's first 48 MB.
const sl::Product* ScanFile(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return nullptr;
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    std::vector<uint8_t> d(static_cast<size_t>(std::min<LONGLONG>(size.QuadPart, 48ll << 20)));
    DWORD got = 0;
    bool ok = d.empty() || ReadFile(f, d.data(), static_cast<DWORD>(d.size()), &got, nullptr);
    CloseHandle(f);
    if (!ok) return nullptr;
    d.resize(got);
    return sl::ScanContent(d.data(), d.size());
}

sl::Identity IdentifyFile(const std::wstring& path, sl::VersionInfo* out = nullptr) {
    sl::VersionInfo vi;
    ReadVersion(path, vi);
    if (out) *out = vi;
    std::string hay = sl::LowerStr(vi.product + " " + vi.description + " " + vi.company + " " + vi.originalName + " " +
                                   vi.internalName);
    const sl::Product* content = sl::FindProduct(hay) ? nullptr : ScanFile(path);
    return sl::Identify(vi, content);
}

std::vector<std::wstring> Files(const std::wstring& pattern) {
    std::vector<std::wstring> v;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) v.push_back(fd.cFileName);
    while (FindNextFileW(h, &fd));
    FindClose(h);
    return v;
}

std::wstring OwnPath() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&OwnPath), &self);
    wchar_t p[MAX_PATH]{};
    GetModuleFileNameW(self, p, MAX_PATH);
    return p;
}

bool StartsWithI(const std::wstring& s, const std::wstring& pre) {
    return !pre.empty() && s.size() >= pre.size() && _wcsnicmp(s.c_str(), pre.c_str(), pre.size()) == 0;
}
}  // namespace

std::vector<std::string> OtherSoftwareLines() {
    sl::Found found;
    const std::wstring dir = GameDir(), self = OwnPath();
    const bool steamOrig = GetFileAttributesW((dir + L"steam_api64_o.dll").c_str()) != INVALID_FILE_ATTRIBUTES;

    // The game folder (and the usual ASI plugin folders).
    std::vector<std::wstring> names;
    for (auto& n : Files(dir + L"*.dll")) names.push_back(n);
    for (auto& n : Files(dir + L"*.asi")) names.push_back(n);
    for (const wchar_t* sub : {L"scripts\\", L"plugins\\"})
        for (auto& n : Files(dir + sub + L"*.asi")) names.push_back(std::wstring(sub) + n);
    std::sort(names.begin(), names.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    for (auto& n : names) {
        std::wstring path = dir + n;
        std::string lower = LowerName(n);
        if (sl::GameOwnFile(lower) || _wcsicmp(path.c_str(), self.c_str()) == 0 || lower == "steam_api64_o.dll") continue;
        sl::VersionInfo vi;
        sl::Identity id = IdentifyFile(path, &vi);
        if (lower == "steam_api64.dll" && !steamOrig && sl::IsValve(vi) && !id.known) continue;  // Steam's own
        found.files.push_back({Utf8(n), id, sl::FileRole(lower, steamOrig), false});
    }

    // DS2Fix's own DXVK (Vulkan renderer), when in use.
    if (fixes::renderer::GetStatus().dxvkLoaded) {
        sl::Identity id = IdentifyFile(dir + L"DS2Fix\\dxvk\\d3d9.dll");
        id.name += " (DS2Fix's Vulkan renderer, [Graphics] Renderer = Vulkan)";
        found.files.push_back({"DS2Fix\\dxvk\\d3d9.dll", id, "", true});
    }

    // Loaded modules: overlays and graphics injectors outside the game folder (those in it are listed above).
    HMODULE mods[1024];
    DWORD need = 0;
    if (EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need)) {
        for (DWORD i = 0; i < std::min<DWORD>(need / sizeof(HMODULE), 1024); ++i) {
            wchar_t p[MAX_PATH]{};
            if (!GetModuleFileNameExW(GetCurrentProcess(), mods[i], p, MAX_PATH)) continue;
            std::wstring path = p, file = path.substr(path.find_last_of(L"\\/") + 1);
            const sl::Known* k = sl::FindModule(LowerName(file));
            if (!k || k->kind == sl::Kind::Driver) continue;
            std::wstring folder = path.substr(0, path.size() - file.size());
            if (_wcsicmp(folder.c_str(), dir.c_str()) == 0 || StartsWithI(path, dir + L"DS2Fix\\")) continue;
            std::string what = std::string(k->name) + " (" + Utf8(file) + ")";
            sl::AddUnique(k->kind == sl::Kind::Injector ? found.injectors : found.overlays, what);
        }
    }

    // Overlay programs running alongside (only names from the fixed list are kept).
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe{sizeof pe};
        for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe))
            if (const char* name = sl::FindProcess(LowerName(pe.szExeFile))) sl::AddUnique(found.running, name);
        CloseHandle(snap);
    }
    return sl::BlockLines(found);
}
}  // namespace diag
