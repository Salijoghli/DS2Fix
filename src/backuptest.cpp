// Save backup probe (see backuptest.h).

#include "backuptest.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "fixes/savebackup.h"
#include "iat.h"
#include "log.h"
#include "savebackuplogic.h"

namespace backuptest {
namespace {
namespace sb = fixes::savebackup;
namespace sbl = savebackuplogic;

double g_delay = 0;
bool g_failed = false;

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(static_cast<size_t>(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

void Check(bool ok, const std::string& what) {
    logger::Info("BackupTest: {} {}", ok ? "ok  " : "FAIL", what);
    if (!ok) g_failed = true;
}

bool ReadAll(const std::wstring& path, std::vector<uint8_t>& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (64 << 20);
    DWORD got = 0;
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        ok = ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &got, nullptr) && got == out.size();
    }
    CloseHandle(f);
    return ok;
}

bool WriteAll(const std::wstring& path, const std::vector<uint8_t>& d) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD put = 0;
    bool ok = WriteFile(f, d.data(), static_cast<DWORD>(d.size()), &put, nullptr) && put == d.size();
    CloseHandle(f);
    return ok;
}

std::vector<std::wstring> List(const std::wstring& pattern) {
    std::vector<std::wstring> v;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern.c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do {
        if (std::wcscmp(fd.cFileName, L".") && std::wcscmp(fd.cFileName, L"..")) v.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(v.begin(), v.end());
    return v;
}

void RemoveTree(const std::wstring& dir) {
    for (auto& n : List(dir + L"\\*")) {
        std::wstring p = dir + L"\\" + n;
        if (GetFileAttributesW(p.c_str()) & FILE_ATTRIBUTE_DIRECTORY)
            RemoveTree(p);
        else
            DeleteFileW(p.c_str());
    }
    RemoveDirectoryW(dir.c_str());
}

std::wstring Documents() {
    wchar_t buf[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, buf))) return buf;
    return {};
}

