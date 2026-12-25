// "Export problem report": one zip on the Desktop with everything needed to debug a problem remotely (see diag.h).
// Text files are anonymised (user profile path -> %USERPROFILE%, user and computer name, Steam ids). Save games are
// never included.

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <format>
#include <mutex>
#include <string>
#include <vector>

#include "buildcheck.h"
#include "diag/darken.h"
#include "diag/diag.h"
#include "diag/internal.h"
#include "diag/recent.h"
#include "diag/traversal.h"
#include "diaglogic.h"
#include "fixes/camera.h"
#include "fixes/devtools.h"
#include "log.h"
#include "menu/menu.h"
#include "timing.h"
#include "wherelogic.h"

namespace diag {
namespace {
constexpr size_t kMaxDumpBytes = 64u << 20;  // all dumps together
constexpr size_t kMaxLogBytes = 16u << 20;   // per log (the end is kept)
constexpr size_t kCrashDumps = 3, kHangDumps = 2;

std::mutex g_statusMutex;
std::string g_status, g_pageStatus;
std::mutex g_exportMutex;  // one export at a time
std::wstring g_lastPath;    // under g_statusMutex
std::string g_note;         // the player's note for the next export (ExportAction), under g_statusMutex
double g_promptAt = -1;     // timing::Seconds() when the note prompt opened (-1 none), under g_statusMutex

bool ReadFileShared(const std::wstring& path, std::string& out, size_t maxBytes = SIZE_MAX) {
    // Share write too: DS2Fix.log is open for writing (by this process) while it is copied.
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(f, &size) != 0;
    if (ok) {
        uint64_t n = static_cast<uint64_t>(size.QuadPart), skip = 0;
        if (n > maxBytes) skip = n - maxBytes, n = maxBytes;
        if (skip) {
            LARGE_INTEGER at{};
            at.QuadPart = static_cast<LONGLONG>(skip);
            SetFilePointerEx(f, at, nullptr, FILE_BEGIN);
        }
        out.resize(static_cast<size_t>(n));
        DWORD got = 0;
        size_t done = 0;
        while (ok && done < out.size()) {
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(out.size() - done, 1u << 24));
            ok = ReadFile(f, out.data() + done, chunk, &got, nullptr) && got > 0;
            done += got;
        }
        out.resize(done);
        if (skip) out = std::format("[... the first {} bytes are left out ...]\n", skip) + out;
        ok = true;
    }
    CloseHandle(f);
    return ok;
}

std::vector<std::wstring> List(const std::wstring& pattern) {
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

std::wstring Env(const wchar_t* name) {
    wchar_t buf[512]{};
    DWORD n = GetEnvironmentVariableW(name, buf, 512);
    return n > 0 && n < 512 ? buf : L"";
}

struct Anon {
    std::vector<diaglogic::Replacement> rules;
    std::vector<std::string> ids;
};

Anon MakeAnon() {
    Anon a;
    a.rules = diaglogic::UserRules(Utf8(Env(L"USERPROFILE")), Utf8(Env(L"USERNAME")), Utf8(Env(L"COMPUTERNAME")));
    DWORD active = 0, size = sizeof active;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", L"ActiveUser", RRF_RT_REG_DWORD, nullptr,
                 &active, &size);
    if (active) a.ids.push_back(std::to_string(active));
    // Account folders: Steam's userdata and Documents\My Games\Darksiders2\<account id>.
    wchar_t steam[MAX_PATH]{};
    size = sizeof steam;
    std::vector<std::wstring> roots;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, steam, &size) ==
        ERROR_SUCCESS)
        roots.push_back(std::wstring(steam) + L"\\userdata\\*");
    wchar_t docs[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, docs)))
        roots.push_back(std::wstring(docs) + L"\\My Games\\Darksiders2\\*");
    for (auto& r : roots) {
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW(r.c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            std::wstring n = fd.cFileName;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && n.size() >= 5 &&
                std::all_of(n.begin(), n.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; }))
                a.ids.push_back(Utf8(n));
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return a;
}

std::string Clean(const std::string& text, const Anon& a) { return diaglogic::Anonymise(text, a.rules, a.ids); }

