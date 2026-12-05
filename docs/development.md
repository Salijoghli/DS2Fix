# DS2Fix development notes

Build, tests, code layout and how each fix works. For players: [README](../README.md) and [features.md](features.md).

## How the save backups work

Import hooks on the game's file functions. The game writes a save with `fopen(path, "wb")` and `fwrite` (MSVCR120),
so before that open empties the slot file, DS2Fix reads the old file into memory (one ~170 KB read on the saving
thread). A worker thread then writes the backup (to a `.tmp` name first, then renamed), skips it when it equals the
slot's newest backup, and deletes the oldest beyond the newest 20 of that slot. The same check runs for
`_wfopen`, `CreateFileA/W` with write access, the target of `MoveFileA` / `CopyFileA` and `DeleteFileA/W` (deleting
a slot from the menu is backed up too). Only files named `dssave<N>.dsav` count. The level is read from the save's
header (offset 0x23, see `tools/savelevel.py`).

## How enemy level scaling works

The game sets an enemy's level in steps, all through the creature's `setLevel`: the template's `Level`, then the
spawner's `LevelOverride` and the region table `base/enemy_levels_by_region` in `media/scripts.obsp` (one row per
area / room, one column per enemy class, e.g. `Z1_OS_08_01` x `construct_champion`), or a random level between a horde
spawner's MinLevel and MaxLevel; then the object's init applies the game's own New Game Plus scale. Right after that
the character's init computes its attributes from the level (each column of its class's stat table, `Level`,
`ExperienceGiven`, `Health`, `Damage`, `Defense`, `Resistance`, at that level, times the class's multipliers) and fills
its health. DS2Fix hooks the init between those two steps, so a raised level is used for everything the game derives
from it, exactly as if the area had that level. XP for a kill is the class table's `ExperienceGiven` at the enemy's
level (and the game cuts it for enemies below Death's level), so scaled enemies give the XP of their new level. Loot
isn't touched: the monster scripts drop it at the player's level (`dropLoot(..., getPlayer().Level, ...)`).

Only enemies of the game's Monster class that are hostile to Death (the game's faction rule) are scaled. Boss scripts
register their boss (`registerBoss`, the boss health bar) after it has spawned; with **Scale bosses too** off, DS2Fix
then puts it back to its own level (its health rescaled to the same share). Enemies that spawn during a loading screen,
before Death's level is known, are scaled on the first frame after loading (their health raised to the new maximum).
The decision itself is in `src/scalinglogic.h` (unit tested in `tests/test_scaling.cpp`).

In-game check: an empty file `DS2Fix_scalingtest` in the game folder (deleted at launch) forces scaling on for that
session and logs `ScalingTest:` lines for the next 5 enemies scaled: their level before and after, the attributes the
game computes at both levels against the class table's values (read with the game's own table lookup), the XP at both
levels, and two seconds later that the level held and health is full; then `ScalingTest: RESULT PASS|FAIL|SKIP`.
Enemies already at or above Death's level are raised by 3 levels for the check. Options in the file: `count=1-20`,
`raise=0-10`, `wait=30-3600` (seconds of play). It needs a save where enemies spawn (walk into a fight or re-enter an
area). See `src/scalingtest.h`.

## Build