// Steam Cloud folder(s) of the game: <SteamPath>\userdata\<account id>\388410\remote (read only, informational).
void LogCloud() {
    wchar_t steam[MAX_PATH]{};
    DWORD size = sizeof steam;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, steam, &size) !=
        ERROR_SUCCESS) {
        logger::Info("BackupTest: Steam path not in the registry (no Steam Cloud folder to report)");
        return;
    }
    std::wstring root = steam;
    std::replace(root.begin(), root.end(), L'/', L'\\');
    DWORD active = 0;
    size = sizeof active;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"ActiveUser", RRF_RT_REG_DWORD, nullptr,
                 &active, &size);
    std::vector<std::wstring> ids;
    if (active) ids.push_back(std::to_wstring(active));
    else ids = List(root + L"\\userdata\\*");
    for (auto& id : ids) {
        std::wstring remote = root + L"\\userdata\\" + id + L"\\388410\\remote";
        if (GetFileAttributesW(remote.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
        auto saves = List(remote + L"\\dssave*.dsav");
        logger::Info("BackupTest: Steam Cloud folder {}{}: {} save file(s)", Utf8(remote),
                     active ? " (active user)" : "", saves.size());
    }
}

// Patches Death's level byte in a save image.
std::vector<uint8_t> WithLevel(std::vector<uint8_t> d, int level) {
    d[sbl::kLevelOffset] = static_cast<uint8_t>(level);
    return d;
}

using Fopen_t = void*(__cdecl*)(const char*, const char*);
using Fwrite_t = size_t(__cdecl*)(const void*, size_t, size_t, void*);
using Fclose_t = int(__cdecl*)(void*);

DWORD WINAPI Run(LPVOID) {
    Sleep(static_cast<DWORD>(g_delay * 1000));
    logger::Info("BackupTest: start");

    // ---- armed
    auto exeFopen = reinterpret_cast<Fopen_t>(iat::Get("MSVCR120.dll", "fopen"));
    HMODULE crt = GetModuleHandleW(L"MSVCR120.dll");
    auto crtFwrite = crt ? reinterpret_cast<Fwrite_t>(GetProcAddress(crt, "fwrite")) : nullptr;
    auto crtFclose = crt ? reinterpret_cast<Fclose_t>(GetProcAddress(crt, "fclose")) : nullptr;
    auto crtFopen = crt ? reinterpret_cast<void*>(GetProcAddress(crt, "fopen")) : nullptr;
    Check(sb::Armed() && exeFopen && reinterpret_cast<void*>(exeFopen) != crtFopen,
          "armed: the exe's fopen import goes through the backup hook (hooked: " + sb::ArmedList() + ")");

    // ---- folder
    std::wstring docs = Documents();
    std::wstring game = docs + L"\\My Games\\Darksiders2";
    std::wstring real = game + L"\\DS2Fix backups";
    bool hadFolder = GetFileAttributesW(real.c_str()) != INVALID_FILE_ATTRIBUTES;
    bool made = hadFolder || CreateDirectoryW(real.c_str(), nullptr);
    std::wstring probe = real + L"\\DS2Fix_backuptest.tmp";
    bool writable = made && WriteAll(probe, {1, 2, 3}) && DeleteFileW(probe.c_str());
    Check(!docs.empty() && writable, "folder: " + Utf8(real) + (hadFolder ? " exists" : " created") + " and is writable");
    std::vector<uint8_t> source;
    std::wstring sourceName;
    for (auto& acct : List(game + L"\\*")) {
        std::wstring dir = game + L"\\" + acct;
        if (!(GetFileAttributesW(dir.c_str()) & FILE_ATTRIBUTE_DIRECTORY) || acct == L"DS2Fix backups") continue;
        auto saves = List(dir + L"\\dssave*.dsav");
        if (saves.empty()) continue;
        logger::Info("BackupTest: save folder {}: {}", Utf8(dir), saves.size());
        for (auto& s : saves) {
            std::vector<uint8_t> d;
            if (ReadAll(dir + L"\\" + s, d)) {
                logger::Info("BackupTest:   {} {} bytes, level {}", Utf8(s), d.size(), sbl::LevelOf(d.data(), d.size()));
                if (source.empty() && sbl::LevelOf(d.data(), d.size())) source = std::move(d), sourceName = s;
            }
        }
    }
    for (auto& n : List(real + L"\\dssave* *.dsav")) logger::Info("BackupTest:   existing backup \"{}\"", Utf8(n));
    LogCloud();

    // ---- routine (temp copy only)
    if (source.empty()) {
        source.assign(0x400, 0);
        const uint8_t head[] = {'D', 'S', 'A', 'V', 0, 0x0D, 0, 0, 0x80, 6};
        std::copy(std::begin(head), std::end(head), source.begin());
        sourceName = L"(minimal header)";
    }
    wchar_t tmpBuf[MAX_PATH];
    GetTempPathW(MAX_PATH, tmpBuf);
    std::wstring root = std::wstring(tmpBuf) + L"DS2Fix_backuptest";
    RemoveTree(root);
    std::wstring acct = root + L"\\Darksiders2\\1", save = acct + L"\\dssave9.dsav";
    std::wstring bdir = root + L"\\Darksiders2\\DS2Fix backups";
    CreateDirectoryW(root.c_str(), nullptr);
    CreateDirectoryW((root + L"\\Darksiders2").c_str(), nullptr);
    CreateDirectoryW(acct.c_str(), nullptr);
    logger::Info("BackupTest: routine in {} with a copy of {}", Utf8(acct), Utf8(sourceName));

    auto A = WithLevel(source, 7), B = WithLevel(source, 8), C = WithLevel(source, 9), D = WithLevel(source, 10);
    std::string pathA(save.size() * 3 + 1, '\0');
    pathA.resize(static_cast<size_t>(WideCharToMultiByte(CP_ACP, 0, save.c_str(), -1, pathA.data(),
                                                         static_cast<int>(pathA.size()), nullptr, nullptr)) - 1);
    // The game's way: fopen(path, mode) through the exe's import, MSVCR120 fwrite / fclose.
    auto gameWrite = [&](const std::vector<uint8_t>* data, const char* mode) {
        void* f = exeFopen(pathA.c_str(), mode);
        if (!f) return false;
        if (data) crtFwrite(data->data(), 1, data->size(), f);
        crtFclose(f);
        return true;
    };
    auto backups = [&] { return List(bdir + L"\\dssave9 *.dsav"); };
    auto contents = [&](const std::wstring& n) {
        std::vector<uint8_t> d;
        ReadAll(bdir + L"\\" + n, d);
        return d;
    };
    auto names = [&] {
        std::string s;
        for (auto& n : backups()) s += (s.empty() ? "\"" : ", \"") + Utf8(n) + "\"";
        return s.empty() ? std::string("none") : s;
    };

    if (exeFopen && crtFwrite && crtFclose && WriteAll(save, A)) {
        sb::SetTestOverride(1, 2);
        // 1: a save write backs up the previous contents (level 7).
        bool ok = gameWrite(&B, "wb");
        sb::WaitIdle(5000);
        auto b = backups();
        Check(ok && b.size() == 1 && contents(b[0]) == A && b[0].find(L" lvl7") != std::wstring::npos,
              "write: previous contents backed up with their level (" + names() + ")");
        Sleep(1100);  // the next backup gets another time stamp
        // 2: reading doesn't.
        gameWrite(nullptr, "rb");
        sb::WaitIdle(5000);
        Check(backups().size() == 1, "read: no backup");
        // 3: the next write backs up level 8.
        gameWrite(&B, "wb");
        sb::WaitIdle(5000);
        b = backups();
        Check(b.size() == 2, "second write: second backup (" + names() + ")");
        Sleep(1100);
        // 4: unchanged contents (B again) are skipped.
        gameWrite(&C, "wb");
        sb::WaitIdle(5000);
        Check(backups().size() == 2, "unchanged: identical to the newest backup, skipped");
        Sleep(1100);
        // 5: level 9 backed up, keep 2 prunes the oldest (level 7).
        gameWrite(&D, "wb");
        sb::WaitIdle(5000);
        b = backups();
        bool hasA = false, hasB = false, hasC = false;
        for (auto& n : b) {
            auto d = contents(n);
            hasA |= d == A, hasB |= d == B, hasC |= d == C;
        }
        Check(b.size() == 2 && !hasA && hasB && hasC, "keep 2: oldest pruned, newest two kept (" + names() + ")");
        // 6: off = no backup.
        sb::SetTestOverride(0, 2);
        gameWrite(&A, "wb");
        sb::WaitIdle(5000);
        b = backups();
        hasC = false;
        bool hasD = false;
        for (auto& n : b) {
            auto d = contents(n);
            hasC |= d == C, hasD |= d == D;
        }
        Check(b.size() == 2 && hasC && !hasD, "off: no backup while backups are off");
        // The slot file itself holds what the game wrote last.
        std::vector<uint8_t> now;
        Check(ReadAll(save, now) && now == A, "the slot file holds the last write");
        sb::SetTestOverride(-1, 0);
    } else {
        Check(false, "routine: could not set up the temp slot file or the CRT functions");
    }
    RemoveTree(root);
    logger::Info("BackupTest: RESULT {}", g_failed ? "FAIL" : "PASS");
    return 0;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_backuptest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* p = std::strstr(buf, "delay=")) {
        double d = std::atof(p + 6);
        if (d >= 0 && d <= 600) g_delay = d;
    }
    logger::Info("BackupTest: probe on (delay {:.0f} s)", g_delay);
    if (HANDLE t = CreateThread(nullptr, 0, Run, nullptr, 0, nullptr)) CloseHandle(t);
}
}  // namespace backuptest
