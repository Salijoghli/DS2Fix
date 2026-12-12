# Regression suite

Rule (2026-12-08, 2026-12-09): every confirmed fix or feature has an automated check. **The full run before every
release** (and after a change to shared parts); **after a merge, `--changed`**: the unit tests plus only the game
checks the changed files need. A FAIL blocks the release.

```
python -I tools/regress.py                 # the full run: unit tests + one game launch (~7.5 min); game must be closed
                                           # (--wait waits)
python -I tools/regress.py --changed [<base>|<A>..<B>]
                                           # unit tests + the probes the files changed since <base> need (see below)
python -I tools/regress.py --dry-run ...   # print the plan (probes and why, flag files, timeline, limits) and stop
python -I tools/regress.py --unit          # only the doctests (seconds; also part of build.bat)
python -I tools/regress.py --game          # only the game part; --dll <path> tests another build, --ini user keeps the
                                           # player's DS2Fix.ini (default: the shipped one), --no-menu / --no-scene
                                           # leave out the Mod Settings tour / the Samael scene
python -I tools/regress.py --measure [<log> ...]  # probe durations and clock offsets from earlier runs' logs
python -I tools/regress.py --replay <log>  # run the time-limit watcher over a finished log (what it would flag)
```

Exit code 0 = all PASS, 1 = a FAIL (or a check that gave no result), 2 = no FAIL but a SKIP, 3 = the game was running.
The table is printed and written to `build/session/regress-<date>/regress.txt`. A full run with every check PASS
writes its build's commit (from the log header) to `build/session/last-full-regress.txt` of the main checkout.

## How it is split

**Code first.** Most fixes are decisions (when to act, where to place, what to parse) that live in pure `src/*logic.h`
headers and are tested offline by doctest (`tests/test_*.cpp`, 570+ cases, run by `build.bat` and CI). Patterns /
hook addresses of every fix are checked by `patchcheck` (build.bat). **The game** is only used for what code can't
reach: that a hook fires and the game's own movie / renderer reacts (a clip really hidden, a picture really drawn, a
menu really laid out). Those checks are probes (`DS2Fix_<name>test` flag files, each logging
`<Name>: RESULT PASS|FAIL|SKIP`) that run by themselves, all in **one launch** at the first world's meadow
(`goto=`), one after the other by their computed `delay=` values so probes that override the same settings or press
keys never overlap.

### --changed: which probes a change needs

