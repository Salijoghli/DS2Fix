#pragma once
// Diagnostics for remote debugging (always on, no gameplay cost):
//   header   a block at the top of DS2Fix.log: DS2Fix version / commit / build date, date, game exe (size, PE time
//            stamp, Steam / GOG / Epic guess), Windows, CPU, RAM, GPUs (name, driver, VRAM), monitors (resolution,
//            refresh rate, scaling), the game's options file (resolution, fullscreen), DS2Fix.ini settings that differ
//            from their defaults. Later lines add the Direct3D adapter the game really uses, the modules loaded into
//            the game (overlays, injectors) and a patch summary.
//   watchdog a thread, from DS2Fix's load on, that notices the main thread making no progress (no frame, no file read
//            on it) for diaglogic::kHangSeconds (kHangLoadingSeconds on a loading screen), also during startup before
//            the first frame and with the window in the background: logs the main thread's stack and CPU use, every
//            other thread's stack (exe / module offsets) and writes DS2Fix_hang_<date>.dmp once.
//   health   every 60 s: frame rate (average / worst second), frame time spikes, memory, game state, device state;
//            then a "Perf:" line (frame costs per frame, CPU and GPU, see perf.h).
//   exit     the run's warning / error count (first few listed) when the game closes.
//   report   "Export problem report" (F2 / Mod Settings > General > Saves and reports): a zip on the Desktop with summary.txt,
//            the logs (personal paths removed), the newest crash / hang dumps, DS2Fix.ini and options.dopt, and the
//            traversal log's last two minutes (traversal.h). summary.txt starts with the player's note (typed when
//            exporting, optional), the other software in the game (software.cpp, softwarelogic.h) and has the last
//            30 s before the export (recent.h).
#include <string>
#include <vector>

struct IDirect3DDevice9;

namespace diag {
constexpr double kHealthSeconds = 60.0;

// DllMain, right after logger::Init and config::Init (cheap calls only: under the loader lock).
void WriteHeader(const std::wstring& gameDir);
// The header lines (for the report's summary.txt).
std::vector<std::string> HeaderLines();
// The graphics cards with their driver versions (sorted), to notice another card or driver. Set by WriteHeader.
const std::string& GpuKey();
// The DS2Fix version as players see it in game ("0.7.4", "0.7.4 dev 8f3f433a"; versionlogic::Display of the build's
// git describe), for the Mod Settings page and the F2 window. Any thread.
const std::string& DisplayVersion();
// DllMain: the Present listener (frame times, adapter info); the watchdog thread (watches the startup too).
void InstallEarly();
// Main thread progress besides frames (file reads / opens, from fixes::loadtimes): a thread busy loading isn't hung.
// Any thread; counts only on the main thread.
void MainThreadBeat();
// End of InitHooks: patch summary and the watchdog line.
void Install(const std::wstring& gameDir);
// DLL_PROCESS_DETACH: the run summary.
void OnExit();

// "<gameDir>DS2Fix_<kind>_<date-time>.dmp" for a new dump (kind "crash" or "hang"), into `out` (no heap use: the
// crash handler calls it). False if it doesn't fit.
bool NewDumpPath(const wchar_t* kind, wchar_t* out, size_t outChars);
// Deletes the oldest DS2Fix_<kind>_*.dmp beyond diaglogic::kKeepDumps.
void PruneDumps(const wchar_t* kind);
std::wstring GameDir();

// Patches looked up this run (memory::Resolve): found, missing (names), found elsewhere than expected.
struct PatchStats {
    int found = 0, moved = 0;
    std::vector<std::string> missing;
};
PatchStats GetPatchStats();
std::string PatchSummary();  // "patches: N found, M missing (names...)"
void NotePatch(const char* name, bool found, bool moved);  // memory::Resolve

// ---- report (report.cpp)
// Writes the zip; any thread. On success `path` is the zip and `summary` "N files, X KB". Logs
// "Diagnostics: report exported to <path> (...)".
// `note`: the player's line for the top of summary.txt ("" none); `until`: the end of the "last 30 s" block
// (timing::Seconds(), < 0 = now).
bool ExportReport(std::wstring& path, std::string& summary, const std::string& note = {}, double until = -1);
void ExportAction(const std::string& note = {});  // exports on a worker thread (F2 button, probes: no prompt)
void ExportPrompt();             // Mod Settings row: asks for the optional note (menu::AskLine), then ExportAction
bool ExportBusy();               // an export started by ExportAction is still running
const char* ExportStatus();      // F2 menu: where it was saved (or why not)
const char* ExportPageStatus();  // Mod Settings row: short text that fits the row
std::wstring LastReportPath();   // the last zip written this run ("" if none)

// ---- probe hooks (diagtest)
struct WatchdogInfo {
    int hangs = 0;               // hangs noticed this run
    bool stackLogged = false;    // a stack line was written for the last one
    std::wstring dump;           // the hang dump written ("" if none)
    int healthLines = 0;
};
WatchdogInfo GetWatchdogInfo();
// The game thread sleeps `seconds` at the start of its next frame (a fake freeze for the watchdog check); with
// `inPresent` the Present listener sleeps instead (render thread: the game thread waits for it; the stall sampler check).
void TestStall(double seconds, bool inPresent = false);
// Marks hangs as the probe's own fake freeze (", test" in the HANG line). The watchdog doesn't need focus anyway.
void SetTestIgnoreFocus(bool on);
}  // namespace diag
