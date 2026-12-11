#pragma once
// Diagnostics probe. Inactive unless the flag file DS2Fix_diagtest is in the game folder at launch: then it deletes the
// flag file and, after "delay=<s>" from the flag file (default 0) and the game's first frame, runs on its own thread
// and logs "DiagTest:" lines (no gameplay needed, the title screen is fine; the game window need not be active):
//   header   the header block lines are in DS2Fix.log (DS2Fix, Started, Game, Windows, CPU, RAM, GPU, Monitor,
//            Options, Settings), the patch summary and the watchdog line; the D3D9 adapter line after the first frame
//   export   presses Export problem report (diag::ExportAction): the zip exists on the Desktop, starts with
//            summary.txt, has README.txt, DS2Fix.log (the current run, up to the export), DS2Fix.ini, every CRC is
//            right, the Windows user name appears in none of the text files, every text file (.txt / .log / .ini)
//            starts with the UTF-8 byte order mark EF BB BF and has no NUL bytes (Notepad), summary.txt lists the
//            dump files, the note line, the "Other software" and "Last 30 s" blocks, and windows_events.txt
//            (when there) has no "Computer: <user>"; summary.txt has the "Where"
//            block and the log the report's Where line; with a save loaded the zip's DS2Fix_devtest (no byte order
//            mark) has the summary's goto line, without one there is no DS2Fix_devtest. The zip is LEFT on the Desktop
//            for a look; its path is logged.
//   hang     the game thread sleeps "stall=<s>" (default 12) at the start of a frame (not on a loading screen); the
//            watchdog must log "HANG" with the main thread's stack and write DS2Fix_hang_<date>.dmp (window focus
//            is ignored for this test), then "Hang over" once frames run again
//   health   a "Health:" line within 75 s of the watchdog start
//   exit     hooks the Steam Cloud write (steamclient64.dll) as dev mode does, passing every write through; the game
//            unloads that module before DS2Fix's static teardown. After the result, close the game normally and run
//            tools\exitcheck.ps1: DS2Fix.log must end with "DS2Fix: closed cleanly" and have no CRASH or exception
//            after "the game is closing"
// `stalls=1`: only this instead: a 150 ms sleep in DS2Fix's tick, then one in the Present listener (render thread); the
// GameTiming long frame line must name each ("Sleep in DS2Fix+..", with "render thread: " when Present runs there).
// Then "DiagTest: RESULT PASS|FAIL" (the exit itself is checked by tools\exitcheck.ps1). Settings are not changed.
#include <string>

namespace diagtest {
// After diag::Install. Zero cost without the flag file.
void Install(const std::wstring& gameDir);
}  // namespace diagtest
