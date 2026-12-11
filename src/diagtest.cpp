// Diagnostics probe (see diagtest.h).

#include "diagtest.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "diag/diag.h"
#include "diag/internal.h"
#include "diaglogic.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/savebackup.h"
#include "log.h"

namespace diagtest {
namespace {
double g_delay = 0, g_stall = 12;
bool g_failed = false;
bool g_stallsOnly = false;  // stalls=1: only the slow frame attribution check
// exit: 1 = hook the Steam Cloud write on the next frame, 2 = hooking, 3 = hooked, 4 = not hooked.
std::atomic<int> g_exitArm{0};
std::atomic<int> g_tickSleepMs{0};  // stalls=1: sleep in this listener (after GameTiming's: the sleep is in its frame)

void OnTick() {
    if (int ms = g_tickSleepMs.exchange(0); ms > 0) {
        logger::Info("DiagTest: 150 ms sleep in the tick (stalls)");
        Sleep(static_cast<DWORD>(ms));
    }
    int want = 1;
    if (g_exitArm.compare_exchange_strong(want, 2)) g_exitArm = fixes::savebackup::HookSteamWriteForTest() ? 3 : 4;
}

void Check(bool ok, const std::string& what) {
    logger::Info("DiagTest: {} {}", ok ? "ok  " : "FAIL", what);
    if (!ok) g_failed = true;
}

bool ReadShared(const std::wstring& path, std::string& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    GetFileSizeEx(f, &size);
    out.resize(static_cast<size_t>(size.QuadPart));
    DWORD got = 0;
    bool ok = ReadFile(f, out.data(), static_cast<DWORD>(out.size()), &got, nullptr);
    out.resize(got);
    CloseHandle(f);
    return ok;
}

bool LogHas(const std::string& text) {
    std::string log;
    return ReadShared(logger::Path(), log) && log.find(text) != std::string::npos;
}

bool WaitFor(bool (*cond)(), double seconds) {
    for (double t = 0; t < seconds; t += 0.25) {
        if (cond()) return true;
        Sleep(250);
    }
    return cond();
}

// The zip's entry data (store-only zip from diaglogic::ZipWriter).
std::string EntryData(const std::string& zip, const std::string& name) {
    auto d = reinterpret_cast<const uint8_t*>(zip.data());
    auto u16 = [&](size_t o) { return uint32_t(d[o] | d[o + 1] << 8); };
    auto u32 = [&](size_t o) { return u16(o) | u16(o + 2) << 16; };
    size_t at = 0;
    while (at + 30 <= zip.size() && u32(at) == 0x04034b50) {
        uint32_t size = u32(at + 18), nameLen = u16(at + 26), extra = u16(at + 28);
        std::string n = zip.substr(at + 30, nameLen);
        size_t data = at + 30 + nameLen + extra;
        if (n == name) return zip.substr(data, size);
        at = data + size;
    }
    return {};
}

// The log's lines written since `from` (bytes) hold `text`.
bool LogHasSince(size_t from, const std::string& text) {
    std::string log;
    return ReadShared(logger::Path(), log) && log.size() > from && log.find(text, from) != std::string::npos;
}
size_t LogSize() {
    std::string log;
    ReadShared(logger::Path(), log);
    return log.size();
}

// stalls=1: a 150 ms sleep on the game thread (DS2Fix's tick), then one in the Present listener (render thread: the
// game thread waits for it); the long frame line must name each ("Sleep in DS2Fix", "render thread: Sleep in DS2Fix").
void RunStalls() {
    WaitFor([] { return !fixes::framelimiter::Loading() && fixes::framelimiter::Frame() > 600; }, 600);
    struct Case {
        bool present;
        const char* want;
    };
    // Present runs on the game thread or on a render thread the game thread waits for (then "render thread: ").
    for (const Case& c : {Case{false, "Sleep in DS2Fix+"}, Case{true, "Sleep in DS2Fix+"}}) {
        Sleep(3000);  // the long frame line is logged at most every 2 s
        logger::Commit();
        size_t from = LogSize();
        if (c.present)
            diag::TestStall(0.15, true);
        else
            g_tickSleepMs = 150;
        bool seen = false;
        for (int i = 0; i < 40 && !seen; ++i) {
            Sleep(250);
            logger::Commit();
            seen = LogHasSince(from, c.want);
        }
        Check(seen, std::string("stalls: the long frame line names the ") + (c.present ? "Present" : "tick") +
                        " sleep (\"" + c.want + "\")");
    }
}

DWORD WINAPI Run(LPVOID) {
    Sleep(static_cast<DWORD>(g_delay * 1000));
    WaitFor([] { return fixes::framelimiter::Frame() > 0; }, 600);
    logger::Info("DiagTest: start");
    if (g_stallsOnly) {
        RunStalls();
        logger::Plain("DiagTest: RESULT {} (stalls only)", g_failed ? "FAIL" : "PASS");
        return 0;
    }

    // ---- header
    for (const char* h : {"DS2Fix    ", "Started   ", "Game      ", "Windows   ", "CPU       ", "RAM       ",
                          "GPU       ", "Monitor   ", "Options   ", "Settings  "})
        Check(LogHas(std::string("\n") + h), std::string("header line \"") + h + "\"");
    Check(LogHas("] patches: "), "patch summary line");
    Check(LogHas("Diagnostics: watchdog on"), "watchdog line");
    Check(WaitFor([] { return LogHas("D3D9: adapter "); }, 30), "Direct3D adapter line");
    logger::Info("DiagTest: {}", diag::PatchSummary());
    logger::Info("DiagTest: previous run log DS2Fix.1.log {}",
                 GetFileAttributesW((diag::GameDir() + L"DS2Fix.1.log").c_str()) != INVALID_FILE_ATTRIBUTES
                     ? "exists (rotation)" : "not there (first run with rotation)");

    // ---- export
    logger::Info("DiagTest: export marker line (must be in the zip's DS2Fix.log)");
    diag::ExportAction();
    Check(WaitFor([] { return !diag::ExportBusy(); }, 60), "export: finished on its worker thread");
    std::wstring path = diag::LastReportPath();
    std::string zip;
    bool have = !path.empty() && ReadShared(path, zip);
    std::string status = diag::ExportStatus();
    for (auto& c : status)
        if (c == '\n') c = '|';  // two lines in the menu
    Check(have, "export: zip written to " + diag::Utf8(path) + " (status \"" + status + "\", page \"" +
                    diag::ExportPageStatus() + "\")");
    if (have) {
        auto entries = diaglogic::ReadZip(reinterpret_cast<const uint8_t*>(zip.data()), zip.size());
        std::string list;
        bool crcs = !entries.empty();
        for (auto& e : entries) {
            list += " " + e.name + "(" + std::to_string(e.size) + ")";
            crcs = crcs && e.ok;
        }
        logger::Info("DiagTest: zip entries:{}", list);
        auto has = [&](const char* n) {
            for (auto& e : entries)
                if (e.name == n) return true;
            return false;
        };
        Check(!entries.empty() && entries[0].name == "summary.txt", "export: summary.txt is the first entry");
        Check(has("README.txt") && has("DS2Fix.log") && has("DS2Fix.ini"), "export: README.txt, DS2Fix.log, DS2Fix.ini");
        Check(crcs, "export: every entry's CRC checks out");
        std::string log = EntryData(zip, "DS2Fix.log"), summary = EntryData(zip, "summary.txt");
        Check(log.find("DiagTest: export marker line") != std::string::npos,
              "export: the zip's DS2Fix.log is the current run up to the export");
        Check(summary.find("DS2Fix problem report") != std::string::npos && summary.find("patches:") != std::string::npos &&
                  summary.find("Crashes, freezes and errors") != std::string::npos &&
                  summary.find("Dump files (") != std::string::npos,
              "export: summary.txt has the report, patch, crash and dump sections");
        Check(summary.find("Player's note: ") != std::string::npos &&
                  summary.find("Other software in the game") != std::string::npos &&
                  summary.find("Last 30 s before the export") != std::string::npos,
              "export: summary.txt has the note line, the other software and the last 30 s blocks");
        // Where: the block is always there; with a save loaded (Death seen this run) it names the spot and the zip
        // has a DS2Fix_devtest that goes there (the same goto line), and the log has the report's Where line.
        auto where = fixes::devtools::WhereNow();
        Check(summary.find("Where (Death") != std::string::npos, "export: summary.txt has the Where block");
        Check(log.find("Diagnostics: report Where: ") != std::string::npos, "export: the log has the report's Where line");
        if (where.ok) {
            std::string devtest = EntryData(zip, "DS2Fix_devtest");
            size_t g = devtest.find("\ngoto=");
            std::string go = g == std::string::npos ? "" : devtest.substr(g + 1, devtest.find('\r', g) - g - 1);
            logger::Info("DiagTest: report where: {} ({})", go.empty() ? "no goto line" : go, where.world);
            Check(!go.empty() && summary.find(go) != std::string::npos && !devtest.starts_with("\xEF\xBB\xBF"),
                  "export: DS2Fix_devtest (no byte order mark) has the summary's goto line");
        } else {
            logger::Info("DiagTest: no save loaded this run: the Where block says unknown, no DS2Fix_devtest");
            Check(!has("DS2Fix_devtest"), "export: no DS2Fix_devtest without a player");
        }
        wchar_t user[256]{};
        DWORD n = GetEnvironmentVariableW(L"USERNAME", user, 256);
        std::string u = n ? diag::Utf8(user) : "";
        bool clean = true;
        if (u.size() >= 3)
            for (auto& e : entries) {
                if (!e.name.ends_with(".txt") && !e.name.ends_with(".log") && !e.name.ends_with(".ini")) continue;
                std::string t = EntryData(zip, e.name), a = diaglogic::Anonymise(t, {{u, "", true}});
                if (a != t) {
                    clean = false;
                    logger::Info("DiagTest: the user name is still in {}", e.name);
                }
            }
        Check(clean, "export: no Windows user name in the text files");
        // Notepad reads every text file right: UTF-8 byte order mark first, no NUL bytes (with stray NULs and no
        // mark it guessed UTF-16 and showed CJK characters).
        bool notepad = true;
        int texts = 0;
        for (auto& e : entries) {
            if (!e.name.ends_with(".txt") && !e.name.ends_with(".log") && !e.name.ends_with(".ini")) continue;
            ++texts;
            std::string t = EntryData(zip, e.name);
            bool bom = t.starts_with("\xEF\xBB\xBF"), nul = t.find('\0') != std::string::npos;
            if (!bom || nul) {
                notepad = false;
                logger::Info("DiagTest: {}: {}{}", e.name, bom ? "" : "no UTF-8 byte order mark ",
                             nul ? "has NUL bytes" : "");
            }
        }
        Check(notepad && texts > 0,
              "export: " + std::to_string(texts) + " text files start with EF BB BF and have no NUL bytes");
        std::string events = EntryData(zip, "windows_events.txt");
        if (!events.empty())
            Check(events.find("Computer: <user>") == std::string::npos,
                  "export: windows_events.txt shows the Computer field as <computer>");
        logger::Info("DiagTest: the zip is left on the Desktop for a look: {}", diag::Utf8(path));
    }

    // ---- hang
    diag::SetTestIgnoreFocus(true);
    WaitFor([] { return !fixes::framelimiter::Loading(); }, 120);
    int before = diag::GetWatchdogInfo().hangs;
    diag::TestStall(g_stall);
    bool fired = WaitFor([] { return diag::GetWatchdogInfo().hangs > 0; }, g_stall + 15);
    // The watchdog counts the hang first and then logs the stack and writes the dump: give it up to 2 s for those.
    WaitFor([] {
        auto i = diag::GetWatchdogInfo();
        return i.stackLogged && !i.dump.empty();
    }, 2);
    auto info = diag::GetWatchdogInfo();
    Check(fired && info.hangs > before, "hang: the watchdog noticed the stalled frame loop");
    Check(info.stackLogged && LogHas("HANG: the game has not finished a frame"), "hang: HANG line with the main thread");
    Check(LogHas("  stack (exe offsets):"), "hang: stack line (exe offsets)");
    bool dump = !info.dump.empty() && GetFileAttributesW(info.dump.c_str()) != INVALID_FILE_ATTRIBUTES;
    Check(dump, "hang: dump written " + diag::Utf8(info.dump));
    uint64_t f0 = fixes::framelimiter::Frame();
    Check(WaitFor([] { return LogHas("Hang over: the game finishes frames again"); }, 20) &&
              fixes::framelimiter::Frame() > f0,
          "hang: frames run again and \"Hang over\" is logged");
    diag::SetTestIgnoreFocus(false);

    // ---- health
    Check(WaitFor([] { return diag::GetWatchdogInfo().healthLines > 0; }, 75), "health: a Health line was written");

    // ---- exit: the run must close with a hook in steamclient64.dll, which the game unloads (SteamAPI_Shutdown)
    // before DS2Fix's static teardown; that hook's destructor writing into the unloaded module crashed every exit.
    g_exitArm = 1;
    WaitFor([] { return g_exitArm.load() >= 3; }, 10);
    Check(g_exitArm.load() == 3, "exit: Steam Cloud write hooked (passes every write through) for the exit check");
    logger::Info("DiagTest: exit check: close the game normally; DS2Fix.log must then end with \"DS2Fix: closed "
                 "cleanly\" and have no CRASH or exception after \"the game is closing\" (tools/exitcheck.ps1)");

    // The probe's own fake freeze logs one "ERROR: HANG" per hang: not counted as errors of the run.
    const char* kOwn = "ERROR: HANG: the game has not finished a frame";
    auto counts = logger::GetCounts();
    int own = std::max(0, diag::GetWatchdogInfo().hangs - before);
    int errors = std::max(0, counts.errors - own);
    logger::Plain("DiagTest: {} warning(s), {} error(s) this run (not counting the probe's own {} HANG error(s))",
                  counts.warnings, errors, own);
    for (auto& e : counts.firstErrors)
        if (e.find(kOwn) == std::string::npos) logger::Plain("DiagTest:   error:   {}", e);
    for (auto& w : counts.firstWarnings) logger::Plain("DiagTest:   warning: {}", w);
    logger::Plain("DiagTest: RESULT {} ({} error(s) besides the probe's own HANG)", g_failed ? "FAIL" : "PASS", errors);
    return 0;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_diagtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        double d = std::atof(s + 6);
        if (d >= 0 && d <= 1200) g_delay = d;
    }
    if (const char* s = std::strstr(buf, "stall=")) {
        double d = std::atof(s + 6);
        if (d >= 11 && d <= 60) g_stall = d;
    }
    g_stallsOnly = std::strstr(buf, "stalls=1") != nullptr;
    if (g_stallsOnly)
        logger::Info("DiagTest: probe on (stalls only: 150 ms sleeps in the tick and in Present, named in the long frame "
                     "line){}", g_delay > 0 ? " after the delay" : "");
    else
        logger::Info("DiagTest: probe on (header, export, a {:.0f} s fake freeze, health line, clean exit){}", g_stall,
                     g_delay > 0 ? " after the delay" : "");
    fixes::framelimiter::AddTickListener(&OnTick);
    if (HANDLE t = CreateThread(nullptr, 0, Run, nullptr, 0, nullptr)) CloseHandle(t);
}
}  // namespace diagtest
