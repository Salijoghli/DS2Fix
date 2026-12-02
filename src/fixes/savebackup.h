#pragma once
// Automatic save backups. Before the game overwrites (or deletes) a save slot file (dssave<N>.dsav), the current file
// is copied to "Documents\My Games\Darksiders2\DS2Fix backups" as "dssave<N> <date> <time> lvl<level>.dsav"; per slot
// the newest [SaveBackup] Keep are kept. A copy identical to the slot's newest backup is skipped.
//
// How: import hooks on the exe's file functions. The game writes a save with MSVCR120 fopen(path, "wb") (its write
// stream, 0x1400C4678) and fwrite; the hooks also cover _wfopen / _wfopen_s, CreateFileA/W with write access, the
// destination of MoveFileA / CopyFileA and DeleteFileA/W, so another write path still gets its backup. The hook
// reads the old file into memory before calling the original (one ~170 KB read); writing the backup, the duplicate
// check and pruning run on a worker thread. The Steam Cloud copy is written by Steam itself, not the game.
#include <string>

namespace fixes::savebackup {
// Import hooks; from DllMain (pointer swaps only).
void Install();
// Re-read [SaveBackup] (menu).
void Reload();
// [SaveBackup] Enabled (the menu greys out Keep while off).
bool Enabled();

// Dev mode (devtools.cpp, the F2 Dev tab and DS2Fix_devtest): while on, the game's writes to a save slot file go to
// DevDir() (%TEMP%\DS2Fix dev saves\dssave<N>.dsav) instead, deletes / replaces of a slot are skipped and the
// game's Steam Cloud write of a slot (ISteamRemoteStorage::FileWrite) is dropped, so a dev jump's autosave never
// replaces the real save. Each redirected write is logged. Loads still read the real slot. Any thread; the first
// switch-on hooks the Steam write (call it from the game thread).
void SetDevGuard(bool on, const char* why);
// The same switch-on from DllMain (devtools::InstallEarly: a DS2Fix_devtest that changes the game), before the title
// can load a save: no Steam hook there (Steam isn't up and the loader lock is held); the game's first
// SteamRemoteStorage call hooks it (or the first guarded save).
void SetDevGuardEarly(const char* why);
bool DevGuard();
std::wstring DevDir();

// ---- test probe support (backuptest.cpp)
// Whether the fopen import (the game's save write) is hooked.
bool Armed();
// Names of the hooked imports, e.g. "fopen, _wfopen, CreateFileW".
std::string ArmedList();
// Overrides for the probe: enabled (-1 = settings), keep (0 = settings).
void SetTestOverride(int enabled, int keep);
// Waits until queued backups are written (false on timeout).
bool WaitIdle(unsigned ms);
// diagtest's exit check: hooks the Steam Cloud write as dev mode does, without turning the guard on (the hook then
// passes every write through), so the run closes with a hook in a module the game unloads before DS2Fix's teardown.
// Game thread. True if the hook is in place.
bool HookSteamWriteForTest();
}  // namespace fixes::savebackup