The base is the last full run's commit (`last-full-regress.txt`), else the merge base with origin/test/v05; the files
are `git diff --name-only <base>` plus uncommitted and untracked ones (`A..B`: that range only). Each file goes
through `FILEMAP` in tools/regress.py (first match wins; derived from what each probe covers and its #includes):

| Files | Picks |
|---|---|
| `*.md`, docs/, .claude/, .github/, tests/, tools outside the launch, probes not in the launch (`src/*test.*`) | nothing (unit tests only) |
| dllmain, framelimiter, menu/menu, menu/native, d3d9hook, gamestate, title, devtools, config, log, memory, pattern, iat, input, gfx, timing, probelogic, renderer, DS2Fix.ini | **the full run** |
| hudalwaystest / hudhidetest (+hudhidelogic) / hudtest (+hudpreset, hudstart, preset logic) | that probe |
| fixes/hud, uimemory, damagenumbers | hudalways, hudhide, hud, minimap |
| barstest, blackbars | bars; fixes/camera: bars + the scene |
| headpiece (test, logic, appearancelist, fixes/appearance); fixes/appearancemenu | headpiece; + rename |
| minimap, waypoint; resolution, displaymode, borderless | minimap; + hud (HudStartTest judges resolution changes) |
| pausetest, pauserowslogic; pausestill | pause + the Mod Settings tour; pausestill: pause, tour, scene |
| rename, itemhelp, sacrifice, navbar, navprompts, keybinds | rename |
| chestbands (fix, logic, test) | chestbands |
| splitaimtest, splitter click / aim logic, fixes/gearscroll, fixes/splitstore | splitpad (the controller round, the virtual pad plugged in at launch; then the keyboard round) |
| shoptest, shopkeyslogic, fixes/shop | shop (the last gameplay probe: opens Vulgrim's shop directly) |
| menu/modpage, modpage logic / tabs, settings, tools/modmenutest.ps1 | the Mod Settings tour |
| cutscene test / logic / skip, actorlight, escguard, esctap | the Samael scene |
| startup probes (intro, title logic, diag, crashlog), loadtimes, savebackup, patches.h, the runner (regress.py, tools/session), CMakeLists, build.bat, any other src file | a base launch: startup probes, goto, log checks, exit, restore |

Every game launch has the startup probes (IntroTest, DiagTest: they run on the title, no extra time), DevTest (the
goto) and the log rows. It prints which file picked what and why. Examples: c6cdf88 (itemhelp.cpp) -> rename, 80 s
of game; 9b424e5 (rename + docs + regress.py) -> rename, 80 s; 35cf20f (dllmain, d3d9hook) -> the full run.

### Timing and time limits

The probes read their flag files at launch only (none can be started mid-session), so each one's `delay=` is computed
by `plan()`: it starts 6 s (`GAP`) after the one before is expected to end. Expected = the measured duration from its
first line to its RESULT (`PROBES` table, `--measure` over the 2026-12-08 / 09 runs: spread under 1 s). The delays
count from different moments (`CLOCK`: steady HUD-up gameplay +2 s, gameplay played -3.1 s, pausetest 0, renametest
-6.9 s from Z, the gameplay after the goto; measured to 0.1 s in every run). HudStartTest's `startcheck=` is set to
report 3 s after the last probe before renametest; renametest comes after it. `--changed` lays out only the chosen
probes, back to back from Z + 5 s.

Each probe gets twice its expected duration (at least 30 s) from its first line, 60 s past its planned start to
begin, and 3 min of silence at most; over that it is a FAIL `STUCK` with its last line, and the run goes on (the probe
itself can't be stopped from outside). The Mod Settings tour and the Samael setup get 2 x their measured 60 s / 27 s.

Full run: 2026-12-09's launch took 589 s of game (log start to exit) with fixed worst-case delays; planned now 444 s
(`--dry-run`). The Samael setup stays as it is: 12 s, half of it the travel's load; the rest is the probe's own
waits.

The game launch (tools/regress.py, launch tag R; times from the launch, planned):

| Planned (s) | Probe | Checks |
|---|---|---|
| startup | introtest, diagtest | logo skip without a logo frame / flash; log header, problem report export, hang watchdog (fake 12 s freeze on the title -> `HANG` + dump), Steam Cloud hook |
| ~37 | DevTest | dev toolkit, travel, save guard |
| 42-84 | hudalwaystest | HUD rows Always: health bars, potions, gilt stay up; fade again when off |
| 90-102 | hudhidetest | with every HUD part forced on as the game's movie does it: H and the Hidden rows keep the boss bar, potion slots, ammo pips, overheat meter and Soul Splitter prompt hidden |
| 109-126 | barstest | no black bars (lock-on, cutscene) |
| from launch, RESULT ~311 | hudtest's HudStartTest | every world entry (Continue), load / travel (the goto) and resolution change (minimaptest): no HUD frame drawn in a wrong layout before the finished one; pause-menu windows logged as INFO |
| 132-215 | hudtest showall=1 | every HUD preset x 4 corners x scales: parts on screen, where the logic puts them, no new overlaps |
| 221-234 | headpiecetest quick=1 | Hide head piece: Abyssal shoulders (memory), off: the head piece drawn; on: out of the scene, the pauldron drawn; off again: back |
| 241-284 | minimaptest | minimap markers at 21:9 / 32:9 / 16:10 (live resolution changes, never saved; only sizes the monitor holds: a larger one becomes the largest of its shape that fits, e.g. 3840x1080 -> 2560x720 on a 2560x1440 monitor) |
| 290-308 | pausetest | pause menu 7 openings: no row flicker, DS2Fix's rows correct, the rows-missing fallback |
| 317-349 | renametest | possessed weapon renaming: Change Name in the popup, the editor (typed keys, the menu key stays text), the name in item, grid and header; named once (greyed Upgrade, no Change Name), Cancel, the longest name that fits the header, an empty name back to the weapon's own; name and level put back |
| 356-359 | chestbandstest | chest loot bands: the three chest tables in memory roll the 17-20 band at 21-30, the rest as shipped (the shipped 21 rolled other odds than 20) |
| 365-415 | splitaimtest pad=1 key=1 (+ `DS2Fix_padtest`, devtest `gear=soulsplitter`, `gear=deathgrip`) | Soul Splitter on the controller: D-pad steps to it, RT splits (a new splitApart), hold B (Switch Forms), RT rejoins (unsplit: the player data's split flag; Deathgrip under Soul Splitter, the other body in view), RT with another gear is the game's (no split), back and RT splits again, RT rejoins; then the keyboard round: Use Gear bound to G (not saved), the wheel to Soul Splitter, middle click doesn't split, G splits and rejoins, back on middle click the wheel is left to the game while its gear scroll is on it, middle click splits and rejoins |
| 350-410 | tools/modmenutest.ps1 -Attach | Mod Settings page: every tab's layout, tooltips below their row, every setting has a row, a toggle written and restored byte for byte, Esc back to the pause menu and to gameplay |
| 411-438 | cutscenetest first=3 (Samael's intro via `walk=`) | Esc in a scene opens the pause menu and doesn't skip; Space then skips with the scene's end events; no slow walk after |
| ~444 | close.py + exitcheck, the log | clean exit, `patches: N found, 0 missing`, no CRASH / NOT applied / first-chance exception |

restore.py R must print ALL MATCH / SAME FILE SET / BACKUPS SAME / SAME ZIPS; the installed dll is put back.

## Coverage map

"Code" = covered offline; "game" = needs the game (reason given). Suite = run by tools/regress.py (U = unit, R = the
game launch). Status from TODO.md Done, CHANGELOG released sections and Unreleased items marked confirmed, features.md,
and the known-bugs table (fixed / verified).

### Crashes, freezes, stability

| Fix | Check | Kind | Suite | Gap |
|---|---|---|---|---|
| Damage numbers crash, HUD memory (#1) | none in code (uimemory.cpp, damagenumbers.cpp have no logic header); hooks by patchcheck | game: a crash path needs huge damage in a fight | - | **gap**: extract the number-rate limit / 2147483647 clamp into a logic header (hitches/uimemory area, being worked on: after that merge) |
| High-FPS menu / loading freeze (#17), loading at 60 FPS | test_timing (Sustain, DeltaTimer); test_pace (slot schedule, wait steps) | game: the cap is a Present-time wait | R (every loading screen of the launch; the log's LoadTimes) | partial: no assertion on the 60 FPS cap itself; gfxtest checks the FPS cap |
| Frame limiter: timer wait (no busy spin), pause menu at 30 FPS | test_pace (timer / sleep steps, due times, slot schedule, wait stats, PausedCap); cputest (`phases=sleep,timer`, `pauseab=2`: fps, CPU in the wait, per-thread CPU) | code + game (CPU numbers) | U | cputest not in R (~4 min standing still + a pause menu stretch); run it when the limiter or menus change |
| Pause menu still picture | test_pausestill (settle, copy, show, drop on another window / new size / failed copy); stilltest (`DS2Fix_stilltest`: copy taken and shown, the presented frame against live, a resolution change while paused, Esc back to live frames, GPU % logged) | code + game | U | stilltest not in R (2026-12-12: mean difference 0.99-1.56, but worst cell 34-38 where wind moves leaf shadows in the live picture: the probe's cell limit FAILs at the meadow; add it to `PROBES` in tools/regress.py after pausetest with a calmer spot or limit) |
| High-FPS streaming stutter | none (gametiming.cpp) | game | - | **gap**: logic in gametiming.cpp (hitches agent's area) |
| Startup freeze (hooks one at a time), hang watchdog, hang dump | test_diag (hang watch, CPU verdict, background start) | code + game (watchdog thread) | U, R (diagtest) | - |
| Crash log, log rotation, dump pruning, problem report, anonymisation | test_diag | code + game (export) | U, R (diagtest) | - |
| Exit without a crash (Steam Cloud hook teardown) | exitcheck.ps1 | game | R | - |
| Exit crash at +0x524B1F (an actor's omni light released twice) | test_smallfixes (SkipFirstLightRelease); the log's `ActorLight: ... released once instead of twice` after the Samael level (its lit door locks / keys) | code + game | U, R | the crash itself is rare (freed memory unmapped by chance); the R row checks the fix ran |
| Soul Splitter split: Death's data stored after the split (none inside it, a catch-up a frame later if the game's own store doesn't come, skipped stores' in-flight gilt replayed) | test_smallfixes (SplitStoreDefer, FlyingGilt); hooks by patchcheck (`splitter.splitApart`, `splitter.storePlayerData`, `splitter.storeGiltAdd`, `splitter.storeFlyList`) | code | U | the R launch doesn't split: `SplitStore: split #N took .. ms (Death's data stored after the split)` shows only after a split (session 2026-12-09: 24.9-27.0 ms per split, before 32.8-33.5; no catch-up needed, the game stored right after every split); gilt replay with pickups in flight not seen in game (none were in flight) |
| Interned-string table with more buckets (shorter name lookups, Soul Splitter split ~2 ms shorter) | test_stringtable (bucket count, when to rebuild, relink keeps every string findable, free nodes, a broken chain); hooks by patchcheck (`stringtable.ctor`, `stringtable.get`, `stringtable.release`) | code | U | the rebuild in game: `StringTable: ... buckets 3001 -> ...` in any R launch log |
| Many-core CPUs (#72) | test_smallfixes (new: smallfixlogic.h; the `DS2Fix_workerstest` measurement cap) | code | U | - |
| Load timing: the game's Sleep / wait calls timed only during loads and the startup | test_loadtimes (TimeCalls) | code + game | U, R (`Load times: call sites during loads`: every load after the startup still names its wait call sites) | the cost saved is below the cputest's noise (docs/development.md, CPU per thread) |
| Faster unpacking (zlib-ng behind the game's inflate) and the fast start of loads | test_fastunpack (z_stream layout, stream ownership, output and input used however the reader feeds it; StartBoost / BoostCap); hooks by patchcheck (`fastunpack.inflateInit`, `.inflate`, `.inflateEnd`) | code + game | U, R (every load of the launch unpacks through it: `FastUnpack: installed`, `unpacking: ... (zlib-ng)` in the LoadTimes lines) | offline check of the game's own streams (246 streams / 838 MB, byte-identical, same input used): a one-off, not in the suite; no assertion on the load times |
| Exceptions after the end credits (gear owner) | test_gearowner | code | U | the in-game end-credits path: needs a save before the credits |
| No exceptions from the gear wheel while a body is taken apart (travel right after a rejoin) | test_gearowner (ComponentsIntact) | code | U | rare in game (1 of 9 travels after rejoins, 2026-12-09); the log line `GearScroll: the gear owner ... is being taken apart` shows when it happens |
| Crash at startup after VSync off; Alt-Tab during launch | test_borderless (options parse), test_diag (background start) | code | U | in game only by restarting with VSync off: not in R (restart-only) |

### HUD

| Fix | Check | Kind | Suite | Gap |
|---|---|---|---|---|
| The HUD stays hidden (H keeps ammo pips, boss bar, overheat, Splitter prompt, potions, wrath menu hidden) | test_hudhide (which clips, from which reasons); **hudhidetest** (new) | code + game: that the hide pass runs after the movie's own code every update | U, R | the wrath quick menu isn't measured by the HUD probe (no rect): covered by code only |
| One row per HUD part (Auto / Always / Hidden, older keys) | test_hudhide, test_settings ("HUD part rows read the older Hide / AlwaysShow keys") | code | U | - |
| Always shown (health, potions, gilt) | hudalwaystest | game: the game's fade timers | R | - |
| Gilt, coins = Hidden covers the Boatman counter; Minimap = Hidden hides the whole minimap | test_hudhide (rows) | code; game: hudhidetest judges boss / potions / gear followers only | U | **gap (game)**: gilt / Boatman / minimap clips not measured hidden by a probe; add to hudhidetest's rows phase once the rects are judged reliable |
| HUD layout presets, HUD corner, scaling in its corner, no part off screen | test_hudpresets; hudtest | code + game (measures the drawn clips) | U, R | - |
| HUD in its layout from the first frame (Continue, loads, travel, resolution change; preset and Custom) | test_hudstart; hudtest's HudStartTest (each HUD movie's draw and the moved clips, frame by frame from the first HUD update) | code + game (the draw order) | U, R | a death / checkpoint reload is not in R (no dev command to die): same world-entry path as a travel; HUD corner changes only by test_hudstart; pause-menu windows not judged (gear icon 2 px case, TODO) |
| Gear icon steady, ammo pips at the game's distance in every corner | test_hudpresets; hudtest (ammo / overheat rects) | code + game | U, R | - |
| Boss name at the top centre | test_enemyinfo; enemyinfotest | code + game | U | enemyinfotest not in R: needs a boss fight (`boss=samael/skip` ~1 min); left out for the 10-minute budget |
| Minimap markers on wide screens (#20) | test_minimap; minimaptest | code + game | U, R | - |
| Skip prompt off the subtitles | test_promptsubs (incl. the 2026-12-08 report's numbers) | code | U | - |
| No black bars | test_blackbars; barstest | code + game | U, R | - |

### Menus, UI, input

| Fix | Check | Kind | Suite | Gap |
|---|---|---|---|---|
| Mod Settings page: grid, headings, scroll, icons, tooltips below their row (above near the bottom) | test_modpage (every tab at 16:9 / 16:10 / 21:9 / 4:3), test_settings (every row has a tooltip); modmenutest.ps1 | code + game (the movie's own text fields) | U, R | title-menu section (`-Title`) not in R (needs the title: a second launch) |
| Settings registry = shipped ini, defaults | test_settings, test_config | code | U | - |
| Pause and title menus without flicker, 8 rows, rows after the Sell list | pausetest (incl. the rows-missing fallback); test_pauserows (a new pause movie at the last one's address is a new opening) | code + game | U, R | title menu flicker: no probe |
| Restart from checkpoint | restarttest.ps1 | game | - | not in R (reloads the checkpoint: +40 s); run before releases that touch native.cpp / title.cpp |
| Clickable button prompts | test_navprompts | code | U | - |
| Menu scrolling, skill description scroll, More Info wheel | test_textscroll; itemtexttest | code + game | U | itemtexttest not in R (~3 min, depends on the save's items) |
| Item panel explanations, fit, several abilities | test_itemhelp; itemtexttest, itemhelptest | code | U | as above |
| Key combos (keyboard and mouse), prompt hint, reset | test_keycombos | code | U | the Key Bindings screen itself: combotest (not in R) |
| Key combos survive a reinstall (copy next to controls.dcon) | test_keycombos (partly) | code | U | **gap**: the copy / migration path in keycombos.cpp has no unit test |
| Key bindings saved after each change (#23) | none | game | - | **gap**: needs the Key Bindings screen; a probe that remaps a key and reads controls.dcon's time |
| DS2Fix keys never Alt / Win / Shift / Ctrl | test_config | code | U | - |
| Mouse pointer (F2, background) | test_cursor; cursortest | code + game | U | cursortest not in R (Alt+Tab steps take the window away) |
| Right click leaves a conversation | none | game: needs an NPC | - | **gap**: needs a dialogue; a probe could start one with `event=` (no recipe yet) |
| Radial menu with the mouse, Tab closes | none | game | - | **gap**: radialmenu.cpp has no logic header (wheel deadband / selection could be extracted) |
| Turn Death in the inventory (drag, right stick) | test_dollrotate: degrees (the game's unit; radians kept him within 3 degrees), drag right = yaw up, a short drag turns visibly, stick at the desc's 125 deg/s, wrap to (-180, 180], drag only from a press on the picture | code | U | **gap (game)**: that the yaw reaches Death's root node and the picture turns needs the inventory open: a probe in invtest's inventory phase could add a drag's yaw and read the node's +0x68 back the next frame (the 2026-12-08 session measured it by hand with temporary logging) |
| Possessed names in red (item lists, sacrifice title) and no greyed Upgrade on a named maxed weapon | test_itemhelp (PossessedNameColour, EntryNameColour), test_rename (UpgradeFailRow); renametest (named popup: no Change Name, no greyed Upgrade, one row less) | code + game | U, R | the red in a list is judged by screenshot only (renametest shots) |
| Room above Death's head in the inventory (horns) | test_dollrotate: Headroom keeps the view's bottom edge and adds 10 % of its height on top at every zoom (distance 90..60, height 30..45), bad input leaves the game's camera | code | U | **gap (game)**: that the horn tips are inside the picture needs the inventory open with the Abyssal shoulders (2026-12-09 session: screenshots by hand) |
| World map zoom / pan / waypoint; map icons steady; legend rows | test_mapicons, test_legendrows; collecttest | code + game | U | collecttest not in R (opens the map, ~1 min) |
| Merchant list scrolls after No; no popup for fixed items | shoptest | game: the shop movie | - | not in R (buys: the default shoptest run) |
| Shop keys: Q / E switch Buy / Sell, A / D the categories, nothing with the F2 switch off; letters on the caps only with the game's keyboard prompts | test_shopkeys (keys, when they act, repeat, letters vs the game's prompt mode); shoptest `prompts=1` with the virtual pad (manual launch, not in R: needs DS2Fix_padtest); **shoptest keys=1** (opens Vulgrim's shop directly in the meadow, the game's showMerchant; presses Q E D D A, D with the switch off, E, Q and reads the movie's mode and category after each; Esc leaves the shop) | code + game: the movie's own handlers | U, R | the conversation's Shop option itself only with go=1 (travels to Vulgrim's Z1_OS_05 spot); a player's menu binding on Q / E / A / D: unit only; the trainer / Blackroot windows (same movie) not in R |
| Space skips dialogue lines after a topic choice | test_dialogskip | code | U | - |

### Scenes and videos

| Fix | Check | Kind | Suite | Gap |
|---|---|---|---|---|
| In-game scene skip: at once, end events, timed steps, control back, no slow walk | test_cutsceneskip; cutscenetest | code + game | U, R | the control-back watch itself only with dev `cutlate=1` in the devtest (Samael's intro walk comes after the skip; 2026-12-12: ended 3.7 s after it), not in R |
| Esc pauses in every scene, never skips / shows / confirms the prompt | test_cutsceneskip ("Esc pauses in every scene", "an Esc ... prompt shown"); cutscenetest first=3 | code + game | U, R | Esc in a pre-rendered video: no probe (videos need the story) |
| Story video keys (F2 switch, off until confirmed: Space / click skip, Esc / keys show the prompt, Enter confirms, pad as the game) | test_cutsceneskip ("story videos"); videokeystest (NG+ save, DS2Fix_padtest; dry-run phases then a real Space skip) | code + game | U | not in R (needs the NG+ opening at the title) |
| Skip in-game scenes off / Show skip prompt off | test_cutsceneskip ("the two options") | code | U | - |
| Skip prompt shows the left click | test_cutsceneskip ("the HUD's cancel picture") | code | U | - |
| Esc / Start that skip don't open the pause menu | test_cutsceneskip (EscGuard) | code | U | - |
| Stuck scene finished (#19) | test_scriptfixes; scenestucktest | code + game | U | scenestucktest not in R (would share Samael's intro with cutscenetest: a second trigger, +40 s) |
| Hidden menu closed (#18) | test_scriptfixes; menustucktest | code + game | U | not in R (opens the character menu; ~30 s): candidate for R |
| Logo skip without a frame / flash | introtest | game | R | - |
| Stuck cutscene video (#64) | test_smallfixes (new) | code | U | - |
| Start in your last save | test_title; titletest skip=1 | code + game | U | titletest needs its own launch from the title |

### Camera, movement, gear

| Fix | Check | Kind | Suite | Gap |
|---|---|---|---|---|
| Pole jump help: Jump alone and stick away + Jump (same frame) jump off; every other pole move as in the game (climb, turn, lean, wall run off a pole, side jumps, stick held before Jump) | test_polejump (incl. the stick-before-Jump lead); `tools/session/polematrix.py rn1,rn2 --devs kb` / `rm04 --devs pad` in a session (00 vs 11 per move, `polematrix.txt`, clips of differing pairs) | code + game | U | polematrix not in R (a driver, not a flag-file probe; pad and keyboard need separate launches, ~8 min each) |
| Camera options, editor | camedtest | game | - | not in R (~1 min, opens the editor through the pause menu) |
| Camera editor / Appearance... from Mod Settings without the pause menu on the way (direct closing) | test_menuclose (hide from the request on, Back once the keys are up, Esc fallback, one user at a time); camedtest (Esc way vs direct: 0 visible pause list frames) | code + game | U | camedtest not in R (~1 min) |
| Aim higher, aim view, circle size | test_aimpitch; aimpitchtest | code + game | U | aimpitchtest not in R (needs Redemption selected; gear= can open a popup that halts the toolkit) |
| Aimed enemy name / level at the lock-on size | hook by patchcheck (`kAimTargetScale`); by hand: `gear=redemption`, aim at a normal enemy (`Gun: aim target name / level: game scale 2.00 x 2.00, shown at the lock-on size 1 x 1`; dev `sw=aimscale=0`: twice as big) | code + game | - | not in R (needs an enemy and aiming; checked 2026-12-12 at the Z2_MD2_Rm14 mummies) |
| Horse aim | test_horseaim; horsetest | code + game | U | horsetest not in R (summons Despair, ~45 s) |
| Camera behind the pause menu | test_campause | code | U | - |
| Dust frozen in the air (found as Death's crow, sent back, held on Death) | test_dust; dusttest `call=1` (after the goto to Z1_OS_06: `Dust: found (Death's crow)`, `sent back to Death`, `held on Death`; dev `sw=dust=0`: stays in TravelToTarget) | code + game | U | dusttest not in R (summons Despair, travels, ~2 min) |
| Lift / rail cameras, wobbling props, lift hold | test_lift | code | U | lifttest needs a save past the Kingdom of the Dead and hand steering |
| Quick presses at low frame rates (the short-press latch) | test_inputlatch; swingtest `tap=1` (the gear press down and up in one frame at 20 FPS, RN02a: a zip per tap; dev `sw=shortpresses=0`: none) | code + game | U | swingtest not in R (needs the RN02a hook chain) |
| Climbing at high FPS (#32, #33) | test_climb | code | U | climbtest needs a wall (recipe "not walked yet"; 2026-12-12: the recipe's spot is over a kill pit, see test-recipes.md) |
| Smooth keyboard movement | test_smoothmove | code | U | - |
| Gear wheel order, Soul Splitter aim / click / radial (also: Deathgrip under Soul Splitter + an enemy in its record = the game's Deathgrip); RT on the controller splits / rejoins with Soul Splitter selected; the key / button bound to Use Gear does too | test_splitteraim, test_splitterclick (PadStep, EventStep, gear inputs), test_gearlist; splitaimtest `pad=1` (the controller round), `key=1` (the rebound gear key round) | code + game (RT) | U, R | in game by griptest `pull=` at Samael (`boss=samael/skip`, 2026-12-10: type 4 valid 0, the click zips) and at the Z2_MD2_Rm14 mummies (2026-12-12: `GhostHook - Grab`; dev `sw=enemywins=0`: split); not in R (needs the boss fight and the camera on him) |
| Soul Splitter split counted as the game's time, not DS2Fix's (long frame line) | test_perf (OwnTicks) | code | U | the split needs Death on the Ivory Citadel hatch (test-recipes.md, portaltest block, ~2 min): not in R; checked by hand 2026-12-08 |
| Pickup guns (tap drops, no recoil, split body keys) | test_gunpress | code | U | earthguntest needs Earth |
| Photo mode (freeze, hide all of Death, row after leaving) | test_photomode, test_appearance (effect hide); phototest | code + game | U | phototest not in R (~1 min, gear= popups) |
| Armor and weapon looks | test_appearance; appearancetest.ps1 | code + game | U | own launch |
| Hide head piece (Abyssal horns out, pauldron stays) | test_appearance (which parts are head pieces; take out / put back); **headpiecetest** quick=1 (new) | code + game: that the parts leave the scene | U, R | look change, photo mode, catalog, split, map load: headpiecetest sweep / catalog / watch in a session (2026-12-09), not in R |

### Game bugs (always on)

| Fix | Check | Kind | Suite | Gap |
|---|---|---|---|---|
| Foundry heartstones (#36, #38) | test_foundry | code | U | foundrytest needs a Foundry save |
| Drenchfort / Abyssal Forge balls (#41-#43) | test_balls, test_probes | code | U | balltest needs DLC rooms in the save's state |
| Stuck arena enemies (#52), Ash Town (#44) | test_arena | code | U | arenatest ~1-10 min in a fight |
| The Bloodless (#46) | test_smallfixes (new: who gets the credit) | code | U | the onKilled call itself: bloodlesstest (needs summons) |
| Level-up during a scene (#2) | test_leveldefer | code | U | leveltest changes the save's level (backup save only) |
| GnoMAD (#53) | test_gnomad | code | U | - |
| New Game Plus again (end-game pop-up on an NG+ save) | test_ngplus | code | U | ngplustest needs an NG+ save (not in the R launch) |
| Chests from level 21 on (21-30 roll the 17-20 band) | test_chestbands; **chestbandstest** (the loaded tables in memory: 21-30 = 20, the rest unchanged) | code + game | U, R | a real chest opened at 21+ (the rolls use the entries the probe reads) |
| BFA (#54) | test_smallfixes (new) | code | U | - |
| Possessed weapon levels (#96), sacrifice carry-over, question before a legendary | test_sacrifice; sacrificetest (`ok   a legendary gets the sacrifice question`, `ok   possessed weapons keep the game's own question`; dev `sw=sacwarn=0` for comparisons) | code + game | U | possessedtest / sacrificetest need the items in the save (the pre-NG+ save has them) |
| Phasewalker after Lilith (#48) | test_scriptfixes | code | U | gearswaptest needs a save before her scene |
| Uriel's barriers | test_barrier | code | U | - |
| Stereo behind 5.1 / 7.1 (#63), missing sounds, voice limit | test_audio | code | U | - |
| Empty controller slots | test_padcache | code | U | - |
| Light shafts (#75), FOV shadow cascades | test_projmath | code | U | - |
| Bloom above 1 | test_bloom | code | U | the picture: gfxtest |
| Inventory 42 slots | test_inventory | code | U | invtest |
| Save backups | test_savebackup; backuptest | code + game | U | backuptest can't share a launch with the dev toolkit: the save guard (on from a DS2Fix_devtest at launch) redirects its fake slot's writes, so every step FAILs (run 2026-12-08); run it in a launch without DS2Fix_devtest |
| Resolution / fullscreen / VSync live and at start, borderless, menu clicks in a window | test_borderless; restest | code + game | U | restest not in R (changes fullscreen / VSync live: own launch) |

### Graphics and accessibility

| Fix | Check | Kind | Suite | Gap |
|---|---|---|---|---|
| Graphics presets, draw distance, stable lighting, post effects, AO, SSAO switch | test_presets, test_gfxmetrics; tools/gfxtest.ps1 | code + game (the picture) | U | gfxtest is its own run (~10 min per renderer): run before releases that touch graphics |
| FOV sun cascades (shadow camera), sun shadow at every camera angle (Weeping Crag / Z1_OS_06 report, not reproduced: watch) | test_shadows (near plane probe logic); `tools/gfxtest.ps1 -Install -Cascades -Places "place=shadowdir: goto=Z1_OS_06/14970,-1754,13066"` (`Sun shadow at every camera angle`: per orbit angle the sun shadow share against a no-caster frame, FAIL on a drop over 30 points between neighbouring angles or casters clipped by the cascade near plane; also `Sun cascades cover the view`) | code + game | U | own launch (~5 min): before releases that touch shadows / FOV / camera; `-OrbitExtra mount` for the horse camera |
| Ambient volume around the camera (crag darkening), zones seen through a doorway (Tree of Death entrance flicker) | test_envvolume (ambient draw, inside test, SkipDoorwayZone); patchcheck (`envvolume.zoneDoorway`) | code + game (the picture) | U | the picture: game MCP sweeps only (pswatch / luma / zone mask at Z2_OS_Tree/-8114,53568,6260 yaw -147..-115 pitch -46; docs/development.md) |
| Vulkan renderer | dxvktest | game | - | own launch (restart-only setting) |
| Colour-blind filter, flash reduction, centre dot, shake blur | test_accvisual | code | U | the drawn picture: screenshots only; flash reduction disabled for now (`kFlashAvailable`) |
| Colour-blind filter: simulated viewer (Machado 2009 matrices vs the paper, CIEDE2000 vs Sharma's test data), 9 confusable pairs per type (seen dE00 < 12.5 without, >= 2x and +6 with, 50 % in between), greys / black / white unchanged, clamp keeps >= 90 % of an in-gamut mapping, strength linear, shader steps match the maths | test_accvisual | code | U | how a colour-blind player finds it (nobody on the team is) |
| Subtitles size / background, speaker names (shared barks by world: Absalom / Hunter, Thane / Mad Smith) | test_subtitles | code | U | the world read in game: the `Subtitles: shared bark` log line in a fight |
| Mono audio, narration, captions, accessibility input | test_audio, test_narration, test_captions, test_accessinput; test_settings (gates) | code | U | not checked in game: disabled for now (k*Available = false, TODO "Turn back on after an in-game check") |
| Item name tags (rarity word, "level too high", the doubled "Possessed" dropped, names shrunk to fit) | test_itemhelp (RarityWord, DropRarityPrefix, NameWithTags, LevelTooHigh, RarityContainer, FitSize), test_settings (available, defaults); itemtexttest (every inventory panel: name wider than its field = FAIL), renametest (renamed weapon + tag fits the header) | code + game | U | renametest is in R; itemtexttest is not (it opens the menu and presses keys for minutes): run them with `set=ItemPanel/RarityName=1` / `LevelMarker=1` after changes to item names; shops not covered (merchant movies not dumped) |

## Runs

2026-12-08 (build of work/regress on test/v05 32ebd4b, shipped DS2Fix.ini), 2 runs, ~8.5 min each, restore ALL MATCH /
SAME FILE SET / BACKUPS SAME / SAME ZIPS both times:
- PASS: unit tests (586 cases), launch, IntroTest, DevTest, DiagTest, HudAlwaysTest, HudHideTest (run 2, after its
  sampling fix), BarsTest, MinimapTest, Mod Settings page (modmenutest), CutsceneTest (Esc pauses, Space skips), restore.
- FAIL both runs, triaged 2026-12-08 (work/pauserows, see below):
  - PauseTest opening 7 (the game's calls hidden, the 2026-12-02 rows-missing case): the list was drawn without
    ShowDialog with the game's 5 rows and DS2Fix's rows were not added ("a draw without ShowDialog", no "pause rows
    added there"). `PauseRowsLate` returns at once when the movie root equals `g_pauseRoot` from the opening before;
    the UI arena now hands the pause movie the same address again, so the fallback never runs.
  - HudTest: overlaps against the Original layout: Compact / Large TopLeft health and potions vs the combo counter,
    TopRight gear icon vs ammo pips / overheat meter. The screenshots look right (pips beside the icon, combo under the
    potions): likely the probe's overlap rule predates the v0.6.1 pip placement and doesn't scale the allowance down
    for Compact; needs a look by the HUD owner before it is loosened.
- Triage (work/pauserows):
  - PauseTest opening 7: a real regression, fixed. The log of the fixed build shows the case: "a new list movie at the
    last pause menu's address; that opening is forgotten", then "pause rows added there". The opening is now told by a
    marker DS2Fix sets inside the movie with its rows (`_root.ds2fixPauseRows`, src/pauserowslogic.h), not by the
    address; a new movie at the last one's address also drops the old opening's rows at its first draw.
  - HudTest: both stale probe rules, the layout is right (the screenshots agree). (1) The combo counter (forced on
    by showall) was measured as the whole `hudcombo` clip, whose bounds include its pulse and fade frames (295x174 to
    454x331 px at the same scale), and its glyphs pulse on their own too (289x166 to 356x255 px): any reference taken
    at another moment was the wrong size. It is now measured as its glyphs at rest (`ComboAtRest` in hud.cpp, the
    content the layout docks) and compared with the same glyphs at the game's place, not the reference step's. (2) On
    the gear icon's other side (Top right, bottom corners) the pips and the overheat meter sit at the mirror image of
    their place about the icon art's centre, and the icon movie's content is lopsided about the art: the allowed
    overlap is now the game's with the follower mirrored about the art (`hudpresets::FollowerRef`, unit tested with the
    measured numbers: exactly the 125 / 139 px the run measured).
- Rerun on work/pauserows (4 launches while the probe rules were worked out; the last one): 16 of 16 PASS, PauseTest 7
  of 7 (opening 7: "a new list movie at the last pause menu's address", then "pause rows added there"), HudTest 890
  checks passed, restore ALL MATCH / SAME FILE SET / BACKUPS SAME / SAME ZIPS, installed dll put back.
- Run 2 only: a crash on WM_CLOSE right after the Samael intro was skipped (0xc0000005 write at Darksiders2.exe+0x524b1f,
  game code, stack +0x5248ba +0x8dd351 +0x519e83 ...; dump kept in the run's `R/new/`). Closing during the boss fight's
  start; not seen in run 1 at the same spot. **Cause found, fixed (work/exitcrash)**: a game bug, an actor's omni light
  (Z4_LD's lit door locks and keys) released twice when the actor leaves the world (+0x519e83 -> +0x5248ba -> the
  second `lock dec` at +0x524b1f on the freed light); measured in game: count 1 before, 0xDEADDEAC after (destroyed,
  then decremented again). Seen once in ~17 closes at that spot (the freed memory must be unmapped by chance);
  DS2Fix's skip is not involved (the same release runs on every level unload). Details: docs/development.md, "How the
  actor light fix works".

## Not coverable automatically (needs a save, a controller or the user)

Listed in docs/TODO.md ("Regression suite: remaining gaps"): controller-only behaviour (XInput isn't simulated),
checks that need a save in a story state (Foundry, Lilith, DLC balls, Archon, Bloodless with summons, end credits),
feel items (camera, captions, narration voices), and the two code gaps in other agents' areas (damage numbers /
uimemory, gametiming).
