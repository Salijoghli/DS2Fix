#pragma once
// Save backup probe. Inactive unless the flag file DS2Fix_backuptest is in the game folder at launch: then it deletes
// the flag file and, after "delay=<s>" from the flag file (default 0; no gameplay needed, the title screen is fine),
// runs on its own thread and logs "BackupTest:" lines. It never saves the game and never writes to a real save:
//   armed    the exe's fopen import points at the save backup hook (the call the game's save write goes through)
//   folder   "Documents\My Games\Darksiders2\DS2Fix backups" can be created and written (a temp file, deleted again);
//            also logs the save folders and the Steam Cloud folder it finds (read only)
//   routine  in %TEMP%\DS2Fix_backuptest\Darksiders2\1\ a fake slot file dssave9.dsav (a copy of a real save if one
//            is found, else a minimal header; its level byte changed per step) is opened through the exe's fopen
//            import like the game does, written with MSVCR120 fwrite: a write backs up the previous contents (name
//            with "lvl<level>"), a read doesn't, an unchanged file is skipped, keep 2 prunes the oldest, and nothing
//            is backed up while backups are off. The temp folder is removed after.
// Then "BackupTest: RESULT PASS|FAIL". Settings are not changed (the probe overrides Enabled / Keep in memory).
#include <string>

namespace backuptest {
// After fixes::savebackup::Install. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace backuptest