Requires Visual Studio 2022 Build Tools (C++ workload, includes CMake and Ninja). Dependencies
([safetyhook](https://github.com/cursey/safetyhook), Zydis, [Dear ImGui](https://github.com/ocornut/imgui),
doctest) are fetched by CMake.

```
build.bat [path\to\Darksiders2.exe]
```

This builds `build/dinput8.dll`, runs the unit tests, and runs the patch check against the game exe
(default: the Steam install path). Any failure stops the script with a non-zero exit code. `build.bat quick` only
compiles (no input check, unit tests or patch check), for iterating; commit only after a full run. It compiles with
half the CPU threads (`set DS2FIX_JOBS=<n>` to change). Build speed: the DLL has a precompiled header for the system
and library headers, logging formats out of line (`logger::detail::VFormat`, so `std::format`'s engine isn't compiled
in every file), the settings registry is compiled once for the DLL and the tests, and the unit tests are built
without optimisation (`DS2FIX_NO_OPTIMIZE`).

## Testing

| Check | Where | What it catches |
|---|---|---|
| Unit tests (`ds2fix_tests`) | `build.bat` and GitHub Actions | Pattern parsing/scanning, ini parsing, a malformed or overlapping patch table, graphics preset table (valid values, each preset recognised, one change = Custom) |
| Patch check (`patchcheck`) | `build.bat` (needs the game exe, so not on CI) | A pattern that no longer matches or matches twice, a hook at the wrong address, a skip target that isn't an instruction boundary or leaves the function |
| Game driver (`tools/play.ps1`) | Local, launches the game | Scripted launch, key presses (DirectInput-visible scan codes), mouse clicks and screenshots, e.g. to load the save and compare a setting visually |
| Test session scripts (`tools/session/`, README there; recipes in `docs/test-recipes.md`) | Local, a combined in-game session: one backup, several launches | Backup once, launch into the world with a watcher that screenshots every probe `SHOT` line, drive keys / mouse / F2, close with the exit check, then restore: the launch's logs kept, new files moved aside (never deleted), every backed-up file, the game folder's file set, the DS2Fix backups folder and the Desktop zips checked against the backup (`ALL MATCH`, `SAME FILE SET`, `BACKUPS SAME`, `SAME ZIPS`) |
| Smoke test (`tools/smoketest.ps1`) | Local, launches the game | Launches via Steam, waits for the main menu, closes the game, and checks `DS2Fix.log` for every expected hook/startup line and for crash or failure lines, and the exit (`tools/exitcheck.ps1`) |
| Exit check (`tools/exitcheck.ps1`, optional `-Log <path>`) | Local, after a game run closed normally (the smoke test runs it) | The last run in the log has `DS2Fix: the game is closing`, then `DS2Fix: closed cleanly` (logged after DS2Fix's static teardown), and no new `CRASH`, first-chance exception or `HANG` line in between (the run summary's indented repeats of earlier ones don't count) |
| Mod Settings layout preview (`build/modpreview.exe [out_dir]`, built with the tests from `tools/modpreview`) | Local, no game | Draws every Mod Settings tab with the page's own layout maths (`src/modpagelogic.h`, rows from the registry via `src/modpagetabs.h`) for every screen of the unit tests, whole and cropped, as `build/modpreview/<tab>_<W>x<H>_<whole\|cropped>.svg` plus `index.html`, and prints each tab's columns, slots and lone rows. Placement only (boxes, text, tab strip, list area, scroll bar), no game art |
| Mod Settings test (`tools/modmenutest.ps1`) | Local, launches the game (or `-Attach` / `-Attach -Title` to a running test session) | Pause menu → Mod Settings: the page is built, a screenshot of every tab at its `SHOT` line, each tab's rows and headings read back from the movie and checked (on screen at the current resolution, inside the list area, on the grid, nothing overlapping, every row of a column with the same left and right edge, headings at that edge right above a row, nothing else shown in the pane, the tooltip of three rows on screen, right on its row (top on the row's top, 12 px in from its left edge, moved up / in only to stay on screen) and drawing letters, the tab icon's tooltip above the icon; a tab that scrolls also scrolled to its end), the Skip intro logo videos checkbox (read only at startup) toggled with Space and back (DS2Fix.ini changed, then byte-for-byte restored), Esc closes it (back to the pause menu, then Esc resumes, and Esc in gameplay must open the pause menu again; `-Vanilla` does the same round trip through the game's own Options); with the title section the same from the title menu |
| Restart test (`tools/restarttest.ps1`) | Local, launches the game (or `-Attach` to a running test session) | Pause menu → Restart from checkpoint → Yes: checks in `DS2Fix.log` that the game's load was queued, the loading screen came and gameplay came back (player position before and after), and that the save file was not written |
| Appearance test (`tools/appearancetest.ps1`, flag file `DS2Fix_appearancetest`) | Local, launches the game (or `-Attach` to a running test session started with the flag file) | For one armor slot and one weapon slot: sets another look in memory (the ini is not written), screenshots Death before / with it / after, and checks in `DS2Fix.log` that the same item stayed equipped (object, description, modifiers), a new visual was made from the other look's Visual name and put on Death, Death's attributes didn't change, the old look came back, and that the save file was not written |
| Item text check (flag file `DS2Fix_itemtexttest`, optional `delay=<s>`, `shots=<n>`, `hold=<s>`, `skills=0`) | Local, in a running game session with Death in gameplay (see `src/itemtexttest.h`) | Opens the Character Menu (its keyboard key), the Inventory tab, highlights every item of every gear category and reads the panel back from the movie: name, level, rows, More Info description and DS2Fix's help field; flags empty text, html shown as text, characters the menu fonts lack (bullets, arrows, thin spaces, ...), clipped values, a help field not in the rows' font / in black / with hidden lines / over a row; More Info once with the help (help hidden, description holds it). Then the Skills tab: every node's name and description, and on the first description longer than its box: scroll to the end (last line visible, scroll bar at the end) and drag the scroll bar to the top and the end. `SHOT` lines for the session's screenshots; `ItemTextTest: RESULT PASS/FAIL/SKIP`. Nothing is changed or saved |
| Startup check (flag file `DS2Fix_introtest`, optional `secs=<n>`) | Local, a game launch, no input needed: start the game and leave it ~15 s (see `src/introtest.h`) | Every Present from launch to the Start Game screen with the game's picture read back (average colour, brightest cell, lit %) and whether DS2Fix showed black instead, Bink opens / skipped finishes / first draws, device resets, window rect / foreground changes, loading and menu windows, and phase times (first present, first logo, logos done, loading screen, Start Game screen). `IntroTest: RESULT PASS/FAIL`: FAIL when a lit picture was shown while logos were skipped, a logo frame was drawn, or no logo was seen. LoadTimes' startup time runs to the first draw of the press-any-key screen |
| Resolution check (flag file `DS2Fix_restest`, optional `delay=<s>`) | Local, in a running game session (see `src/restest.h`) | Logs the resolution the game asked for, window, client and back buffer sizes, the Present rectangle and the HUD's Scaleform viewport; in a menu (opens the pause menu from gameplay) puts the pointer on known points and checks what the game's `GetCursorPos` gets and what the Scaleform movies report (`_xmouse`), and the game's `SetCursorPos`; runs again after a resolution change in the options; `live=1920x1200,2560x1440` changes the resolution through the options screen's own call after each run, then back; `vsync=0,1` / `fullscreen=0,1` toggle VSync (present interval, frame rate against the refresh rate) and Fullscreen (window style, size, place, then the cursor run) live, then back (never saved to options.dopt) (`ResTest: RESULT PASS/FAIL`) |
| Cursor check (flag file `DS2Fix_cursortest`, optional `delay=<s>`) | Local, in a running game session (see `src/cursortest.h`) | Opens and closes the inventory, Alt+Tabs away and back (in gameplay and in a menu), the Chronicle menu, the pause menu, the F2 menu over the inventory and the radial menu with real input, and logs the pointer's state after each step (`CursorTest:` lines, `RESULT PASS/FAIL/SKIP`); fails when the pointer is hidden while a menu needs it, or shows next to the F2 menu's own |
| Camera editor check (flag file `DS2Fix_camedtest`) | Local, in a game session started with the flag file | Opens the editor from the pause menu through the row's action, moves every value to both ends and checks the live camera (rendered FOV, camera distance to Death, rendered position for height / side, aim and shake factors), orbit and freeze, then Cancel: values restored exactly and `DS2Fix.ini` unchanged byte for byte; screenshots with the panel |
| Aim pitch check (flag file `DS2Fix_aimpitchtest`, optional `delay=<s>`, `secs=<s>`, `up=<deg>`, `off`, `fire=0`) | Local, in a running game session with an aimable gear selected (e.g. a `DS2Fix_devtest` with `gear=redemption`, `deathgrip` or `voidwalker` and `god=1`; see `src/aimpitchtest.h`) | Holds the aim key, moves the mouse up, holds, fires once (the fire input read from the input map while aiming: the gear button GAMEPLAY_POWERATTACK 0x1B, middle mouse by default; the gun's fire in context 6), moves it down, lets go; logs the player's aim yaw / pitch at the shot (what the fire code builds its direction from) against the view, notes and re-presses when the aim ends, and the aim camera's pitch, the camera matrix's pitch, the game's aim ray against the view, the limits (desc, used, orbit) and the camera's height above Death's feet; `SHOT` lines at the start, top, after the shot and bottom (`AimPitchTest: RESULT PASS/FAIL/SKIP`) |
| Sound check (flag file `DS2Fix_soundtest`, optional `delay=<s>`, `rolls=<n>`, `fps=60,0,30`) | Local, in a running game session (see `src/soundtest.h`) | Rolls a number of times at each frame rate cap and logs per roll Death's move states, the animation sound triggers and the sound events posted to Wwise; per cap, every roll sound missing from a performed roll, voices stopped by the voice limit and refused events (`SoundTest: RESULT PASS|FAIL|SKIP`) |
| Idle footstep check (flag file `DS2Fix_idletest`, optional `secs=<n>`, `phases=<n>`, `delay=<s>`) | Local, in a running game session with Death standing still, keyboard untouched (see `src/idletest.h`) | Alternates smooth keyboard movement on / off per phase and logs every second the keyboard move stick reads (non-zero as the game made them / as sent on), animation sound triggers (with the object each belongs to, "(you)" = the body you control, so a Soul Splitter twin or an NPC shows apart), step-like Wwise events and Death's move states (`IdleTest: RESULT PASS|FAIL|SKIP`; FAIL names the phases with sounds while idle) |
| Bloodless check (flag file `DS2Fix_bloodlesstest`, optional `delay=<s>`, `wait=<s>`) | Local, in a running game session (see `src/bloodlesstest.h`) | For the session, every enemy killed by something other than Death (summoned ghouls or crows) is credited to him like a Bloodless; logs each death with victim and attacker class and `BloodlessTest: RESULT PASS` once such a credit went through the game's own call |
| Save backup check (flag file `DS2Fix_backuptest`, optional `delay=<s>`) | Local, any game session, no gameplay needed (see `src/backuptest.h`) | Never saves the game: checks the exe's fopen import is hooked and the backup folder is writable, then runs the backup on a fake slot file in `%TEMP%` through the game's own fopen / fwrite (a write backs up, a read doesn't, unchanged is skipped, keep 2 prunes, off backs up nothing); `BackupTest: RESULT PASS/FAIL` |
| Ball check (flag file `DS2Fix_balltest`, optional `delay=<s>`, `wait=<s>`, `stuck=1`) | Local, in a running game session in the Drenchfort, or (`stuck=1`) in an Abyssal Forge ball room (recipe in `docs/test-recipes.md`; see `src/balltest.h`) | Drops a Drenchfort push ball 3000 units under its statue and checks that the put-back brings it back within 300 units; `stuck=1`: moves an Abyssal Forge ball into its trap (the Shadow Helm bridge) or next to Death, shortens the stuck wait to 8 s and checks it goes back to its spot as "stuck" (`BallTest: RESULT PASS`) |
| Foundry third heartstone check (flag file `DS2Fix_foundrytest`, optional `delay=<s>`, `wait=<s>`, `karn=1`) | Local, on a Foundry save with Karn, with the recipe's flags (`docs/test-recipes.md`; see `src/foundrytest.h`) | Puts the third heartstone on Rm12's floor (and Karn by his wait spot), shortens the fix's wait to 5 s and checks that Karn is asked again and picks it up (`FoundryTest: RESULT PASS`, `SHOT foundry_karn_pickup`) |
| Level-up hold check (flag file `DS2Fix_leveltest`, optional `delay=<s>`, `wait=<s>`, `scene=1`) | Local, in a running game session on a backup save (it gains a level; see `src/leveldefertest.h`) | Holds level-ups as a scene would (or waits for a real NPC dialogue with `scene=1`), gives the XP the level needs, checks the level stays until the hold ends and then goes up by one (`LevelTest: RESULT PASS`) |
| Climb check (flag file `DS2Fix_climbtest`, optional `delay=<s>`, `wait=<s>`, `step=<s>`, `fps=60,240,0`, `vanilla=0`) | Local, in a running game session with Death on a climbable wall (see `src/climbtest.h`, recipe in `docs/test-recipes.md`) | Holds Forward / Back on the wall at each frame cap and compares the climbing speed; logs the dt the climb code gets, its per-frame snaps, how often the stuck check refused the move and its counter; then the last cap once more with the fix off (`ClimbTest: RESULT PASS` = same speed at every cap with the fix; "the fix is what helps" when the run without it is slower) |
| Portal flight check (flag file `DS2Fix_portaltest`, optional `count=<n>`, `wait=<s>`, `fps=<cap>`) | Local, in a running game session; the Ivory Citadel statue puzzle (Z3_LD_Rm02) for a verdict, any portal flight for numbers (see `src/portaltest.h`, recipe in `docs/test-recipes.md`) | Hooks the portal exit state (only with the flag file) and logs each flight at the current frame rate: push-out speed, the exit point, distance and speed per second, the stick and the move check's stuck counter, where it stopped and the closest it came to the grate (`PortalTest: RESULT PASS` = reached the grate, FAIL = stopped short, SKIP = no flight near it). Run at 60 and 144+ FPS and with F2 "Move: stuck check per time" off to compare |
| Diagnostics check (flag file `DS2Fix_diagtest`, optional `delay=<s>`, `stall=<s>`) | Local, any game session, no gameplay or focus needed (see `src/diagtest.h`) | Header lines, patch summary and adapter line in `DS2Fix.log`; Export problem report (zip on the Desktop, left there: summary.txt first, README, the current log up to the export, DS2Fix.ini, CRCs, no Windows user name in text files, the Where block; with a save loaded, a `DS2Fix_devtest` with the summary's `goto=` line: start the probe with `delay=` long enough to load a save); a fake 12 s freeze of the game thread must give a `HANG` line with the stack, a hang dump and `Hang over`; a `Health:` line; hooks the Steam Cloud write in `steamclient64.dll` (passes every write through), a module the game unloads before DS2Fix's teardown, so closing the game afterwards and running `tools/exitcheck.ps1` checks a clean exit with such a hook (`DiagTest: RESULT PASS/FAIL`, with the run's error count not counting the probe's own `HANG` error) |
| Shop check (flag file `DS2Fix_shoptest`, optional `wait=<s>`, `talk=0`, `fixed=<text>`, `rolled=<text>`) | Local, in a running game session with a `DS2Fix_devtest` that puts Death next to Vulgrim (see `src/shoptest.h`): `goto=Z1_OS_RN_5B/-15637,-19585,12720` (first world, his Z1_OS_05 spot), `goto=Z1_OS_06/18694,764,13090` (first world, Z1_OS_06 spot), `goto=Z2_OS_Cave/-18297,-7108,2950` (second world), `goto=Z3_AO_01/2671,-42671,-700` (third world); each ~250 units from his spawn point (media/worlds.bin) on the way in, no facing (goto sets none). `fasttravel=Z1_OS_05_Vulgrim_Icon_01` is no good: it arrives at Z1_OS_05's Start, far from him. Vulgrim is only at a spot once the story brought him there | Switches the save guard on for the session (box purchases autosave). Within 700 units of a spot it does the interact key's action (the context manager, `fixes::gun::test::Interact`) until the conversation opens and selects its merchant option itself (the movie's own `getDialogOptions` / `selectDialogOption` calls); gives gilt and coins; highlights the Legacy Artifact (row names from the game's `CallbackItemDetails` answers, Up / Down presses) and buys one: fixed result, item popup recognised and answered (`SHOT shop_fixed`); then the Gilded Box: rolled result, item popup open (`SHOT shop_rolled`), closed with Space. `ShopTest: RESULT PASS/FAIL/SKIP` |
| HUD always-show check (flag file `DS2Fix_hudalwaystest`, optional `delay=<s>`, `timeout=<s>`) | Local, in a running game session with Death standing idle in gameplay (see `src/hudalwaystest.h`) | Holds `[HUD] HideAll` / `HideSouls` off and runs four idle phases through in-memory overrides: all `AlwaysShow*` off (10 s), all on (10 s), only potions (10 s), all off again (12 s); every 0.5 s logs the health bars (HudHealth `HealthControl_mc` _alpha / _visible, bar state), potion slots (hudcanvas `_root.gearmenu`, gearStayAlive, forceGearHide) and gilt counter (HudSouls `_root`, currentState, forceShow). PASS: every part shown (visible, _alpha >= 95) from 3 s on while on, the potion slots also without the health bars, and nothing that faded in the first phase still shown after the last (`HudAlwaysTest: RESULT PASS/FAIL/SKIP`) |
| Boss name check (flag file `DS2Fix_enemyinfotest`, optional `delay=<s>`, `wait=<s>`, `timeout=<s>`) | Local, in a running game session with a boss fight to start: a save before a boss, then e.g. `goto=Z1_MD1_Rm09` (Drenchfort, Gharn) or `goto=Z1_MD2_Rm17` with the dev toolkit, or the Crucible's boss waves (see `src/enemyinfotest.h`) | `[HUD] BossName` Game (no label, 6 s), then Top until the boss name has shown 10 s; every 0.5 s logs the decision, the boss bar's bounds and the label read back from the HUD movie (text, y, `textWidth`, text format: font, size, colour, glyph check); the label must show exactly with the boss bar, saying the boss's name, in the reticle name's font and colour, in letters (not boxes), at the top or under a boss bar that is at the top, never over it; `SHOT boss_name` for a screenshot (`EnemyInfoTest: RESULT PASS/FAIL/SKIP`) |
| Title timing check (flag file `DS2Fix_titletest`, optional `skip=1`, `settle=<s>`, `wait=<s>`, `list=<s>`, `menu=<s>`) | Local, a game launch with a test save in the save list's first slot; the game window in front (see `src/titletest.h`) | Plays launch -> press-any-key (`wait` s after it showed, default 6, then Space) -> save list (Space on the first slot) -> autosave notification (Space) -> main menu (Space: Continue) -> gameplay and logs `TitleTest: RESULT PASS/FAIL` with each step's time (launch to press-any-key, key to save list, load asked to main menu = the title load, key to gameplay without the probe's own waits) and the title loads' `LoadTimes`; `skip=1` times Start in your last save (no keys pressed, launch to gameplay; PASS only when it got into the game itself), `settle=<s>` with it: how long after DS2Fix's startup it picks the save (default 1) |
| Graphics test (`tools/gfxtest.ps1`) | Local, launches the game | Switches every graphics setting in game (DS2Fix.ini untouched) and checks that the picture changes and comes back and that each module reports the value: post effects, ambient occlusion (and the depth buffer it found), the game's SSAO override, stable lighting, draw distance, FPS cap; applies each graphics preset and checks every value it sets, Custom after one change, and Original against Ultra+ on screen. `-ShadowSweep` adds the restart-only shadow resolutions |
| Black bars check (flag file `DS2Fix_barstest`, optional `delay=<s>`, `hold=<s>`, `watch=<s>`, `force=0`, `lockon=0`, plus dev toolkit lines) | Local, in a running game session with Death in gameplay (see `src/barstest.h`) | For each bar set (cutscene, lock-on) and source (`forced`: the probe sets the camera's flag; `lockon`: it holds the Focus key, needs an enemy in reach; `scene`: cutscene bars the game switches on while it watches, e.g. after `goto=<region>` + `scene=<name>` lines in the flag file): the game's draw (bar height against `blackbarslogic::BarHeight`, back buffer top rows black), then hidden (no draw, kept height 0, the scene visible in the top rows); per-0.25 s lines, `SHOT bars_<set>_<source>_<game|hidden>` and `BarsTest: RESULT PASS/FAIL/SKIP`; settings switched in memory only |
| Minimap markers check (flag file `DS2Fix_minimaptest`, optional `delay=<s>`, `hold=<s>`, `sizes=<w>x<h>,...`, `res=<w>x<h>`) | Local, in a running game session with the minimap up (see `src/minimaptest.h`; recipe in test-recipes.md) | At the start size and each live size (default 21:9 2560x1080, 32:9 3840x1080, 16:10 1920x1200, then back; never saved), the game's marker placement (fix off) and DS2Fix's (on): every minimap draw's marker ring and each marker's place on screen against the minimap clip as the movie draws it (getBounds through Stage.visibleRect); per phase the offset in stage units, markers outside, `SHOT minimap_<W>x<H>_<game|fixed>`; `MinimapTest: RESULT PASS/FAIL/SKIP` (PASS: no marker outside with the fix at every size, its ring where the game has it at 16:9, at 16:9-or-narrower sizes exactly the game's placement for that size started fresh) |
| Graphics test (`tools/gfxtest.ps1`) | Local, launches the game | Switches every graphics setting in game (DS2Fix.ini untouched) and checks that the picture changes and comes back and that each module reports the value: post effects, ambient occlusion (and the depth buffer it found), the game's SSAO override, stable lighting, draw distance, FPS cap; applies each graphics preset and checks every value it sets, Custom after one change, and Original against Ultra+ on screen. `-ShadowSweep` adds the restart-only shadow resolutions. `-Places default` (tools/gfxplaces.txt) runs it at several places in one launch, Death put there by the dev toolkit (meadow, Tri-Stone, lava inside and out, Psychameron rune doors): the natural effects along a camera turn count there (heat haze, the game's light fades, depth of field, draw distance), Death's shadow is checked by taking him out of the scene with StableLights on and off, and frame times from each arrival are reported; `-Renderers DirectX9,Vulkan` repeats it per renderer (session-only switch), with stability lines, DXVK errors, contact sheets per place and a setting x place matrix (tools/gfxsheets.py) |

### Code layout

All hook locations live in `src/patches.h`. Fix code resolves them from there, and `patchcheck` verifies the
same table, so the two can't drift apart. Add new hooks to that table.

At exit the game calls `SteamAPI_Shutdown` (it unloads `steamclient64.dll`) before Windows tells DS2Fix the
process is ending; DS2Fix logs "the game is closing", then its static destructors run. A `SafetyHookInline` /
`SafetyHookMid` destructor writes the hooked function's original bytes back, so a hook on code in a module that can
be unloaded first (anything outside the game exe and the system DLLs it imports, e.g. the Steam Cloud write hook)
must be a never-destroyed object (`SafetyHookInline& h = *new SafetyHookInline;`), or the exit crashes writing to
the unloaded module. The logger's statics live in the library init segment (`#pragma init_seg(lib)` in
`src/log.cpp`), so they outlive every other file's, and its last one logs `DS2Fix: closed cleanly` once the
teardown is done (`tools/exitcheck.ps1`).

GitHub Actions builds and tests every push. Pushing a tag like `v0.1.0` also publishes a release with
`DS2Fix.zip`.

## How the menu works

The menu is a Dear ImGui overlay drawn at `IDirect3DDevice9::Present`. It is the developer menu: only the Dev tab
(the toolkit, test switches and diagnostics); it shows no settings (every setting is on the Mod Settings page, the
few the page leaves out, `Setting::page` false, only in `DS2Fix.ini`). Mouse input comes from the game's Raw
Input stream (`GetRawInputData` is hooked and blanked for the game while the menu is open). The Mod Settings page is
generated from the settings registry in `src/settings.cpp`; unit tests fail if the shipped `DS2Fix.ini` and the registry
differ (keys or defaults). The registry holds only player choices: fixes and confirmed behaviour have no setting, and
tuning numbers are constants (possessed carry-over 10 %, voice limit 256, 20 backups per slot). Developer switches
live in the F2 Dev tab (`src/menu/devmenu.cpp`): Testing (session-only toggles for behaviour still being tried) and
Diagnostics (`[CrashLog] Enabled`, `[Debug] VerboseLog`, still read from the ini when present, not in the shipped one).

## How the Mod Settings page works

The game's Options screen (movie `CharacterMenu_Options`) is laid out and run by its own ActionScript: four panes of
rows (checkbox rows and slider rows from the game's shared UI library), four tab icons, and calls to the game only to
read options and to report changes (`setOption`). When **Mod Settings** is chosen, DS2Fix gives the game its own
Options choice and takes the screen over as it opens: it copies the Game pane once per DS2Fix tab, fills each copy with
copies of the pane's checkbox / slider rows and of its heading (one row per setting, a heading per section), points
the tab icons at the copies and lets the movie's own code wire up focus, tabs and listeners. Changes reaching the game
as `setOption` for DS2Fix's rows are kept from the game and written through the settings registry
(`settings::Write`). The page is a grid: up to three columns that fit the visible part of the screen, every row of a column with its body (the dark backing) at the same left and right edge (checkbox rows at the game's size, slider rows narrowed to that width and flattened to a slot with `_xscale` / `_yscale`, their pointed ends reaching past the column; a checkbox row can't be narrowed, CLIK's scaled Constraints would shrink its label field), every row and heading one slot (43.75 px) on the same lines in every column, every column's first slot a title slot (a heading, or empty where the column goes on with a section, so every column's rows start on the same line), no lone row of a section in a column, sections whole where they fit (the tab strip without its upper box and raised 36 px, so the list has 9 slots); a tooltip (a `createTextField` with its own TextFormat in `$MenuFontLarge`, as a new field's default font draws boxes) shows a setting's short help (`settings::Tip`) right on its row (its top on the row's top, 12 px in) while the mouse rests on it, and a tab's name above its icon; long tabs scroll with the mouse wheel (the page reads it itself; `fixes/menuscroll` sends no arrow presses then), by dragging the scroll indicator, and with the focus. Tabs past the game's four get one of the character menu's category icons (`CategoryIconMC` from `SH_CLIK_Library`, attached on `m_PageMC`) over an invisible copy of a game icon that does the click. The layout maths (grid, headings, scrolling, tooltip placement, and the on-screen / grid / overlap check the in-game probe also uses) is in `src/modpagelogic.h`, unit tested for every tab at 16:9, 16:10, 21:9 and 4:3; the movie's positions are the SWF's constants, never read back from the copies while they are built. Details in `src/menu/modpage.cpp` and `docs/native-mod-menu.md`.

## How the camera editor works

`src/menu/cameditor.cpp`, drawn by the F2 menu's ImGui overlay. Opening sets a request; the overlay's Present tick then
closes the F2 menu and, while the game is paused (pause menu, Mod Settings page), taps Esc once a second as a player
would (Back on the page, then resume), until the game has been in gameplay for a quarter of a second (at most 5 taps
in 12 s; logged as `CameraEditor: ...`). Values are applied live without the ini: `fov::SetScaleLive` and
`camera::SetLive` change what the existing hooks use, so the camera reacts exactly as it does with those settings
(distance through the camera state, height / side offset through the rendered camera matrix). The orbit preview turns
only the rendered copy of the camera matrix around the platform camera's focus point (Death), like the height / side
offset, so the game's camera never moves. The HUD is hidden through the HUD module's hide flag, and the freeze holds
one pause count of DS2Fix's own (as the pause menu does), given back when the editor closes or a loading screen starts.
Save writes each value whose text differs from the ini through the settings registry (as the menus do); Cancel puts
the opened values back exactly. Input to the game stays blocked until Esc / Enter are released, and their release is
hidden from the game.

In-game check: an empty file `DS2Fix_camedtest` in the game folder (deleted at launch) opens the pause menu, chooses
the Camera editor row's action (the editor has to close the pause menu itself; `frommenu=0` opens it from gameplay),
moves each value to its minimum and maximum with the editor's own steps and checks what the game uses (the rendered
FOV against the camera's own FOV scaled, the camera's distance to Death, the rendered camera position against the
game's own for height and side, the factors the aim and shake hooks read), tries the orbit and the freeze, then
cancels and checks that the live values are exactly the opened ones and `DS2Fix.ini` is unchanged byte for byte.
Screenshots with the panel go to `DS2Fix_camedtest_captures\`, the result to `DS2Fix.log` (`CamEdTest: RESULT
PASS|FAIL|SKIP`). `delay=<s>` waits longer before starting. It needs Death on open ground with no wall right behind the
camera. See `src/camedtest.h`.

## How the title into the game works (timing, Start in your last save)

`src/fixes/title.cpp` (details there), measured by `LoadTimes:` and `Title:` lines in `DS2Fix.log`.
The game's way in: press-any-key screen -> save list -> autosave notification (Space accepts) -> the picked save's
world loads behind a loading screen (`Save.loadGame(slot)`, the title load) -> main menu with Death in his world ->
Continue. Run 30 baseline: launch to press-any-key 5.4 s, key to save list 0.35 s, load asked to main menu 4.4 s,
main menu to gameplay 1.8 s. The title movies are told apart by their file name (`_root._url`, %-escaped), the save
list also by its window name; `Save.loadGame` is hooked only to time the load request.

- **Start in your last save** (`[IntroVideos] SkipTitle`, off by default): DS2Fix takes the player's steps through
  the movies' own ActionScript: the press-any-key screen's `_root.onExit` (what its button animation ends with), the
  save list's row of the active save slot (`selectedIndex`, read back before going on) and `_root.activateSelectedGame`
  (only for a plain save; empty, damaged, recovered or content-restricted rows leave the save list to the player;
  and only 1 s after DS2Fix's own hook installs are over: picked during them, run 31's load took 7.5 s, not 4.4),
  the autosave notification's Accept (`_root.OnButtonClick` with its `m_Button1`, what Space does), and the main
  menu's first row when it is Continue (`_root.OnMenuListItemClick` with that row, once the menu is set up). Shift or
  Esc held while the game starts (or pressed before Continue) stops it; a step with no next screen in 90 s stops it
  too. `SkipTitle:` lines in the log.
- **Tried and dropped: title loads without the frame cap.** The title load looked frame-paced (main thread idle 79%
  in the limiter's wait), but uncapped it took longer (run 30: 5.36 s / 728 frames against 4.37 s / 258 frames at
  the 60 FPS loading cap), so it keeps the cap.
- **Tried and dropped: loading the save early** (at the press-any-key screen, then at the save list). A level load
  (0x14015EAFC) and a playing Bink video (0x1407417E8 / 0x140743D68) take the same one-user memory block
  (0x140126B90, flag 0x141EEC96E); taken twice, the game sleeps 10 s and crashes on purpose. The title's background
  video holds it on both screens: run 29 crashed in every launch at the press-any-key screen, and in run 30 the block
  never came free at the save list (12 s). The game's own title load starts only once that video has stopped.
- **Loader threads**: the "thread 0x140a175dc" Sleep that looked like loader polling is an idle heartbeat (no work,
  nothing waits on it), so it is left alone; the load lines now give the loader threads' CPU time and the game's
  waits by call site instead.

## Deathgrip on creatures (findings, vanilla)

The game's only Deathgrip marker outside aiming is the GhostHookPoint effect, spawned by the scripts of grab points
(traversal nubs, flip walls, heartstones, Dead Lord / Archon / Construct boss weak points). Creatures get none. The
Deathgrip gear keeps a target record (+0x490..+0x528: type +0x4A0, target-valid flag +0x520, objects at +0x4B0 / +0x4B8);
the game's GhostHookConditional pulls only when both type and valid are set. The DS2Fix_griptest probe (griptest.cpp)
logs that record, the interact prompt and the aim reticle state. On the Swarm's phantoms (swarm/swarm, body
PhantomBody) the record is type 4 with valid always 0, also while aiming with Deathgrip (record type 0 then, reticle
state flickering 1 / 3), and no pull happens. The Swarm is not among the creatures with a "grabbed by Deathgrip" state
(MonsterGhostHookGrab in scripts.obsp: constructs, skeletons, makers, human ghosts, vengeful spirits, ...), so the
game sees the phantom as a candidate but never validates it: vanilla behaviour; DS2Fix doesn't touch Deathgrip
targeting.

## How the lift, horse aim and arena fixes work (user reports, 2026-12-02)

- **Lifts** (`src/fixes/camera.cpp` "Moving platforms", decision in `src/liftlogic.h`, unit tested): the on-foot camera
  is carried with Death's moving ground object (the character physics' contact under his feet); a jump that takes off
  during a ride or within 0.5 s of one gets no jump camera hold, because the hold keeps the camera at its take-off
  height in the world while the lift goes on moving Death. Rail cameras (`TrackCameraState`, elevator rides) get no
  height / side offset. F2 Dev > Testing: "Lift: camera rides along", "Lift: jumps keep the game's camera", "Rail
  cameras: no height/side offset". Check: `DS2Fix_lifttest` (docs/test-recipes.md).
- **Aiming on Despair** (`camera.cpp` "Aim on the horse", `src/horseaimlogic.h`, unit tested): the horse aims with the
  same `TargetCameraState` as on foot. Centred behind Death (the on-foot aim view: no side offset) the reticle's aim ray
  ran through Death into the horse (2026-12-02), so while the gear owner's mounted flag is set (`gearscroll::Riding()`)
  the game's side / up offset stays (`ruintargetcamerastate`: side 60, up 0; the ray runs that far beside Death at any
  distance). Since 2026-12-05 the zoom and FOV change are left out like on foot: the aim camera's distance and FOV are
  the riding camera's just before the aim (the game's aim camera: 150 / 55); focus height and pitch limits are the
  game's, no aim higher. F2 Dev > Testing "Horse: the game's aim camera" (on = the game's own aim camera). Check:
  `DS2Fix_horsetest` with `aim=1`.
- **Arena fights after the last wave** (`src/fixes/arena.cpp`, `arenalogic::PointSet`, unit tested): the game empties a
  `SpawnMonsterEventModule`'s spawn point list right after its last spawn (0x1406B47D1, after output 2 "Done
  Spawning"), and the fight's area came from that list, so a stuck last enemy was never brought back. The spawn-step
  hook now reads the list before every step and the fight keeps every point it saw. F2 Dev > Testing "Arena: keep the
  spawn points". Check: `DS2Fix_arenatest` with `done=1`.

## How aim higher works

The aim camera (TargetCameraState: Redemption, pickup guns, Deathgrip, Voidwalker) keeps its pitch within its
TargetCameraStateDesc's MinTiltAngle (+0x50) .. MaxTiltAngle (+0x4C), in degrees from straight down (90 = level). The
game's values: `base/targetcamerastate` (every aimed gear on foot; the guns, grabbable and no-weapon descs inherit it)
55 .. 125, i.e. 35 degrees down and 35 up; `base/ruintargetcamerastate` (aiming on Despair) 75 .. 150 (15 down, 60 up);
the engine default is 45 .. 145. Three places clamp: the state's activation (0x1401C34E4), the mouse / stick look
(0x1401C4E04) and the recoil kick in the update (0x1401C3EB4). DS2Fix hooks the update and raises MaxTiltAngle for the
length of the call (put back right after), so look and recoil allow the higher limit. The update then builds the camera
matrix as an orbit around the focus point (Death + focus height): T(side, up, distance) * Rx(pitch) * Rz(yaw) *
T(focus). Above level the orbit takes the camera below the focus point, so after the update, while the view's pitch is
above the orbit limit (the game's MaxTiltAngle, lower where the camera would come within 25 units of the height of
Death's feet), DS2Fix moves the matrix's position back to the orbit at that limit and leaves the rows (the view) at the
full pitch: the camera stays put and only the view turns. Once Death's focus point would sink more than 65% of the half
vertical FOV below the view's centre, the camera slides horizontally toward him at the same height (`KeepInFrame`), just
enough to keep him there, down to 50 units from the focus point (closer would be inside his back); only at the very top
of the range does he leave the view from the bottom. Never lower (the floor), and the rows stay, so the reticle stays
true. The game computes its aim ray (0x1401C5284: the reticle through this matrix, the next update; aim yaw / pitch at
+0xB0 / +0xB4, copied to the player +0xA70 / +0xA74) from the same matrix, so shots go where the reticle points. Math in
`src/aimpitchlogic.h` (unit tested). Always on at 80 degrees; the aim pitch probe (`DS2Fix_aimpitchtest`) can switch it.

## How Restart from checkpoint works

The pause menu row is added like Mod Settings (`src/menu/native.cpp`). Choosing it hands the game a Quit choice, so the game opens its own Quit confirmation, which DS2Fix retitles; No and Back go to the game as usual. Yes is kept from the game and runs, through the game's own ActionScript-to-script bridge, the same calls as the game's "Load Last Save" script module: `Save.loadContinueGame()` (queues a load of the active save slot, the save the main menu's Continue loads), `WindowManager.setWindow("ui_core/loadingscreen")` (closes the pause menu, shows the loading screen) and `WindowManager.setUITransition("ui_hud/hud", "Hud", 3)`, the same sequence as the game's own in-game Load Game. Each call, its result, the load as it goes (save manager, game state, new player object, window in front) and the return to gameplay (with the player's position) are written to `DS2Fix.log`.

## How smooth keyboard movement works

The player controller's update (`0x1402D3A28`) asks its active input map for the move stick (vtable slot `0x70`), then applies a 0.35 radial dead zone and turns it into a camera-relative move. With a controller that is the pad map, which reads the left stick. With keyboard and mouse it is the keyboard input map's `GetMoveStick` (`0x14016B66C`), which builds a digital stick from the bound keys: x = Move Right - Move Left, y = Move Back - Move Forward, each -1, 0 or +1. DS2Fix hooks that function and, only when it is called from the player controller, turns the direction it returns toward the keys' direction at the turn speed (keeping the keys' length), in `src/smoothmove.h` (unit tested). Releasing the keys returns zero at once; turns of 135 degrees or more are not eased. An in-game check (`DS2Fix_movetest` flag file, `src/movetest.h`) presses W, W+D, D, W, S with the setting off and on and logs the direction the game gets over time.

## How the sacrifice carry-over works

An item's properties are `ItemModifier` objects in a list on the item; a special ability is the modifier labelled
"Special Ability", and what it does (extra elemental damage, on-hit and on-crit effects) is in that same modifier.
Possessed weapon level-ups add their new stats to the weapon the same way, and the game saves every modifier of an
item in full, so a modifier added there stays in the save. DS2Fix hooks the game's feed function (it gets the
possessed weapon and the items being sacrificed): it notes their special ability modifiers first, and when the game
reports the sacrifice as done, rolls for each one (not when the possessed weapon already shows 4 attribute rows:
the item panel lists a modifier when it has a label and an attribute modifier, 0x1402BCFF0, stats and special
abilities alike; the F2 "always carry over" switch only forces the roll). Nothing tells the player the result; the
log does. On a win it builds a copy with the game's own allocator and
`ItemModifier` constructor (label, level offset and attribute modifiers copied, the combat effects shared with the
sacrificed weapon, which the game destroys right after), adds it to the possessed weapon's modifiers and attaches it
with the game's own attach call, then runs the item refresh the game runs after a level-up. Abilities whose effect is
in the weapon's own script (Midas Touch spawns gilt from Goldbringer's script, for example) have a modifier that is
only a label: it is copied the same way (name, tooltip, save), and while the possessed weapon is equipped DS2Fix runs
that script for it. Those scripts all work the same: on equip the weapon registers itself as an event handler of its
owner (`getOwner().attachEventHandler(this)`, or sets a player flag / adds a buff), and the owner's events then reach
it (`onHitVictim` for hits, `onKilled` for kills). DS2Fix keeps a stand-in of the source weapon's class, attaches it to
the possessed weapon's owner with the inventory's own attach, gives it the possessed weapon's description (the scripts
only act on hits with a weapon of their own type) and raises `onEquip` on it, the call the game makes when an item
is equipped; on unequip it raises `onUnequip` and detaches it. A stand-in starts only in gameplay and only once the
game has attached the weapon (its own container pointer +0x320 set): during a save load an equipped weapon is listed in
its container with that pointer still empty, and stand-ins attached to the listing container then never got a handler
call (2026-12-03 report: Fate, 0 script calls in 18 hits; the ones started in gameplay got every hit). A failed start
is tried again every 10 s. A watcher checks the equipped items of the body in control four times a second, so this
also comes back after loading a save. Soul Splitter switches the body in control (each split body has its own gear);
the body left behind keeps its stand-in, so a switch only parks the running ones (no calls into them) and takes them
up again when their body, weapon and container are back in control. A load parks everything; parked stand-ins whose
weapon isn't back after it, and the oldest beyond 8 parked, are dropped without calling into them (container pointer
cleared, released), as are all parked ones when a different Death object appears (death and respawn). Stand-ins run
only on Death himself (his class's vtable slot 0x708 is `addBoatmanCurrency`, as in `cheats.cpp`): the split bodies
share Death's inventory, and a stand-in started on one added its buff there for good. Fate's buff item
(`items/enhancement_guillotine_buff`, `sacrificelogic::EquipBuff`) is saved with the inventory, so every `onEquip`
without its `onUnequip` left one more in the save (v0.6 restarted the script on every load and switch; a report save
had 134). A start notes the buff its `onEquip` added (the one new item of that class), and `Dedupe` takes every other
one out of Death's inventory with the game's `Container::removeItem` (what Fate's own `onUnequip` uses; `kContainerRemove`
+0xA7) right after a start and every 10 s, logged with the counts (`Sacrifice: 135 items/enhancement_guillotine_buff
items in the inventory: 134 extra removed (N of them equipped), 1 kept`). Each buff gives Critical Chance from
`base/Misc_Modifier_Values` `GuillotineCriticalChance` at its own Level (the combo count when it was last updated: 10 at
levels 1-4 up to 18 at 40). The minute line of Fate also gives the crit count, to compare before and after. The panel line is a text field DS2Fix adds to the sacrifice panel of the
inventory movie, in the rows' own font: in the free right column or under the candidate's property rows; with all six
rows shown there is no room left inside the box under them (about 10 px above the frame; a backing drawn past it showed
as a strip below the box, 2026-12-03 screenshot), so it goes on the header line beside the candidate's name
(`m_ItemHeader`, from where its text ends, at least the right column, to the inner right edge, down to row 1's top;
right-aligned like the game's `m_LevelRequirement` there, not while that shows; `sacrificelogic::HeaderSpot`). Only
if that fails too does the backing extend the panel.

A possessed weapon's level-ups append their new stat modifiers after a carried-over ability, and
the item panel lists modifiers in list order, so before each item panel DS2Fix moves a possessed weapon's special
ability modifiers to the end (only the order of the same references changes; the next save keeps it, so older saves
come right too). The level-up preview ("The following attributes will increase", `0x14059E68C`) makes one entry per
attribute modifier of every modifier; a special ability's label attribute has no attribute (id -2, shown as "INVALID
ID -1 > -1"), so DS2Fix takes entries without an attribute out of that list (`sacrifice.passiveIncreases`).

Does a carried-over ability fire (`src/fixes/sacrificefire.cpp`, logging only): hooks that count and then run the
game's code. The script event raise (`0x14052D718`, (object, Name* event, Handle* arg)): the player's `onHitVictim`
with its HitInfo is one hit, its `onKilled` one kill; HitInfo byte +0x158 bit 0x20 is IsCritical (its property's copy
function `0x14067B170`, vtable slot 9 beside the init `0x14067B060` that names it; +0x154 bit 0x20 is DoesHitPause,
copy `0x14067B040`, which v0.6 read as the crit bit; the first 5 hits log both). The handler call it makes for every
event handler (`0x1403AA7A8`, reached through the raise's call at +0x183): a call into a script ability's stand-in is
its script running. The Enhancement combat effect's apply (`0x1406F13C4`, a vfunc; the class name is the Name at
effect+0x58): the data abilities fire by applying an enhancement (Defile: `enhancement_elemental_defile` on a crit,
50 %; `sacrificelogic::kFireSpecs`). Script abilities never go through it: Fate adds `items/enhancement_guillotine_buff`
to the inventory on equip (`getInventory().addItem`) and on every hit on a monster with the weapon's type sets the
buff's Level to `getCurrentComboCount()` and calls `executeEvent("updateMods")` on it (scripts.obsp; the buff's
`updateMods` copies its Level to its CriticalChance modifier); Execution and Might of Saron add their buff items. So
for them the script call by name (`0x140105480`, the call `executeEvent` makes; `fixes::barrier` keeps a mid hook on
it and passes each call to `sacrificefire` through `SetScriptCallListener`) is watched while a stand-in's trigger
handler runs: a call on another object than the stand-in and the HitInfo is the script acting, i.e. its own condition
passed (`sacrificelogic::kScriptTriggers` names each condition). Log: `watching <ability> ...: trigger: <condition>`,
the first 5 trigger handler calls per ability (`Fate script got onHitVictim (a critical hit): trigger met: updateMods on
items/enhancement_guillotine_buff` or `trigger not met (needs ...)`), the first 5 fires of a data ability, then each
minute `Defile: trigger (critical hit) met 12 times in the last minute, fired 6 times (50% chance: about 6 expected)`
or `Fate: its script got 22 of 22 hits in the last minute; trigger (...) met on 18 of them; its buff item in the
inventory: 1 (1 expected)`. Warnings: a data ability with about 10 fires expected and none (`Defile: 0 fires in 30
crits - not working?`), a script ability whose handler got none of 10+ hits (`Fate: its script got 0 of 18 hits - not
running?`: the stand-in isn't attached). A script that runs but never meets its condition in 20 calls is an info line.
Not watched: data abilities without an enhancement (Bloodlust), equip-only scripts (Blackened Heart, Grim, Demonheart,
Blademaster).

The question before a sacrifice: the game asks only for possessed weapons. On Sacrifice the sacrifice screen
(`PossessedFeedInterface.onSelectionPopupClick`) calls the inventory script's `needsFeedConfirmation(container,
index)` (`ui_inventory/charactermenu_inventory` in `scripts.obsp`: `getItem`, then `Game.isPossessed(item)`); on true
it calls `confirmFeedOperation`, which opens the game's `ui_core/genericpopup` with `$UI.FeedItem.Header` /
`$UI.FeedItem.Confirmation` (MenuMode `FEEDCONFIRM`), and Yes runs the movie's `onFeedConfirm`, the sacrifice. A
legendary (special ability, not possessed) got no question, since only DS2Fix lists them. DS2Fix works its question
out with the highlighted candidate's rows (`WarnFor`, by container index), answers `needsFeedConfirmation` with true
for it (ExternalInterface filter; `gfx::SetExternalResult`, the AS2 MovieRoot's SetExternalInterfaceRetVal, vtable
slot 0xE0: GFx clears the return value before the handler runs and hands it to ActionScript after, 0x140C85643 /
0x140C85671) and asks the native menu to show its text in place of `$UI.FeedItem.Confirmation` for that one popup
(`menu::native::SetPopupText`; the popup is fitted to the text as the other game popups). Title, buttons and the Yes
path stay the game's. The game's own text is logged once (`Sacrifice: the game's sacrifice question: ...`). F2 Dev >
Testing "Sacrifice: ask before a legendary" switches it off for comparison.

Developer test: an empty file `DS2Fix_sacrificetest` in the game folder makes DS2Fix check the copy once in gameplay
(with the roll forced to win) on a possessed weapon, for a data ability and a script ability from the inventory (for
the script one it also starts and stops its script, and with Fate checks its buff), and take it all off again within
the same frame; nothing is sacrificed or saved. See `src/sacrificetest.h`.

## How the in-game scene skip works

The short scenes are DSCinematic sequences (worlds.bin "cinematic" objects): a director (length, takes the camera,
the game's own Skippable flag) and tracks of camera states, curves, animations, timed script events (VisScriptTrack),
sound, VO, fades and so on. Level scripts start them with a CinematicModule and hang their follow-up (control back,
"..._Completed" save flag, door, next wave) off its onCinematicComplete output. Of the 641 scenes, 60 are flagged
Skippable (story cutscenes, videos); 451 camera scenes are not. The game's own skip stops a sequence where it is and
reports "skipped" (output onSkipped), which the scripts of the unflagged scenes don't listen to, and events after that
point never fire, so DS2Fix doesn't use it as is (`src/fixes/cutsceneskip.cpp`):

1. For main scenes without the flag it switches on the game's own skip prompt (any key after 2 s shows Skip, a second
   press confirms), and adds the skip key. The prompt's state lives in the DSCinematic (+0x30: shown, confirmed, delay
   2 s, shown at, shown for 5 s; set up only by its constructor 0x14030B418 and never cleared by the game), so it is
   cleared when the scene starts again (logged `skip prompt state left from an earlier play ... cleared`). The game's
   show check asks the active input device and missed keyboard presses in a test session (Enter at 2.4 / 3.0 s in
   `Intro_Cine` showed nothing), while its confirm takes any key or button still held (once DS2Fix showed the prompt,
   the same 0.1 s Enter confirmed it a frame later). So for the keyboard DS2Fix decides both (raw keyboard filter,
   `cutscenelogic::PromptShows` / `PromptConfirms` / `GameConfirmCounts`): any fresh key press (not auto-repeat, not a
   key held from before the scene) after the 2 s delay shows the prompt when it isn't up (DS2Fix sets shown and the
   time after the game's update; the game draws it and hides it after 5 s; logged `skip prompt shown by DS2Fix`);
   only a fresh Enter with the prompt up for 0.3 s confirms it (logged `skip prompt confirmed with Enter`), so the
   press that showed it never skips and movement keys never do. The game's own confirm counts only when a controller
   was used last (`input::PadUsedLast`, the game's pad flow); from the keyboard or mouse it is undone (skipped flag
   and the prompt's confirmed byte cleared; logged once `the game's skip prompt confirm from a key or mouse button
   undone`): the skipped flag is cleared and, since the game's confirm writes the word 0x100 (confirmed set, shown
   cleared), the prompt is put back up with its shown-at time (`cutscenelogic::UndoGameConfirm`), so it stays drawn
   and the next fresh Enter confirms it. Without that, an Enter that opened the prompt (still held the next frame, so
   the game confirmed it) left no prompt, and every later Enter showed and lost it again (session 4, H). Space, Esc
   and a left click skip at once as before.
2. A skip fast-forwards the scene to its end within the frame: the sequence's own update runs in ~100 time steps
   until the director says it is over, so every track ends in its final state and every timed event fires in order.
   Sound, VO, rumble and camera shake triggers are muted on the way.
3. The stop takes the game's skip path (camera back at once, cinematic sounds stopped), then the skipped flag is
   cleared, so the CinematicModule is told a normal finish and the script carries on as if the scene had played.
4. Scenes whose script runs timed steps alongside them (world-time delay chains started with the scene: spawns,
   move states, method calls; `src/cutscenetimed.h` lists the 128 whose last step comes after 1 s). Skipping before
   them gave the script its "finished" first: in the Z2_MD3 Lich intro the helpers were summoned after the finish had
   set everyone to combat, and later the throne gave no Action prompt; in the Samael intro Death walked on slowly
   (7). Holding the skip until the last step (v0.6.x) made many scenes wait seconds or not skip at all (DLC rooms:
   `DLC90_Rm02_MageReveal_Cine_01` held until 12.8 of 15 s, `DLC60_Rm07_Sorcerer_Cine_01` not skippable). Now the
   script's delays run on with the fast-forward instead: a DelayModule's Start makes a one-shot timer in its world's
   timer list (World +0xA0; `kDelayInput`, `kTimerTick`: timer +0x10 duration, +0x14 elapsed, +0x18 one-shot, +0x19
   removed, +0x20 the module, +0x28 its callback, which fires the module's output 0 and restarts it if it loops).
   With every fast-forward step of the scene, each running DelayModule timer of the scene's world (and Death's) is
   moved on by the same time, and those that come due fire in due order, the way the list's tick does it (marked
   removed, then the callback), so steps and scene events happen in the scene's order (Samael: the 5 s walk, then
   the scene's EndWalk at 12 s) and every step due before the scene's natural end has run when its finish is told.
   Delays due later are moved on by the scene's remaining time, as if it had played. Looping delays keep their own
   pace; at most 256 fires per skip. Since a delay may play another scene, the fast-forward now runs at the start of
   the CinematicManager's update (`kCineManagerUpdate`) in the frame after the press, not inside its loop over the
   playing scenes (that loop reads the array's begin and end once; a scene played meanwhile would be appended to it).
   Logged `CutsceneSkip: the script's delays ran on ...` and one line per fired delay (first 12). Without those
   game functions (not found), or with F2 Dev > Testing "Skip runs the scene's script delays" off (until confirmed in
   game), the skip waits for the table's time as before, and the game's skip prompt isn't shown until then (or at all
   for a scene that can't be skipped).
5. The skipping press is kept from the game (a raw keyboard filter; a left click, which skips too, by the raw mouse
   filter): while such a scene plays, Esc, the skip key's and the click's press and release never reach it, and
   after any skip Esc stays blocked until the keys held at the skip are released plus 200 ms. Without this the game
   opened its pause menu about 0.1 s after an Esc skip.
6. Esc / Start after any scene: the game opens its pause menu on the pause key's release, so a press that skips a
   scene the game handles (its own skip prompt, in its cutscenes or in these; a video; leaving an NPC dialogue) and is
   let go after the scene ended opened the pause menu in gameplay (v0.6.0, a scene in Z4_LD_04). A release whose press
   came during a scene (cinematic or NPC dialogue camera, a Bink video) and that arrives after the scene ended is kept
   from the game (Esc: raw keyboard filter; Start: pad filter, which keeps reporting the button held), and a press
   within 0.3 s of that end, when the key was pressed in the scene within 0.5 s of its end, counts as the same skip.
   The game then still thinks the key is held: it gets the release at the next scene or loading screen, or the
   player's next press settles it. Decision logic in `src/escguardlogic.h` (unit tested); F2 Dev > Testing "Esc /
   Start after a scene" switches it until confirmed. In-game check: `DS2Fix_cutscenetest` with `first=5` (Enter shows
   the game's prompt, Esc confirms it and is held past the scene's end; the release must be kept and the pause menu
   must stay closed).
7. Control back after a skip. The table in 4 followed only Delay chains, but the level scripts hang the "walk Death
   into the room" chain off `enablecharactercontrolmodule`'s third output (InputDisabled, fired by the scene start's
   "control off"; its events in `scripts.obsp` are Out, InputEnabled, InputDisabled). v0.6.0, Z4_LD_08 `Intro_Cine`
   (the Samael boss intro, 12 s): start -> control off -> 5 s -> Death `Special - Walk Forward`; the scene's own
   VisScript event `EndWalk` at 12.0 s sets him back to `Idle - Move`. Skipped at 3.3 s, `EndWalk` fired in the
   fast-forward, the finish gave control back and 1.7 s later the walk started with nothing left to end it: Death
   stuck in a slow scripted walk. `tools/cutscenelate.py` lists the scenes whose start chain (through those outputs)
   sets Death's move state later than the table says; the seven where that state holds him or ends such a hold were
   raised / added (`Intro_Cine` waited until 5.3 s; now the walk's delay runs in the skip itself, see 4). As a
   safety net for any scene (`cutscenelogic::AfterSkip`), from the skip until the scene's natural end + 1 s, while
   no other scene, dialogue camera or video plays: Death in a move state only scripts set and that holds him
   (`Special - Walk Forward`, `Idle - Cinematic`, the cinematic idles) while the player has control is put in
   `Idle - Move` with `Character::stateByName` (`0x1405437E4`, what the scripts' `setcharactermovestate` calls; the
   state they end those holds with), and control switched off after the skip and still off at the natural end is
   switched on (`Game.setEnableCharacterControl`, `0x14014351C`: game object +0x1E0). A hold with control off is left
   alone (a scripted sequence walking Death into the next scene).
   Logged `CutsceneSkip: control given back after the skip of <scene>: ...`; F2 Dev > Testing "Control back after a
   skip" switches it until confirmed. The cutscene probe checks after each skip that nothing holds Death once the
   scene's natural end has passed (it waits for the scene's skip point + 1 s before calling a press unanswered, and
   closes the F2 menu before pressing). To reach the boss intro again, a `DS2Fix_devtest` next to `Darksiders2.exe`.
   The intro starts when Death enters `Z4_LD_08_StartFight_Trig` (a box around (-5, 5251, 3517)) while
   `Z4_LD/Z4_LD_08_BossFightStarted` isn't True; the level load sets that flag True again, so it is cleared after
   arriving. A `pos=` jump into the box didn't start it (run34), so Death is walked in with `walk=` (small steps every
   frame from (5, 6900), on the path he walks into the arena, to `Z4_Boss_DeathStart_Present`):
   ```
   delay=3
   level=30
   gear=all
   goto=Z4_LD_08/5,6900,3470
   flag=Z4_LD/Z4_LD_08_BossFightStarted=False
   pos=5,6900,3470
   walk=5,5608,3460/3
   ```
   Skip at once (Space / Esc / click, from 1 s): the skip runs right away; the log shows `script delay of 5.0 s done
   in the fast-forward, at scene time 5.0` before the finish, and Death must stand free at
   `Z4_Boss_DeathStart_Present` (no `control given back` line needed). Without the delay hooks (fallback) the skip
   waits until 5.3 s (`skip (key) held until 5.3 s`).

## How the enemy randomizer works

Every enemy comes from a spawn point (`spawnpoint` objects in `worlds.bin`, with a `ClassToSpawn` such as
`skeleton/skeleton`): arena waves (a `SpawnMonsterEventModule` calls its spawn points), enemies placed in the level
(the spawn point's own `AutoSpawn` / respawn) and script spawns all go through `AISpawnPoint::spawn` (`0x140503E14`),
which creates the class its `ClassToSpawn` names and then sets the enemy up from the spawn point (level, loot
override, XP scale, name, emerge state, paths). DS2Fix hooks that function, puts another class into the spawn point's
`ClassToSpawn` for the one call and puts the original back right after, so everything else, including the arena's
count of living enemies, works as for the original type.

The replacement has to be:

- a listed regular enemy type (`src/randomizerlogic.h`), like the original: no bosses (no type whose script calls
  `registerBoss`), NPCs, quest, cinematic, stationary, no-XP or spawner variants;
- from a spawn point without an `NPCName`: the level's scripts know those enemies by name;
- of the same size group (small, humanoid, elite, large, flying);
- used by the loaded area: the `ClassToSpawn` of a spawn point that updated in the last 3 seconds (`0x14050378C`,
  spawn points update while their part of the world is loaded) or of the same arena fight, seen there with the same
  `SpawnEmergeState`;
- already in the game's class registry (looked up without loading), so nothing has to be loaded for it.

The original type takes part in the draw, so some enemies stay as they are; a spawn point whose area has no other
type of its group keeps its type. With **Same swaps every time** the draw comes from the seed and the spawn point's
name, so the same spawn point gets the same type on every load as long as the same types are around.

**XP and loot** are the new type's: its class sets the base XP and the loot table, and the spawn point's level, XP
scale and loot override (where it has one) still apply. Since the new enemy is of the same size group at the same
level, it gives about the same.

Limits: an area with only one regular type (many are) stays as it is; types never mix across areas (a Forge Lands
construct won't show up in the Kingdom of the Dead). The few enemies placed in a level as objects of their own
rather than through a spawn point (in `worlds.bin`: some prowlers, a stalker and undead guards, one level each) stay
as they are.

Developer test: a file `DS2Fix_randomizertest` in the game folder turns the randomizer on for that session and checks
the next swapped arena fight: the swapped enemies are Monsters on the fight's list of living enemies, and each one
killed leaves that list (`RandomizerTest: RESULT ...` in `DS2Fix.log`; details in `src/randomizertest.h`).
## How the armor and weapon appearance works

Armor pieces and weapons are `EquippableItem`s whose description names their model (`Visual`, e.g. `SlayerC02_body`,
`doublescythet01`). Equipping one streams that visual by name and creates the item's visual object from it
(`createVisual`); armor is then merged into Death's skin mesh in the slot's merge slot, a weapon's visual is attached
to Death and moved between the hand and back helpers when it is drawn or stowed, and the weapon's trail and attack
effects are created at that visual's nodes. DS2Fix hooks the stream request and `createVisual`: for an equipped item
of the player's with a look set for its slot, the description's `Visual` name is swapped for the other look's for the
length of the call and put back right after, so the game streams and creates the other model and uses it for
everything after (merge, held, stowed, trails), while the item itself (stats, modifiers, name, merge slot, stow
points, effects) stays the real one. Weapons only take looks of their own class, so the moves and the stow points fit.
In the inventory, DS2Fix adds its rows to the game's own item popup while the movie builds it (the popup's row list is extended before the list shows it) and takes the clicks on them. After a re-load DS2Fix runs the weapon's show / stow placement again (the game skips it while the weapon's state hasn't changed, which left a re-loaded weapon hanging nowhere visible). When the setting changes, or an item was loaded before the player existed, DS2Fix makes the game load the item's
visual again (its own unload / load, which also rebuilds the weapon's trail effects). The looks (201 armor pieces in
51 sets, 194 weapon models) come from the item descriptions in `scripts.obsp` (`src/appearancelist.h`). Details in
`src/fixes/appearance.cpp`.

## How photo mode hides Death

G in photo mode (`appearance::SetDeathHidden`, game thread, every frame while hidden) takes the mesh parts (static /
skin / cloth sub-visuals) of Death's visual, of the visuals of every item of his inventory (equipped weapons, gear:
Redemption's holstered pistols stayed drawn while only the two weapon slots were looked at) and of a held pickup gun out
of their scene (Scene::remove, put back with Scene::add). Mesh parts are also looked for below sub-visuals that are no
mesh themselves (up to 4 levels, their lists at +0x28 / +0x30 as the attach code 0x1408DCEF4 reads them; below the
first level only pointers that look like objects and lists of at most 64). A mesh visual is taken whole and never
looked into: its +0x28 is no such list (read as one it gave 0xFFFFFFFFFFFFFFFF entries, and the fault stopped the whole
walk after the first part). Each visual is looked at under its own guard; a fault skips only that branch and is logged
(`Appearance: photo mode hide: N guarded fault(s) ...`, once per hide) and counted in the hide line.

Soul Splitter: split, Death is three bodies, and the player (`getPlayer`) is only the soul in control. Each player
body's +0xE18 is the player data the clones share with Death (copied onto each clone at its spawn, 0x1406DA3C8); its
+0x18 is the split's DeathSplitter (the game's getter 0x1406DA3AC) and +0x11 is set while split (set in splitApart
0x1404EFA08, cleared at the rejoin 0x1406DD0AE). The DeathSplitter holds Death himself at +0x78 (script `getDeath`),
his stone body at +0x18 (`getStoneForm`: Death himself, turned to stone) and the two souls at +0x20 / +0x28
(`getOtherForm` returns the other one, `getCurrentForm` picks by the player data's +0x10); each is a ref-counted object
pointer. While split, photo mode hides all of them, each with its own inventory's items (`effecthidelogic.h`
`deathbodies`, unit tested); the log line says how many mesh parts per body (`PhotoMode: Death hidden (3 bodies, split
by Soul Splitter: ...)`).

What hangs on his bodies goes too: the world's attachment manager (`kAttachToObject`: a component of the world's
component map at World+0x170, found under the type key the attach code passes; both MSVC std::maps, read without
calling anything) has a node per attached object, child at +0x20 and the object it hangs on at +0x30. Objects hanging
on a body, and on those in turn, are hidden with him (a carried lantern, Dust if perched on him); split, also what a
body hangs on (on the horse Death hangs on Despair, who stays: only while split). Soul Splitter's big see-through reaper
figure between the souls stayed drawn without this. Split, every object of Soul Splitter's own found in the
attachment map (script class `gear_splitter/...`, not a body: the reaper figure is `gear_splitter/splitterfocusactor`)
is hidden too, whatever it hangs on; those are looked up once per hide and held (a reference) until it ends. Each hide
logs the attachments it found by script class (`Appearance: photo mode hide: N attachment(s) in the world, M object(s)
hang on Death's bodies: ...`, split also `... Soul Splitter objects in the attachments (hidden too): ...`). A map
object holds its head node pointer at +0 and the head's +8 is the root (`effecthidelogic.h` `stdmap`, unit tested);
reading the map object's +8 (its size) as the root faulted every frame in the first try. A fault while reading the
maps turns this part off for the session (logged), never a fault per frame.

Effects are not mesh parts: everything the game plays on a visual (Deathgrip's GhostHook_Gauntlet_Active / _Inactive
and Voidwalker's Voidwalker_Active on his hands, weapon trails and attack effects, item ambient effects, script
`playEffect`) goes through that visual's effect set (`[visual+0x80]`,
`kVisualEffectsGet`): weak handles to particle systems, each with a render proxy (`[effect+0x140]`) whose byte +0x120
makes its draw skip it. The game's own fade of an actor sets that byte for all effects of a visual (`kVisualEffectsHide`).
DS2Fix sets it per effect of the same visuals (each body, its items, the held gun) and remembers which ones it set
(`src/effecthidelogic.h`, unit tested); showing Death clears only those, so an effect the game had hidden itself stays hidden. Effects started
or shown again while hidden are hidden at the next frame. The horse, Dust (a creature of its own) and effects spawned
into the world stay. F2 Dev > Testing **Photo: hide Death's effects too** switches the effects part off for comparison.