// A console program's output as UTF-8: UTF-16 LE if it looks so, UTF-8 if it is valid UTF-8, else the console's OEM
// code page (wevtutil writes there when its output is a file). Stray NULs are dropped later (NotepadText).
std::string ConsoleTextToUtf8(const std::string& bytes) {
    auto narrow = [](const wchar_t* w, int n) {
        std::string out;
        int len = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
        if (len > 0) {
            out.resize(static_cast<size_t>(len));
            WideCharToMultiByte(CP_UTF8, 0, w, n, out.data(), len, nullptr, nullptr);
        }
        return out;
    };
    if (diaglogic::LooksUtf16(bytes)) {
        size_t skip = bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF ? 2 : 0;
        std::wstring w((bytes.size() - skip) / 2, L' ');
        std::memcpy(w.data(), bytes.data() + skip, w.size() * 2);
        return narrow(w.data(), static_cast<int>(w.size()));
    }
    if (diaglogic::IsUtf8(bytes)) return bytes;
    int n = MultiByteToWideChar(CP_OEMCP, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (n <= 0) return bytes;
    std::wstring w(static_cast<size_t>(n), L' ');
    MultiByteToWideChar(CP_OEMCP, 0, bytes.data(), static_cast<int>(bytes.size()), w.data(), n);
    return narrow(w.data(), n);
}

// Application Error events of the game from the Windows event log (crashes DS2Fix's handler may not see).
std::string WindowsEvents(const std::wstring& tempDir) {
    std::wstring out = tempDir + L"DS2Fix_report_events.txt";
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE f = CreateFileW(out.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "";
    std::wstring cmd =
        L"wevtutil.exe qe Application /c:10 /rd:true /f:text /q:\"*[System[Provider[@Name='Application Error' or "
        L"@Name='Windows Error Reporting']]] and *[EventData[Data='Darksiders2.exe']]\"";
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = f;
    PROCESS_INFORMATION pi{};
    std::string text;
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        if (WaitForSingleObject(pi.hProcess, 4000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    CloseHandle(f);
    ReadFileShared(out, text, 1u << 20);
    DeleteFileW(out.c_str());
    return ConsoleTextToUtf8(text);
}

// The crash / hang / error lines of a log (with the stack lines right after them), and how the run ended.
// `dumpsWritten`: the dump files this log says it wrote, with "<log> (run started <time>)".
void ScanLog(const std::string& name, const std::string& text, std::vector<std::string>& events, std::string& runLine,
             std::vector<std::pair<std::string, std::string>>& dumpsWritten) {
    std::vector<std::string> written;
    std::string started, version;
    bool closed = false;
    size_t pos = 0;
    int keepAfter = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        pos = end + 1;
        if (line.starts_with("Started   ")) started = line.substr(10, 19);
        if (line.starts_with("DS2Fix    ")) version = line.substr(10);
        std::string body = line.size() > 15 && line[0] == '[' ? line.substr(15) : line;
        if (body.starts_with("DS2Fix: the game is closing")) closed = true;
        if (std::string d = diaglogic::DumpWrittenName(body); !d.empty()) written.push_back(d);
        bool event = body.starts_with("CRASH") || body.starts_with("HANG") || body.starts_with("ERROR:") ||
                     body.starts_with("Crash dump") || body.starts_with("Hang dump") || body.starts_with("Exception (first");
        if (event && events.size() < 40) {
            events.push_back("  " + name + " " + line.substr(0, 400));
            keepAfter = 4;
        } else if (keepAfter > 0 && body.starts_with("  ")) {
            if (events.size() < 60) events.push_back("    " + body.substr(0, 400));
            --keepAfter;
        } else {
            keepAfter = 0;
        }
    }
    for (auto& d : written)
        dumpsWritten.push_back({d, std::format("{} (run started {})", name, started.empty() ? "?" : started)});
    runLine = std::format("  {}: started {}, {}; {}", name, started.empty() ? "?" : started,
                          version.empty() ? "no header (older DS2Fix)" : version,
                          closed ? "closed normally"
                                 : name == "DS2Fix.log" ? "still running"
                                                        : "no closing line (crashed, froze, was killed or the PC shut down)");
}

// A file's last write time, local: "2026-11-30 15:20" ("date unknown" if unreadable).
std::string FileDate(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    FILETIME local{};
    SYSTEMTIME t{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a) ||
        !FileTimeToLocalFileTime(&a.ftLastWriteTime, &local) || !FileTimeToSystemTime(&local, &t))
        return "date unknown";
    return std::format("{:04}-{:02}-{:02} {:02}:{:02}", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
}

std::wstring DesktopDir() {
    wchar_t buf[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, SHGFP_TYPE_CURRENT, buf))) return buf;
    return {};
}

const char* kReadme =
    "DS2Fix problem report\r\n"
    "=====================\r\n"
    "\r\n"
    "This zip was made by DS2Fix (F2 menu or Mod Settings > General > Saves and reports > Export problem report).\r\n"
    "Send the whole zip to the person who gave you DS2Fix, with a few words about what happened and when.\r\n"
    "\r\n"
    "What is inside:\r\n"
    "  summary.txt         the short version: your note, other mods and overlays in the game, where Death was,\r\n"
    "                      DS2Fix and game version, your PC, the last 30 s before the export, warnings,\r\n"
    "                      crashes and freezes\r\n"
    "  DS2Fix.log          the current (or last) game session; DS2Fix.1.log .. DS2Fix.4.log are the sessions before\r\n"
    "  DS2Fix_crash_*.dmp  memory snapshots written when the game crashed (newest few)\r\n"
    "  DS2Fix_hang_*.dmp   memory snapshots written when the game froze (newest few)\r\n"
    "  DS2Fix.ini          your DS2Fix settings\r\n"
    "  options.dopt        the game's own options (resolution, volumes, ...)\r\n"
    "  windows_events.txt  Windows' own crash records for the game, if any\r\n"
    "  DS2Fix_devtest      for the DS2Fix developer (you don't need it): put it next to Darksiders2.exe, load any\r\n"
    "                      save and play a few seconds; DS2Fix's dev toolkit then takes Death to the spot of this\r\n"
    "                      report (level, gear, region and position, see \"Where\" in summary.txt)\r\n"
    "\r\n"
    "Privacy: your Windows user name, computer name and Steam id were replaced in the text files\r\n"
    "(%USERPROFILE%, <user>, <computer>, <steamid>). Save games are NOT included. The .dmp files are\r\n"
    "memory snapshots of the game only (no other programs); they hold the game's own data and file paths.\r\n";
}  // namespace

