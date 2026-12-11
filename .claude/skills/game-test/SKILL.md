---
name: game-test
description: Test a DS2Fix change in the real game - launch, get into the world reliably, drive keys/mouse, take screenshots, check DS2Fix.log, close. Use whenever a change needs checking in gameplay (HUD, gear, radial menu, world map, input, crashes in combat), when the user says "test it in game", "check it in game", or before merging a gameplay feature.
---

# Test a change in the game

`tools/play.ps1` drives the game: one launch, a list of steps, screenshots into `build\shots`, close.
One gameplay test replaces the smoke test: it checks the same log. Never run `smoketest.ps1` before or
alongside it; that launches the game a second time for nothing.

## The game runs in the background (the standard since 2026-12-10)

Every test runs with the game in the background: the user keeps using the PC (other windows in front, typing, the
mouse) while a session runs. In a test session (any probe flag file `DS2Fix_<name>test` in the game folder at launch,
`DS2Fix_devtest` included) DS2Fix's test input layer (`src/testinput.h`) is on:
- the game window opens without the focus, behind the other windows, and never takes the focus;
- probes (`input::Send`) and the session tools (`drv.py`, `play.ps1`: the registered message `DS2Fix.TestInput`) put
  keys, mouse and the virtual pad in inside DS2Fix; nothing calls SendInput, so nothing lands in the user's window;
- the user's real keyboard / mouse / pad never reach the game while it is in the background;
- screenshots are the game's own picture (DS2Fix captures the back buffer: `drv.grab`, `play.ps1 shot:`, the watcher),
  not a screen grab, so windows in front don't matter.
