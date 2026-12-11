#include "buildcheck.h"

#include <windows.h>

#include <atomic>
#include <cwctype>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <vector>

#include "diag/diag.h"
#include "log.h"
#include "menu/menu.h"

namespace buildcheck {
namespace {
std::atomic<uint64_t> g_size{0};
std::atomic<uint32_t> g_stamp{0};
std::atomic<Mask> g_marked{0};
std::atomic<bool> g_toastDone{false};

// The patterns missing in the publicbeta player report (2026-12-11).
constexpr const char* kReportMissing[] = {
    "appearance.loadRequest",  "arena.spawnStep",        "cheats.creatureApplyDamage", "cheats.inventoryAdd",
    "cheats.itemCreate",       "cheats.objectiveLookup", "cheats.playerClassRef",      "cheats.questLookup",
    "damagenumbers._parent",   "damagenumbers.value",    "gear.classIsAName",          "itemhelp.localize",
    "rename.nameAssign",       "resolution.startup",     "sacrificefire.eventRaise",   "script.callArgs"};

struct Sim {
    bool on = false;
    std::set<std::string> missing;
    std::string branch = "publicbeta";  // "branch=<name>" in the file
};

const Sim& GetSim() {
    static const Sim sim = [] {
        Sim s;
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring path(exe);
        path = path.substr(0, path.find_last_of(L"\\/") + 1) + L"DS2Fix_buildtest";
        std::ifstream f(path);
        if (!f) return s;
        s.on = true;
        std::stringstream ss;
        ss << f.rdbuf();
        std::string text = ss.str();
        for (char& c : text)
            if (c == ',' || c == ';') c = ' ';
        std::istringstream words(text);
        for (std::string w; words >> w;) {
            if (w.rfind("branch=", 0) == 0)
                s.branch = SafeToken(w.substr(7));
            else
                s.missing.insert(w);
        }
        if (s.missing.empty())
            for (const char* n : kReportMissing) s.missing.insert(n);
        return s;
    }();
    return sim;
}

std::wstring ExePath() {
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    return exe;
}

// <library>\steamapps\appmanifest_388410.acf for an exe in <library>\steamapps\common\<game>\.
SteamBranch ReadBranch() {
    std::wstring exe = ExePath(), low = exe;
    for (auto& c : low) c = static_cast<wchar_t>(towlower(c));
    size_t at = low.rfind(L"\\steamapps\\common\\");
    if (at == std::wstring::npos) return {};
    std::ifstream f(exe.substr(0, at) + L"\\steamapps\\appmanifest_388410.acf", std::ios::binary);
    if (!f) return {};
    std::stringstream ss;
    ss << f.rdbuf();
    return ParseManifest(ss.str());
}

std::string ReadFileVersion() {
    std::wstring exe = ExePath();
    DWORD handle = 0, size = GetFileVersionInfoSizeW(exe.c_str(), &handle);
    if (!size) return {};
    std::vector<char> data(size);
    if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data())) return {};
    VS_FIXEDFILEINFO* fi = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&fi), &len) || !fi || len < sizeof *fi) return {};
    return std::to_string(HIWORD(fi->dwFileVersionMS)) + "." + std::to_string(LOWORD(fi->dwFileVersionMS)) + "." +
           std::to_string(HIWORD(fi->dwFileVersionLS)) + "." + std::to_string(LOWORD(fi->dwFileVersionLS));
}

std::mutex g_cacheMx;
ULONGLONG g_cacheAt = 0;
Mask g_cacheMissing = 0;
size_t g_cacheCount = 0;

Mask MissingMask(size_t* count = nullptr) {
    std::lock_guard lk(g_cacheMx);
    ULONGLONG now = GetTickCount64();
    if (!g_cacheAt || now - g_cacheAt > 1000) {  // the rows ask every refresh; the set only grows during startup
        auto st = diag::GetPatchStats();
        g_cacheMissing = FromMissing(st.missing);
        g_cacheCount = st.missing.size();
        g_cacheAt = now;
    }
    if (count) *count = g_cacheCount;
    return g_cacheMissing;
}
}  // namespace

// Read on first use (not in DllMain): the menus, the report, the log line after the patch summary.
const SteamBranch& Branch() {
    static const SteamBranch b = [] {
        SteamBranch r = ReadBranch();
        if (Simulated()) {
            r.manifest = true;
            r.selected = r.mounted = GetSim().branch;
        }
        return r;
    }();
    return b;
}

const std::string& FileVersion() {
    static const std::string v = ReadFileVersion();
    return v;
}

void SetExe(uint64_t size, uint32_t stamp) {
    g_size = size;
    g_stamp = stamp;
}

void LogSimulation() {
    if (Simulated())
        logger::Warn("BuildCheck: TEST (DS2Fix_buildtest): pretending the exe is Steam's publicbeta branch, {} patterns "
                     "reported missing",
                     GetSim().missing.size());
}

Build GetBuild() { return Simulated() ? Build::PublicBeta : Classify(g_size, g_stamp); }
bool Simulated() { return GetSim().on; }
bool SimulateMissing(const char* name) { return name && GetSim().on && GetSim().missing.count(name); }

void MarkOff(Feature f) { g_marked |= Bit(f); }

Mask Off() { return MissingMask() | g_marked.load(); }

bool NoticeActive() { return NoticeNeeded(GetBuild(), Off()); }
std::string NoticeText() { return Notice(GetBuild(), Off(), Branch()); }

std::string ReportText() {
    size_t n = 0;
    Mask m = MissingMask(&n) | g_marked.load();
    return ReportLine(GetBuild(), FileVersion(), g_size, g_stamp, m, n);
}

std::string BranchText() { return BranchLine(GetBuild(), Branch()); }

bool RowUnavailable(const wchar_t* section, const wchar_t* key) { return RowOff(Off(), section, key); }

void ToastOnce() {
    if (!NoticeActive() || g_toastDone.exchange(true)) return;
    menu::Notify(Toast(GetBuild(), Branch()), 12);
    logger::Info("BuildCheck: told the player (toast): {}", NoticeText());
}

void ShowNotice() { menu::Notify(Wrap("DS2Fix: " + NoticeText(), 90), 20); }
}  // namespace buildcheck