bool ExportReport(std::wstring& zipPath, std::string& summaryOut, const std::string& noteIn, double until) {
    std::lock_guard exportLock(g_exportMutex);
    // The last 30 s first (as close to the export as possible), then the rest.
    const std::vector<std::string> recentLines = recent::ReportLines(until);
    const std::string recentCost = recent::CostText();
    const std::string note = diaglogic::NoteLine(noteIn);
    // Where Death is (the game thread's last snapshot): logged first, so the log copy in the zip carries it too.
    wherelogic::Snapshot where = fixes::devtools::WhereNow();
    // The camera too: some problems show only from one direction (shadows gone at some view angles, ...).
    if (where.ok) where.camOk = fixes::camera::RenderedCamera(where.camPos, where.camYaw, where.camPitch);
    const wherelogic::Spot spot = where.ok ? wherelogic::Locate(where.world, where.pos) : wherelogic::Spot{};
    logger::Info("Diagnostics: report {}", wherelogic::LogLine(where, spot));
    if (where.camOk) logger::Info("Diagnostics: report camera {}", wherelogic::CameraText(where));
    logger::Commit();  // the current log up to this moment
    const std::wstring dir = GameDir();
    const Anon anon = MakeAnon();
    const auto now = Now();
    std::vector<std::string> events, runs;
    std::vector<std::pair<std::string, std::string>> dumpsWritten;  // dump name -> the log / run that wrote it

    // Logs (newest first).
    std::vector<std::pair<std::string, std::string>> logs;
    for (int i = 0; i < diaglogic::kKeepLogs; ++i) {
        std::wstring n = diaglogic::RotatedName(L"DS2Fix", L".log", i);
        std::string text;
        if (!ReadFileShared(dir + n, text, kMaxLogBytes)) continue;
        std::string name = Utf8(n), clean = Clean(text, anon), run;
        ScanLog(name, clean, events, run, dumpsWritten);
        runs.push_back(run);
        logs.push_back({name, std::move(clean)});
    }

    // Dumps: the newest few of each kind, and an old-style DS2Fix_crash.dmp.
    std::vector<std::wstring> dumps;
    auto names = List(dir + L"DS2Fix_*.dmp");
    for (auto& d : diaglogic::Newest(names, L"DS2Fix_crash_", L".dmp", kCrashDumps)) dumps.push_back(d);
    for (auto& d : diaglogic::Newest(names, L"DS2Fix_hang_", L".dmp", kHangDumps)) dumps.push_back(d);
    if (std::find(names.begin(), names.end(), L"DS2Fix_crash.dmp") != names.end()) dumps.push_back(L"DS2Fix_crash.dmp");
    std::vector<std::pair<std::string, std::string>> dumpData;
    size_t dumpBytes = 0;
    std::vector<std::string> dumpLines;
    for (auto& d : dumps) {
        std::string data;
        if (!ReadFileShared(dir + d, data)) continue;
        std::string name = Utf8(d), from = "older: its log is no longer kept";
        for (auto& [n, run] : dumpsWritten)
            if (_stricmp(n.c_str(), name.c_str()) == 0) from = "written in " + run;
        bool left = dumpBytes + data.size() > kMaxDumpBytes;
        dumpLines.push_back(std::format("  {}  {}, {} KB: {}{}", name, FileDate(dir + d), (data.size() + 1023) / 1024,
                                        from, left ? " (NOT in the zip: over the size cap)" : ""));
        if (left) continue;
        dumpBytes += data.size();
        dumpData.push_back({name, std::move(data)});
    }

    std::string ini, options, eventsText;
    bool haveIni = ReadFileShared(dir + L"DS2Fix.ini", ini, 1u << 20);
    std::wstring optPath = OptionsFilePath();
    bool haveOptions = !optPath.empty() && ReadFileShared(optPath, options, 1u << 20);
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    eventsText = WindowsEvents(temp);
    bool haveEvents = eventsText.find("Event[") != std::string::npos;

    // summary.txt
    std::string s;
    s += std::format("DS2Fix problem report, made {}\n\n", diaglogic::Stamp(now));
    s += buildcheck::ReportText() + "\n" + buildcheck::BranchText() + "\n\n";
    s += note.empty() ? "Player's note: (none)\n\n" : "Player's note: \"" + note + "\"\n\n";
    for (auto& l : OtherSoftwareLines()) s += l + "\n";
    s += "\n";
    s += "Where (Death; DS2Fix_devtest in this zip takes the dev toolkit there):\n";
    for (auto& l : wherelogic::Block(where, spot)) s += l + "\n";
    s += "\n";
    for (auto& l : HeaderLines()) s += l + "\n";
    for (auto& l : LateInfo()) s += "Later     " + l + "\n";
    s += std::format("\nLast 30 s before the export ({}keys and buttons with the game command bound to them, nothing "
                     "typed is recorded; move = Death's move states; cost {}):\n",
                     until >= 0 ? "until the note prompt opened; " : "", recentCost);
    if (recentLines.empty()) s += "  nothing recorded\n";
    for (auto& l : recentLines) s += l + "\n";
    s += std::format("\nThis run (up {}):\n", RunTime());
    for (auto& l : logger::SummaryLines()) s += "  " + l + "\n";
    auto wd = GetWatchdogInfo();
    if (wd.hangs) s += std::format("  {} freeze(s) noticed by the watchdog this run\n", wd.hangs);
    if (traversal::kEnabled) {
        // Death Grip swings, wall runs, poles, falls: the player exports right after a bad one.
        auto tr = traversal::ReportLines();
        s += std::format("\nTraversal (last 2 min; Death Grip, wall runs, poles, falls; log cost {}):\n",
                         traversal::CostText());
        if (tr.empty()) s += "  none\n";
        for (auto& l : tr) s += "  " + l + "\n";
    }
    {
        // Sudden whole-picture darkening (or brightening) with the camera nearly still: the place, the camera and the
        // ambient light volumes round it (diag/darken.h).
        auto dk = darken::RecentEvents();
        s += "\nScreen darkening events (this run, newest last):\n";
        if (dk.empty()) s += "  none\n";
        for (auto& l : dk) s += "  " + l + "\n";
    }
    s += "\nRuns in the included logs (newest first):\n";
    for (auto& r : runs) s += r + "\n";
    s += "\nCrashes, freezes and errors in the included logs:\n";
    if (events.empty()) s += dumpLines.empty() ? "  none\n" : "  none in these logs (see the dump files below)\n";
    for (auto& e : events) s += e + "\n";
    s += "Dump files (memory snapshots of a crash or freeze), with the run that wrote each:\n";
    if (dumpLines.empty()) s += "  none\n";
    for (auto& l : dumpLines) s += l + "\n";
    if (haveEvents) s += "Windows recorded crashes of the game: see windows_events.txt\n";

    // The files in the order a reader wants them (summary.txt first, then README.txt); summary.txt lists the others.
    // Every text file: UTF-8 with a byte order mark, CRLF, no NUL bytes (Notepad guesses the encoding otherwise).
    std::vector<std::pair<std::string, const std::string*>> order;
    std::string readme = diaglogic::NotepadText(kReadme);
    order.push_back({"README.txt", &readme});
    // CRLF but no byte order mark: the toolkit reads it as plain lines.
    std::string devtest = wherelogic::DevtestFile(where, spot);
    if (!devtest.empty()) {
        devtest = diaglogic::NotepadText(devtest).substr(3);
        order.push_back({"DS2Fix_devtest", &devtest});
    }
    for (auto& [n, t] : logs) {
        t = diaglogic::NotepadText(t);
        order.push_back({n, &t});
    }
    for (auto& [n, d] : dumpData) order.push_back({n, &d});
    std::string iniClean = haveIni ? diaglogic::NotepadText(Clean(ini, anon)) : std::string();
    if (haveIni) order.push_back({"DS2Fix.ini", &iniClean});
    if (haveOptions) order.push_back({"options.dopt", &options});
    // The Computer field first: the anonymiser would make it <user> when the PC is named like the user.
    std::string eventsClean =
        haveEvents ? diaglogic::NotepadText(Clean(diaglogic::MaskField(eventsText, "Computer:", "<computer>"), anon))
                   : std::string();
    if (haveEvents) order.push_back({"windows_events.txt", &eventsClean});
    s += "\nFiles in this zip:\n";
    for (auto& [n, d] : order) s += std::format("  {:<28} {:>8} KB\n", n, (d->size() + 1023) / 1024);
    std::string summary = diaglogic::NotepadText(Clean(s, anon));
    diaglogic::ZipWriter zip(now);
    zip.Add("summary.txt", summary);
    for (auto& [n, d] : order) zip.Add(n, *d);
    const auto& bytes = zip.Finish();

    std::wstring desktop = DesktopDir();
    std::wstring outDir = desktop.empty() ? dir : desktop + L"\\";
    zipPath = outDir + L"DS2Fix_report_" + diaglogic::WStamp(now) + L".zip";
    HANDLE f = CreateFileW(zipPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE && !desktop.empty()) {  // Desktop not writable: next to the game
        zipPath = dir + L"DS2Fix_report_" + diaglogic::WStamp(now) + L".zip";
        f = CreateFileW(zipPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (f == INVALID_HANDLE_VALUE) {
        logger::Warn("Diagnostics: the report could not be written ({})", GetLastError());
        return false;
    }
    DWORD put32 = 0;
    bool ok = WriteFile(f, bytes.data(), static_cast<DWORD>(bytes.size()), &put32, nullptr) && put32 == bytes.size();
    CloseHandle(f);
    if (!ok) {
        DeleteFileW(zipPath.c_str());
        logger::Warn("Diagnostics: writing the report failed ({})", GetLastError());
        return false;
    }
    summaryOut = std::format("{} files, {} KB", order.size() + 1, (bytes.size() + 1023) / 1024);
    logger::Plain("Diagnostics: report exported to {} ({})", Utf8(zipPath), summaryOut);
    {
        std::lock_guard lock(g_statusMutex);
        g_lastPath = zipPath;
    }
    return true;
}

namespace {
std::atomic<bool> g_busy{false};

// The export itself, on its own thread: reading the logs and dumps, wevtutil and the zip take up to a few seconds.
void RunExport() {
    std::wstring path;
    std::string summary, note;
    double until = -1;
    {
        std::lock_guard lock(g_statusMutex);
        note = std::move(g_note);
        g_note.clear();
        until = g_promptAt;
        g_promptAt = -1;
    }
    bool ok = ExportReport(path, summary, note, until);
    std::string shown, where, name;
    if (ok) {
        std::wstring desktop = DesktopDir();
        std::wstring n = path.substr(path.find_last_of(L"\\/") + 1);
        bool onDesktop = !desktop.empty() && path.rfind(desktop, 0) == 0;
        name = Utf8(n);
        shown = onDesktop ? "Desktop\\" + name : Utf8(path);
        where = onDesktop ? "Saved to your Desktop:" : "Saved next to the game:";
    }
    {
        std::lock_guard lock(g_statusMutex);
        // Two short lines (the F2 menu wraps the status at the panel edge); the toast shows the whole path.
        g_status = ok ? where + "\n" + name : "Export failed (see DS2Fix.log)";
        g_pageStatus = ok ? "Report saved" : "Report failed";
    }
    menu::Notify(ok ? "DS2Fix: problem report saved to " + shown + "\nSend this zip file to get help."
                    : "DS2Fix: the problem report could not be written (see DS2Fix.log)",
                 12);
}

DWORD WINAPI ExportThread(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    RunExport();
    g_busy = false;
    return 0;
}
}  // namespace

// Menu button (game thread): starts the export on a worker thread so the game keeps running. Every line logged up to
// the click is already handed to Windows, so the worker's copy of DS2Fix.log has it.
void ExportAction(const std::string& note) {
    if (g_busy.exchange(true)) {
        menu::Notify("DS2Fix: the problem report is still being written", 4);
        return;
    }
    {
        std::lock_guard lock(g_statusMutex);
        g_note = note;
        g_status = "Exporting...";
        g_pageStatus = "Exporting...";
    }
    if (HANDLE t = CreateThread(nullptr, 0, ExportThread, nullptr, 0, nullptr)) {
        CloseHandle(t);
    } else {
        RunExport();
        g_busy = false;
    }
}

namespace {
void OnNote(bool ok, const std::string& text) {
    if (ok) {
        ExportAction(text);
    } else {
        std::lock_guard lock(g_statusMutex);
        g_status = g_pageStatus = "Export cancelled";
        g_promptAt = -1;
    }
}
}  // namespace

// Mod Settings row: a one-line note first ("what happened", optional), then the export.
void ExportPrompt() {
    if (g_busy) {
        menu::Notify("DS2Fix: the problem report is still being written", 4);
        return;
    }
    if (!menu::AskLine("DS2Fix: export a problem report",
                       "What happened? One line for summary.txt, optional: Enter on an empty line is fine.", OnNote))
        return;
    std::lock_guard lock(g_statusMutex);
    g_pageStatus.clear();  // the row keeps its label while the prompt is open
    g_promptAt = timing::Seconds();
}

bool ExportBusy() { return g_busy; }

std::wstring LastReportPath() {
    std::lock_guard lock(g_statusMutex);
    return g_lastPath;
}

const char* ExportStatus() {
    static thread_local std::string copy;
    std::lock_guard lock(g_statusMutex);
    copy = g_status;
    return copy.c_str();
}
const char* ExportPageStatus() {
    static thread_local std::string copy;
    std::lock_guard lock(g_statusMutex);
    copy = g_pageStatus;
    return copy.c_str();
}
}  // namespace diag
