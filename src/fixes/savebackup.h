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

// ---- test probe support (backuptest.cpp)
// Whether the fopen import (the game's save write) is hooked.
bool Armed();
// Names of the hooked imports, e.g. "fopen, _wfopen, CreateFileW".
std::string ArmedList();
// Overrides for the probe: enabled (-1 = settings), keep (0 = settings).
void SetTestOverride(int enabled, int keep);
// Waits until queued backups are written (false on timeout).
bool WaitIdle(unsigned ms);
}  // namespace fixes::savebackup