Rules: **never call `drv.focus()` / SetForegroundWindow / Alt+Tab or bring the game to the front** in a test (focus()
is gone from drv.py); never use SendInput, `mouse_event`, `SetCursorPos` or a screen grab in session tooling (pclick /
click:x,y set the game's own test cursor). `drv.launch` / `play.ps1 launch` write a plain `DS2Fix_devtest` (god=1)
when no flag file is there, so even a probe-less launch is a test session. The log says `TestInput: test session (...)`,
`TestInput: game window ... created hidden, shown without taking the focus` and `Background: (test session) first frame
with the game window in the background`; a line `Input: (test session) real ... event` means the user's own input
reached the game (only when they clicked into it).
Foreground only (run them only when nobody uses the PC, and say so): `cursortest` (switches windows with Alt+Tab; it
SKIPs in a background session), `tools/bgtest.ps1` (sends real input across focus changes on purpose).
If the user clicks into the test game it becomes the active window: then their real input reaches it too (they may
play there), and the test cursor follows the Windows cursor.

## Regression suite (after merges, before releases)

`python -I tools/regress.py` runs the unit tests and the in-game regression launch (one launch, ~7.5 min, backup /
restore built in, the shipped DS2Fix.ini, the build installed only for the run); map and gaps in docs/regression.md.
The full run before every release, after a change to shared parts and when the user asks; not after every merge
(user, 2026-12-09: it takes too long). After a merge: `python -I tools/regress.py --changed` = the unit tests plus
only the probes the changed files need (since the last full run; it prints which file picked what), docs only = unit
only. Check the plan first with `--dry-run` (probes, flag files, timeline). Any FAIL blocks the release.
- The delays are computed from measured durations (`PROBES` in regress.py): a probe that changes how long it runs
  gets its new duration there (`--measure` reads it from the run's log); a new probe gets an entry and a `FILEMAP` line.
- A probe over twice its expected time (or 3 min silent) is a FAIL `STUCK` with its last line; the run goes on.
  `--replay <log>` shows what the watcher flags for a finished log.

A new confirmed fix gets its check in the same change: a doctest first (decision logic in a `*logic.h` header), a
probe in the regression launch only for what code can't reach, and a row in docs/regression.md.

## Before launching

1. **Build**: `cmd //c build.bat > build/tmp/build.log 2>&1` (from the repo root) must end with `PASSED`.
2. **Is the game running?** `tasklist | grep -i darksiders`. With the gamelock held (`lock.py status`) it is another
   agent's session: wait for the lock. Without it, the user is playing: don't install, don't launch, don't kill it. Ask them
   to close it.
3. **Install**: `cp build/dinput8.dll "/d/steam/steamapps/common/Darksiders II Deathinitive Edition/"`.
   Never overwrite the user's `DS2Fix.ini`; add a new section to it only when a new feature needs one.
4. **Tell the user in one line** that a test session runs (the game opens in the background and never takes the
   screen or the keyboard), unless they asked for the test.

## Rules learned the hard way (2026-11/12)

- **Several agents, one game: the lock, with an owner.** Before a launch AND before a build take the gamelock with
  your own tag (e.g. `ag-<topic>`), never a raw `mkdir`: `python -I tools/session/lock.py take <tag>` (exit 1 = another
  owner holds it, printed: wait in the background with `take <tag> --wait 1800`, never a tight loop). Build:
  `python -I tools/session/lock.py take <tag> && cmd //c "<wt>/build.bat" > build/tmp/build.log 2>&1; python -I
  tools/session/lock.py release <tag>`. Session: put `DS2_LOCK_TAG=<tag>` before every session command
  (`DS2_LOCK_TAG=<tag> python -I tools/session/start.py A`; backup.py takes it too); `drv.launch` refuses (exit 6) a
  lock another owner holds, or one held while no tag is given. Release after restore: `lock.py release <tag>`.
  `lock.py status` shows the owner (tag, PID, since, worktree); a lock whose owner process is gone for 20+ min shows
  STALE: break it on purpose with `lock.py break` (logged), never by deleting the folder. A running Darksiders2.exe
  with the lock held is another agent's session, not the user's. regress.py and gfxtest.ps1 take the lock themselves
  (or use DS2_LOCK_TAG when you hold it).
- **The user may play in your game.** They sometimes pick up the game a test session launched (2026-12-09). A report
  they export there stays on the Desktop (restore.py prints `USER EXPORT ... kept`, copies it to the work dir): say
  so in your report, it is a user report to read. Nothing they do there is saved (save guard).
- **A launch waits up to 240 s for the game** (`drv.launch`; Steam's "Launching... Running install script" took ~90 s
  on 2026-12-10). If it gives up it writes `DS2Fix_cancelledlaunch`: a game Steam starts after that quits at once in
  DllMain (only while the file is under 5 minutes old; restore.py leaves it in place), so no test game runs unattended.
- **Time limit for every wait.** A probe gets at most twice its expected time (`PROBES` in regress.py, the probe's header);
  no new line from it for 3 min = stuck: stop it, note the last section reached, restore. Never wait open-ended
  (2026-12-09: cursortest sat 6+ min before its first section).
- **Only the probes the change needs.** Don't add slow or off-suite probes (cursortest: Alt+Tab) unless the change
  touches that area; list what you left out instead.
- **60 fps for every launch** (CPU heat): `drv.launch` caps `[FrameLimiter] MaxFps` at 60 for the session
  (`drv.cap_fps`); a new launcher must call it too.
- **Build in a worktree** with the full path: `cmd //c "<repo>-wt-<name>/build.bat" > build/tmp/build.log 2>&1`
  (a bare `build.bat` isn't found from Git Bash's cmd).
- **Clicks in F2**: `drv.mclick` can miss a second click on the same row; use cursor + mdown + 0.25 s + mup.

- **A controller without the user**: `DS2Fix_padtest` (empty) at launch, then `do.py "ptap:a"`, `"pad:rx=1; wait:1;
  pad:none"` (the game only looks for pads at startup, so it must be there at launch). Touching the pad makes the
  game's prompts are fixed at startup too: a pad connected at launch = pad prompts for the whole session, whatever
  device is used (button platform at 0x141FF7168 +0x38; input::GamePromptsPad()).
- **One session, many checks.** Bundle every pending probe into as few launches as possible; don't launch once
  per feature. A fresh test agent per session with a short brief; ask for a short report.
- **Never build while Darksiders2.exe runs** - any instance, the user's game or a test session (CPU heat). Check
  `tasklist | findstr /i darksiders` before every build; if it runs, commit unbuilt work and report, don't poll. No
  agent builds in parallel with a test session.
- **Back up, then restore by SHA-256**: DS2Fix.ini, DS2Fix.ini.bak, DS2Fix.log and every rotated DS2Fix.N.log,
  both save copies (`Documents\My Games\Darksiders2\<id>\dssave0.dsav` and
  `<Steam>\userdata\<id>\388410\remote\dssave0.dsav`), `options.dopt`, the game folder's file list, and a full
  **copy** of `Documents\My Games\Darksiders2\DS2Fix backups` (an autosave on Continue rotates it and deletes the
  oldest backup: hashing alone lost one). Remove flag files, dumps and extra logs you created. Desktop report
  zips (`DS2Fix_report_*.zip`): list them before; afterwards MOVE only the ones not in that list into the work dir,
  never delete by name pattern (run30 deleted two of the user's). Redirected dev saves land in
  `%TEMP%\DS2Fix dev saves\`; leave that folder. `tools/session/backup.py` and `restore.py <tag>` do all of this
  (restore moves new files into the work dir and prints `ALL MATCH`, `SAME FILE SET`, `BACKUPS SAME`, `SAME ZIPS`).
- **Never save; Cloud Conflict dialog = stop and report.** Use the dev toolkit early: its first changing command
  turns on the save guard (saves go to a temp folder for the rest of the session).
- **Set up preconditions yourself, never SKIP for a missing one.** Wrong gear, wrong place, no enemy, menu
  didn't open: use the dev toolkit (below) or the obvious in-game action (select the gear with the mouse wheel,
  open the menu), then check it took effect (log line, gear icon). SKIP only with a concrete reason after trying.
- **Check the obvious yourself; ask the user only for feel** (camera feel, how lighting looks). Sizes, places,
  texts, prompts, quest/item fixes are screenshot/log/probe checks.
- **Startup timings include the title's "press any key" wait** when nobody presses a key; don't read a slow
  "LoadTimes: startup" in a test launch as a regression.

## Make it fast (run34 took 31 min for 9 checks; most of it was avoidable)

Where run34's time went: B 5 min (2 min stuck because a pausetest flag at launch opened Mod Settings on the title),
E 13 min (finding Vulgrim by looking around, a cutscene recipe worked out by hand, bloom values set by clicking in
F2), plus reading and rewriting last session's scratch scripts.
- **Reuse, don't rewrite**: the session scripts live in `tools/session/` (backup, restore + hash check, launch,
  ingame, watcher that screenshots SHOT lines, contact sheets). Use them as they are; fix them there if they break.
  Never copy a previous run's scratch folder.
- **Recipes, not exploring**: `docs/test-recipes.md` has a ready `DS2Fix_devtest` block per check (place, flags,
  gear, settings). Use the recipe; if a check has none and needs a place, SKIP it and say a recipe is missing.
- **Settings without the menu**: change settings for a check with the dev toolkit's `set=<Section>/<Key>=<value>`
  line, not by clicking through F2 or Mod Settings.
- **Timebox**: 3 minutes per check from "in world". Over that: SKIP with what blocked it, move on.
- **Fewest launches**: one launch for all self-driving probes that don't fight over keys (several flag files at
  once); one more for the checks that need a different place or setting. Back up once per session, hash-check after
  every launch.
- **Key-pressing probes never share a launch with menu tests** (run34: Space presses toggled Mod Settings
  rows ~60 times while that page was open).
- **Never at launch**: probes that open menus at startup (pausetest `modsettings`); start them with `-Attach` once
  in the world.
- **Report as you go**: write each check's result line into the work dir as soon as it's known, so an aborted
  session still has its results.

## Dev toolkit: put Death anywhere with anything

Flag file `DS2Fix_devtest` in the game folder, read once at launch (one command per line or `;`-separated,
`delay=<s>` of gameplay first); during a session `python -I tools/session/dev.py "<cmd>" ["<cmd>" ...]` with the same
commands (one at a time through the file `DS2Fix_devcmd`; needs `listen=1` in the launch's DS2Fix_devtest, which
start.py adds). Never type commands into F2 > Dev by clicking (run35: F2 reopened on the Graphics tab and the click
moved the Ambient occlusion slider, which F2 saved into DS2Fix.ini). Full list in
`src/fixes/devtools.h`; places, waypoints and scenes in `src/devplaces_list.h`. The log must say
`Dev: toolkit ready` (not `NOT installed`).

| Need | Command |
|---|---|
| a place | `goto=<region>`, `goto=<region>/<waypoint>`, `goto=<region>/<x>,<y>,<z>`, `pos=<x>,<y>,<z>` |
| the spot of a user's problem report | the `DS2Fix_devtest` file inside the report zip (also the `Where:` lines / summary.txt) |
| gear | `gear=soulsplitter|deathgrip|voidwalker|redemption|interdiction|all`, `give=<item class>` |
| survive / level | `god=1`, `heal`, `level=<n>` |
| story state | `scene=<name>`, `event=<object>/<event>`, `flag=<level>/<flag>=<value>`, `objective=<quest>/<obj>=<state>` |
| a boss fight | `boss=<name>[/skip]` (travels, resets the boss's flags, starts it as the level does; `/skip` skips scenes), `boss=list` |
| timing | `wait=<s>` |
| a setting | `set=<Section>/<Key>=<value>` (live, memory only: DS2Fix.ini untouched; no save guard), `set=<Section>/<Key>` reads |

A goto waits for the load (map loader or loading screen; a warp inside the same world shows only the latter) and
falls back to the world's nearest fast travel point; `travelcases=1` in `DS2Fix_devtest` checks every kind of travel,
`bosscases=1` starts a few bosses one after the other (look for `boss registered:` lines).
Graphics at several places and on both renderers: `tools/gfxtest.ps1 -Places default -Renderers DirectX9,Vulkan`
(one launch per renderer, contact sheets and a setting x place matrix in build\shots\gfx-places-<date>).

## Probes

Each probe is a flag file `DS2Fix_<name>test` (options inside; see `src/<name>test.h`), read at launch, logging
`<Name>Test:` lines and a `RESULT PASS|FAIL|SKIP`. Several can run in one launch. Many emit `SHOT <name>` lines:
take a screenshot at each one (watch the log). Current ones include hudtest (`showall=1`: every preset and HUD
corner), itemtexttest (item panels, skill description scroll), jumptest (jump camera rounds), idletest (sounds while
standing still, which object made them), introtest (startup frames), enemyinfotest, griptest, diagtest, devtest.
Probes that press keys must hold them across frames (a press and release inside one tick is never seen) and must
check they reached the right window (the pause menu is not the character menu).

## Pictures the user can trust

- **UI text**: every change to text the player reads gets screenshots of each affected panel and setting value;
  the probe reads the text back (empty fields, box glyphs, clipped or out-of-box text).
- **Camera**: burst-capture ~4 frames/s from take-off to a second after landing, note each frame's time and match
  it to the `Camera:` log lines. Try stairs and rolls, not only flat ground, and once with the F2 toggle off.
- **HUD**: all four corners x all presets; check alignment (gear vs bars on the same edge), overlaps, nothing off
  screen.
- **Contact sheets** to review many shots: `python -I tools/session/grid.py <out.jpg> "<shots>/A_*.jpg"`, labelled
  with the file name; read the sheet, then crop details. Send the user the sheets plus a list of what's wrong.
- Name files after the SHOT line or `<check>_<n>`; put them in `build\shots\session-<date>\`.

## Get into the world: always `launch; waitlog:Menu: ready; ingame`

- `launch` starts the game through Steam and waits for the main menu. Steam starts the exe twice (the
  first process exits early); the script tolerates that gap.
- `ingame` taps Space (skips intros, picks Continue, skips the loading screen) **only until DS2Fix logs
  `HUD: in world`**. Then it stops. If the save opens on a cutscene, it taps Space until the log shows the
  gameplay camera (max 30 s). It fails after 120 s with "never got into the world".
- Never get into the world with fixed `wait:`s and blind `key:Space` taps. The load time varies, and Space
  in the world is jump: blind taps leave Death jumping and break the test.
- `HUD: in world` comes from `src/fixes/hud.cpp` (the gameplay HUD's gear display appears). Keep that line.

## Drive the test

The steps are in the header of `tools/play.ps1`: `key:`, `hold:<key>:<ms>`, `wheel:<n>`, `mmid`,
`mmove:`, `drag:`, `mclick`, `click:`, `wait:`, `shot:<name>`, `waitlog:<regex>`, `close`. Always end with `close`.
All of them go through DS2Fix's test input layer (the game stays in the background).

Useful in-game keys (the user's bindings, from `%LOCALAPPDATA%\Darksiders2\controls.dcon`). Ask the user rather
than guess a key from one test run:

| Key | Action |
|---|---|
| W A S D / arrows | move (on the world map: pan) |
| Space | jump; in menus: confirm/skip; on the map screen: toggle the overworld map |
| O | the game menu: every tab (character, items, skills, map, ...) lives there; switch tabs to reach the map |
| Tab | radial menu (gear/abilities wheel); on the map screen: quest display |
| Escape | back / pause menu |
| I | the PAUSE menu (also Esc), not the character menu |
| Q | aim mode - a TOGGLE: holding then releasing leaves Death aiming, a short tap ends it |
| right mouse | secondary weapon attack (e.g. the hammer slam) |
| middle click | gear button: uses the selected gear (fires Redemption / Deathgrip / Voidwalker while aiming; Soul Splitter splits) |
| LShift | lock-on (focus) |
| LAlt | roll / evade - so never tap Alt to give the window focus |
| LCtrl | bound (check controls.dcon before using it) |

More (run27-29, 2026-12-02):
- run34: a `DS2Fix_pausetest` set to `modsettings` at launch preselects Mod Settings on the title menu, so the
  `ingame` Space taps open it and flip rows: run `tools\modmenutest.ps1 -Attach -Title` first, or Esc + Continue.
- `gear=all` in a devtest file can open an item popup (Interdiction) that halts the queue until Space is pressed.
- Moving through Mod Settings: use Up/Down; Left/Right on a slider row changes its value.
- Close the F2 menu before a probe presses keys in the game.
- Cutscene skips can be held by the scene's script (log: "skip (key) held until N s"): wait past N before checking.
- Game menus: arrow keys move through the inventory (mouse hover doesn't update the item panel); Space opens the Equip popup.
- jumptest: pass `weaponkey=0x2` (right mouse, the secondary weapon) and equip a heavy secondary for the slam round.
- Shot names repeat across launches: prefix screenshots with the launch letter (A_, B_, ...).
- Defaults can crash: after installing a build, the first launch should have no probe at all except god=1, to catch a crash in default settings before stacking probes.
- Never refocus the game window (the game runs in the background; see the top). Find the window with Win32 calls
  (tasklist from Python can hang).
- The F2 overlay: the cursor moves by raw mouse deltas scaled by screen height/1080 and starts at the centre; F2
  reopens on the tab it was left on (any click can change a setting, and F2 saves it into DS2Fix.ini): dev commands
  go through `dev.py` (file), never through clicks.
- run35 probe pitfalls, fixed in the probes: names compare without case (Where says `world`, worlds.bin `World`:
  shoptest never found Vulgrim); menustucktest opens the menu with the Chronicle key (O), not I (= pause menu), and
  Esc's back to gameplay after any result; horsetest checks it really got off (riding flag off 1.5 s and a jump
  lifts Death, `STILL RIDING` = FAIL); balltest takes a ball only after the devtest travel and never a solved one
  (`ball=<name>` picks one); `modmenutest.ps1 -Attach -Title` waits for the test mode line instead of failing.
- A dev `goto` that stays in the same world may log "no level load started ... FAILED" in builds before
  work/gfx-places although Death arrived: check his position (F2 Dev, or the `Where:` line).
| F2 | DS2Fix menu |

Example: test the world map.

```
powershell -ExecutionPolicy Bypass -File tools/play.ps1 "launch; waitlog:Menu: ready; ingame; key:O; waitlog:WorldMap: opened; wait:1; shot:map_0; wheel:-3; wait:1; shot:map_1; hold:W:600; wait:0.5; shot:map_2; key:Escape; wait:1.5; close"
```

Use a 300000 ms timeout on the Bash call. If the user interrupts or says the test misbehaves, stop at once:
kill the `play.ps1` PowerShell process, and leave the game alone unless they want it closed.

## Check the result

- **Log**: `grep -E "<Feature>|CRASH|NOT applied|failed" "/d/steam/steamapps/common/Darksiders II Deathinitive Edition/DS2Fix.log"`.
  Add temporary `logger::Info("DBG ...")` lines when a value matters, and remove them before committing.
- **Screenshots** are the game's own picture (back buffer after DS2Fix's overlay, captured by DS2Fix): play.ps1 saves
  half-size PNGs (1280x720 at 2560x1440), the session watcher full-size JPGs.
  To view several at once: `python -I tools/session/grid.py build/shots/grid.jpg "build/shots/map_*.png"`, then Read
  the sheet. Crop the relevant part (e.g. the top-right HUD icon) when it's small.
- Report what each screenshot shows against what was expected, and say plainly what wasn't tested (a controller:
  the virtual pad: an empty `DS2Fix_padtest` flag file at launch plugs it in (log `TestInput: virtual pad plugged in at
  start`), then `do.py "pad:<spec>; ptap:<spec>[,ms]"` sets it (`drv.pad`: a, b, x, y, lb, rb, lt, rt, start, back,
  ls, rs, up/down/left/right, lx= ly= rx= ry= in -1..1); Steam Input, plugging / unplugging and Steam's keyboard stay
  user-only).

## Clean up

Before reporting, kill every `tail -F`, `grep --line-buffered`, polling loop or monitor you started. They outlive
the task and keep a CPU core busy for days (2026-12-02: 23 leftover watchers made the laptop run hot).

## Report

Short: per check PASS / FAIL / SKIP (with the reason) and the key log lines, the screenshot list, what the
pictures show against what was expected, warnings/errors, the `patches:` line, and the restore/hash result.
Say plainly what wasn't tested and why.

## Keep it working

- When a test step misbehaves, fix `play.ps1` first, and update this skill in the same change.
- When a feature adds a startup log line, add it to `$required` in `tools/smoketest.ps1` too.