In-game check: `DS2Fix_phototest` (see `src/phototest.h`) checks every effect on Death is not drawn while he is hidden
and exactly as before after G off and after leaving; `gear=deathgrip,voidwalker` in the file adds a pass per gear
(selected with the game's own setter) with `SHOT photo_<gear>_shown / _hidden / _effects_only / _back` lines.

The pause menu photo mode opens again on leaving is built (ShowDialog) a few ms before photo mode sees the game paused
and goes back to idle; `photomode::Available()` counts that reopen state as idle (`photomodelogic.h`, unit tested), so
that menu has its Photo mode row too (it was the one menu without it).

## How the black bars work

`src/fixes/blackbars.cpp`, layout in `src/patches.h` (`kBarsDrawCinematic`). The bars are neither a HUD movie nor a narrower viewport: the gameplay camera (StateCamera, World +0x1D8) keeps two bar sets and draws them itself, as two black rectangles over the finished 3D picture in its overlay draw (vtable +0x70). Each set is 0x14 bytes: flag, amount (0..1), size, rate, and the bar height the draw keeps. The cinematic set (+0x70, size 1.0, 1.5 per second) is switched on by in-engine scenes whose director has ShowBars and by AnimCameraState descs with ShowCinematicBars (finishers, some interactions); its flag is also what the script function `isPlayingCinematic` reads. The lock-on set (+0x84, size 0.4, 4-5 per second) is switched by FocusCameraState (and ForcedFocusCameraState) as the lock-on camera starts and ends. StateCamera::Update moves each amount toward its flag; the draw (0x1402D9D70) computes the height (`blackbarslogic::BarHeight`: a 2.35:1 crop, 16:9 on screens narrower than 1.7:1, none on 21:9 and wider) and draws with alpha = amount. No projection, FOV or viewport depends on the bars, so the picture under them is always rendered in full. The only other reader of a kept height is the lock-on camera's on-screen check (0x140290710), which keeps the target out from under the bars.

With `[Camera] NoLockOnBars` / `NoCutsceneBars` on, a mid hook at the set-up of that set's draw call skips the call and sets the kept height to 0 (so the on-screen check uses the whole screen). Flags, amounts, `isPlayingCinematic` and the HUD hiding in scenes stay the game's. Pre-rendered Bink videos are not touched. In-game check: `DS2Fix_barstest` (testing table above).

## How the world map fix works

The map object (shared by minimap and full map) computes its view each frame at `0x140918B38`.
It reads the active `MapParams` (`MinimapParams` or `FullmapParams` from the level's `MapInfo`) and shows
`ViewWidth (+0x50) * Zoom (+0x14) * ZoomMultiplier (+0x18)` world units across. Byte `+0x10` of the map
object is 0 when rendering the full map. DS2Fix mid-hooks right after the zoom product is computed and
scales it for the full map only.

Map icon size (`src/mapiconlogic.h`, unit tests in `tests/test_mapicons.cpp`): the full map's quad drawer
(`0x140919E94`) draws an icon `size` map icon units square centred on its projected position, `size *
IconScreenSizeScale^2 / viewport width` clip units across: `size * scale^2 / 2` pixels at any resolution
(IconScreenSizeScale is MapParams `+0x30`; the viewport width is the renderer's, which the view function also takes,
`edx` at the zoom hook, `ecx` the height). The full map is orthographic (MapParams `+0x34` AngleMap off: projection `2
/ (ViewWidth * zoom)`, no parallax), so the game's icons, DS2Fix's collectibles and the waypoint all project with the
same matrix and stay on their spots at any zoom. The collectibles' overlap spread took map icon units as 1280 across
the screen: at 2560 px and scale 1 four times the real icon, so items 2-3 icons apart on screen counted as overlapping
and were put on a circle two icons wide around their middle, a fixed distance on screen; zooming scaled the map art
under them but not that offset, and groups formed and broke up as the distance on screen crossed the (too large)
limit. The spread now uses the game's icon size (`worldmap::IconUnitWorld`, read each frame in the zoom hook); the map
state log line names the icon scale, the viewport and the quest marker's size in pixels and world units.

Log lines for map reports: `WorldMap: opened (zoom Z)`; a second later `WorldMap: map shown: ...` or `WorldMap: the game
shows NO map here: ...` with the map area (`+0x50`), the map region the view draws (`+0x110`) and its tile count,
whether the game drew the full map's icons with map data (the waypoint icon pass hook sees `+0x160 == 1`), the view
size, center and zoom; `WorldMap: the game's map appeared N s after opening` if it comes later; `WorldMap: zoom A -> B
(wheel, N notches)` once the wheel rests; and `closed (zoom Z)`, noting a map that never showed. A map screen that
opened empty (2026-12-03, Abyssal Forge, first open after loading a save in DLC2_Rm12, with no map drawn, minimap
included, since the load) had no game icon pass at all, so neither the collectibles nor the waypoint drew; the next
open in Rm03 showed the map at the same zoom.

Collectibles legend and hover panel rows (`src/fixes/collectibles.cpp`, row logic in `src/legendrowlogic.h`): a row
shows only for a type with spots in the shown map and its dungeons, and the rows close up. The map screen re-creates
DS2Fix's text fields on the same movie (reopening the map, another map shown), so after the fields are built again
every shown row is laid out and written again; a cache of "already written" text that survived the rebuild left
rows with a badge and no text. Every 0.5 s the shown rows' fields are read back; one without its text is written
again and logged (`CollectTest` fails on it). Both lists sit on a dark translucent rounded panel (`ds2ColBack` /
`ds2ColPBack`, below the rows) sized to the badges and the text shown, redrawn when the rows or their text change.

## How the minimap markers work (wide screens, #20)

The minimap picture is a clip of the hudcanvas movie (`_root.hudminimap`), drawn with the movie: its 1280x720 stage
shown whole and centred (ShowAll). The markers on it (quest markers, Dust, Death's crow, doors, DS2Fix's waypoint) are
drawn by the engine on top: HudMinimap's draw (`0x140289688`) translates the canvas by `+0x1C8 / +0x1CC` and calls the
map's HUD icon pass (`0x140919730`) with `+0x1C4` (MapRadius in pixels) and `+0x1A0` (RadiusOffset in pixels); the
pass centres the ring at `+0x1C4 / 2` from there with radius `+0x1C4 / 2 + +0x1A0` and draws every marker inside it
(out of range: on it). HudMinimap's init (`0x1402893C8`) computes those once from the MapOffset (1044, 482: the
minimap box's top-left), MapRadius (189) and RadiusOffset (-1/1280) properties for a stage scaled to the window's
width and centred vertically (`k = W / 1280`; `+0x1CC = k * 482 + (H - 720 k) / 2`; `+0x1A0 = RadiusOffset * W`;
the window size from HudMinimap vtbl `0x348`). That is ShowAll up to 16:9 and on narrower screens; wider, the movie
is scaled to the height and centred sideways, so the markers' circle was 4/3 too large and ~250 px right of the
minimap at 2560x1080 (32:9: twice the size, ~1280 px right at 5120x1440).

`src/fixes/minimap.cpp` (inline hook `kMinimapDraw`) puts the ShowAll values (`src/minimaplogic.h`, unit tests in
`tests/test_minimap.cpp` for 16:9, 16:10, 4:3, 21:9, 32:9) into the four fields for the call and the game's values
back right after, so the init / deinit pair (`0x140289624` divides `+0x1A0` by the width again) keeps working on
its own numbers. It writes only when the result differs from the game's by more than half a pixel, so at 16:9 and
narrower the draw is the game's own (1366x768, a hair wider than 16:9, is 0.2 px apart and also left alone). The
game keeps the init's values over a live resolution change (Options > Video; seen in run35 at 2560x1440 -> 1920x1200),
so after one its markers sit where they sat at the start size, at any aspect; the fix places them for the new size,
which at 16:9 and narrower equals the game's own init at that size (`minimaplogic::FreshGame`, unit tested). The
waypoint is drawn in the same pass and follows. F2 Dev > Testing "Minimap: markers on wide screens" switches it off
for comparison. The probe `DS2Fix_minimaptest` (recipe in test-recipes.md) also reads each marker's place on screen
through a mid hook in the base MapTileIcon HUD draw (`kMinimapIconPos`, installed only for the probe).

Minimap door icons (#21, not fixed): the door icon is the script class `ui_core/maptileicon_door` (members Door,
Locked, LockedTexture / UnlockedTexture, PlayerHasKey; handlers onDoorLocked / onDoorUnlocked, onKeyForDoorAdded,
onTileRevealed, refreshKeyIcon). The door's own script (base door, `updateMapTile`) calls
`getComponent(MapTileComponent).getTile().onDoorUnlocked()` (state Unlocked) or `onDoorLocked()` (Locked /
LockedFromKey save value) from its setState and init, also for the second map tile of two-sided doors. A door
unlocked while its tile doesn't exist yet would leave the icon on its default; this was not confirmed, and the one
report cited for it could not be found (see known-bugs.md #21).

## How the bloom soft limit works

The HDR final pass (`0x14077A8C0`) adds its bloom texture (sampler 1) times the bloom scale (pixel shader c6, HDR
object `+0x38`). `[PostFX] Bloom` up to 1.0 scales c6 (1.0 = the game). Above 1.0 a plain scale clipped wide bright
areas (lava) to a flat sheet, so the game keeps its own 1x and DS2Fix draws the rest right after the pass's quad
(`postfx.bloomDrawn`, `0x14077ADA2`, before the textures are unbound and the per-frame bloom texture is released):
`shaders/bloom_add.hlsl`, additive, `(k - 1) * knee * (1 - exp(-x / knee))` per channel with `x` the game's bloom
there (curve in `src/bloomlogic.h`, knee 0.15). Faint halos grow almost like the plain scale, large bloom levels off
at `(k - 1) * 0.15`. If the pass can't run the plain scale is used. F2 Dev Testing switch while being tried.

## How the damage numbers guard works

Floating damage numbers are Scaleform clips built by `HudDamageIndicator` (spawn at `0x1402A1598`). The game
calls into the HUD movie (`_root.addDamageIndicator`, `AttachMovie`, `GetMember("_parent")`) and dereferences
the returned `GFx::Value` without checking that the call worked. If the HUD movie can't respond (loading, menus,
cutscenes during combat) that is a null read. DS2Fix mid-hooks before each of the four dereferences
(`0x1402A1DFC`, `0x1402A240E`, `0x1402A25CC`, `0x1402A1B61`) and, when the value is invalid, jumps to the game's
own cleanup path so only that number or digit is skipped. Blocked cases are logged to `DS2Fix.log`.

## How the high-damage fix works

Every digit of a floating damage number is its own animated Flash clip, and the HUD movie has a fixed-size
Scaleform heap. The game keeps up to 5 numbers alive (`cmp [r14+0x200], 5` at `0x1402A1A96`, evicting the oldest),
which is about 20 digit clips normally but 50+ with very high damage (damage above 2^31 overflows to
`-2147483648`, 11 characters). That fills the heap within a few hits; Scaleform's character factory gets null from
the allocator and crashes at `0x140BB5B64` (its callers don't check for failure either, so it can't be guarded
there). DS2Fix hooks right after the evict step (`0x1402A1BF1`) and evicts more numbers while they are long,
keeping about 25 digits on screen (unchanged up to 5-digit damage). An overflowed value is shown as `2147483647`.

The same heap also ran out with short numbers in a fight with Necromancer summons out (crash during the HUD
movie's advance, no DS2Fix HUD calls in that session). The 5-number limit is already global: there is one
`HudDamageIndicator` for the whole HUD (the HUD looks it up by its control id, `[hud+0x1E4]`), and `[r14+0x200]`
counts its numbers. What nothing limits is churn: the game allows 5 new numbers per frame (`cmp [rcx+0x1F4], 5` at
`0x1402A160C`, reset every frame), each new one past the fifth evicts the oldest, and each number is several clips
(the number, its holder and one per digit) whose memory doesn't come back right away. Summons hitting many enemies
create and drop numbers far faster than Death's own attacks. DS2Fix hooks that per-frame check and makes new
numbers draw from a clip budget (a number costs its digits + 2; burst of 35, refilled at 50 per second); while it
is empty, new numbers are skipped, using the check's own exit. Normal combat stays under the budget.

The budget alone wasn't enough (the crash came back after 51 minutes); the memory the HUD runs out of is the UI
arena, see below.

Developer test: an empty file `DS2Fix_dmgtest` in the game folder makes every damage event spawn 5 numbers (the
game's per-frame cap), each showing 5 digits. With `nofix` in the file the spawn budget and the UI arena extension
are off. Delete the file afterwards.

## How the inventory size works

Death's script sets `NumSlots = 21` on his seven gear containers (`getInventory().getContainer("PrimaryWeapon")`
and so on); every other container keeps the engine default of 1000. Nothing else reads `NumSlots` (container
`+0x18`; item count `+0x38`) except the item's `canAddTo(container)` (vtable `+0x460`), which
`Container::canAddItem` (`0x1405FF770`) asks before every add: loot pickups (`0x14060098C`, a refusal plays Death's
"inventory full" emote and leaves the item), merchant purchases and script rewards (`Inventory::addItem`). The base
version (`0x1405C2600`, every non-stacking item) returns `count < NumSlots`; stackable items (`0x140667478`) do the
same when the container has no stack of them yet. DS2Fix mid-hooks both checks and allows `NumSlots` + 21 (3 more
rows of 7) for the sized containers, never the 1000 ones. The armor containers can carry `NumSlots` 22: their
invisible base item (`armor_*_base`, hidden by the menu's `HideBaseItems`) takes a slot, so + 21 keeps 42 visible
items there too. Memory and the save keep the game's own `NumSlots`.

Saves: per container the writer (`0x1402C56B0`) stores the name, `NumSlots`, the item count and the items; the
reader (`0x1402C5A6C`) rebuilds the container from those, reserves `count` entries and appends every item with no
slot check (no fixed-size array, no limit). A save with more items therefore loads in the unmodified game; there
`count >= NumSlots`, so that category refuses new items until it is back under 21.

The grid (`SH_CLIK_Library`'s `Inventory` component, used by `CharacterMenu_Inventory`) is a vertical CLIK
`TileList` with 7 columns over 21 placed renderers (3 rows), fed one entry per item by the game's
`updateInventoryItems` (no fixed count; the native list builders never read `NumSlots`). The list itself scrolls by
rows once it holds more than 21 entries (moving the selection past the last visible row scrolls it). What the game
never needed: its scroll indicator `m_InventoryScrollIndicator` is placed with `visible = false`, and the game sends
the movie no mouse wheel. DS2Fix (`src/fixes/itemhelp.cpp`) shows the indicator while the shown category has more
entries than fit (and hides it again otherwise), and turns the wheel into the TileList's own `scrollWheel` while
More Info is closed (with More Info open the wheel keeps scrolling the description).

`src/fixes/inventorygrid.cpp` pads every gear category's list to its 42 slots (the game's
`CallbackUpdateInventoryItems` array gets undefined entries, which the tiles draw as empty slots), keeps those empty
entries from being selected or used (the selection sticks at the last item as on the game's grid, empty tiles take no
clicks, Accept there opens no popup), puts the scroll indicator right against the grid and moves the left-hand panel
(header backdrop, item panel, overview buttons) left by as much as the indicator reaches past the grid, measured in
the movie's own units: Death is a picture inside the same movie, so the layout is the same at every resolution.
The overview, non-gear categories and the look catalog are not padded.

In-game check: create an empty file `DS2Fix_invtest` in the game folder before launching (see `src/invtest.h`). Once
Death is in gameplay it logs every container (`InvTest:` lines), adds temporary copies of an item to the fullest
gear category until it is 2 past 21, checks they went in and removes exactly those copies again in the same frame.
Then it waits for the inventory to be opened (up to 3 minutes; `openkey=<hex VK>` in the file presses that key),
shows every category tab (gear: 42 slots, indicator shown), checks and logs the layout (indicator right of the grid,
panel shift, screen rectangles), the empty slots (no clicks, selection sticks at the last item, Accept opens nothing),
then in the fullest category adds copies until 2 items are past one screen and checks the list, the scroll to the
last item, the scroll indicator and a wheel step before removing the copies and checking the list is back. For
`watch=<s>` seconds afterwards (default 600) it logs the layout again whenever the inventory shows at another
resolution. `InvTest: RESULT PASS|FAIL|SKIP` sums up both parts. Nothing is saved. File content `logonly` only logs the
containers. Every run also lists every item of every container (`InvTest:   item <container>[<index>] <class>`, with
`equipped`, `new` and `NOT SAVED` when the save writer's +0x314 / +0x318 fields are set) at the start and again at
the end, so a report of missing items can be checked against what the containers hold. For a saved game without the
game running, `tools/saveinventory.py` gives the per-category counts.

## How the shop popup fix works

`src/fixes/shop.cpp`. The merchant movies (`ui_merchant/MerchantMenu`, Vulgrim's `ui_vulgrim_menu/VenderMenu`) and the
item popup are not dumped; everything below is from the exe and the scripts in `media/scripts.obsp`.

**A purchase.** The merchant screens' UI control is the native script class `MerchantMenu` (natives registered at
`0x14024B4BE..0x14024C4BA`): `+0x178` the merchant's script object, `+0x180` mode (0 = the player buys), `+0x190` the
shown `Item**` list, `+0x198` its count. The movie calls it through ExternalInterface `("A", "parent", <native>, ...)`
(`getMerchantItems`, `getItemDetails`, `canTransactionCommit`, `commitTransaction`, ...). `commitTransaction`
(`0x14024FAB0`, `(menu, index, count)`) buys: it takes the gilt and Boatman coins, gives the item, then fires the
merchant script's `onItemPurchased(player, item)` and `onTransactionComplete(menu)`.

**Vulgrim's boxes.** `extended_base/merchant_vulgrimex` (on top of `base/merchant_vulgrim`), `onItemPurchased`: for
`items/item_vulgrim_gildedbox` / `jeweledbox` / `ornatebox` / `possessedbox` it removes the box, rolls the result with
`Merchant.generateItemsWithAttributeLevelTable` (`0x1404BC3A0`; loot tables `Vulgrim_Enchanted_Loot`,
`Vulgrim_Rare_Loot`, `Vulgrim_Elite_Loot`, `Vulgrim_Possessed_Wepaon_Loot`), gives it (`tryGiveLoot`), autosaves and
keeps it in `recentlySoldBoxItem`. The Legacy Artifact (`items/item_vulgrim_artifactbox`, 25000 gilt) goes the same
way but gives one fixed item, `items/item_vulgrim_legacy_artifact`, without a roll. `onTransactionComplete` calls the
screen script's `showItemPopup(recentlySoldBoxItem)` (`ui_merchant/merchantmenu`):
`WindowManager.setOverlayWindow("ui_merchant/genericitempopup")` ("Random Item", "You received:"; pauses the game while
open), `initFlash` (`Callback_SetTitleText`, `Callback_SetDescriptionText`, ...) and `updateItem` (`Callback_SetItem`).
Respec and the bone keys use `showKeyItemPopup` (`ui_core/MerchantInfoDialog`). The popup's Accept is
`ui_core/genericpopup`'s `returnTrue`: `WindowManager.dialogResult(1)` (native `0x140233744`, `(wm, value)`).

**The fix** (`[Shop] SkipFixedPopup`). `commitTransaction` is hooked; a mid hook on
`generateItemsWithAttributeLevelTable` notes a roll while a purchase runs. The item popup is recognised when the game
sends a movie `Callback_SetItem` from the purchase until 3 s after it (one per purchase): the WindowManager's overlay
window at that moment is the popup's window. Its window has no name the WindowManager lookups saw ("window without a
known name"), and after the shop's "Buy?" confirmation it is set up after the purchase call, so it is not looked up
right after the call (the first version did, by name, and never found it). For a purchase that rolled nothing the
popup's `_root._visible` is set to false at once and at the next frame `dialogResult(1)` is called with a stand-in
script value (vtable slot `0x48` = the int) while that window is still the overlay: the popup closes as with its Accept
button, before it is drawn. The rule is the game's own: a result is random when the merchant script rolled it from a
loot table for that purchase.

**Buying several at once was dropped** (user decision, 2026-12-02: show it with the game's own UI or not at all). The
merchant movies could not be had offline: `media/media.upak` is an `OBPK` package with no raw `GFX` / `FWS` / `CWS`
movie headers in it (scanned, 2026-12-02; the dumped `genericpopup.swf` body is not in it either), so its entries are
packed and the format is not known; the only way is the live dump (research/dump, `DS2Fix_dumpswf`). Without the
movie the quantity could only go into DS2Fix's own message box, which the user turned down. The first version also
searched the merchant movie's clips for the row's number fields at run time and crashed the game when Vulgrim's shop
opened (2026-12-02: a read of address 0 at `exe+0xC5A17E`, a virtual call on a null object under `GFx GetVariable`
`0x140B9F088`, 7 ms after the first row was worked out, the movie still being built). The working loop (the game's
own `commitTransaction` n times with `canTransactionCommit`'s checks in between, loot boxes only) is in git history
(64f5f43) if the movies are dumped later.

Logged: `Shop: item popup for a fixed / rolled result[: skipped]`, `Shop: item popup answered ...`, `Shop: no item
popup after the purchase ...`.

**Merchant dialogs and the list's focus** (user reports 2026-12-03 / 12-05, DLC3 merchant and Vulgrim, mouse: after
an item was clicked in Buy or Sell and the question answered with No, the wheel no longer scrolled the list).
From the screen script's strings in `scripts.obsp` (`ui_merchant/merchantmenu`): `showTransactionPopup` opens
`ui_core/genericpopup` as the overlay window (`$UI.Merchant.Buy.*` / `$UI.Merchant.Sell.*`, mode `CONFIRMTRANSACTION`);
the popup's Yes / No / Esc call `returnTrue` / `returnFalse` / `returnCancel` (decompiled genericpopup), and the
script's `setDialogResults` clears the overlay, starts `setFocusTimer` and, only for Yes, invokes
`Callback_TransactionConfirm` on the merchant movie (`FlashMenu`), which rebuilds the list and focuses it. After No the
movie gets no call. What that leaves (2026-12-05 log, the focus lines below): the list is the CLIK component
`_level0.m_PageMC.m_MerchantList`, its rows are separate clips `m_PageMC.m_Renderer1..N`. The mouse press on a row
puts the keyboard focus on the row clip (`m_Renderer2`), the question opens, and after No the focus stays there. Up /
Down (DS2Fix's wheel is arrow presses, menuscroll.cpp; the arrow keys the same) go to the row, which doesn't handle
them, so CLIK's `FocusHandler.handleInput` falls back to `Selection.findFocus` and moves the focus to the next clip in
that direction (`m_Renderer3.m_MouseBarrier`, `m_Merchant.m_Inventory.m_RightCategoryButton`, ...) instead of the
list's selection: the list never scrolls. A vanilla bug with the mouse.

The fix (`src/fixes/shop.cpp`, plain reads only, the merchant movie is not dumped): while a merchant window
(`ui_merchant/...`, `ui_vulgrim_menu/...`, not the popups) is in front and no overlay is up, the list movie (found by
`_root._url`: merchantmenu / vendermenu / blackrootmenu / trainermenu) has its focus read every 10 frames:
`Selection.getFocus()` and `_global.gfx.managers.FocusHandler._instance.currentFocusLookup[0]._target`. A focused clip
whose own name ends in `List` (`m_MerchantList`, `m_Merchant.m_Inventory.m_InventoryList`) is remembered as the list.
Overlays over the merchant are logged opening and closing with the answer the popup sent. 0.3 s after one closes (or at
the first wheel notch before that), if the focus is not on a list (a row, a row's mouse barrier, a category button, a
header, nothing), the remembered list gets it back: `Selection.setFocus(path)`, which CLIK's FocusHandler hears as
`onSetFocus`; `FocusHandler.setFocus(clip, 0)` when only CLIK lost it; retried until 2 s. After Yes the game has
focused the list again by then and nothing is done. The same check runs at every wheel notch in the merchant (the
notch is noticed at the start of the frame, the list movie's draw in the same frame gives the focus back). F2 Dev >
Testing "Shop: list focus back after a dialog" (on) switches the give-back off, the logging stays. After Yes the item
popup (a second overlay) opens and is closed ~20 ms later by the fixed-result skip above ("answer none seen (closed by
the game)").

Logged: `Shop: merchant window ... in front`, `Shop: merchant list movie ...`, `Shop: list focus ...` (20 per visit),
`Shop: dialog <window> opened over <merchant>; list focus before it: ...`, `Shop: list focus with the dialog up: ...`,
`Shop: dialog ... closed, answer Yes (returnTrue) / No (returnFalse) / Esc / Back (returnCancel) / none seen`, `Shop:
list focus after the dialog: ...` or `Shop: list focus OFF the list after the dialog (...); given back to ...`, `Shop:
wheel with the focus off the list (...); given back to ...` (10 per visit), `Shop: wheel in the merchant after a
dialog: list focus ...` (10 s after a dialog, only when the focus changed, 4 per dialog). MenuScroll logs the first
wheel notch in every active window / overlay combination: `MenuScroll: wheel in <window>[, dialog <overlay>]: Up / Down
arrow presses ...` (or why not).

## How the UI memory fix works

Each Scaleform movie has its own heap (Scaleform HeapPT), and the game puts UI heaps in memory arenas
(`DSMemoryArena`, created on first use at `0x14015EAFC`): a `Scaleform::SysAllocStatic` over one fixed block of
game memory. The heap's own limit (`+0x60`) is soft: its limit handler (`0x140BA0C68`) collects garbage and raises
the limit, then the allocation retries. Only the arena can really fail: when its block is used up, the segment
allocation (`0x140ACE814`) returns null and the character factory crashes at `0x140BB5B64`. Both crash dumps show
the failing heap: the HUD movie's (MovieView heap id 3, arena 1), at a limit of about 3.3 MB, after 9 and 51 minutes
of play.

DS2Fix hooks the arena's creation right after the game builds its `SysAllocStatic` (`0x14015EBAF`) and adds a 64 MB
block of its own with `SysAllocStatic::AddMemSegment` (`0x140A1B6F4`, up to 4 blocks), the same call the
constructor makes for the game's block. Windows only backs the pages Scaleform touches. The block is reused when the
game recreates the arena.

Telemetry: about once a second during HUD updates, DS2Fix reads the HUD heap's footprint and the total footprint of
the heaps in its arena (pGlobalHeap's children, under its lock). It logs a `UIMemory:` line once a minute and
whenever arena use crosses a new 10% step of the game's block size (above 100% is where the game would have
crashed), with the live, created (`_root.damageNumberID`) and skipped damage-number counts.


## How the boss name works

The game shows an enemy's name, level and health only on the lock-on reticle (HUD control `HudFocusTargetID`, movie
`reticule_focus`, whose ActionScript hands its text fields to the game with `REGISTER`), while locked on. A boss (the
script's `registerBoss`: bit 10 of the monster's +0xCE4, kept by the boss manager singleton at +0x70) gets its own
reticle without text and the health bar (hudcanvas `_root.bosshealth`, bottom centre) without a name, so its name shows
nowhere. With `[HUD] BossName` Top, DS2Fix adds a text field to the HUD movie (hudcanvas) and, after every HUD update,
shows the registered boss's name (its description's text key, looked up in the player's language) while the boss bar
is visible, centred on the stage. Its line is the top HUD row as the HUD layout last placed it (`hud::Measured`, the
parts' rects on screen, converted to stage units through the movie's ShowAll mapping): the health part's centre line
in the top corners, the gear icon's in the bottom corners, scaled with that part's `[HUDLayout]` Scale; if that place
overlaps the health part, potions, gear icon, minimap (or the ammo pips / Splitter prompt / overheat meter while
shown) or the boss bar, it moves down right under it (`PlaceLabel`). Its TextFormat is the reticle's `txtName`
(DefineEditText in `reticule_focus.swf`): `$MenuFontMedium`, #FF0000, centred, no filters, plain case, size 34 (the
reticle's name as it looks on screen, 21, plus about 30 %). The reticle's own clip can't be attached:
it is a symbol of another movie. A glyph check ("MMMMMMMM" must lay out wider than "iiiiiiii"; a font the movie lacks
draws boxes) keeps a label of boxes off screen. Regular enemies are not touched. Decisions in `src/enemyinfologic.h`
(unit tested), game side in `src/fixes/enemyinfo.cpp`.

## How the sound fix works

The game's sound engine is Audiokinetic Wwise, linked into the exe (which exports the `AK::` API by name). Every sound
is a Wwise event the game posts by name through its sound manager (`0x14078B6CC` -> `AK::SoundEngine::PostEvent`):
animation sound triggers (a roll's whoosh, footsteps: `SoundComponent::playSoundId` `0x1403F5DC0`), cinematic sound
tracks, ambience, UI. A posted event can go unheard in three places, all in the game as shipped:

- PostEvent refuses it (playing ID 0): its bank isn't loaded, or Wwise's default memory pool is full. The game ignores
  the result.
- Wwise can't create the voice because the lower engine pool (voices, decoders, mixing and stream buffers) is full; it
  drops the sound silently (its error monitor is compiled out of this build).
- The voices playing are over the global voice limit (the Wwise project's setting, from Init.bnk; the game never sets
  one): the limiter (`0x140DB9110`, `0x140DB7760`) stops the lowest-priority voices, typically short effects.

The game creates both pools at 8 MB (config vars `WW_DEFAULT_POOL_SIZE`, `WW_LOWER_ENGINE_POOL_SIZE`; Wwise's own
defaults are 16 MB). DS2Fix raises them to 32 MB and 48 MB before the game starts (always on; only memory), and,
once Init.bnk has set the project's voice limit, raises it to at least 256 with
`AK::SoundEngine::SetMaxNumVoicesLimit` (never lowers it). It logs the project's limit, every event Wwise refused
(once per name), the first voice the limiter stopped, Wwise pool use (a warning above 95%), every pause / resume of
the sound manager's four categories (flags at `+0xE4C`, whatever changed them) and a summary every 5 minutes.

Ruled out as causes: the in-game scene skip only leaves out the cinematic's own sound triggers during its fast-forward
(no category, bus or volume state is touched, and the scene's sounds are stopped by the game's skip path); the
background fix skips the game's focus-loss suspend as a whole, and its resume only acts when that suspend ran, so
nothing is left paused; the UI memory extension is Scaleform's arena, separate from Wwise's pools; the streaming slice
limit only applies above ~100 fps and Wwise streams its sounds on its own I/O thread.


## How hooks are written safely, and the hang watchdog

Hook writes are serialised. safetyhook writes a hook by making the target's code page and the trampoline's page
read/write (not executable) for a moment, writing the jump and restoring the protection it read before; a thread that
runs into such a page meanwhile faults and safetyhook's exception handler lets it retry until the page is back. The
guard is per hook only, and DS2Fix hooks from more than one thread at startup (the hook thread, and the game thread
installing the shadow hooks from CreateDevice). Two hooks at once could each read the other's temporary protection as
"old" and leave a shared trampoline page non-executable for good: the next thread to run a hook on it faulted and
retried forever. That was a startup hang (2026-12-05, launch B: the game thread stopped right after creating the
device, before the shadow size hook it had just installed, while the hook thread went on to the end). DS2Fix patches
safetyhook's `trap_threads` at configure time (`cmake/safetyhook_serial.cmake`, idempotent, fails the configure if
the function changed) so one trap runs at a time across the process.

The watchdog (`src/diag/monitor.cpp`, decision in `diaglogic::StepHang`, unit tested in `tests/test_diag.cpp`) starts
in DllMain. Its heartbeat is the main thread's progress: the frame count plus file reads / opens on the main thread
(fixes::loadtimes calls `diag::MainThreadBeat`); the main thread is the one that loaded DS2Fix until the frame loop's
tick says otherwise. Every 0.5 s it checks the beat: 8 s without progress (30 s on a loading screen) is a hang, also
before the first frame and with the window in the background; gaps over 2 s between checks (sleep, hibernate) and a
debugger or a destroyed game window (closing) are not counted. A hang logs `HANG:` with the main thread's place, its
CPU use over the stall (spinning or blocked), its stack (exe offsets, return addresses into other modules), then one
line per other thread (start address, CPU time, where it is, stack), and writes `DS2Fix_hang_<date-time>.dmp` once a
run (the problem report packs the newest ones). Each thread is suspended only while its registers and stack are
copied into a static buffer, one at a time. `Hang over` follows when the beat moves again.

A start held while frames keep coming is not a hang: `diaglogic::StepSlowStart` logs one `Diagnostics: the start is
held` warning when there is still no title screen (`title::GetTimeline`) 30 s after launch, frames are running and the
game window is not active, with the game's own focus-loss pause flag and the frame limiter's state.

The game's focus-loss suspend (`fixes/background.cpp`) is the first hook InitHooks writes, before the game window
exists (~0.4 s after launch). A focus loss before it still reached the game's suspend in a test (window pushed back
0.8 s after launch, the hook in at 1.8 s): the game sat paused, logos and title held while it drew at 60 fps, for
3 min 11 s until the window was active again. So the background tick checks the inactive flag (platform object +0x40,
found through the suspend's getter call) every frame and, while it is set, calls the game's resume (`kFocusResume`)
on the game thread, as the window procedure does on activation (`Background: the game had paused itself ...`, once).
fixes::audio takes the suspend's address from fixes::background (the hooked entry no longer matches the pattern).

## How the Where lines work

Once a second during the HUD update (`devtools.cpp` OnWhere, installed even when the rest of the dev toolkit is not)
DS2Fix takes Death's world and position, the map area the game keeps (DSMapManager +0x50, the object the minimap or
the full map last drew with), his level, the traversal gear in his inventory (every 5 s) and the equipped items
(appearance's slot texts). The level region is the region of the waypoint nearest him in his world
(`src/wherelogic.h`, unit tested), the same pick as the toolkit's `loadpos`; the game has no level-region field of
its own. A `Where:` line goes to the log when world / region / map area changed and held for 3 s, under a crash or
`HANG` line (a try-lock: never blocks) and at a report export, whose `summary.txt` gets the block and whose
`DS2Fix_devtest` runs `level=`, `gear=` and `goto=<region>/<x>,<y>,<z>` (equipped items, quests and save flags are
not recreated).

## How the stuck puzzle rescues work (push balls, Karn)

Push balls (`src/fixes/rolleyball.cpp`, rules in `src/balllogic.h`, unit tested in `tests/test_balls.cpp`): an inline
hook after the game's rolleyball update (`kRolleyballUpdate`, called every frame per loaded ball) finds the ball in a
table by its Name hash (vtable +0x58; for the Abyssal Forge balls also the world's Name, `dlc2_world`, World +0x10, so a
ball called plain "rolleyball" elsewhere is left alone) and feeds `balllogic::Watch` its position (vtable +0x70),
Death's, whether it is dragged (PhysicsDraggableActor +0x330: the dragging object, set by the player's physics drag
state before it raises onBeginDrag, 0x14043BD99, cleared after onEndDrag, 0x14064BB80; a ball right at Death and above
his head also counts as held) and whether the player is in gameplay. Out of its area (below `minZ` or beyond
`maxFromHome`) for 3 s, or stuck (Shadow Helm: resting inside the bridge's pit, not at the one-way gate, for 60 s with
Death in the room; the other DLC balls: resting away from their start and plates for 90 s in total with Death within 400
of it), it goes back to its placed position with setPosition (vtable +0x68), the game's own call for the Z1_LD ball;
5 times per ball and session at most. The waits only count in gameplay and are held (not restarted) in scenes and
menus; a dragged ball restarts them. F2 Dev > Testing switches the two DLC groups. Placed positions, plates, the
bridge and the gate are from `media/worlds.bin` (rolleyball, physicsball_pressureswitch / pressureswitch,
z2_ld_rm03_rotatebridge, blocker / resistancefield objects; known-bugs.md #42, #43). Open question: the rolleyball
script removes the ball's rigid body on onPhysicsDisabled and adds it back on onPhysicsEnabled; if a wedged ball is
unmovable because its body is out of the physics world, setPosition alone won't make it roll again.

Karn's heartstones (`src/fixes/foundry.cpp`, `src/foundrylogic.h`, `tests/test_foundry.cpp`): once a second in
gameplay in the Foundry (one of the stones exists in Death's world), per stone a `foundrylogic::State` from the level's
save flags (`kGetSaveFlag` with the world's Name and level Z1_LD), Karn's move state (Character +0x3B0 -> +0x10 ->
Name +0x18) and, for the third stone, the stone's own position (it must lie on Rm12's floor: Rm06 resets
HasHeartStoneRm12 when it takes the stone, so the flags alone can't tell "never picked up"). After 30 s stuck, the event
that starts Karn's walk is fired on the stone with `WorldObject::executeEvent` (`kExecuteEvent`): the stone's script and
every VisScript listener run, so the level's own chain walks Karn there and he picks it up; once per stone and level
load; the pickup (or not) is logged 90 s later. Second stone: onGhostHookImpactEvent; third: onGround (each listener
only sets states that are already set). The first stone isn't covered (its onGround also collapses the room). Karn
standing still far from Death (`foundrylogic::KarnWatch`: within 100 units for 120 s of play, Death over 2500 away) is
logged once per level load with his move state and the game's own catch-up flags (`Z1_LD_Karn_Is_Trapped_At_*`,
`_Karn_CatchUp_VSM`); nothing is moved (#37).
## How the three hang fixes work (#48 Phasewalker, #19 stuck scene, #18 invisible menu)

Decision logic in `src/scriptfixlogic.h` (unit tested, `tests/test_scriptfixes.cpp`); each acts only on its exact
state, logs every action and has an F2 Dev > Testing switch (on by default) until confirmed in game.

- **Phasewalker after Lilith** (`src/fixes/gearscroll.cpp`). Lilith's `onLilithAddPhasewalker` removes
  `items/death_voidwalker` and adds `items/gear_phasewalker`. Item vfuncs: attach 0x450 (an item flagged equipped,
  +0x330, is equipped through 0x540: the load path, 0x14066E9E4), detach 0x458 (equipped: unequip 0x550, flag kept),
  equip 0x540 (gear 0x1403B0F74: base equip, onEquip raised now or deferred via +0x3CE, hotkey +0x3F0 from the desc's
  AutoHotkey), unequip 0x550 (gear 0x1403B155C: releases +0x460/+0x468/+0x470, onUnequip). Four times a second the
  Gear container is read (gear-class items, radial slot by isA on gearlist's slot classes, equipped flag) with the
  active gear; one item of a slot gone and exactly one new item of that slot (same owner) is a swap
  (`gearswap::Detect`). After 1 s of gameplay in a row: unequip (if flagged) + equip through the item's vfuncs, then
  the game's setActiveGear when the old item was active or the active gear isn't owned (`gearswap::Decide`). An active
  gear no longer owned for 1 s of gameplay is replaced by the owned item of its slot. Which state was stale in vanilla
  (active gear or the portal proxy) is not confirmed; the refresh covers both.
- **Stuck scene** (`src/fixes/cutsceneskip.cpp`). A main scene's update (kCineUpdate) that still returns "running"
  after 5 s of its own updates at its end (time >= length - 0.05) with no menu / popup window (gamestate
  `MenuWindowUpNow`) and no loading screen is finished like a skip: skipped flag set for the stop (the game's skip path),
  cleared before the listener, so the CinematicModule fires onCinematicComplete (`scenestuck::Watch`). The Guardian:
  BossLoad_VSM -> Cutscene 9 -> Cutscene 9.1 (Z1_Boss_Corruption_Cinematic) whose complete output runs "Cutscene9.1
  Done" (control, Z1_LD_BossDead, RewardPlayerForDefeatingBoss: objective Z1MQ6_obj4 complete, MQ7, tarot card).
  Probe hold: `HoldNextSceneAtEnd` keeps the next main scene's normal end back so the finish can be seen.
- **Invisible menu** (`src/fixes/menustuck.cpp`). WindowManager: active window +0x50, stack of windows to go back to
  +0x38/+0x40; popWindow (0x140232DF8, kWindowPop) re-activates the stack's top. A window is a _UIControl (children
  +0x20, next sibling +0x30); its movies are the UIFlashControl children (vtable +0x358 = kUiMovieGetter, movie +0x188,
  root movie +0x18), and every visible one draws each frame through MovieImpl::SetViewport (hud draw listener). Stuck =
  active menu window with movie controls, none drawn in 0.3 s, the HUD's gear movie drawn, no loading / scene / video,
  for 1 s (`hiddenmenu::Watch`); popWindow only when the stack's top is ui_hud/hud*, at most 10 times a session.

## How the dev toolkit travels

`goto=` calls the global script object TeleportHelper's warpToMap with the region's world, spawn waypoint and load
region (`src/devplaces_list.h`), as the world map's fast travel does, then waits for the load. A level in another world
runs the map loader, but a warp inside Death's world (another dungeon room, the same region again) only puts the
loading screen up while the game is paused, so a load counts when either is seen (loadtimes' own detection), or when
Death moved more than 1000 units. On arrival he is put at a position given with the goto (always: a problem report's
spot), at the waypoint asked for (more than 300 units off) or at the region's spawn point (more than 1500 off), and a
`Where:` line logs where he ended up. If no load starts within 15 s, the fast travel point of that world
nearest the target is used and Death is put at the target (`src/wherelogic.h` travel helpers, unit tested). The probe
option `travelcases=1` in `DS2Fix_devtest` runs every kind of travel. Every command that changes the game (all but reads, `wait`,
`savepos`) switches the save guard on first; a `DS2Fix_devtest` that changes the game switches it on at launch, before
the Continue autosave (the Steam Cloud block is armed at the first redirected save, once Steam is up). With
`listen=1` in `DS2Fix_devtest` the toolkit also reads a file `DS2Fix_devcmd` (same command syntax) every 0.5 s of HUD
updates, deletes it, queues its commands and logs `Dev: DS2Fix_devcmd done (N command(s), M failure(s))` once they
have run: `tools/session/dev.py` sends mid-session commands that way instead of clicking into the F2 overlay.

`set=<Section>/<Key>=<value>` changes a DS2Fix setting for the session: it looks the key up in the settings registry
(`settings::Find`), parses the text as the setting's kind (`settings::Parse`: numbers clamped to the slider's range, a
choice in the list's spelling, a key name) and writes it with `settings::WriteMemory`, which is `settings::Write` (the
setting's apply, preset members, the preset line) inside a `config::MemoryWrites` scope: on that thread every config
setter becomes an in-memory override, so the modules react as to a menu change and DS2Fix.ini is never written (the value
is gone at the next start). A later real write of that key (the player in F2 or Mod Settings) drops the override, so
the menu change wins. `set=<Section>/<Key>` logs the value. A setting is not game state, so set= doesn't arm the save
guard (`wherelogic::DevChangesGame`).

## How the dev toolkit starts a boss fight

A boss is a class whose script calls `registerBoss` (the HUD's boss bar); standing in a boss's arena starts nothing,
because the level script spawns the boss from a trigger, an event or the region's load and the boss's own script then
registers it. `tools/devplaces.py` works out each fight of its `BOSSES` list (key, label, world, the boss's spawn point)
from `media/worlds.bin` into `kBosses` / `kBossFlags` / `kBossObjectives` in `src/devplaces_list.h`: from the
SpawnMonsterEventModule that spawns that spawn point it follows the level scripts' links backwards (module outputs,
VisScriptCallModule -> ExternalCallModule, a cinematic's VisScriptTrack -> the CinematicModule that plays it) to the
nearest start: a trigger region (TriggerEventModule), an event on an object (AttachEventModule; the event is the one on
the output used), the region's load (StartModule) or an external call nothing in the level scripts makes (a script or
a menu does). It notes the save flags the chain checks (SaveDataModule output 0 = the flag has the value, 1 = it
hasn't; the value written is the one that takes the chain's output; the debug `*_Cutscene_PlayOne` switches are
skipped), the flags and objectives that enable the trigger or listener, the flags the boss's death sets (named like
dead / defeat / killed / complete / played / boss: cleared, so the arena's own load checks see an unbeaten boss), the
first external call after the start, and a spot: the nearest waypoint outside the trigger (else beside it, away from
the boss; near the boss for a fight that starts by itself). `python -I tools/devplaces.py --bosses` prints every
chain. The Crucible's flags are its progress and are left out; its boss floors start from the stage script's
`FL_0nn_Complete` call (the floor before), Wicked K from `CR_FightKillingtonManual` (override: his platform trigger is
off until the centre scene ran).

`boss=<name>` (devtools.cpp StartBoss): switches the save guard on, logs the objectives the start checks (not changed),
writes the flags under the boss world's name (taken to be the lower-case file name, as the save names worlds; the
read-back in the log shows whether it took; `Global` as is),
travels to the spot's region with Death at the spot, then `boss!=<key>` writes the flags again in Death's world (so the
log shows what the level's load read) and starts it: Death walked into the trigger with `walk=` (small setPosition steps over 1.5 s; a single jump
into a trigger doesn't fire it), then `boss!!=<key>` waits;
executeEvent on the object (its AttachEventModule listeners run), nothing (the load spawned it), or the call. The call is
WorldObject::visScriptCall (`kVisScriptCall`, the script function `obj.visScriptCall(script, call)`, made on Death): it
finds the level script by name in Death's world and fires its ExternalCallModule of that name, as a VisScriptCallModule
does, so the rest of the chain (scenes, layer loads, the spawn) runs. When 12 s of gameplay after the start (30 s for a
load) bring no boss, the call is made as the fallback (`src/bosslogic.h`, unit tested: lookup, timings, flag world). A
scene or loading screen doesn't count as gameplay; `/skip` skips the scenes cutsceneskip may skip. Done when the boss
manager (enemyinfo::RegisteredBoss, the `kBossManagerRef` global) holds a live boss other than the one registered when
the command started: `boss registered: <name> (<key>, seconds, Death's distance)`; it gives up 45 s of gameplay after the
call or 10 minutes after the start. `bosscases=1` in `DS2Fix_devtest` runs god mode, the Archon, Gharn, the Wailing Host
and Bheithir with `/skip`, then travels back.

Not covered: bosses whose class doesn't call `registerBoss` (the Crowfather, `crow_father/cfather`) or that no spawn
point places (e.g. Gnashor, the horse lord); the ordinary monsters that also call it
(bone giants, jailers, mud golems outside Gorewood) are not listed.
