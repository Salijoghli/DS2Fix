# In-game test session scripts

One session = one backup, any number of launches (A, B, ...), each restored and hash-checked. Run every script with
`python -I` from the repo root; ready flag-file blocks per check are in `docs/test-recipes.md`.

The game runs in the background: the user keeps using the PC. Keys, mouse and screenshots go to DS2Fix's test input
layer (`drv.post`: the registered message `DS2Fix.TestInput`); nothing here sends real input, grabs the screen or brings
the game to the front (there is no `focus()`). Needs a test session: a probe flag file at launch (start.py always writes
`DS2Fix_devtest`; `drv.launch` writes a temporary one when none is there).

```
python -I tools/session/lock.py take ag-x          # the gamelock, your own tag (DS2_LOCK_TAG=ag-x on the commands below)
python -I tools/session/backup.py                 # once, game closed: prints the work dir and shots dir
# write the launch's flag files into the game folder (DS2Fix_devtest, DS2Fix_<probe>test)
python -I tools/session/start.py A                # watcher + launch + into the world (--menu: stop at the title)
python -I tools/session/do.py "key:o; wait:2; shot:A_map"   # drive it; waitfor.py / dev.py / menu.py / pos.py
python -I tools/session/close.py && python -I tools/session/restore.py A    # must print ALL MATCH .. SAME ZIPS
python -I tools/session/lock.py release ag-x
```

| Script | What it does |
|---|---|
| `backup.py` | Refuses while the game runs or when the work dir already has a backup. Copies DS2Fix.ini / .bak / .log and the rotated logs, both save slot folders, `%LOCALAPPDATA%\Darksiders2` (options.dopt, controls), the whole `DS2Fix backups` folder; hashes them plus dinput8.dll and DS2Fix_crash.dmp; lists the game folder and the Desktop zips |
| `restore.py <tag>` | Game closed: stops this session's watchers, keeps the launch's logs in `<work>/<tag>/`, **moves** (never deletes) new game-folder files, save slots, DS2Fix backups and `DS2Fix_report_*.zip` into `<work>/<tag>/new/`, puts everything back, prints `ALL MATCH`, `SAME FILE SET`, `BACKUPS SAME`, `SAME ZIPS` (exit 0 only if all four) |
| `start.py <tag> [--menu]` | Writes a `god=1` DS2Fix_devtest if none, starts `watch.py`, launches through Steam, taps into the world only until `HUD: in world`, screenshot `<tag>_inworld`, prints the key log lines |
| `watch.py <tag>` | Background (start.py starts it): a screenshot at every `<Probe>Test: SHOT <name>` line (`<tag>_<probe>_<name>.jpg`), one per file dropped into `<work>/snap/` (the game's own picture), ends with the game |
| `launch.py`, `ingame.py` | The two halves of start.py on their own |
| `do.py "<steps>"` | Keys, holds, mouse, the virtual pad (`pad:` / `ptap:`, with `DS2Fix_padtest` at launch), waits, screenshots, F2 clicks, `waitlog:` on the running game (list in its header) |
| `waitfor.py <regex> [s] [now]` | Waits for a log line (only new ones with `now`) |
| `menu.py open\|closed`, `dev.py "<cmd>" ["<cmd>" ...]`, `pos.py` | F2 menu state; dev toolkit commands mid-session, one at a time, through the file `DS2Fix_devcmd` (start.py puts `listen=1` into DS2Fix_devtest; no F2 clicks: run35's click hit a Graphics slider and wrote DS2Fix.ini), each waiting for `Dev: DS2Fix_devcmd done`; where Death is (last `Where:` line, F2 crop) |
| `grid.py <out> <globs>` | Contact sheet with file names, to review many shots in one picture |
| `lock.py take\|release\|status\|break <tag>` | The gamelock with an owner file (tag, PID, start, worktree): take it before a launch or a build, release it after restore; session commands name it with `DS2_LOCK_TAG=<tag>` (`drv.launch` refuses another owner's lock, exit 6). A stale lock (owner gone, 20+ min) is only broken by `break`. `test_lock.py` tests it offline |
| `close.py` | WM_CLOSE, waits for the exit, runs `tools/exitcheck.ps1` |

Paths: `DS2_WORK` (default: a new `build/session/session-<date>[-n]`, remembered in `build/session/current`),
`DS2_SHOTS` (default `build/shots/<work dir name>`), `DS2_GAME` (default: found through Steam). The save folders are
found by listing, so no Steam user id appears in the scripts. Window pixels in `pos.py` are for 2560x1440.
Write each check's result line into `<work>/results.txt` as soon as it is known.
