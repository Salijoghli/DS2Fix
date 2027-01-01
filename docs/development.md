# DS2Fix development notes

Build, tests, code layout and how each fix works, grouped by topic. For players: [README](../README.md) and
[features.md](features.md). Addresses are of Steam's default `Darksiders2.exe` (ImageBase 0x140000000). Some sections
tag their facts: **[C]** confirmed from code or data, **[L]** likely, **[U]** unverified.

## Contents

| Topic | Sections |
|---|---|
| [Build, tests and code layout](#build-tests-and-code-layout) | [Build](#build), [Testing](#testing), [Code layout](#code-layout), [How the game version notice works](#how-the-game-version-notice-works) |
| [Hooks, safety and diagnostics](#hooks-safety-and-diagnostics) | [How hooks are written safely, and the hang watchdog](#how-hooks-are-written-safely-and-the-hang-watchdog), [Close hang while Steam leaderboard lookups are out](#close-hang-while-steam-leaderboard-lookups-are-out), [VirtualQuery on hot paths](#virtualquery-on-hot-paths), [How the Where lines work](#how-the-where-lines-work), [How the problem report's extra blocks work](#how-the-problem-reports-extra-blocks-work), [How the traversal log works](#how-the-traversal-log-works) |
| [Dev toolkit and cheats](#dev-toolkit-and-cheats) | [How the dev toolkit travels](#how-the-dev-toolkit-travels), [How the dev toolkit starts a boss fight](#how-the-dev-toolkit-starts-a-boss-fight), [How the cheats work](#how-the-cheats-work) |
| [Saves](#saves) | [How the save backups work](#how-the-save-backups-work), [How New Game Plus again works](#how-new-game-plus-again-works) |
| [Start, loading and performance](#start-loading-and-performance) | [How the title into the game works (timing, Start in your last save)](#how-the-title-into-the-game-works-timing-start-in-your-last-save), [How the faster loads work (unpacking, fast start)](#how-the-faster-loads-work-unpacking-fast-start), [The first frame after a loading screen](#research-the-first-frame-after-a-loading-screen), [The high-FPS menu / loading freeze (#17, #33)](#research-the-high-fps-menu--loading-freeze-17-33), [FPS drop at the Lord of Bones throne climb](#research-fps-drop-at-the-lord-of-bones-throne-climb), [Performance](#performance) |
| [Rendering and picture options](#rendering-and-picture-options) | [Renderers: the game's, DXVK, Direct3D 11, RTX Remix](#renderers-the-games-dxvk-direct3d-11-rtx-remix), [Anisotropic filtering, SMAA and picture adjust](#anisotropic-filtering-smaa-and-picture-adjust), [Render scale with FSR 1](#render-scale-with-fsr-1), [FSR 2 research](#fsr-2-research), [How the bloom soft limit works](#how-the-bloom-soft-limit-works), [How the accessibility picture options work](#how-the-accessibility-picture-options-work), [How the actor light fix works](#how-the-actor-light-fix-works), [Still lights after a device reset](#still-lights-after-a-device-reset), [Pictures sized once at the start](#pictures-sized-once-at-the-start), [Live resolution changes in a borderless window](#live-resolution-changes-in-a-borderless-window) |
| [Shadows and ambient light](#shadows-and-ambient-light) | [Shadows vanishing at some view angles, Weeping Crag](#research-shadows-vanishing-at-some-view-angles-weeping-crag), [Ambient light volumes: the darkening around the camera](#ambient-light-volumes-the-darkening-around-the-camera), [Darkening detector](#darkening-detector) |
| [Camera](#camera) | [How the camera editor works](#how-the-camera-editor-works), [How aim higher works](#how-aim-higher-works), [How the lift, horse aim and arena fixes work](#how-the-lift-horse-aim-and-arena-fixes-work), [How the black bars work](#how-the-black-bars-work), [How photo mode hides Death](#how-photo-mode-hides-death) |
| [Movement and combat](#movement-and-combat) | [How smooth keyboard movement works](#how-smooth-keyboard-movement-works), [Deathgrip swing points at low frame rates](#deathgrip-swing-points-at-low-frame-rates), [How the pole jump help works](#how-the-pole-jump-help-works), [Deathgrip on creatures](#deathgrip-on-creatures), [How Teleport Slash picks its target](#how-teleport-slash-picks-its-target-srcfixestpslashcpp) |
| [Soul Splitter](#soul-splitter) | [Soul Splitter on the controller](#soul-splitter-on-the-controller), [Soul Splitter and the wheel follow Key Bindings](#soul-splitter-and-the-wheel-follow-key-bindings), [Soul Splitter split and the camera distance](#soul-splitter-split-and-the-camera-distance), [How a Soul Splitter split works and what it costs](#how-a-soul-splitter-split-works-and-what-it-costs) |
| [Scenes and conversations](#scenes-and-conversations) | [How the in-game scene skip works](#how-the-in-game-scene-skip-works), [Dialogue line skip with Space](#dialogue-line-skip-with-space), [Leaving a conversation while the NPC still speaks](#leaving-a-conversation-while-the-npc-still-speaks) |
| [HUD](#hud) | [How HUD hiding works](#how-hud-hiding-works), [How the boss name works](#how-the-boss-name-works), [The HUD in its layout from the first frame](#the-hud-in-its-layout-from-the-first-frame), [DS2Fix's own viewport coming back as the game's](#ds2fixs-own-viewport-coming-back-as-the-games), [The gear icon's measured content](#the-gear-icons-measured-content), [The gear icon's companions and the potion slots on wide screens](#the-gear-icons-companions-and-the-potion-slots-on-wide-screens), [Movies drawn lately (`hud::RecentMovies`)](#movies-drawn-lately-hudrecentmovies), [How the damage numbers guard works](#how-the-damage-numbers-guard-works), [How the high-damage fix works](#how-the-high-damage-fix-works), [How the UI memory fix works](#how-the-ui-memory-fix-works) |
| [Map and minimap](#map-and-minimap) | [How the world map fix works](#how-the-world-map-fix-works), [How the minimap markers work](#how-the-minimap-markers-work-wide-screens-20) |
| [DS2Fix's menus and the game's menus](#ds2fixs-menus-and-the-games-menus) | [How the menu works](#how-the-menu-works), [How the Mod Settings page works](#how-the-mod-settings-page-works), [The game's menus behind the Mod Settings page](#the-games-menus-behind-the-mod-settings-page), [How Restart from checkpoint works](#how-restart-from-checkpoint-works), [The pause menu on wide screens](#the-pause-menu-on-wide-screens-issue-5), [Pause menu rows after a resolution change while it is open](#pause-menu-rows-after-a-resolution-change-while-it-is-open), [The health block on the Character Stats panel](#the-health-block-on-the-character-stats-panel-wide-screens-issue-3), [How the menu text size and the item name tags work](#how-the-menu-text-size-and-the-item-name-tags-work) |
| [Inventory, items and loot](#inventory-items-and-loot) | [How the item panel explanations work](#how-the-item-panel-explanations-work), [How the inventory size works](#how-the-inventory-size-works), [How turning Death in the inventory works](#how-turning-death-in-the-inventory-works), [How the armor and weapon appearance works](#how-the-armor-and-weapon-appearance-works), [How weapon renaming works](#how-weapon-renaming-works), [How the sacrifice carry-over works](#how-the-sacrifice-carry-over-works), [How Blackroot's combinations work](#how-blackroots-combinations-work), [How the Soul Arbiter's Maze book works](#how-the-soul-arbiters-maze-book-works), [How the relic rewards work](#how-the-relic-rewards-work), [How the shop popup fix works](#how-the-shop-popup-fix-works), [How the game rolls loot](#how-the-game-rolls-loot), [Chest loot bands](#chest-loot-bands-srcfixeschestbandscpp), [Cut content](#cut-content), [Cut weapons in chests](#cut-weapons-in-chests-srcfixescutweaponscpp) |
| [Input and controller](#input-and-controller) | [How key combos work](#how-key-combos-work), [Controller bindings](#controller-bindings), [How the accessibility input options work](#how-the-accessibility-input-options-work) |
| [Sound, subtitles and narration](#sound-subtitles-and-narration) | [How the sound fix works](#how-the-sound-fix-works), [How the subtitle options work](#how-the-subtitle-options-work), [How menu narration works](#how-menu-narration-works) |
| [Enemies, Dust and puzzle rescues](#enemies-dust-and-puzzle-rescues) | [How enemy level scaling works](#how-enemy-level-scaling-works), [How the enemy randomizer works](#how-the-enemy-randomizer-works), [How the Dust fix works (frozen in the air)](#how-the-dust-fix-works-frozen-in-the-air), [How the stuck puzzle rescues work (push balls, Karn)](#how-the-stuck-puzzle-rescues-work-push-balls-karn), [How the three hang fixes work (#48 Phasewalker, #19 stuck scene, #18 invisible menu)](#how-the-three-hang-fixes-work-48-phasewalker-19-stuck-scene-18-invisible-menu) |
| [Known game bugs: research list](#known-game-bugs-research-list) | [Summary](#summary), [Crashes and freezes](#crashes-and-freezes), [Menus, UI and input](#menus-ui-and-input), [Progression blockers and quests](#progression-blockers-and-quests), [Achievements](#achievements), [Saves (known bugs)](#saves-known-bugs), [Audio (known bugs)](#audio-known-bugs), [Graphics and performance (known bugs)](#graphics-and-performance-known-bugs), [Second sweep](#second-sweep) |

## Build, tests and code layout

### Build

Requires [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) with the
**Desktop development with C++** workload (it includes CMake and Ninja) and [Git](https://git-scm.com/); get the
source with `git clone https://github.com/Salijoghli/DS2Fix.git`. The game is found in your Steam libraries; if it
is somewhere else, pass the path of `Darksiders2.exe`. Copy the resulting `build\dinput8.dll` and `DS2Fix.ini` next
to `Darksiders2.exe`. Dependencies
([safetyhook](https://github.com/cursey/safetyhook), Zydis, [Dear ImGui](https://github.com/ocornut/imgui),
[zlib-ng](https://github.com/zlib-ng/zlib-ng) (zlib licence), doctest) are fetched by CMake.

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

### Testing

The unit tests (`tests/`) run in `build.bat` and in GitHub Actions; the patch check runs in `build.bat` when the game is installed. Changes are also
tried in the game before a release.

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
teardown is done (the exit check looks for that line).

GitHub Actions builds and tests every push. Pushing a tag like `v0.1.0` also publishes a release with
`DS2Fix.zip`.

### How the game version notice works

DS2Fix is made for one exe (Steam's default branch: 33637376 bytes, PE time stamp 0x56414237). Another exe (Steam's
publicbeta branch: 32141312 bytes, 0x564b4fba, 16 patterns missing) loads DS2Fix fine, but features whose patterns
aren't found stay off. `src/buildchecklogic.h` (unit tested in `tests/test_buildcheck.cpp`) holds the table: per
feature the player-facing name, the `patches.h` names its Install can't do without (`needs`), and the Mod Settings
rows that belong to it (`kSettingLinks`, by ini section and key prefix). `src/buildcheck.cpp` puts together what is
off: the features whose needs are in `diag::GetPatchStats().missing` plus those whose Install called
`buildcheck::MarkOff` (a lookup inside a found pattern failed). The exe is classified in `diag::WriteHeader`
(`buildcheck::SetExe`). The Mod Settings page greys out a row of a feature that is off and replaces its disabled hint
with "Not available in this game version" (`modpage.cpp` UpdateDisabled / ShowTip); the General tab gets a "Game
version" row (an Action, `visible` only while `NoticeActive`, its tooltip the full notice via `Setting::tipText`,
choosing it shows the notice as a toast); the F2 menu shows the notice above its tabs; the first title or pause menu
shows a short toast (`menu::Notify`, once per session); `summary.txt` starts with `ReportLine` ("Game build: ...")
and the log has a `BuildCheck:` warning after the patch summary. The Steam branch comes from
`<library>\steamapps\appmanifest_388410.acf` next to the game's `steamapps\common` folder (`ParseManifest`): a beta
branch puts `"BetaKey" "<name>"` into the `UserConfig` block (picked in Properties > Betas) and `MountedConfig`
(installed); no key = the default branch. Only the branch name (letters, digits, `.`, `_`, `-`) and the build id are
used: never the library path or the Steam user id in the manifest. It is read on first use (menus, report, the log line
after the patch summary), not in DllMain; so is the exe's file version (`GetFileVersionInfoW`). A new feature that can be lost this way gets a
`kFeatures` entry (and `kSettingLinks` rows) and a `MarkOff` at its "NOT installed" line.

Test without the other exe: an empty flag file `DS2Fix_buildtest` in the game folder at launch pretends the exe is the
publicbeta one (Steam branch "publicbeta", `branch=<name>` sets another) and makes `memory::Resolve` report the report's
16 patterns as missing (or the names listed in the file), so those features really don't install (log `BuildCheck: TEST
(DS2Fix_buildtest) ...`). The Mod Settings tab tour (an in-game check `modsettings`) logs every notice / unavailable row
it shows (`Check: build row '<label>' (...): tip '...'`). With the publicbeta patterns missing the page's window name is
unknown (it comes from itemhelp's window hooks), so the page counts as open only while the movie calls DS2Fix (5 s): the
unattended tour stops after the first tab unless keys keep coming (a Down press every 1.5 s does).

## Hooks, safety and diagnostics

### How hooks are written safely, and the hang watchdog

Hooks go in while the game runs (the hook thread `InitHooks` runs beside the game thread from the first logo on),
so a hooked function can be called the moment its jump is written. Two rules follow, both kept by helpers:
- **Inline hooks**: `hooks::Inline(g_hook, target, detour)` (`src/inlinehook.h`), never
  `g_hook = safetyhook::create_inline(...)`. safetyhook writes the jump inside `create_inline`, before the hook
  object is moved into `g_hook`; a detour that runs in between calls `g_hook.call(...)` on the still-empty object,
  which returns 0 / nullptr instead of calling the game. The helper creates the hook disabled, stores it, then enables
  it. (Mid hooks are safe: safetyhook builds them disabled and enables them after their stub knows the trampoline.)
- **Import hooks**: `iat::Hook(dll, function, replacement, original)` stores the original pointer before it writes
  the import slot.
`tests/test_hookrace.cpp` also scans `src/` and fails on any `safetyhook::create_inline(` outside `inlinehook.h`.

Why the first rule: a startup crash (access violation reading 0x0 at `Darksiders2.exe+0x151CD8`, a 4x4 matrix inverse on
the game thread, in the same millisecond the hook thread put the camera matrix hook in). The view code at 0x14011C9CB
calls World::GetViewMatrix 0x1409E7EF8, which calls the world's vtbl[0xF8] GetCameraMatrix (0x14011CF18, DS2Fix's
`camera::MatrixDetour`) and hands the returned pointer to the inverse. The detour returned what `g_matrixHook.call()`
gave, and on the empty hook object that is nullptr. `tests/test_hookrace.cpp` reproduces it: a thread calls a hooked
function while the hook goes in, 300 rounds. (Its target is code in its own allocation, as the game's is in another
module than safetyhook: only then does safetyhook make the page non-executable while it writes, so a thread inside the
first bytes waits and is moved to the trampoline. A thread that is paused there for the whole write isn't moved: with a
target of three-byte instructions it went on in the middle of the jump and crashed the test, 182 of 300 runs with twelve
at once. The target now starts with one instruction of the jump's five bytes: none of 900.)

Hook writes are serialised. safetyhook writes a hook by making the target's code page and the trampoline's page
read/write (not executable) for a moment, writing the jump and restoring the protection it read before; a thread that
runs into such a page meanwhile faults and safetyhook's exception handler lets it retry until the page is back. The
guard is per hook only, and DS2Fix hooks from more than one thread at startup (the hook thread, and the game thread
installing the shadow hooks from CreateDevice). Two hooks at once could each read the other's temporary protection as
"old" and leave a shared trampoline page non-executable for good: the next thread to run a hook on it faulted and
retried forever. That was a startup hang (the game thread stopped right after creating the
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

Game objects DS2Fix keeps between frames die with their world. The wheel gear switch (`gearscroll.cpp`) keeps the
gear owner (the player, captured from the game's getActiveGear calls) as a raw pointer; when the end credits went back
to the title or a save was loaded, reads of the freed owner faulted (caught by guards). Now the owner's
lifetime is the world's (`gearownerlogic.h`, unit tested in `tests/test_gearowner.cpp`): at the start of every frame
it is dropped when the game's getPlayer has no player, put aside while a load runs and taken back after it only if it
is still the player (log: `GearScroll: no player any more (the world went), gear owner dropped` / `... didn't survive
the load ...`, five times a run at most); the game hands the new one with its next getActiveGear call.
`gearscroll::OwnerAlive` / `Owner()` look the memory up (`memory::Readable`) before reading it, for what is left.
An owner can also be taken apart before `framelimiter::Loading()` says so (component count +0x48 > 0 but no list at
+0x40, or both overwritten): the game's getComponent (0x14095FBAF) then faults. `gearscroll::Owner()` returns null for
such an owner (`gearowner::ComponentsIntact`, unit tested), and a component count over `gearowner::kMaxComponents`
counts as torn down without a memory look-up.

### Close hang while Steam leaderboard lookups are out

`src/fixes/exitwait.cpp`. A close within about a second of a story video skip hung the game in its
shutdown for minutes (pad or keyboard skip alike). The main thread sat in 0x1409EB6C8, called by the game singleton's
(0x141FF3210) shutdown 0x1401324E4 on its +0x38 object, `gfc::SteamLeaderboardManager` (vtable 0x14137B6F8, RTTI
name): `if (+0x72 && +0x74) while (IsBusy()) { Pump(); Sleep(100); }`. IsBusy (vtable +0x10, 0x14077E2C0) = the
current request (+0x90) still has a Steam API call out (+0x18, the SteamAPICall_t handle, != 0). The request (made by vtable +0x20, 0x14077DD38, as the
leaderboards are set up) asks Steam to find each leaderboard (a `CCallResult` for `LeaderboardFindResult_t`, callback
1104, at request +0x28). Steam delivers call results only inside `SteamAPI_RunCallbacks`, which the game calls from
its main loop; Pump (vtable +0x28, 0x14077DE7C) does nothing while lookups are out. So a close while they are in flight
can never finish the wait. The hang dumps hold only stacks (no heap); the stacks show the main thread in this loop's Sleep. Fix: a mid hook on the loop's busy test (0x1409EB713) ends the
wait after 2 s (`exitwaitlogic.h`); the shutdown then flushes the leaderboard lists and releases the manager as after
a finished request. Logged: `ExitWait: a Steam leaderboard lookup is still out at the close (call 0x...)` and `ExitWait:
stopped waiting ... after 2.0 s`. Always on.

### VirtualQuery on hot paths

`memory::Readable` / `LooksLikeObject` ask VirtualQuery, and VirtualQuery sizes the region it answers for by walking
its pages: on a small region it costs a few microseconds, on the game's big heap regions far more. The player object
(the gear owner) sits in a heap region of 27-100+ MB that grows during a session; one look-up there took 0.12-0.46 ms.
gearscroll's owner checks (`OwnerAlive`,
`OwnerComponentsOk`, three look-ups per `Owner()`) ran many times a frame: the gun's input context hook calls
`Owner()`, and the gear ticks check the owner several times. A thread sampler (suspend + RIP + scanned return
addresses) on the game thread found 75-85 % of its samples in `ntdll` under `Readable` from those two functions, on
DirectX 9 and Vulkan alike: the game was "CPU-bound" mostly on DS2Fix's look-ups. How bad it got depended on the
region's size, so it varied by launch and grew with play time.
Fix: the owner checks look up through a per-thread `gearowner::LookupCache` (a range found readable is reused for
0.5 s; the reads after it stay under SEH, so a page freed in that window is a caught fault). Rule for new code: no
`memory::Readable` / `LooksLikeObject` on a per-frame or per-call path without a cache like this; prefer SEH-guarded
reads there.

### How the Where lines work

Once a second during the HUD update (`devtools.cpp` OnWhere, installed even when the rest of the dev toolkit is not)
DS2Fix takes Death's world and position, the map area the game keeps (DSMapManager +0x50, the object the minimap or
the full map last drew with), his level, the traversal gear in his inventory (every 5 s) and the equipped items
(appearance's slot texts). The level region is the region of the waypoint nearest him in his world
(`src/wherelogic.h`, unit tested), the same pick as the toolkit's `loadpos`; the game has no level-region field of
its own. A `Where:` line goes to the log when world / region / map area changed and held for 3 s, under a crash or
`HANG` line (a try-lock: never blocks) and at a report export, whose `summary.txt` gets the block and whose
`DS2Fix_devtest` runs `level=`, `gear=` and `goto=<region>/<x>,<y>,<z>` (equipped items, quests and save flags are
not recreated).

### How the problem report's extra blocks work

`summary.txt` (`src/diag/report.cpp`) starts with the player's note, then two blocks made for remote debugging:
- **Player's note**: the Mod Settings row's action is `diag::ExportPrompt`, which opens `menu::AskLine`: a small ImGui
  box over the game (menu.cpp, drawn at Present like the toast). While it is open the game's input is blocked
  (`input::SetBlocked`) and DS2Fix's hotkeys are off (`input::SetTextEntry`); characters come from the window's
  WM_CHAR (handled before the rename editor's text listener), Backspace, Enter / pad A answers, Esc / pad B cancels.
  Keys held when it opened (the Enter or Space that chose the row) are ignored until released, so that press neither
  types nor answers; the key that closed it keeps the input blocked until it is up and 200 ms after (its raw release
  must not reach the page). The answer goes through `diaglogic::NoteLine` (control characters out, 240 bytes) and the
  anonymiser with the rest. F2 Dev has an ImGui field next to its button; `diag::ExportAction()` without a note (the
  diagnostics probe) exports at once. Dev command `report=prompt` opens the prompt (tests type into it with the test
  input layer).
- **Other software in the game** (`src/diag/software.cpp`, decisions in `src/softwarelogic.h`, unit tested in
  `tests/test_software.cpp`), made on the export's worker thread: every `*.dll` / `*.asi` in the game folder (and
  `scripts\` / `plugins\` `*.asi`) other than the game's own (bink, steam_api) and DS2Fix itself, named from its
  RT_VERSION resource read as data (`LoadLibraryEx` with `LOAD_LIBRARY_AS_DATAFILE`, parsed by
  `softwarelogic::ParseVersion`: no version.dll call, which a proxy in the game folder could replace) and, when that
  names no known product, from marker strings in its first 48 MB (DXVK has no version resource). `steam_api64.dll`
  is listed only when it isn't Valve's or `steam_api64_o.dll` is beside it. Loaded modules are matched against
  `softwarelogic::kModules` (overlays, injectors; the same table names them in the log's `Modules:` list), running
  processes against `kProcesses` (only names from that list are kept). A d3d9.dll in the game folder or a loaded
  graphics injector (ReShade, Special K, DXVK, dgVoodoo, ENB, GeDoSaTo) gives the WARNING line; DS2Fix's own DXVK
  (`DS2Fix\dxvk\d3d9.dll`, the Vulkan renderer) is named without one.
- **Last 30 s** (`src/diag/recent.cpp`, decisions and format in `src/recentlogic.h`, unit tested in
  `tests/test_recent.cpp`): a frame-limiter tick listener (game thread) pushes into a 256-event ring, on changes only.
  Presses: one atomic (`input::PressSerial`) tells whether any of input.cpp's press counts moved; only then the 256 key
  and 18 pad counts are compared. A key gets the gameplay commands bound to it (`keybinds::CommandsOn`, names in
  `recentlogic::CommandName`), a pad button its Controller action (`padbinds::Current`); in menus only the key. No key
  is taken while a DS2Fix text entry, the prompt or the F2 menu is open (`input::TextEntry` / `Blocked`); the wheel
  as up / down. Death's move state comes from the traversal log's tick (`recent::NoteMove`, its existing
  `MoveStateNameOf` read), screens from `gamestate::Reason`, loads from `framelimiter::Loading`, the active gear from
  `gearscroll::ActiveRadialSlot` (4 times a second in gameplay), world / map area and equipped items from the Where
  snapshot (`devtools::WhereNow`, once a second). Repeats within 1 s merge (`x3`), move states within 1 s of each
  other join on one line. The ring's own cost is in the block's heading and in every `Perf:` line (`report ring
  N us`). The window ends when the note prompt opened, so time spent typing doesn't push the moments before out.

### How the traversal log works

Player builds, always on (`src/diag/traversal.cpp`, decisions in `src/traversallogic.h`, unit tested in
`tests/test_traversallog.cpp`). Why: the Death Grip swing reports (wall runs, "backwards" at 20-40 fps, see
"Deathgrip swing points at low frame rates") could not be reproduced reliably; the player's own log has to show what
happened. Switch it off in code with
`diag::traversal::kEnabled` (no setting).
- A frame-limiter tick listener (game thread) reads, in gameplay only, Death (`cheats::dev::Player`), his move state
  name (`cutsceneskip::MoveStateNameOf`, the probes' "Traversal" names) and his position (WorldObject vtable +0x70),
  plus the gear / jump press counts from input.cpp (`input::KeyPresses` by the keyboard binding's VK,
  `input::PadPresses` by the pad button the action is on; both also count the presses the short-press latch kept).
  Only on a logged state change: his heading (Character vtable +0x268, turned into a world yaw with
  `kHeadingOfDir` for +X / +Y once), the rendered camera yaw (`camera::RenderedCamera`) and the Death Grip target
  (`gearscroll::DeathgripTarget` + `kHookTargetPos`). No new hooks or addresses.
- A chain starts at a Death Grip (GhostHook / BeamNub), wall run, pole, ledge, kill region or other `Traversal`
  state and ends after 1.5 s out of all of them and of falls / jumps (or at a load). Each state change in a chain is
  one line: `Traversal: #<chain> +<s> '<state>' [from '<before>'] at (x, y, z) vel <u/s> yaw <deg> up <u/s> face
  <deg> cam <deg> [nub (x, y, z) dist <u> off <deg>] | dt <ms> <fps over the last second> fps [gear|jump [-<n>f]
  [kept]] [| note]`. Yaws are world degrees (0 = +X, 90 = +Y, the camera's convention); `off` is the hook's bearing
  minus Death's facing (the targeting cone is 20 degrees); the velocity is the move since the last frame over the
  engine's step (dt clamped to 0.1 s); `kept` = the press was let go inside its frame and the latch held it.
- Marks: `BACKWARDS (moving <yaw>, swing <yaw>)` when the horizontal velocity (over 150 u/s) points more than 120
  degrees away from the last zip's direction (Death -> hook) for 0.08 s and two frames, in a hook / fall / jump
  state (not on walls, poles, ledges, a hook catch), once per state; `zip back (toward <yaw>, the last zip <yaw>)`
  on a zip more than 120 degrees from the chain's last zip (e.g. a hook taken back after a pole jump-back, whose
  flight is a pole state and isn't checked); `after hook (<s>)` on a wall run that starts
  within 1 s of a hook state (`(wall hook)` after `Grab From WallRunV`, which is by design); `wall run ended after`.
- Each chain ends with `Traversal: chain #N ended after <s>: hooks, misses, falls, kills, wall runs (after hook),
  poles, BACKWARDS, presses gear / jump (kept), fps lowest, longest frame, path <GA Z GC CJ ...>, lines`.
- Limits: 48 full lines per chain (then only misses, falls, kills, wall runs and marks; the path keeps the rest),
  200 lines a minute (a line says how many were left out; chain lines always pass).
- The report: the last 2 minutes of lines (and the open chain) in `summary.txt` "Traversal (last 2 min ...)", plus the
  last 3 chain summaries when they are older, with the log's own cost (microseconds per frame, timed in the listener).
- The velocity on a hook catch line is the zip's last step (it snaps onto the hook: 1400-3000 u/s, mostly upward);
  a teleport (dev toolkit, the swing probe's resets) shows as one huge step.

## Dev toolkit and cheats

### How the dev toolkit travels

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
have run: test scripts send mid-session commands that way instead of clicking into the F2 overlay.

`set=<Section>/<Key>=<value>` changes a DS2Fix setting for the session: it looks the key up in the settings registry
(`settings::Find`), parses the text as the setting's kind (`settings::Parse`: numbers clamped to the slider's range, a
choice in the list's spelling, a key name) and writes it with `settings::WriteMemory`, which is `settings::Write` (the
setting's apply, preset members, the preset line) inside a `config::MemoryWrites` scope: on that thread every config
setter becomes an in-memory override, so the modules react as to a menu change and DS2Fix.ini is never written (the value
is gone at the next start). A later real write of that key (the player in F2 or Mod Settings) drops the override, so
the menu change wins. `set=<Section>/<Key>` logs the value. A setting is not game state, so set= doesn't arm the save
guard (`wherelogic::DevChangesGame`).

`scene=<name>` plays the cinematic at the start of the next game tick (`OnTick`, a framelimiter tick listener), not
during the HUD update where the commands run. The HUD update is the Hud control's own update (vtable 0x1414589A8 slot
0x228, Hud::Update 0x14029D760), called from the UI manager's loop over its controls (0x140C8F4C4: refcount 1 =
dropped, else slot 0x210 "active", then slot 0x228 update); the HUD's child controls come after it in that list. The
prologue's portal video (`Z0_CF_Rm09_Cutscene_3_Cinematic`, VideoTrack CS03_Portal) unloads the HUD controls at once
(a control's slot 0x2A8 unload; for HudHealthWrathControl, vtable 0x141449230, it releases the bar controller at
+0x1D0, which its slot 0x298 load creates), and the loop went on to update them in the same frame: the health
control's update 0x14025A8A8 jumps to the bar update 0x14025977C with this = null (read 0x20 at exe+0x25980F, a
crash); with a null check there, the potion slots' update crashed next (read 0x18 at
exe+0x1598E8, from 0x140256F1A). Started on the game tick (as the level scripts start scenes, from the world update),
the same scene from the same spot plays its video without a crash. So: never change world / story state from a HUD
update listener when the change can tear down UI; queue it for the tick.

### How the dev toolkit starts a boss fight

A boss is a class whose script calls `registerBoss` (the HUD's boss bar); standing in a boss's arena starts nothing,
because the level script spawns the boss from a trigger, an event or the region's load and the boss's own script then
registers it. A local generator script works out each fight of its `BOSSES` list (key, label, world, the boss's spawn point)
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
the boss; near the boss for a fight that starts by itself), and can print every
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

**Rooms of a finished dungeon.** A room's layers are loaded by load regions (`loadregion`, `conditionalloadregion`, `multipleconditionalloadregion`:
`LoadOnEnter` = (region, layer) pairs, -1 = all layers; `ConditionalLoads` = the same with save flags, the first that holds counts). A finished
dungeon has another version of its rooms, without the boss: flags like `Global/Z1_MD3_CombatRTNActive`, Ghorn's `Global/SD1_LavaRaised`. In such a save the
boss's spawn point and trigger aren't there at all. The generator reads the flags from the load region the travel names (else the nearest one that
has the layer) and adds them to the boss's flags. The Tormentor's is set again by a script of his dungeon as the room loads.

**Without the level script.** After 6 s of gameplay without him (35 s after an external call, whose intro comes first) the boss's own spawn point is
asked directly (`randomizer::SpawnNow`: the game's `AISpawnPoint::spawn`), once his resource package is loaded: without it Gnashor's skull was at
the world's zero point 0.3 s later. A boss who stands there for 2.5 s without registering is
woken with his script's `setBehaviorCombat`: Karkinos (state `Dormant`), the Construct Hulk (`RubblePile`), Argul (`Ice`), Ghorn and the Phariseer
(`Scripted`), Thane (`Ambient`).

**Who is a boss.** 39 classes of scripts.obsp name `registerBoss` (found by the 8-byte hash of the name in their bytecode). Not in any level:
`araxis_dlc/araxis_dlc`, `dead_lord_champion/horselord` and its rider. War is `dark_war/dark_war`: no spawn point has him, the Crowfather
(`crow_father/crow_father_boss`) sends him out. Beaten, he goes into the ground with his health left: his script sets `Stage` to 3 at the end of that move, and that counts as beaten.
The ordinary monsters that also call it (bone giants, jailers, mud golems outside Gorewood) are not listed one by one.

### How the cheats work

They go through the game's own functions, so the HUD and the save stay consistent: the add-gilt button calls the
game's `addCurrency`, skill points its `addBonusSkillPoints`, and level up calls `addExperience` with the XP the
current level needs (the game then levels up normally, with the skill point and effect; max level repeats that up
to the game's own cap), Boatman Coins its `addBoatmanCurrency`, and the collectible buttons create each missing item and hand it to the game's `Inventory::addItem` (the call the game's own scripts and its developers' "add all" test items use). God mode zeroes the damage in the player's
damage handler, one-hit kills raise the damage of the player's hits in the enemies' damage handlers and, if the enemy
still has health afterwards, run the game's own death handler. Bosses (the characters the game registers with
`registerBoss`) are never forced: the boss's own script limits each hit to the end of its current fight phase, so
every hit takes the boss to its next phase and the last one leaves it to its own death / execution scene. Infinite
potions stop the consumable
from being subtracted, unlimited horse stamina keeps the pip the game takes from Despair's dash meter for each dash
(the meter still recharges as usual), unlimited ammo refills a gun to its maximum in the game's own shot code instead
of taking the shot's ammo (the guns' own scripts then show full ammo pips), no gun overheat adds no heat in the same
shot code (heat the gun already had still cools as usual), and the XP/gilt multipliers scale what `addExperience` / `addCurrency` receive (selling to a
merchant is left alone). `DS2Fix.log` lists which cheats were found (`Cheats: installed: ...`) and logs each button.

## Saves

### How the save backups work

Import hooks on the game's file functions. The game writes a save with `fopen(path, "wb")` and `fwrite` (MSVCR120),
so before that open empties the slot file, DS2Fix reads the old file into memory (one ~170 KB read on the saving
thread). A worker thread then writes the backup (to a `.tmp` name first, then renamed), skips it when it equals the
slot's newest backup, and deletes the oldest beyond the newest 20 of that slot. The same check runs for
`_wfopen`, `CreateFileA/W` with write access, the target of `MoveFileA` / `CopyFileA` and `DeleteFileA/W` (deleting
a slot from the menu is backed up too). Only files named `dssave<N>.dsav` count. The level is read from the save's
header (offset 0x23).

### How New Game Plus again works

`src/fixes/ngplus.cpp` (rule and save header in `src/ngpluslogic.h` with doctests, hook `kIsNewGamePlus`). What players
saw: the end-game pop-up came after the first run but not after the NG+ run, so no second NG+.

- **Where the pop-up comes from** (worlds.bin, Z6_Epilogue_VSM): Z6_Epilogue_Cine -> ShowCredits
  (`base/showcredits`, window `ui_credits/endgamecredits`) -> "Show New Game Plus Prompt" (`base/shownewgameplus`,
  `WindowManager.setWindow("ui_hud/endcreditshandler")`) -> Commit Save Data -> character control. No
  "Is New Game Plus" module on the way: the handler's own script is the only check.
- **The check** (scripts.obsp bytecode of `ui_hud/endcreditshandler.onInitTimer`, opcodes: `23 n` argument count,
  `2C` global, `38` call, `19` not, `0D` / `0E` and / or, `10` jump if false, `12` jump):
  `if (Save.getDisableSave() || Game.isNewGamePlus() && Game.getNightmareMode()) gotoStartMenu(); else if
  (getNightmareMode()) { if (!isNewGamePlus()) doNewGamePlusPopup(); else gotoStartMenu(); } else
  { setNightmareMode(true); doNightmareModePopup(); }`, and after the Nightmare pop-up again
  `!isNewGamePlus() ? doNewGamePlusPopup() : gotoStartMenu()`. getNightmareMode is the saved "Nightmare unlocked"
  flag (options object +0x3D). The pop-up is `ui_core/genericpopup` with `$UI.PostGame.NewGamePlus.Header` /
  `.Confirmation`; Yes: `Save.saveNewGamePlus()` and the HudAutoSave movie, then the title; No: the title.
- **Game.isNewGamePlus** (binding 0x1401430A4, registered at 0x14013DF0D) returns the loaded save header's +0x11.
  C++ callers (call the function directly, not through the binding): the NG+ enemy level scale 0x1405193D8,
  0x140225A23 (picks NG+ variants of three values), 0x1403EDCEB, 0x1404A78C3, 0x1406D6DC1.
- **The save header** (writer 0x1403C6978; file offsets after "DSAV", byte order, version): 0x09 u8 6, 0x0A difficulty
  (0-3, 4 = Nightmare; getNightmareModeGame = difficulty 4), 0x0B NG+ (+0x11), 0x0C +0x12, 0x0D +0x13, 0x0E 0;
  level at 0x23. getGameClassification (0x140292684): NG+ ? 2 + (+0x13) : (+0x13); the title's first row is Continue
  Game+ for 2 and 3. displayNewGamePlusDifficulty(slot) (0x1401AAE48) = NG+ and not +0x13.
- **saveNewGamePlus** (0x1402B1C1C): save manager +0x4F = +0x50 = 1 and the normal save (0x1402B1C3C ->
  writer 0x1402C3C08 with both flags). The writer on that path: +0x12 = 1 if the save is already NG+ **or** was played
  on Nightmare; +0x11 = 1; difficulty to root +0xE8; run statistics reset (0x1406C6CE4) keeping a counter at +0x7C
  that goes up by one and the completion time (+0x80; +0x84 on Nightmare); the world's saved data cleared except what
  NewGamePlusPersistence keeps; +0x13 = 0. Any other save sets +0x13 = 1. Death (level, inventory, skills, gilt) is
  written as is. The loader (0x1402B1A78, flag = +0x13) starts the new run from a header with +0x13 = 0.
  So the native code expects NG+ from an NG+ save (the +0x12 branch); nothing refuses it.
- **The fix**: an inline hook on isNewGamePlus answers false while the active window (WindowManager +0x50, named by
  itemhelp's get-window-by-name hook) is `ui_hud/endcreditshandler` (`ngpluslogic::Answer`). The handler pauses the game
  (onInit setPaused), so no enemy spawns meanwhile; every other caller sees the real value. Saves without the flag
  are not touched (vanilla already offers the pop-up).
- **No higher tier**: NG+ is one flag and one level scale step (ScaleLevelInNewGamePlus: level = MaxPlayerLevel +
  level / MaxPlayerLevel * (MaxNGPPlayerLevel - MaxPlayerLevel), capped; the player cap is MaxNGPPlayerLevel). A
  second tier by level would need a higher player level cap with XP table rows past it and loot levels above the current
  tables. Not built; later runs get harder without levels instead (next point).
- **Harder from the third run on** (`ngplus::Step`, numbers in `src/ngpluslogic.h`): the run is the +0x7C counter + 1, only with the
  header's NG+ flag. A mid hook at the end of the attribute recompute (`kAttributesDone`, 0x14053D9D9, `src/fixes/levelscaling.cpp`) multiplies
  attribute 0x1E (max health) and 0x07 (damage: the attack code at 0x1405415FE takes it as the base of a hit) of Monsters
  hostile to Death. The recompute clears all attributes first, so the factors never add up. Enemies that come with
  a loaded save are computed before Death exists, so with an unknown faction: they are kept (referenced) and computed again once he is there and they
  have health. XP and gilt go through the hooks of the
  multipliers in `src/fixes/cheats.cpp`.

### How the run summary works

`src/fixes/runsummary.cpp`, numbers and text in `src/runsummarylogic.h` (unit tested). The game's PlayerStatTracker (player data +0x50)
counts everything itself. Offsets, from its property table (0x1406C1E50) and the code that counts: kills of all runs +0x10, kills while riding
+0x14 and on foot +0x20 (each kill raises +0x10 and one of the two, 0x1406C6F60), most kills with one attack +0x34, deaths +0x38, deaths of
all runs +0x3C, finished runs +0x7C, seconds played +0x88, best combo +0x90, chests +0x9C. The New Game Plus save clears all but
+0x10, +0x3C, +0x7C and the completion times (0x1406C6CE4), so the kills of one run are +0x14 plus +0x20, and the summary has to come before the
question: the numbers are read when `ui_hud/endcreditshandler` becomes the active window. The first `ui_core/genericpopup` shown on it gets the
summary: its title and question are hidden, our fields stand in their place, `Callback_SetSelectionMode(2)` leaves Accept alone. Its answer is
kept from the game, the box gets its own mode and texts back and is fitted as usual.

## Start, loading and performance

### How the title into the game works (timing, Start in your last save)

`src/fixes/title.cpp` (details there), measured by `LoadTimes:` and `Title:` lines in `DS2Fix.log`.
The game's way in: press-any-key screen -> save list -> autosave notification (Space accepts) -> the picked save's
world loads behind a loading screen (`Save.loadGame(slot)`, the title load) -> main menu with Death in his world ->
Continue. Measured without it: launch to press-any-key 5.4 s, key to save list 0.35 s, load asked to main menu 4.4 s,
main menu to gameplay 1.8 s. The title movies are told apart by their file name (`_root._url`, %-escaped), the save
list also by its window name; `Save.loadGame` is hooked only to time the load request.

- **Start in your last save** (`[IntroVideos] SkipTitle`, off by default): DS2Fix takes the player's steps through
  the movies' own ActionScript: the press-any-key screen's `_root.onExit` (what its button animation ends with), the
  save list's row of the active save slot (`selectedIndex`, read back before going on) and `_root.activateSelectedGame`
  (only for a plain save; empty, damaged, recovered or content-restricted rows leave the save list to the player;
  and only 1 s after DS2Fix's own hook installs are over: picked during them, a load took 7.5 s, not 4.4),
  the autosave notification's Accept (`_root.OnButtonClick` with its `m_Button1`, what Space does), and the main
  menu's first row when it is Continue (`_root.OnMenuListItemClick` with that row, once the menu is set up). Shift or
  Esc held while the game starts (or pressed before Continue) stops it; a step with no next screen in 90 s stops it
- **The title load keeps the frame cap**: it looks frame-paced (main thread idle 79% in the limiter's wait), but
  uncapped it took longer (5.36 s against 4.37 s at the 60 FPS loading cap).
- **The save can't be loaded early** (at the press-any-key screen or at the save list). A level load (0x14015EAFC) and a
  playing Bink video (0x1407417E8 / 0x140743D68) take the same one-user memory block (0x140126B90, flag 0x141EEC96E);
  taken twice, the game sleeps 10 s and crashes on purpose. The title's background video holds it on both screens; the
  game's own title load starts only once that video has stopped.
- **Loader threads**: the "thread 0x140a175dc" Sleep that looked like loader polling is an idle heartbeat (no work,
  nothing waits on it), so it is left alone; the load lines now give the loader threads' CPU time and the game's
  waits by call site instead.

### How the faster loads work (unpacking, fast start)

Where a travel's loading screen went before (60 FPS loading cap, files in the Windows cache): a ~1.5-1.9 s stretch at the
start with nothing busy, then ~3 s with the loader thread 60-75 % busy, two thirds of that in the exe's zlib 1.2.5
inflate (0x140D30290 / inflate_fast 0x140D31D4C), then ~0.4 s for the first frames of the new area.

**Unpacking** (`src/fixes/fastunpack.cpp`, `src/unpacklogic.h`). The game calls inflateInit 0x140D300B4 (no version /
size arguments, windowBits 15), inflate and inflateEnd 0x140D319B0 (inflateReset only from inflateInit). Callers: the
archive stream reader (vtable 0x141408610: a 4-byte uncompressed size, then the zlib stream inside the archive's file
stream; Read 0x1401057D4 drains inflate into the caller's buffer, its refill 0x14010585C reads 2 KB at a time, and at
Z_STREAM_END 0x1401058EC seeks the file stream back by avail_in) and 0x140AACE74. DS2Fix hooks the three entries;
streams opened while the switch is on are set up by zlib-ng 2.3.3 (ZLIB_COMPAT: the same 0x58-byte z_stream, uLong
32-bit, checked by test_fastunpack; the game's zalloc / zfree kept), and inflate / inflateEnd pick the implementation
by the stream's state: zlib-ng's inflate_state starts with a pointer back to its stream, the game's with mode and last
(small ints). Offline proof with the game's own data (246 zlib streams, 838 MB, from maps.upak and media.upak, fed and
drained as the reader does, followed by other data): output identical byte for byte and the same input used at the
stream end (the seek back depends on it). MSVC builds, 2 KB input pieces: zlib 1.2.5 5.68 s, zlib-ng 3.86 s (1.47x);
64 KB pieces 7.19 / 4.26 s. libdeflate 1.27 unpacked the same streams whole in 2.35 s (3.1x), but it needs a whole
stream in memory: the reader only learns where a stream ends by inflating it, from a file stream that other data
follows, so that would mean replacing the reader. In game a travel's unpacking went from 2.2-2.5 s to 1.5-1.7 s.

**Fast start** (`loadtimeslogic::StartBoost`, loadtimes' frame listener, `framelimiter::SetLoadBoost`). The quiet
stretch at the start is counted in frames, not time: the loader's first unpack came after 3.67 s at a 30 FPS loading
cap, 1.6-1.9 s at 60, 1.0 s at 120, 0.4 s uncapped (~110-120 frames each time; same warps). Meanwhile the
main thread only draws the loading screen, and the loader posts requests to the main thread's streaming step
(0x1409F10C8: mgr+0x180 listener notices, ~30 in the stretch) and waits; from the first unpack on it posts mgr+0x168
work requests. The counter itself wasn't found (the streaming step's per-group countdown at +0x2C is set to 2 at
most). So from the start of a load, while a loading screen is in front and until the first inflate call off the game
thread (at most 4 s), loading / paused frames are paced at 240 FPS instead of 60; then 60 again. Tried: 240 gave
0.46-0.65 s (travels 3.2-3.4 s, Restart from checkpoint 2.8-3.0 s), uncapped 0.31-0.48 s (3.0-3.1 / 2.7-2.9 s); 240
keeps the stretch short and bounded. Screenshots of the stretch at 60 and at 240 look the same (the loading screen's
own brightening is time-based). Not used when `[FrameLimiter] MaxFps` holds loading screens under 60.

Before / after (one launch, the same loads, both speed-ups off then on, 60 FPS cap): same-world travel Z1_OS_06 5.27
-> 3.26 s, Z1_Twn_Rm01 5.55 / 5.41 -> 3.38 / 3.29 s, another world Z3_LD_Rm12 4.48 -> 2.65 s, Restart from checkpoint
after the travel 4.91 -> 2.92 s, again in place 4.77 -> 2.88 s.

The LoadTimes line has `| unpacking: <MB> in <s> (zlib-ng | the game's zlib)` and the phases `first read`, `first
unpack` (the loader's first inflate) and `(start at 240 FPS)`. Both are always on (no switch or dev command any more).

**Streaming every 0.25 ms in the wait** (`framelimiter::SetWaitPoll`, `loadtimeslogic::WaitPollUs`;
always on). Where the rest of a load went after the fast start: a load thread sampler showed the unpacking loader thread
about half the time in zlib-ng and a quarter waiting at
0x1409FA11E: its request to the main thread (0x1409F9FC8 stores itself in mgr+0x170, increments +0x168, waits on the
event +0x178 INFINITE; the main thread's slice 0x1409F10C8 runs 0x1409FA148 with a deadline of budget + time, clears
+0x170 and sets the event; the loader then does its part, 0x1409FA148(req, 1, 0), and posts again while that returns
true). The main thread meanwhile sat ~90 % in the frame limiter's wait. The wait was meant to run the slice every
millisecond ("streaming in the frame limiter's wait"), but since the limiter waits on a high-resolution timer
(v0.7.1, less heat) Pace calls the wait work once and then sets the timer to the slot: each request waited up to a
frame again. With loading screens at 240 FPS (dev `safecap=240`) the wait at 0x1409FA11E dropped by two thirds and
loads got 0.4-0.6 s shorter, which pointed there. Now, while a load runs with that streaming on, the timer wakes every
0.25 ms (pacelogic::TimerWake; the wait work still gets the slot as its deadline) and runs the slice again; the
loading screen itself stays at 60 FPS. The load line's phases say `streaming every 0.25 ms in the wait`.

Measured in one launch per renderer (60 FPS cap, same four loads per round, after a warm-up round), seconds for Z1_OS_06
/ Z1_Twn_Rm01 / Z2_LD_Rm12 (another world) / Restart
from checkpoint:

| Variant | DirectX 9 | Vulkan |
|---|---|---|
| off (as v0.7.4) | 3.19-3.28 / 3.37-3.40 / 2.52-2.67 / 2.41-2.42 | 3.10-3.24 / 3.40-3.41 / 2.39-2.41 / 2.36-2.43 |
| every 1 ms | 2.39-2.58 / 2.68-3.03 / 1.78-1.84 / 1.90-1.95 | 2.31-2.32 / 2.60-2.61 / 1.68 / 1.95 |
| every 0.25 ms (chosen) | 2.26 / 2.61 / 1.66 / 1.82 | 2.12-2.15 / 2.38-2.39 / 1.52-1.55 / 1.76-1.86 |

The fast start's stretch got shorter too (first unpack 0.39-0.41 s -> 0.22-0.28 s on the first travel). Still open: the
start's ~110 frames themselves (at 240 FPS plus the
0.25 ms polls about 0.2-0.5 s; the loader's waits before the first unpack are in the same request at 0x1409F2A9F /
0x1402C5688, not a separate counter found yet) and libdeflate (above).

### Research: the first frame after a loading screen

The first ticks after a load are long (35 ms after Continue, 437 ms after a warp in the same world, 158 ms after a
travel to another area; test laptop, 60 fps cap). The page faults in them (2.5k-7.3k) are two things: the HUD movie
built again, whose Scaleform allocator (0x140ACB800, 0x140ACF194, 0x140ACEC28) touches fresh UI arena pages, and the
NVIDIA driver compiling shaders for the new area's materials on its own thread when they are first drawn.

**Can it move into the loading screen?** Not usefully. Page faults themselves are cheap (about 0.4 us each: 2-7k
faults = 1-3 ms of a 150-440 ms frame); the cost is the work (UI rebuild, first draws). Pre-touching the arena during
the loading screen would save those 1-3 ms at most; building the HUD or drawing the new area during the loading screen
would change the game's load sequence (risky, not proven to help). The long tick after a same-world warp (437 ms) is
the biggest; it is the game's warp path, not DS2Fix (DS2Fix 1.1 ms in that tick). No fix.

### Research: the high-FPS menu / loading freeze (#17, #33)

What players see (Steam threads in #17): after leaving the inventory, map or pause menu, a white textured panel covers
~80% of the screen from the left, the game shows on the right, nothing responds; a 60-120 FPS driver cap stops it.

Static cause candidate (data: scripts.obsp, the dumped SWFs in the UI movie dumps, AS2 decompiled with FFDec):
- Closing a character / Chronicle menu swaps in `ui_core/transitionscreenOut` (travel: `transitionscreenteleportout`,
  Vulgrim: `transitionscreenvulgrimout`), class `ui_core/transitionscreenbase`, movie `ui_core/MenuTransitionOut`.
  Its script waits for two things: `onEnterUICategory(cat)` for its `desiredUICategory` (then it calls the movie's
  `onDesiredUICategoryLoaded` through the flash control's `invoke`, sets `desiredUICategoryLoaded`) and the movie's
  ANIMATIONDONE (`fscommand("uievent", "0,80085")` -> `onAnimationDone`); with both it calls `changeWindow`.
- MenuTransitionOut.swf: 30 fps, 2 root frames. **`onDesiredUICategoryLoaded` is defined in root frame 2's actions**
  (it plays the 15-frame wipe `m_Background`, whose last frame sends ANIMATIONDONE). The wipe's first frame (stopped)
  is a white brush stroke. A call before the root reaches frame 2 (the first 1/30 s) finds no function and is lost:
  no wipe, no ANIMATIONDONE, the window never changes. That is exactly the reported picture. The other transition
  movies (MenuTransition, Menu_BG_Loading: the "in" side and loading screens) define their handlers in frame 1.
Measured (70 menu closes and 7 travels incl. another world; dev `safecap=0` + MaxFps 0 for
loading / paused / gameplay uncapped, then 240, 500, 60): the race **never fired**. The call came 74-89 ms after
the window at 60 FPS and 44 ms at ~400 FPS (menu at 400 FPS, the transition window itself only ~60-90 FPS: it is
paused at its start and does the HUD category's load), always at root frame 2/2; no lost call, no stuck window, no
HANG, all loading screens uncapped finished. So the category load is mostly wall time, not frame-counted; the margin
over the 33 ms shrinks with the frame rate (44 ms left 11 ms at 400 FPS) and a faster CPU / disk cache would cross it.
The picture itself is shown: dev `transearly=1` puts the movie back to its first frame, without the function, when the game makes the
call (what a load under 33 ms does). Without the hold the call is lost, the window is still up after 5 s, the white wipe covers the
screen and no button works: the players' report. With it the call is given 36-40 ms later and the menu closes in 0.57 s. Which PCs load
that fast is not known; a player's log would show `function MISSING`.

What's in the build: `src/fixes/transition.cpp` logs every lost call (`Transition: game calls onDesiredUICategoryLoaded
... function MISSING`) and a transition window still up after 5 s (with the movie's root / wipe frames), so a player
report would show it; it holds the call until the function exists (always on, max
1 s; `transitionlogic.h`, tests/test_transition.cpp). Flag file `DS2Fix_transtest` traces every handshake and
transition window (`rescue=1`: calls it again on a stuck window). Dev commands `safecap=<fps>` (test only: loading /
paused cap, 0 = none, -1 = back) and `transfix=0|1`.
Fast start (240 FPS until the first unpack): runs only while a loading screen window is in front, before any out
transition, and the loading screen's movie defines its handlers in frame 1; uncapped loads here never hung. No
mechanism found that 240 FPS there could trigger.

### Research: FPS drop at the Lord of Bones throne climb

A single Reddit comment: on the DirectX 12 `closed` beta branch (the "Gen9" build, put on PC only in that branch in
October 2024) the FPS dropped badly climbing to the Lord of Bones' throne, and relaunching fixed it. Nothing else
was found (Steam, Reddit, PCGamingWiki), and DS2Fix targets the default DX9 exe, so it may not apply. To check:
climb to the throne after a long session and again fresh, and compare the `Health` lines at area changes: GPU free
memory or the working set shrinking / growing across areas means a leak (flush caches or free unused D3D resources
on level change); a spike only at the throne means that room's content; one-time long frames that go away on a
revisit mean shader compiles (DX12 build only).

### Performance

Where a frame's time goes, from the `Perf:` (every minute), `GameTiming: long frame`, `Health:` and `LoadTimes:` log
lines (a test laptop, 2560x1440 borderless,
native size: swap effect DISCARD, not the scaled COPY path). `diag/perf.cpp` does the accounting; the GPU numbers are
D3D9 timestamp queries.

**Steady frame (default settings, ~85-90 fps, 11-12 ms):**

| Part | Time per frame | Whose |
|---|---|---|
| Game tick (game thread; waits for the render thread) | 9.4-12.3 ms | game |
| Present (render thread; the wait for the GPU) | 4.3-7.0 ms | game (GPU bound) |
| DS2Fix tick listeners | 0.03-0.04 ms | DS2Fix |
| DS2Fix Present listeners (overlay, film grain, GPU timing) | 0.02-0.08 ms | DS2Fix |
| DS2Fix render thread (post FX set-up, shadow cascade hooks) | 0.001 ms | DS2Fix |
| Shadow maps, GPU, at 4096 | 0.9-5.4 ms (varies by area) | game |
| Shadow maps, GPU, at 8192 (Ultra+) | 19-22 ms | game, DS2Fix's resolution option |
| Ambient occlusion, GPU (when on) | 1.0-1.5 ms | DS2Fix |
| Sharpen, GPU (when on) | 0.2-0.3 ms | DS2Fix |
| Frame limiter wait at the cap | 0.01 ms CPU (high-resolution timer); was 1.25 ms of Sleep(1) + 2 ms spin | DS2Fix (only with a cap) |

- Present is not DS2Fix's: at the native size nothing is scaled and the swap effect is the game's; the render thread
  sits in Present while the GPU still works on earlier frames (GPU bound at ~85-90 fps). DS2Fix's own Present work is
  under 0.1 ms.
- **8192 shadow maps** cost 19-22 ms of GPU per frame against 1-5 ms at 4096: that alone takes the Ultra+ preset from
  70-95 fps to 33-38 fps on this laptop (game tick 27-30 ms there, Present 5-8 ms).
- The frame limiter is accurate: 89.5-89.9 fps measured over 100-160 s stretches at a 90 fps cap, 60.00 fps over 70 s at
  60. It waits on a high-resolution waitable timer (see "CPU per thread" below).

**CPU per thread.** Measured with an in-game check (an in-game check: per thread QueryThreadCycleTime, user / kernel
time and context switches from NtQuerySystemInformation, start addresses; the game's Sleep / wait call sites from
loadtimes' import hooks; no sampling profiler) at the 60 fps cap, 2560x1440, standing at the Tree of Life meadow, 10 s
windows. % = of one core.

| Thread (start address) | Still | Moving / attacking | Inventory | Pause menu 60 | Pause menu 30 | Map |
|---|---|---|---|---|---|---|
| Game thread (main; also EndScene / Present) | 31-35 (43 with the old wait) | 49 | 18-29 | 12 | 8.5 | 24 |
| NVIDIA driver thread (nvd3dumx.dll+0x52f9f0, threaded optimization) | 52-55 | 56 | 7-11 | 48 | 27 | 8 |
| Engine world thread (0x1400ffdf8, the heavy one) | 48-50 | 51 | <1 | 46 | 26 | <1 |
| 7 job workers (0x1400ffdf8), each | 4.1-4.3 | 5.0 | 4.2-8 | 2.9-3.4 | 2.1 | 7.3 |
| Audio? (0x140df5df0) | 2.8 | 3.2 | 2-3.8 | 2.0 | 2.3 | 3.5 |
| Process total | 164-172 | 187 | 53-106 | 127-130 | 79-80 | 81-91 |

- *Frame limiter wait.* The old wait (Sleep(1) steps, a busy spin for the last 2 ms) cost the game thread 1.25 ms of CPU
  per frame (7.2 ms -> 5.1 ms game thread CPU per frame with the timer, 70 s each, same spot). The wait is now one
  `CreateWaitableTimerExW(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)` wait per frame (pacelogic.h, test_pace.cpp; the old
  wait where the timer can't be made, before Windows 10 1803; always on, an in-game check's `phases=` still compare the
  old wait). 60.00 fps in both; CPU in the wait 0.010 ms/frame; the timer wakes 250 us late on average (interval spread
  0.39 ms against 0.15 ms A short final spin was measured too: not worth it.
- *Pause menu.* The pause menu draws the whole frozen world every frame: the world thread and the driver thread work as
  in gameplay (GPU load 81 % in the overlay against 39 % at 30 fps). With the pause menu cap (always on; an in-game
  check `pauseab=` compares) the window `ui_core/pausemenu` is paced at 30 fps (pacelogic::PausedCap: not its
  sub-screens, the inventory, radial menu, photo mode or the camera editor, never above a lower player cap, not with F2
  open): process CPU 127-130 % -> 79-80 % of a core. The menu moves and resumes normally at 30.
- *Pause menu still picture (always on, an in-game check / an in-game check `stillab=` compare).* The heavy "world
  thread" (0x1400ffdf8 start, the one at 46-50 %) is the game's render thread: a sampling profile of it in the pause
  menu (an in-game check `profile=1`) has 25 % of its time in the renderer's view render (vtable +0x98, 0x14076BD74,
  called from 0x1409E77E8: shadows 0x1407645E4, scene pass 0x14076B5D8, post chain) and the rest waiting for the game
  thread, i.e. all of its work is drawing the frozen world; the NVIDIA thread is the driver executing those D3D9 calls.
  `fixes/pausestill.cpp` (decision in pausestilllogic.h, unit tested) hooks in through postfx's detour of that function:
  once the window `ui_core/pausemenu` alone has been in front 600 ms (and 6 frames; F2, photo mode, the camera editor,
  the freeze and loads excluded) the picture the view render leaves bound (the back buffer, 2560x1440 format 21 here,
  after DS2Fix's AO / sharpen) is copied with StretchRect into an own render-target texture; from then on the view
  render is not called and the copy is StretchRect'ed into the back buffer instead, so the menu movie draws over the
  same picture. Any other window (Options, Mod Settings, loading screen), the switch, a device reset or a new back
  buffer size: live frames at once, the copy released, a new one after the settle time. The Quit / Restart confirmations
  are a popup over the pause menu (the window stays `ui_core/pausemenu`), so the copy stays behind them; the world is
  frozen there anyway and the screenshots match. Not checked: a real alt-tab and exclusive fullscreen. Measured (an
  in-game check `stillab=3`, Tree of Life meadow, pause menu at 30 fps, 10 s windows): render thread 25-27 % -> 0-2.4 %,
  driver thread 27-29 % -> 3.5-5 %, game thread 9.7 % -> 14 % (more frames of UI work in the same time slot), process
  83-93 % -> 57-61 % of a core, GPU (nvml) 38-39 % -> 8-14 % (one window 30 %). an in-game check compares the presented
  frame (menu included) with the still and live: mean difference 0.6-0.8 of 255, also after a resolution change while
  paused (1920x1080 and back: a new copy at each size).
- *Job workers.* Seven workers (the job system capped at 8 processors, workers.cpp) use 3-8 % each
  in every screen, mostly kernel time, with 3,500-9,000 context switches per second each. Their waits are per frame:
  ~385 semaphore waits per frame at 0x1400c3331 (the barrier in the task group function 0x1400C3204: the last worker in
  releases the others), ~210 at 0x1400c313d, ~220 at 0x1400c31f2 and ~110 at 0x1400c3114, plus ~450 Sleep(0) per frame
  at 0x1400c31d2 (0.3-0.5 us each); all halve at 30 fps. That is the engine splitting each frame into many tiny job
  batches; the workers do little work (user time 10-20 ms/s each).
  Fewer workers don't help: with 3 instead of 7 (the `DS2Fix_workerstest` probe `cap=4`; the snowy meadow and the Samael
  fight) they save their own ~7-8 % of a core but the game thread gains about as much (it runs jobs itself while it
  waits), the game tick gets 0.15-0.5 ms longer and the process total doesn't move, so the cap stays at 8. A crowded
  fight or streaming while running wasn't measured.
- *Driver thread (not DS2Fix's).* NVIDIA's threaded optimization runs the D3D9 calls on its own thread (about half a
  core while the world is drawn); it follows the frame rate (pause menu 30 fps: 48 -> 27 %). Threaded optimization off
  was not measured.
- *Game thread kernel time.* 230-415 ms/s of the game thread's time is kernel time in gameplay (25-30 in menus), with
  ~2,500 switches/s (37 job waits per frame at 0x1400c3a48, ~35 us each). Where the rest of the kernel time goes (D3D9
  runtime / driver calls are likely) can't be told without a profiler.
- *DS2Fix's import hooks.* loadtimes times the game's Sleep / wait calls (50,000-90,000 per second in gameplay) to name
  call sites in the load lines only while a load or the startup is followed (loadtimeslogic::TimeCalls, test_loadtimes):
  outside loads the hooks call straight through. A side effect: a wait that began before a load doesn't count whole in
  the load's line. an in-game check turns the timing on for its call site list (`calls=0`: off).

**DS2Fix's own CPU per frame, by part.** The CPU probe's `parts=1` (`diag::perf` part
profile: every tick / HUD update / draw listener by registration site, each HUD update step by name, ms and calls per
frame; off otherwise) at the 60 fps cap, 2560x1440, HUD preset Compact, Minimap / BossHealth / Potions / HealthBars
Hidden (WrathMenu Hidden by default), FOV x1.7, two spots: the snowy meadow Z1_OS_03 (12956,-4499,13042) and the
Weeping Crag Z1_OS_06 (14839,-1374,13065), standing still, 10 s windows, 23-32 windows a launch.

| DS2Fix part | ms per frame |
|---|---|
| tick listeners, all | 0.08-0.09 (gearscroll 0.018-0.023, appearance 0.009, dust 0.007, accessinput 0.006, the rest under 0.005 each) |
| HUD update steps + update / draw listeners, all | 0.21-0.22 before, 0.17 after (below) |
| - ApplyLayout (Compact: 4 clip transforms written per moved part) | 0.041-0.048 |
| - subtitles draw listener (6 movies drawn per frame) | 0.034 -> 0.030 |
| - dialogexit draw listener | 0.030 -> 0.004 |
| - native menu draw listener | 0.0066 -> 0.0019 |
| - ApplyCombo / ApplyGearFollowers / ApplyHealthFlip / ApplyHiddenClips | 0.017 / 0.012 / 0.007 / 0.007 |
| Present listeners | 0.034-0.037 |
| render thread (post FX set-up, shadow cascade hooks) | 0.001 |

- *Where the HUD time goes.* A Scaleform `GetVariable` / `SetVariable` by path costs ~1 us, but the first read of a
  movie in a frame ~4-5 us, whoever makes it. The draw listeners that find their movie by reading a path on every movie
  drawn (subtitles: the text field, dialogexit: `_root.g_allowExitAfter`, the native menu: `_root.ds2fixKind`) paid that
  for each of the 6 movies a gameplay frame draws. Now (`probeskiplogic.h`, `probeskip::MissCache`, unit tested) a root
  that missed on every draw for a second (60 draws) is read only every 16th draw; a hit, a root not drawn for more than
  2 frames (freed, another movie at the address) or a new root reads every draw again. Both variables exist from the
  movies' first frame (NPCDialog `var g_allowExitAfter = 0`, the subtitle movie's field placed on frame 1 and never
  removed; native's kind is decided once and kept), so no movie is recognised later than before. Measured (an in-game
  check `hudab=2`: the skip off / on every 2 windows, Crag, 11 / 12 windows): HUD 0.206 -> 0.166 ms per frame; skipping
  only two of the three moved the first-read cost to the next listener (native 0.0065 -> 0.029), so all three skip.
- *Hidden clips (not changed).* Re-setting `_visible` of the hidden boss bar / potion slots / wrath menu / minimap /
  health every frame costs 0.007 ms for all five; reading `_visible` first and writing only when the game turned it on
  measured the same, so it stays a write (the path string is
  built once now). The Compact layout's per-frame transforms (ApplyLayout, combo, gear followers) are the placement
  itself (the game's timelines reset them), not waste.
- *VirtualQuery in hot paths.* `memory::Readable` (VirtualQuery) per frame was left in one place: dialogskip's tick
  (the dialog manager, once a first talk has made it). A heap region's VirtualQuery cost 0.1-0.5 ms in the 0.7.4 speed
  bug; it now goes through the same `gearowner::LookupCache` (a range found readable is reused for 0.5 s, the reads
  under SEH). No other per-frame `Readable` / `VirtualQuery` / `LooksLikeObject` use was found (the rest are in probes,
  load-time set-up or one-off paths).

**Shadow camera fix and draw distance cost.** The sun cascade shadow camera fix costs nothing measurable.
`[Graphics] DrawDistance` 3 instead of 1 costs nothing in the snowy meadow and ~0.2 ms of game tick and ~0.35 ms of
shadow map GPU time at the Crag's long view (more far casters drawn).

**Hitches DS2Fix caused or carries:**

1. *Ambient occlusion depth check (fixed).* With `[PostFX] AmbientOcclusion` on, a 64x64 copy of the depth
   buffer was read back every 10 s (sky cut, near depth) and every 0.5 s until the encoding was known, with
   `GetRenderTargetData` + `LockRect` in the same frame: the render thread waited for the GPU to finish everything
   queued. Each one was a 50-90 ms frame (40-75 ms of it in DS2Fix's render work), exactly every 10.0 s in one report
   and at menu exits in others. The copy is now queued with an event query behind it and read a frame or more later
   (`perflogic::ProbeSchedule`, unit tested; after 8 frames without an answer it is read anyway, as before). Values
   and timing of the check are otherwise the same.
2. *Soul Splitter split (the game's).* The split is one long frame of the game's own work (it builds two bodies). What
   DS2Fix takes out of it (the record store, longer string table chains) and why the rest stays is in
   [How a Soul Splitter split works and what it costs](#how-a-soul-splitter-split-works-and-what-it-costs). Game work a
   DS2Fix listener starts goes through `diag::perf::GameCallScope` (GearScroll's `UseInstant`): its time counts as the
   game's, not as the listener's own (`perflogic::OwnTicks`, unit tested), and the long frame line adds `game work
   started by DS2Fix <ms> (Soul Splitter split / rejoin)`.
3. *UI arena growth:* `UIMemory: UI arena ... extended by 64 MB` frames of 70-140 ms with ~10k page
   faults.

**Game costs (not DS2Fix):** the first frames at startup (600-750 ms, ~23k page faults, DS2Fix 0.04 ms of them); level
loads and Continue are short (Continue 0.04-0.18 s). Long frames while paused in menus (50-130 ms, game thread CPU
3-5 ms) are the menu movies loading.

**What a long frame line says:** `game tick` (the game's update, including the wait for the render thread), `game
thread CPU` (if much larger than the game tick, the time went to DS2Fix's listeners, the limiter or game work DS2Fix
started), `game work started by DS2Fix <ms> (<what>)` (only when there was some: game calls such as a Soul Splitter
split, counted as the game's), `DS2Fix ... (tick,
HUD, Present, render, saves; slowest listener file:line)`, `page faults` (memory being touched for the first time:
allocation growth, streaming). `waiting in: ...` (below) names what the game thread sat in.

**Who the game waited on (src/diag/stall.cpp, naming in src/stalllogic.h, test_stall).** A sampler thread (highest
priority, asleep otherwise) reads the frame's start (set in `perf::EndFrame` at every Game::Tick) and sleeps until the
frame has run `stalllogic::TriggerMs` (3x the smoothed frame time, clamped to 25-45 ms). If the frame is still running
then, it samples the main thread with the watchdog's capture (`CopyThread`: suspended only while the context and up to
16 KB of stack are copied) every 4 ms (after 32 samples every 20 ms, at most 64 per frame); not on loading screens and
never once the game window is gone (closing). A sample's frames: rip (with the ntdll / win32u system call stub it is in,
by export address, 32 bytes each), then the stack values that are in a module, inside a function with `.pdata`
(`RtlLookupFunctionEntry`, which also gives the function start; guarded with SEH, as a module can unload meanwhile) and
right after a call instruction. Naming, innermost first: a graphics driver part (nvd3dum*, nvwgf2um*, aticfx*, atiumd*,
igd*, ...), a shader compiler (nvgpucomp*, amdxc*, igc*), an overlay or injector (the problem report's table
`softwarelogic::kModules`, named by product: `gameoverlayrenderer64.dll (Steam overlay)`, `ow-graphics-hook64.dll
(Overwolf)`, `ReShade64.dll (ReShade)`) or a d3d9 / dxgi proxy in the game folder (`<module> (<role or product>[,
waiting])`); else d3d9.dll on the stack (`d3d9.dll (Direct3D)`); else the system call (`Sleep`, `WaitForSingleObject`,
`lock / condition wait`, `disk I/O (ReadFile)`) with the first game / DS2Fix / other caller (`exe+<function RVA>`,
`DS2Fix+<RVA>`; a DS2Fix caller with the game below it, such as loadtimes' import hooks that pass the game's waits
through, adds `from exe+<function>`); else busy code (`game code exe+<function>`). A main thread that only waits (an
event or lock in the game's code: the render thread sync) gets the render thread sampled as well: `render thread: <its
name>`. The samples of a frame go into the long frame line (`waiting in: A 80%, B 20% (N samples)`); every sampled frame
of 50 ms or more counts as a stall, named by its top entry, in the Perf line (`stalls: N, mostly in X (n), then Y (m)`
plus the sampler's own CPU time and how long it held the main thread).

Cost: nothing outside long frames (the thread wakes about once per frame to read two numbers); in a long frame ~0.09 ms
of main thread hold per sample, at most 64 samples. Sampling stops when the window is gone or diag::OnExit runs, and the
unwind lookup is guarded: without that, one closing game crashed (an access violation in ntdll while DLLs unloaded and
the never-ending last frame was being sampled).

## Rendering and picture options

### Renderers: the game's, DXVK, Direct3D 11, RTX Remix

Static findings from `Darksiders2.exe` (Steam v1.0, ImageBase 0x140000000). The player-facing summary is in
features.md, "Renderers". DS2Fix's ambient occlusion: the game renders scene depth into a texture (it is a light
pre-pass renderer); DS2Fix picks that texture out of the render targets the game creates, works out how depth is
stored in it from a small read-back, and computes the occlusion after the game's post effects, before the HUD
(`src/fixes/postfx.cpp`, shaders in `src/fixes/shaders/ao*.hlsl`).

#### What the game renders with

- The exe imports `d3d9.dll` (`Direct3DCreate9`, `D3DPERF_BeginEvent` / `EndEvent` / `SetMarker`), `d3d10.dll`
  (`D3D10CreateBlob` only), `d3dx9_43`, `d3dx11_43`, `D3DCOMPILER_43`. It does not import `d3d11.dll` or `dxgi.dll`:
  the Direct3D 11 renderer loads `d3d11.dll` at run time (`LoadLibrary`, string at 0x1412D6988, used at 0x140D6C839).
- The config value `Platform/Renderer` picks the renderer at startup (0x1409E22B4, default 1; read at 0x1400A32C0):
  1 = Direct3D 9 (loads the shader library named by `DX9.Filename`, default `./Darksiders2.dsl`, which ships with the
  game), 2 = Direct3D 11 (`DX11.Filename`, default `./Darksiders2.wsl`, which does **not** ship). The command line
  switch `-dx11` (0x1400A22E8) sets it to 2.
- The Direct3D 9 renderer (vtable 0x1415DE3D0) is a light pre-pass renderer: a depth pass writes scene depth into a
  render-target texture, a normals pass, light accumulation into diffuse / specular buffers, then the material pass
  and the post chain (0x14076BD74). The shader generator names the screen buffers `FrameBuffer`, `DepthBuffer`,
  `NormalsBuffer`, `DiffuseBuffer`, `SpecularBuffer`, `SSAOTexture` (0x1407FCDC0). There is no hardware depth
  texture (the exe never uses the INTZ / RAWZ / DF24 formats), so the readable depth is that colour target.
- The game's own SSAO (Options screen switch, `SSAOEnabled` = Options +0x58, mirrored into the renderer flags bit 4
  every frame) is a half-resolution sphere-sampling SSAO (`pSpherePoints`, `pHalfDepthBuffer`, `pProjectionParams` =
  {near, far / (far - near), tan of the two half FOVs}) applied to the ambient light only (`AmbientPS`).

#### Screen-space effects in DS2Fix's post chain

DS2Fix runs its own passes right after the game's post chain returns (sharpening already did), on the render target
the chain leaves bound: the 3D picture after tone mapping, depth of field and colour grading, before the HUD. For
depth-based effects DS2Fix needs the engine's depth texture; it picks it out of the render-target textures the game
creates (a `CreateTexture` listener in `d3d9hook.cpp`): a single-channel float target the size of the frame. Its
encoding is decided from a 64x64 read-back (view depth in world units, view depth / far, or post-projection z / w),
and near / far / FOV come from the renderer (+0x60, +0x64, +0x358, +0x35C). The first in-game run logs every
screen-sized render target the game creates and the choice made (`PostFX: game render target texture ...`,
`PostFX: depth buffer ...`), so if the guess is wrong the log shows what to pick instead.

| Effect | Status | Notes |
|---|---|---|
| Ambient occlusion | Built: `[PostFX] AmbientOcclusion` (off by default), 40 % in the Ultra+ preset | Normal-oriented hemisphere test: 12 spiral samples at full resolution, radius 5 % of the view depth (a fixed size on screen, so it doesn't depend on the depth's absolute scale), normal rebuilt from the depth neighbours; each sample counts by its angle above the surface (cosine, less than 9 degrees ignored, so flat and gently curved ground stays open) and its distance, x2, at most 0.7; 4x4 rotation pattern removed by a depth-aware 4x4 blur. FOV from the frame's own camera projection (renderer+0x110, rebuilt every frame from World::GetFOV), so FOV changes, camera zooms and cutscenes apply at once (the renderer's two angles are not a square-pixel pair). Faded out from 12x to 24x the near end of the scene. Sky / cleared depth excluded (the cleared value the read-back finds, e.g. 0.9496 in the first test scene). Bright pixels (flames, lamps, glow) are spared. The graphics test checks that it finds the depth buffer, darkens 2-15 % on average (at most 10 % off the brightest 2 %, concentrated in dark detailed areas) and comes back when off. |
| Contact shadows | Not built | Needs the sun direction in view space: the shadow module already reads the sun cascade light rows (`shadows::GetSunState`) and the camera matrix is known (`camera::GameView`, the cascade fit snapshot), so a screen-space ray march from each pixel towards the sun over ~30 cm is feasible next, reusing the AO pass's depth and linearisation. Best only for the sun; point lights would need each light's position. |
| SSR (reflections) | Not built, doubtful | The post chain's target is after tone mapping and depth of field, and the game has few flat glossy surfaces; screen-space reflections would also need the material's gloss (the `NormalsBuffer` alpha holds the specular power, see `GeometryPS`), which makes it possible but the payoff small. |
| GI-style indirect light | Not built, doubtful | A one-bounce screen-space GI on the post-tone-mapping picture brightens and bleeds colour but can't add light that isn't on screen; with the game's baked lighting it would mostly wash colours out. Lower priority than contact shadows. |
| Camera motion blur | Possible now | The D3D9 renderer sets up MotionBlur / CameraBlur materials but never draws them. With the depth buffer and the previous frame's camera, a camera motion blur is straightforward; not requested. |

All of these run in Direct3D 9 shader model 3 (`ps_3_0` with a `vs_3_0` full-screen quad; DS2Fix checks the caps
and turns the effect off with a log line if the GPU lacks them).

#### Vulkan through DXVK

DXVK's `d3d9.dll` translates Direct3D 9 to Vulkan. Linux / Steam Deck players already run this game that way (Proton
uses DXVK for Direct3D 9 games), so the game itself works on it; the question is DS2Fix.

**Do DS2Fix's hooks keep working?** By design, yes:

- Load order: `dinput8.dll` (DS2Fix) and `d3d9.dll` are both imports of the exe, so both load before the game
  starts; a `d3d9.dll` in the game folder wins over the system one (the application folder is searched first and
  d3d9 is not a KnownDLL). DS2Fix's DllMain rewrites the exe's import of `Direct3DCreate9`, which then points into
  whichever `d3d9.dll` the loader bound, so DS2Fix wraps DXVK's function exactly as it wraps Microsoft's.
- From there DS2Fix swaps entries in the `IDirect3D9` / `IDirect3DDevice9` vtables (CreateDevice, Reset, Present,
  CreateTexture). DXVK's objects are ordinary COM objects with vtables in its own image; the swap uses
  `VirtualProtect`, which works the same there (ReShade and similar tools hook DXVK's D3D9 the same way).
- The code hooks (post effects, shadows, light fade, draw distance, FOV) are in the game's renderer, above the API,
  and don't care what implements D3D9.
- What DS2Fix itself calls on the device is all supported by DXVK: state blocks, `StretchRect` between render targets
  (including R32F), `GetRenderTargetData`, `ps_3_0` / `vs_3_0` with `VPOS`, `D3DCREATE_MULTITHREADED`, a windowed
  device for borderless, and the Dear ImGui DX9 backend for the F2 menu.
- The exe's other `d3d9.dll` imports, `D3DPERF_BeginEvent` / `EndEvent` / `SetMarker`, are exported by DXVK too.

**As built**: `[Graphics] Renderer = DirectX9 | Vulkan` (restart). DXVK 3.2's x64 `d3d9.dll` is fetched by CMake (pinned release, SHA-256 checked) into
`build/DS2Fix/dxvk/` with its licence and DS2Fix's `dxvk.conf`, and the release zip ships that folder. With Vulkan
`fixes/renderer.cpp` gives d3d9hook a provider: the game's first `Direct3DCreate9` loads `DS2Fix\dxvk\d3d9.dll` (full
path, outside the loader lock) after setting `DXVK_CONFIG_FILE` / `DXVK_LOG_PATH` (unless set), and hooks its
`IDirect3D9` (own original `CreateDevice` per vtable). Missing dll, failed load or `Direct3DCreate9`: the imported
one is used. `CreateDevice` failing on DXVK: the device is made with the system `d3d9.dll` instead (the game keeps
DXVK's `IDirect3D9` for its other calls, e.g. adapter queries). The log always names the `d3d9.dll` behind
`Direct3DCreate9` and behind the device.

**No card DXVK can use = a C++ exception, not a null pointer** (issue #2, v0.7.4 / v0.7.5 crashed at the start). DXVK
3.2's `DxvkInstance::initAdapters` returns false when every card is skipped, the constructor throws `DxvkError` and
`Direct3DCreate9` lets it out (exception 0x20474343); the same for a missing `vulkan-1.dll`. DXVK needs, among others,
`VK_KHR_maintenance5` (since 2.7; its release notes name AMD Polaris / Vega on Windows as the cards that lose support)
and `VK_KHR_maintenance6`; its log has a `Skipping:` line per card. Reproduced with v0.7.5 and `dxvk.deviceFilter` set to
a name no card has: a crash right at the first `Direct3DCreate9` call, with a dump, before "D3D9:
device created". `renderer.cpp` (`CallCreate`) takes the exception with `__try` and goes on with the
system d3d9.dll. Unwinding DXVK's MinGW frames raises more exceptions (0xC00000FF), which are taken too; DXVK must not
be called again in that process (a second call reads a null pointer). What the reporter's card lacks is not known.

**Start guard** (`src/rendererlogic.h`, `fixes/renderer.cpp`). `DS2Fix_vulkan.txt` next to the exe is written right
before DXVK is loaded and deleted when the start is over: the title / pause menu is up, or 300 frames over 10 s, or the
window is being closed / Windows ends the session (window messages). Still there at the next start = that start died:
DirectX 9, and the file becomes the "Vulkan is off" record. Details:
- The crash handler marks the record `crashed` (from the first fatal exception on: the game can replace the unhandled
  filter); a plain leftover counts as `died` (a hang ended in Task Manager too).
- A start that ended with the Windows sign-in (another sign-in id or boot number, no crash seen) is tried once more; two
  in a row count. A second game started while the first one still starts leaves the record alone.
- Off stays off until the player chooses Try Vulkan again (Mod Settings > General, shown only then), changes the
  Renderer setting, deletes the file, or DXVK's dll (size), a graphics card or a driver version changes.
- `[Graphics] Renderer` is never written. The toast shows once (`told`), the log's `Renderer:` warning every start.
- Not told apart: a start ended by force within the first seconds (Task Manager on a healthy start) counts as died.

#### The unused Direct3D 11 renderer

- The code is complete enough to have its own classes (`gfc::dx11Graphics`, `dx11RenderTexture`, `dx11Texture`,
  `dx11ShaderCompiler`, `dx11InstanceManager`, `dx11SamplerManager`, ... around 0x140D4xxxx-0x140D7xxxx), creates
  its device with `D3D11CreateDevice` from a run-time loaded `d3d11.dll`, and is selected with `-dx11` (above). It
  looks like the renderer of the console / later ports of the engine (the shader generator also has GLSL and PSSL
  paths: `GLSLAmbientPS`, `#pragma PSSL_target_output_format`, `StdCafePSInclude` for Wii U).
- It needs `./Darksiders2.wsl`, which the PC release doesn't ship (only `darksiders2.dsl`, the D3D9 library). So
  `-dx11` most likely fails at startup or renders without materials. Untested: one launch with `-dx11` (Steam launch
  options) and a look at `DS2Fix.log` / the crash log would settle it.
- Even if it ran, every DS2Fix graphics fix is a hook in the D3D9 renderer's code or on the D3D9 device (post effects,
  shadow resolution and cascades, light fade, the F2 overlay, borderless via the D3D9 present parameters); none would
  apply, and each would need a D3D11 counterpart. With DXVK available for a modern API path, reviving the D3D11
  renderer isn't worth it.

#### RTX Remix

RTX Remix replaces a Direct3D 9 game's rendering with path tracing by capturing its draw calls, textures and
transforms. It targets fixed-function D3D9 games: it needs the world / view / projection matrices the game hands to
`SetTransform`, and it treats each draw as a mesh with its albedo texture. This game is the opposite case:

- Every draw uses vertex and pixel shaders with matrices in shader constants (`gWorldViewProj`, `gWorld`,
  `gViewProj`); the game never calls `SetTransform` for its 3D scene. Remix's vertex-shader capture (experimental, as far as
  known) can take positions after the vertex shader, but it still needs the camera, and without `SetTransform` it has
  none.
- The light pre-pass draws each object several times (depth, normals, then material, plus shadow-map passes), with
  material shaders that combine several textures; Remix would see the same mesh four times with no plain albedo.
- The exe is 64-bit; Remix's runtime can be used directly for 64-bit games (the bridge is for 32-bit ones), so that
  part isn't a blocker.

A DS2Fix shim could in principle feed Remix what it needs: call `SetTransform` with the camera and per-object world
matrices (both known in the renderer), and skip the depth / normals / shadow passes so Remix sees each mesh once with
its diffuse texture. That is a large project with an uncertain result (materials, skinned characters, particles and
the baked lighting would all need work), so the realistic "ray traced" path stays the screen-space effects above.
Compatibility verdict: not compatible as shipped; a test with the Remix runtime as `d3d9.dll` would most likely show
the game unchanged or a black scene.

#### Graphics presets and the game's own options

The game's Options screen (CharacterMenu_Options, Video page) has resolution, fullscreen, V-sync, Shadow quality
(0-3), SSAO (on / off), anti-aliasing (post AA level) and gamma. DS2Fix's presets cover the two that are quality
settings, without touching the Options file:

- Shadow quality: DS2Fix's `[Shadows] Resolution` already replaces it while not `Game` (`shadows.cpp`).
- SSAO: `[Graphics] GameSSAO` (Game / On / Off) forces bit 4 of the renderer flags at its two reads in the scene pass
  (0x14076B8C0 before the SSAO pass, 0x14076B9C9 for the ambient pass). The SSAO target is created with the other
  screen targets whatever the option says (0x1407639F0), so forcing it on is the same as the option on.
- Anti-aliasing, V-sync and resolution stay with the game's Options (taste and monitor, not presets). If a preset
  should ever set the AA level: the Options object copies it from a config int (0x141C3C428, probably Options +0x54)
  and applies changes through `onAntiAliasingChanged` (Options vtable +0xB8); not verified.

### Anisotropic filtering, SMAA and picture adjust

#### Anisotropic filtering

`[Graphics] Anisotropy` (Game / 2 / 4 / 8 / 16; `anisologic.h`, applied in `d3d9hook.cpp`). The game samples its
world textures with MINFILTER LINEAR (trilinear) and never sets D3DSAMP_MAXANISOTROPY. The device's `SetTexture`
(vtable 65) and `SetSamplerState` (69) are now always hooked (pass-through at Game: one compare per call, no texture
query). Per pixel sampler 0..15 the hook keeps what the game set (MINFILTER, MAXANISOTROPY; D3D9 defaults after
creation and Reset), what it put on the device, and the class of the bound texture. With a level set, a sampler whose
texture is a world texture and whose game filter is LINEAR gets MINFILTER ANISOTROPIC + MAXANISOTROPY = level
(clamped to the caps). World texture (`anisologic::Classify`): a 2D texture with more than one mip level that is not
a render target, depth surface or dynamic texture. That excludes by construction: shadow maps and the depth buffer
(render targets; the engine has no hardware depth texture), the post chain's screen buffers and DS2Fix's own
targets (render targets), Scaleform UI, fonts, the SSAO noise and other lookup textures (one level), colour grading
tables (volume textures) and cube maps. A sampler the game sets to POINT stays POINT. The class is stored on the
texture with SetPrivateData (a reused pointer can't inherit a stale class).
DS2Fix's own drawing must not be taken for the game's: Present listeners run inside `d3d9hook::OwnDrawScope`, and
postfx's `SavedState` holds one, so their SetTexture / SetSamplerState calls pass straight through; their state block
Apply puts the device back to the state the hook already knows. The graphics self-test reads the device's sampler
states back (`RequestAnisoReadback`: all 16 stages at the next world-texture bind) and checks them against the classes
and the hook's cache. dxvk.conf's `d3d9.samplerAnisotropy` (forces every sampler, shadow maps included) is not used.
The game binds world textures on samplers 0..7 only. Cost of 16x at 2560x1440, uncapped: +1.4 ms (13.3 -> 14.7 ms, DX9)
and +1.0 ms (12.1 -> 13.1 ms, Vulkan).

#### SMAA

`[PostFX] Antialiasing` = SMAA (`picturelogic.h`, postfx.cpp `Smaa`): the reference SMAA 1x (src/fixes/shaders/smaa/,
MIT licence, unchanged; wrapper `shaders/smaa.hlsl`, preset High, luma edges, `SMAA_HLSL_3`) on the post chain's
output, right after the post chain returns, before sharpening: after the game's tonemap and its own post AA option,
before the HUD. Three passes into two A8R8G8B8 targets (edges, weights, both cleared first) from a copy of the
picture; the area texture is D3DFMT_A8L8 (read .ra), the search texture L8, both managed. Gamma space throughout (the
picture is stored gamma-encoded; luma edge detection wants that). GPU time: `diag::perf::kGpuSmaa` ("SMAA" in the
Perf line). With the game's own AA on, SMAA finds fewer edges (the game's pass has softened them already).
GPU time 0.54 ms (DX9) / 0.52 ms (Vulkan) per frame at 1440p; frame time +0.5 ms.

#### Picture adjust

`[PostFX] Brightness`, `Contrast`, `Saturation` (0.5..1.5): the photo mode grade (`photo.hlsl`, `PhotoConstants`) with
look 0, after sharpening, before the HUD; all three at 1.0 = not drawn. In photo mode the gameplay pass is skipped
and the photo look (at Present) gets the photo values multiplied by the gameplay ones (`picturelogic::Combine`).
GPU time: `kGpuGrade`, 0.20 ms.

#### Checks (graphics self-test)

New cases: `Graphics.Anisotropy = 4` (16x: device read-back, more fine detail in the native crop),
`PostFX.Antialiasing = 1` (`gfxmetrics::EdgeFlatChange`: edge pixels move, flat pixels don't, against the restored
frame; HUD portrait unchanged), Brightness / Contrast / Saturation 1.5 and 0.5 (mean luma, luma spread, chroma move as
set; HUD unchanged); "Picture options at defaults" (nothing drawn, no sampler state changed); a cost window ("Cost:"
lines, uncapped for a few seconds: each option off / on twice, frame time and the pass's GPU time).

### Render scale with FSR 1

`[Graphics] RenderScale` (50-100 %, 100 = off) and `[Graphics] Upscaler` (FSR / Bilinear). Logic in
`renderscalelogic.h` (unit tested), the D3D9 side in `d3d9hook.cpp`, the upscale in `fixes/postfx.cpp`, shaders
`shaders/fsr_easu.hlsl` / `fsr_rcas.hlsl` (ports of FsrEasuF / FsrRcasF from AMD's ffx_fsr1.h to ps_3_0, MIT, licence
in `shaders/fsr/LICENSE.txt`; EASU's four gathers became 12 point fetches, 371 instruction slots).

How the scene gets smaller (all at the D3D9 level, no engine patch):
- The engine sizes its screen targets (FrameBuffer, DepthBuffer, NormalsBuffer, Diffuse / SpecularBuffer, ...) from its
  own idea of the screen size and creates them as render-target textures of exactly the back buffer's size. While a
  scale is in effect, `CreateTexture` calls from the exe with that size get the scene size instead and are tagged
  (private data: the full size they stand in for). Fractions of the screen (bloom 1/8, half-size SSAO) keep their
  size: they read the scaled targets by texture coordinate. The depth-stencil surface stays full size (allowed in D3D9).
- The scale is latched at CreateDevice / Reset; a change asks the game for a device reset through its own lost-device
  path (`displaymode::RequestDeviceReset`, the renderer's +0x3B8 flag, as for a VSync change).
- On a tagged target, the game's viewports, scissor rectangles, clear rectangles and StretchRect / ColorFill rectangles
  (all in full-size pixels) are scaled to it (tracked per thread: the render thread binds, then sets its viewport).
- The light pre-pass shaders find their buffer texel from VPOS: `uv = (vPos + 0.5) * ScreenDimensions.zw` (pixel
  shader c0 in ~640 shaders of Darksiders2.dsl). The engine fills ScreenDimensions from the target it binds, so it is
  already the scene size (trace: 1971, 1109, 1/1971, 1/1109 at 77 % of 2560x1440): nothing to patch.
- `gViewport` (pixel shader c50, engine-wide: the viewport's x, y, width, height as a share of the target) does need a patch: the
  engine divides its own full-size numbers by the scaled target's real size (or the other way round), so the whole target came
  out as 2 (lamp lights in the light pre-pass, which read depth and normals with it) or 0.5 (tone mapping, which reads the bloom
  with it) at 50 %. `renderscale::FixViewportShare` puts exactly those two values back to 1 inside the view render. Checked in
  Z2_MD3_Rm09 (lamps and candles) against 100 %: 32 % of the picture's tiles off before, 7 to 8 % after at 50, 67 and 75 %, the
  same as between two pictures at 100 % (flickering candles). Test only: dev `sw=rsview=0`.
- The shadow passes bind the back buffer as a dummy colour target next to the shadow depth surface; inside the view
  that is the proxy too (smaller than the depth surface: allowed).
- The view render (0x14076BD74, postfx's detour) runs inside `d3d9hook::ViewScope`: binding the back buffer there binds
  a scene-sized proxy texture instead. After it, postfx runs its AO and SMAA on the proxy (the depth buffer has the
  scene size), then upscales: FSR = EASU from the proxy into a full-size texture, RCAS from that into the back buffer
  (sharpness: [PostFX] Sharpen 0..100 % = 0.5..0 stops; DS2Fix's CAS is left out then); Bilinear = one StretchRect.
  Grade and the accessibility passes run on the upscaled picture. The back buffer is bound again, so the HUD draws at
  the full size. Should postfx not upscale, the scope's end does a bilinear StretchRect.
- Test sessions log a `RenderScale: perf` line every 10 s (frames, ms per frame, GPU time of the view render and of
  the upscale; perf GPU kinds `kGpuView` / `kGpuUpscale`, also in the minute Perf line). The first scaled view render
  after each change logs a trace of its device calls (`RenderScale: trace: ...`).

Measured (2560x1440, Forge Lands meadow `goto=Z1_OS_01`, Death standing, uncapped 10 s windows; GPU =
the game's view render + the upscale, frame = ms per frame):

| Scale | Vulkan GPU | Vulkan frame | DX9 GPU | DX9 frame |
|---|---|---|---|---|
| 100 % | 11.73 | 12.02 (83 fps) | 12.13 | 13.26 (75 fps) |
| 77 % FSR (1971x1109) | 9.48 + 0.50 | 10.31 (97 fps) | 9.54 + 0.53 | 11.21 (89 fps) |
| 67 % FSR (1715x965) | 8.72 + 0.49 | 9.53 (105 fps) | 8.63 + 0.53 | 10.27 (97 fps) |
| 50 % FSR (1280x720) | 7.70 + 0.47 | 8.47 (118 fps) | 7.50 + 0.51 | 9.29 (108 fps) |
| 50 % bilinear | 7.67 + 0.05 | 7.99 (125 fps) | 7.27 + 0.07 | 9.14 (109 fps) |

The shadow maps (~5.2 ms at 4096, part of the view render) don't shrink with the scale, so the gain is smaller than
the pixel count suggests; on a GPU-bound PC the scene part scales.

**Passes outside the view render (the inventory's paper doll).** The doll (a View, see "Room above the
head") renders with the same screen targets but outside 0x14076BD74: G-buffer MRT (fmt 113 x 2 + fmt 114 linear depth)
with viewport 0 0 1024 1024, light pre-pass into fmt 21 targets with `ScreenDimensions` = the target's size, then the
material pass into its own 1024 x 1024 A8R8G8B8 target (not a screen target, viewport not scaled), which reads the light
buffer at `uv = vPos * ScreenDimensions.zw` with the screen target's size (trace at 77 %: c0 = 1971 1109 1/1971 1/1109
while the 1024 target is bound). On the scaled targets the G-buffer / depth went into a 788 x 789 corner while the
composite read 1024 x 1024 of it: Death too big, pieces missing (depth test against the shrunk pre-pass), flat lighting.
Fix (d3d9hook `TwinOf`): outside the view render, a scaled target the game binds (render target, texture, StretchRect,
ColorFill) is swapped for a full-size stand-in (made on first use, released at Reset), so no viewport / rectangle is
scaled there, and pixel shader constants equal to the scaled `ScreenDimensions` are written as the full size
(`renderscale::PatchScreenDims`, unit tested). The doll is then drawn exactly as at 100 %, at full resolution. Costs the
VRAM of the stand-ins (about 130 MB at 2560x1440) once the inventory has been opened at a scale below 100 %.

### FSR 2 research

Static research only (exe, `darksiders2.dsl`, DS2Fix code and logs); nothing built. What temporal upscaling (AMD FSR 2,
later DLSS) would need on top of the render scale above. Short answer: feasible on the Vulkan renderer through DXVK's
D3D9 interop, with camera motion vectors rebuilt from depth; moving characters are the open problem. The DirectX 9
renderer keeps FSR 1. FSR 2's public releases ship DirectX 12 and Vulkan backends only.

#### What FSR 2 needs and where it comes from

| Input | Source in this engine | Notes |
|---|---|---|
| Colour | The scene-sized proxy the view render already draws into (`d3d9hook::ViewScope`), or the HDR scene before the tonemap (see placement) | At render resolution, as FSR 1 gets it now. |
| Depth | The engine's `DepthBuffer`: a colour render target, D3DFMT_R32F (format 114), screen size (scaled with the render scale), found by postfx's CreateTexture listener | Post-projection z / w, **not reversed, finite far plane**: every logged probe says so (e.g. min / median / max 0.85 / 0.98 / 0.9998, sky cleared to 1.0). It is an ordinary texture, so it can be sampled in D3D9 (the game's soft particles, SSAO and DoF do, and DS2Fix's AO); with DXVK it is a VkImage reachable through interop. FSR 2 flags: no `DEPTH_INVERTED`, no `DEPTH_INFINITE`. The hardware depth-stencil surface stays full size and is not readable (no INTZ). |
| Motion vectors | **The engine writes none.** Rebuilt for the camera from depth + this and last frame's view-projection | See below. |
| Jitter | DS2Fix adds it to the projection of the scene draws | See below. |
| Exposure | After the tonemap: 1.0 (LDR input). Before it: FSR 2's auto exposure, or the game's adapted luminance (the HDR pass has `pAdaptedLum` / `pCurrentLum` / `g_fElapsedTime`) | |
| Reactive / transparency masks | Not produced by the game; DS2Fix has to make them (see below) | |

**No motion vectors in the game.** The D3D9 renderer creates a camera blur material `Int_CameraBlur` and caches its
parameter handles at init (0x140762A63..0x140762C47: renderer +0xAA0 material, +0xAA8 `InvViewProj`, +0xAB0
`PrevViewProj`, +0xAB8 `NumSamples`, +0xAC0 `Scale`), but nothing ever reads those handles again (the only other
references to +0xAA0..+0xAB0 are the constructor's zeroing at 0x14075F483 and the release at 0x140763044): the pass is
never drawn, and the renderer keeps no previous view-projection. The shader library has one object motion blur vertex
shader (`gPrevWorldView`, `gPrevWorldViewProj`, `gWorldView`, `gWorldViewProj`, followed by a `BlurScale` /
`FrameBuffer` pixel shader); the exe has no `gPrev*` string, so no code feeds it. So no velocity buffer to reuse.

**Camera motion vectors** are cheap and exact for everything that doesn't move: per pixel, clip = (uv, z / w) from the
depth texture, world = clip x inverse(view-projection this frame), previous clip = world x previous view-projection,
vector = previous uv - uv. The matrices are in the renderer: +0x190 is the frame's view-projection (row vectors,
`patches::kRendererViewProj`, already read by the god-ray fix with `projmath::ProjectRow`), +0x110 the projection
(postfx's `ReadView`), near / far at +0x60 / +0x64. DS2Fix keeps last frame's +0x190 itself. They are also in the shader
constants DS2Fix's device hooks see; the register layout is fixed across the whole shader library (CTAB of all 2515
vertex / 1499 pixel shaders in darksiders2.dsl):

| Constant | Register | Shaders |
|---|---|---|
| `gWorldViewProj` (VS) | c62..c65 | 2354 of 2515 VS |
| `gViewProj` (VS) | c66..c69 | 64 (world-space geometry: particles, ribbons) |
| `gWorld` (VS) | c54..c56 (4x3) | 1139 |
| `gWorldView` (VS) | c58..c60 | 283 |
| `gLightViewProj` / `gLightViewProjOff` (VS) | c123 / c139 | 272 (shadow receivers) |
| `gInvProj` (PS) | c62..c65 | 166 (soft particles, water: linearise `DepthBuffer`) |
| `ScreenDimensions` (PS) | c0 | 640 (the pre-pass buffer lookup, see render scale) |

**Per-object motion** is missing: moving characters, enemies, the horse, doors and lifts have their own motion that
camera vectors miss. No vertex shader in darksiders2.dsl takes BLENDWEIGHT / BLENDINDICES and none has a bone palette,
so skinning happens before the vertex shader and last frame's skinned positions are gone unless DS2Fix keeps them.
Rigid objects would need a velocity re-draw with last frame's c62. The practical first step is to mask characters (the
skin mesh draw is known: SkinMeshVisual draw 0x140905008, `drawdistance.skinNearFade`).

**Jitter** would go into c62..c65 / c66..c69 in `SetVertexShaderConstantF` while the scene pass 0x14076B5D8 runs (the
shadow passes use c62 for the light and are outside that window), or into the projection +0x110 before the scene pass
builds +0x190 (whether every draw's matrix is built from +0x190 has to be checked).

**Reactive mask.** It would need the scene colour with opaques only and the final colour; the opaque / transparent
boundary is inside the scene pass 0x14076B5D8. Particles write no depth, so they need it.

#### Where FSR 2 would sit

The view render (0x14076BD74) runs, in order: shadows 0x1407645E4, 0x14076B18C, the scene pass 0x14076B5D8 (light
pre-pass, lighting, materials, transparents), god rays 0x140768538 (bit 0x12), 0x140768074, the distortion buffer
0x1407682E0, renderer vfunc +0x138, the HDR pass 0x140768C64 (bit 0x11; calls the tonemap + bloom final 0x14077A8C0,
which writes an 8-bit A8R8G8B8 target), 0x140768A5C, DoF + colour grading 0x14076943C (bit 6), 0x140769910 (bit 0xF),
0x14076A118, 0x140769F08, 0x140769CCC, the distortion composite 0x14076A620 (bit 0xB), 0x14076A3F4. DS2Fix's AO / SMAA /
FSR 1 run after it returns, the HUD after that at full size.

Two places: after the post chain, where FSR 1's EASU runs now (simplest; tonemapped 8-bit input), or before the tonemap
(mid hook at 0x14076BE6D; HDR input and post effects at full resolution, but everything after it then has to run on
full-size targets).

### How the bloom soft limit works

The HDR final pass (`0x14077A8C0`) adds its bloom texture (sampler 1, 320x180 A8R8G8B8 at 2560x1440) times the bloom
scale (pixel shader c6, HDR object `+0x38`) into an 8-bit target (A8R8G8B8, no sRGB write). `[PostFX] Bloom` up to 1.0
scales c6 (1.0 = the game). Above 1.0 a plain scale clipped bright areas (lava) to a flat white sheet, so the game keeps
its own 1x and DS2Fix draws the rest right after the pass's quad (`postfx.bloomDrawn`, `0x14077ADA2`, before the
textures are unbound and the per-frame bloom texture is released), `shaders/bloom_add.hlsl`, curve in
`src/bloomlogic.h`:

- **Knee on the brightest channel, colour kept.** With `x` the game's bloom there (rgb) and `m` its brightest channel,
  the pass outputs `x * E(m) / m` with `E(m) = cap * (1 - exp(-(k - 1) * m / cap))`. The ceiling `cap` is
  `0.15 * (k - 1)` up to 2.0 and `0.15 * sqrt(k - 1)` above (0.21 at 3.0, not 0.30). Faint halos get almost the plain
  `(k - 1) * x`, strong bloom levels off at the cap, and the glow keeps the bloom's hue. (The first version compressed
  each channel on its own: orange bloom `(1, 0.5, 0.1)` became a near-white `(0.15, 0.14, 0.07)`.)
- **White part held back.** The share all three channels have in common (the smallest channel `w`) is replaced by
  `0.06 * (1 - exp(-w / 0.06))`; the coloured rest stays. Next to a very bright source the game's 8-bit bloom texture
  is near white in every channel, so even a colour-keeping extra was pale: at 3.0 it covered the orange lava beside
  the near Forge fall in a cream haze (in-game test: near-white pixels 5.0 % at 3.0 vs 2.1 % at 1.0). Coloured bloom
  has a small white part and is barely touched.
- **Screen blend** (`SRCBLEND INVDESTCOLOR, DESTBLEND ONE`): `out = dst + extra * (1 - dst)`. Dark pixels next to a
  light get nearly all of the extra, already-bright pixels (the lava itself) almost none, and no channel below full
  brightness reaches it. (The first version added it, `ONE, ONE`: the lava, close to 1 at the game's 1x, clipped white
  at 2.0, and 3.0 looked the same as 2.0.)

So 2.0 and 3.0 brighten the glow in the dark around lights while the lava keeps its colour (unit tests: 1.0 = the
game, below 1 unchanged, monotonic, extra under the cap and never paler than the bloom, bright channels gain at most
`(1 - dst) * cap`, mid-bright orange lava under pale bloom keeps its saturation within 8 % and hue within 5 degrees at
3.0). If the pass can't run the plain scale is used.

### How the accessibility picture options work

Options for colour blindness, motion sickness and light sensitivity (`[Vision]`, the Accessibility tab; all off by
default). The maths is in `src/accvisuallogic.h` (unit tested in `tests/test_accvisual.cpp`), the passes in
`src/fixes/postfx.cpp` next to sharpening.

Gate: `fixes::postfx::kFlashAvailable` (`postfx.h`), on; false keeps `g_flash` at 0 (no flash pass, shaders or textures) and
greys out the row. Measured on the whole picture at 100 %: Earth's lightning, fastest rise within 6 frames 1.92 -> 0.61 of the
normal level; the picture at rest as without it; a quick camera turn (55 degrees a second, sunlit canyon) 14 % darker on
average, 20 % at most, evenly, without visible tiles or trails.

- **No blur at 0 % camera shake.** The game has no motion blur pass (the D3D9 renderer sets up MotionBlur / CameraBlur
  materials but never draws them). The blur players see on hits, landings and slams is the camera shake manager's own:
  every shake goes through its add-shake function (`patches::kCamShakeAdd`), whose 12th argument is a blur power
  (`patches::kShakeBlurArg`); while a blur runs the manager adds a radial blur material to the post effects and sets
  its `BlurWidth` (faded over the blur's times and the distance to the shake) and `Center` (the shake's screen point)
  every frame. `fixes/camera.cpp` scales that argument with `[Camera] Shake` like the shake powers, and at 0 % sets
  it to 0 for every shake, cutscenes included (their shake itself is left alone).
- **Colour-blind filter** (daltonization). For protanopia, deuteranopia or tritanopia the colours the viewer sees are
  simulated with Machado, Oliveira and Fernandes' matrices (2009, severity 1); what is lost (the difference to the
  original) is moved into channels the viewer still tells apart (Fidler's daltonize: red-green types get the lost red
  in green and blue, tritanopia the lost blue in red and green) and added back. All of it is one 3x3 matrix per type
  and strength, `accvisual::Daltonize`, applied in linear light (gamma 2.2) by `shaders/colorfilter.hlsl` on a copy
  of the frame: before the HUD on the post chain's target (the 3D scene), or with `ColorBlindHud` at Present on the
  back buffer (HUD, menus, title screen; then not before the HUD as well). Greys are unchanged at any strength.

  *How it is verified* (nobody on the team is colour-blind, so objectively). `tests/test_accvisual.cpp`
  simulates the viewer with the same Machado matrices (checked against the paper's table) and measures colour
  differences as CIEDE2000 (dE00; helper checked against Sharma et al.'s published test pairs; ~2 = just noticeable).
  Display values are linearised with 2.2 like the shader, and a test reads `colorfilter.hlsl` to make sure it still
  does those steps (2.2, the three rows c0..c2, saturate, 1/2.2). Results at 100 % (dE00 normal / as the viewer sees it
  / as the viewer sees it with the filter):

  | Type | Pair | normal | seen | seen, filter |
  |---|---|---|---|---|
  | Protanopia | red / green | 59.4 | 0.6 | 44.0 |
  | | orange / yellow-green | 45.9 | 0.1 | 28.2 |
  | | purple / blue | 25.5 | 3.2 | 19.1 |
  | Deuteranopia | red / green | 66.9 | 2.2 | 27.0 |
  | | orange / yellow-green | 39.8 | 1.1 | 13.4 |
  | | purple / blue | 25.1 | 0.2 | 7.3 |
  | Tritanopia | blue / green | 34.5 | 10.7 | 35.7 |
  | | yellow / pink | 48.9 | 11.8 | 30.4 |
  | | yellow / violet | 55.9 | 11.1 | 30.3 |

  The test asserts seen < 12.5 without and at least 2x and +6 with the filter, 50 % in between. On random confusable
  pairs (seen dE00 < 5, normal > 10; 4-12 k pairs per type) the mean goes 3.3 -> 8.4 (P), 3.3 -> 6.4 (D), 3.6 -> 5.6
  (T). Strength is linear (50 % = the halfway matrix, 0 % = identity).

  Clipping: the matrix is a plain linear map, so saturated colours land outside the gamut and the shader clamps. Measured
  against a luminance-preserving in-gamut mapping the clamp loses almost nothing, so it stays; the test keeps the clamp
  at >= 90 % of the in-gamut result per pair.

  The trade-off (inherent to Fidler's method, not a bug): what is gained on the confused axis is taken from others
  (for protanopia the green row becomes ~(R + G) / 2). Averaged over all random colour pairs the seen difference drops
  8-11 %. So the filter helps where the
  game's information is in the confused colours (red vs green bars, markers, rarity colours) and costs a little in
  scenes without them; that is what the strength slider is for.
- **Flash reduction**: a temporal limit on how fast the 3D picture may brighten, region by region, before the HUD
  (so the HUD and menus opening are never dimmed), in the post chain after sharpening. Per frame: the frame is
  copied at a quarter size (StretchRect, linear); `flash_tiles.hlsl` reduces it to 32 x 18 tile lumas (gamma-space
  luma, 16 bilinear taps per tile; 16-bit float targets, 8-bit if those can't be made); `flash_apply.hlsl` multiplies
  the frame (blend ZERO / SRCCOLOR, no full-size copy) by `allowed / luma`, where allowed = the tile's adapted level +
  `rise` (bilinear between tiles, colours kept); `flash_adapt.hlsl` writes the next adapted levels into the other of
  two ping-pong textures: down to the tile's luma at once, up by `1 - exp(-dt / tau)` of the way (the same in time at
  any frame rate). Strength sets rise 0.5 -> 0.08 and tau 0.1 -> 0.5 s (`accvisual::FlashFor`). Without a limiter
  frame for 0.25 s (menus, loading, switched off) it starts over from the current picture. Why tiles and not per
  pixel: a per-pixel history leaves trails behind anything that moves; per tile, moving lights are a small part of
  their tile's average and pass, while a flash lights whole tiles. Not covered: flashes the game draws in the HUD
  layer (its screen fades are HUD movies, `HudScreenFade`); that is for the in-game check.
- **Centre dot**: drawn last in the post chain (before the HUD), only while `fixes::gamestate::InGameplay()` (no menu,
  cutscene, NPC dialogue or loading screen) and not in photo mode (`postfx::SetPhoto`'s active flag). One small
  pre-transformed quad around the screen centre whose texture coordinates are the pixel offsets from it;
  `shaders/dot.hlsl` turns the distance into an anti-aliased white disc with a dark rim (premultiplied alpha, blend
  ONE / INVSRCALPHA). Radius = size x height / 1080 (`accvisual::DotRadius`), rim 35 % of it (at least 1 px).

### How the actor light fix works

Crash on closing the game (0xC0000005, write, at `Darksiders2.exe+0x524B1F`). A game bug, not tied to the scene skip.
Actors whose description has an `OmniLight`
(`OmniLightOffset`, `OmniLightFadeOutTime`, script call `Actor.enableOmniLight`; in Z4_LD the lit door locks and keys,
e.g. `Z4_LD_Lock_Key_Rm06`) keep the light at `[actor+0x258]` (`+0x260` = fading out) with **one** reference.
`0x140524AD4` takes it away (from `enableOmniLight(false, now)` at `0x14052447C`, the end of the fade-out in the actor
update `0x140524904`, and the actor's removal from the world `0x140519AD0`, which runs for every actor on a level
unload and on exit): it removes the light from the scene (`0x14095EA14`), then `lock dec [light+8]` (at 0: the
`0xDEADDEAD` mark and the deleting destructor), then **again** on the same pointer, then clears `[actor+0x258]`. So
the first release frees the light and the second decrements freed memory. Measured with a temporary hook: count 1 before every release; right after it the freed light's count word was
`0xDEADDEAC` at the exit (destroyed, then decremented) and `0x12A` at a level load (the memory already reused: the
decrement hit someone else's data). It faults only when the freed light's page is gone, hence ~1 crash in 17 closes
at that spot. The crash stack (+0x5248BA, +0x519E83) is the world removal path.

Fix (`fixes/actorlight.cpp`, always on): a mid hook on the first release (`patches::kActorLightRelease`, `0x140524AF5`)
jumps to the second one (`0x140524B13`) while the light's count is a live one (`smallfix::SkipFirstLightRelease`, test
in `tests/test_smallfixes.cpp`), so the light is released once, by the game's own code that also clears the pointer.
With the fix the count word read `0xDEADDEAD` after the exit release (destroyed once, untouched afterwards). Logged
once per run: `ActorLight: an actor's light released once instead of twice`.

### Still lights after a device reset

`shadows.cpp`, patch `shadows.entries`: the shadow pass (0x1407645E4) keeps an entry per
shadowed light in a std::map (renderer +0xD60, key = light +0x250): map references, kind +0x30, size +0x34, used +0x36, and +0x38 =
"drawn" (spot lights 1, point lights a bit per face). A light with nothing moving in range is drawn while that is 0, then kept. A
reset makes every target again from its size, empty, and leaves +0x38. Two frame captures at the Tree of Death's portal, before and
after 1440p -> 1080p -> 1440p: of 43 light draws only the two whose map the frame doesn't draw changed, to nothing. The mark is set
to 0 for every entry before the first shadow pass after a reset (`Shadows: device reset: 2 still light(s) ...`).

### Pictures sized once at the start

`resolution.cpp` ResizePictures, `smallfix::PictureSize`: 0x1401193C0 makes three square
targets of the largest power of two not above the screen's height: app +0x210 (Death in the inventory), and the views at +0x218
/ +0x220 (the portals; size +0x1D0 / +0x1D2, target +0x1C8). They are drawn with the screen's own depth and light buffers, so
after a live change from 1440p to 900p the 1024 ones no longer fitted and Death was not drawn. A device reset makes each texture
again from its object's size (+0x58 / +0x5A, 0x1407792E4), so that is written before the change. The views also keep the area they
draw in (+0x1B8 / +0x1BC, set once from the size by their init, 0x1409B598C): left at 1024 in a 512 picture, an open portal showed
the top left quarter of its view, enlarged (seen at 1600x900 and 1280x720; right at both since it is written too).

### Windows display scaling

The game has no DPI setting of its own, so Windows gives it scaled sizes (a 7680x2160 monitor at 200 % is 3840x1080). `borderless` made the window that
big, and 0.24 s later DXVK (`d3d9.dpiAware`, its log: "Process set as DPI aware") switched the whole process to real pixels: the same numbers were now a
quarter of the screen, until the next resolution change sized the window again. `resolution::RealPixels` says it first, from DllMain, per monitor.
Checked at 200 % on a 2560x1440 screen: a stand-in program with the old order (window as big as the reported monitor, then `SetProcessDPIAware`) ends
at 1280x720, with the new one at 2560x1440; the game's window covers the screen from the start.

### Live resolution changes in a borderless window

The game applies a new Video Resolution with a device Reset whose back buffer is its window's client size, then sizes
the window. Borderless keeps the window at the monitor size, so without DS2Fix's fix a live change to a smaller size
(2560x1080 on a 2560x1440 monitor) reset to a monitor-sized back buffer again: the game drew its 2560x1080 picture
into the top of it and the rows below were never drawn (stale frames, the minimap's mask target: log `Resolution: asked
the game for 2560x1080 5 s ago, the back buffer is still
2560x1440`). Now `resolution::LiveTarget` holds the
size handed to the game until its Reset, and borderless gives that Reset this back buffer size (log `Borderless: live
resolution change: back buffer WxH instead of ...`), which is then shown with black bars as at a start at that size.

**Not during a load** (`resolution.cpp` OnTick): a change asked for right before a fast travel was applied 0.7 s into its
loading screen and the game crashed at 0x1409E553F (read of -1: the level's resources being created). A pending change
waits while `framelimiter::Loading()` or a `*loadingscreen*` window is up.

## Shadows and ambient light

### Research: shadows vanishing at some view angles, Weeping Crag

A player's report: before Vulgrim's first serpent hole in the Weeping Crag (Z1_OS_06), shadows and AO vanish when looking
in some directions. Two spots measured by turning the camera all the way round (`Z1_OS_06/18694,764,13090` and
`Z1_OS_06/14970,-1754,13066`, FOV x1.7 and x1.0): nothing in the sun shadow path drops out with the view direction there.
Not reproduced, no fix. The game's SSAO and exposure (eye adaptation) were not measured by that turn. Facts found:
- The game fits the sun's cascades and draws its sun shadows in every direction; the sun direction stays fixed.
- With DS2Fix's shadow camera fix every cascade covers its slice of the view at every angle (0.0 % outside) at both
  FOVs. Without the fix (the game's own 20000-unit distance) at FOV x1.7 the last cascade misses up to 100 % of its
  slice depending on the yaw (over about half of the turn): that is the wide-FOV case the fix exists for; at FOV
  x1.0 the game's fit covers everything.
- The sun setup (vtable slot 0x68 of the sun object, 0x1407CC8C8) only checks enabled (+0x18), intensity > 0.01
  (+0x24), the view's flag and that the view's one sun light slot is free (0x1407EDADC); shadows need +0x19. Nothing
  view-direction based.
- The sun cascade's depth range: after placing the shadow camera 20000 units sunward of the slice's centre,
  the fit (0x140821400) transforms the slice's 8 corners with an orthographic matrix (x / y scale 1/5000, z 1/40000)
  and keeps min / max: near = min z - 0.00045 (18 units; 0x1416B4298), clamped at 0, times 40000 -> light+0xDC
  (0x140821C1E); far = max z -> +0xE0; 0x140821244 builds the projection from them. The caster culling box built after
  (0x140821C2B..0x1408222BF -> light+0x1F0) reaches from the slice's far side to 20000 behind the shadow camera, so
  casters on the sun side of the slice's nearest corner are culled in but would be outside the depth range. Measured
  near planes at the spot (sun dir 0.760, -0.307, -0.574: 35 deg up): c0 ~18300-20100 (only ~1700 units sunward of the
  slice centre), c1 14500-21800, c2 5500-25300, c3 ~480 (FOV x1.7, shadow camera fix) / 2900-20000 (FOV x1.0).
  Pulling the near plane back to the shadow camera changed no pixel beyond noise at the second spot.

#### Sun cascade snapping, split and depth range at the Forge Lands courtyard door

Reported: a shadow flickering on the arch over a door in the Forge Lands courtyard (region Z1_OS_08_01, the door
Z1_OS_08_Door_PortElev_04 at 29536,8064,13376) while the camera turns. Measured per frame while turning (cascade fit
snapshot, 4096 shadow maps):

- **Width:** each cascade's width stays fixed while the camera turns (3476 / 12195 / 32604 / 83913 units: the bounding
  sphere's diameter).
- **Texel snapping:** the game already snaps. The fit (0x140821B1F..0x140821B95) takes width = 2 x radius, asks the
  renderer for a resolution (vtable +0x78 = 0x140747434, `mov eax, 0x400`: always 1024) and rounds the light view's x / y
  translation to width / 1024. At 4096 that is a step of 4 texels, so the texel grid stays put. The shadow camera's
  position as stored (light +0x70) moves a few units per frame; that is the snapped position.
- **Split:** the split distances are (far - near) x fractions on the sun light (0x141FF54F0 +0x2C / +0x30 / +0x34 = 0.05
  / 0.15 / 0.39, far +0x38 = 20000), read in the sun setup at 0x1407CCB28: splits 999, 2997, 7792. The door is 830-1010
  units in front of the camera at that spot, on the first split. Moving the split live (fraction 0.02 / 0.05 / 0.10)
  changes the arch's shadow edges by up to about 10 pixels (6850 / 3127 pixels differ by more than 40 against 42 between
  two plain pictures); no large change.
- **Depth range:** the depth range changes with every degree of the turn: the first cascade 2741 -> 1636 units, the
  second 8189 -> 4556 in one turn. The sun shadow map is R32F. The shadow pass writes the light z as a 0..1 fraction of
  that range + 0.001 + 0.075 x slope (pixel constants c92), so its bias in world units is the range / 1000 and changes
  frame to frame. The sun shader (gSunSampler, 32 taps) adds no bias of its own. The vertex shader clamps z (`max`), so
  casters in front of the near plane are flattened onto it rather than dropped. Pulling the near plane back changes the
  arch (8128 pixels).
- **SSAO:** the game's SSAO off makes no difference: the jagged lower edge of the lintel's own shadow changes from frame to
  frame with it on and off, so it is the sun shadow.

**Steady depth range** (tried, removed): each cascade given its bounding sphere's depth range (centre depth -+
radius) so the range and the bias stay fixed as the camera turns. Measured: the ranges did stay fixed, but no visible
change at the door; the code was taken out again.

**What it is:** turning at Z1_OS_08_01 / 28666,8068,13377 (pitch 0.1, yaw 57 -> 21) shows a dark wedge growing over the
wall. It is a sun shadow: with the shadow atlas left empty the wedge is gone (mean brightness there 37 -> 144). The caster
is the structure at 27870,8998,14244. It is drawn into the first cascade both at yaw 48 (lit) and at yaw 31 (shadowed),
with the same light direction; why the result differs is not known. Ruled out: the cascade split, the culling planes,
the near plane, the depth range, the SSAO and the draw distance. No fix yet.

### Ambient light volumes: the darkening around the camera

`src/fixes/envvolume.cpp`, decisions in `src/envvolumelogic.h` (`test_envvolume`). The first pass into the HDR target
(A16B16G16R16F) draws the area's environment (ambient) volumes, lights of type 13, with one pixel shader, two draws each:
- the marking draw marks the box (12 triangles) in the stencil: no colour, stencil always, z less-equal, no culling,
  two-sided, z-fail INCR, fail / pass KEEP;
- the ambient draw adds the volume's ambient: z off, no culling, alpha blend SRCALPHA / INVSRCALPHA (so the last volume
  drawn wins where they overlap), stencil not-equal 0 with ops ZERO, two cube maps on s3 / s4 (pDiffuseMap /
  pSpecularMap).

Pixel constants: c52 camera position, c103 box centre, c115 the **half** extent, c107 / c111 colour. The shader
(f8147a790d272e56) takes p = ProbeTrans * world (c0..c3: identity rotation and scale, translation -c103) and alpha =
prod(1 - saturate((|p| - c115 (1 - w)) / (c115 w))), w = c115.w (0.1): the ambient fades out at |p| = c115. The engine's
bounds for these lights (0x1408C0A24) are centre +- 0.5 * size(+0x190) = c103 +- c115. The box mesh is 8 vertices per
volume in its own vertex buffer, World = pure translation.

#### The camera inside a volume (crag ride, Vulgrim)

Riding Despair from Z1_OS_06/14839,-1374,13065 to 15400,-600 and 16145,198, the frame went from luma ~47 to ~25 in one
frame and recovered in about a second, every ride: with the camera inside a volume the game's marking misses parts of
the picture, so its ambient reaches only a fraction of it. No shader input or render state changes at the step; only the
camera moved. Strafing near Vulgrim (camera ~18870,560, where the drawn set hands over from one area's volume to the
next) went 84 -> 48 in one frame the same way.

Fix: a draw filter in d3d9hook (draw hooks, SetTexture and SetPixelShaderConstantF are kept while a filter is set) finds
the ambient draw (cube maps on stages 3 and 4, stencil on with not-equal, colour written, alpha blend) and, with c52
inside the whole box c103 +- c115, draws it with the stencil func D3DCMP_ALWAYS; After() puts NOTEQUAL back. From inside
a box only its back faces are in view, one per pixel, so the volume covers the view once. Always on (dev `envvolume=0|1`).
- The stencil test must stay on: with STENCILENABLE off (0.7.2) the ambient draw's ZERO ops don't run, so the box's
  z-fail marks stay and the next volume's ambient also lands on this box's part of the scene: a straight-edged quad on
  the floor around Death where two volumes overlap (Z0_CF_Rm02).
- c115 must be read as the half extent: read as the full size, only the inner half was tested and the fix never engaged
  in the outer half (Vulgrim's ground).
- What remains at the region border is the game's: two areas' volumes with different ambient.

#### Volumes without cube maps (cave wall black-out)

At Z2_OS_08_06 a cave wall went black at one camera yaw. The wall is drawn but gets no light: one volume there (centre
29425,-13498,-2405) has a **1x1 2D texture (A8R8G8B8, the engine's stand-in) on stages 3 and 4** where the shader samples
cube maps, so its ambient comes out black with alpha = the box weight. The volumes' draw order changes with the yaw:
drawn first it darkens an empty buffer (no effect), drawn after another volume it erases that one's ambient.

Fix (envvolume.cpp, envvolumelogic.h SkipVolumeWithoutCubes, test_envvolume): the volume shader is learned from the
volume ambient draws with cube maps (GetPixelShader on those few draws); a draw with that shader, volume states
(marking or ambient), volume constants (c115.w the edge fade, 0..1) and 2D textures on stages 3 and 4 is drawn with
colour writes and the stencil off (both draws: no marks left for the next volume).
On by default, dev `sw=cubeless=0|1`.

#### The box past the far plane (black area behind the title menu)

At the title, with a save in the Crowfather's realm (Z0_CF_Rm00), a black area with straight edges stood left behind the menu: no
ambient light in it. The volume there (centre 23087,-14493,-13079, half extent 20000) reaches 42000 units from the camera, past the far
plane at 30003. From inside a box its back faces carry the ambient to the screen, and what of them lies past the far plane is clipped. The
game's own quad path doesn't have it (`sw=volbox=0`: gone), so it came with the box path below. Fix (envvolume.cpp, envvolumelogic.h
`Unclipped`, test_envvolume): for the camera-inside ambient draw the vertex shader's z row (c64 of gWorldViewProj c62-c65) is half its w row;
the draw has no depth test, so nothing else changes. Always on, dev `sw=volflat=0|1`. Log: `EnvVolume: the ambient volume at ... reaches ...
past the far plane at ...: drawn whole` (once per volume). Checked: the title with 0 and 1; the Forge Lands courtyard (Z1_OS_08_01, 29 views at
two places, far plane 8000, reach 8691): the same picture with and without, so the shadow reported there on 2026-12-20 is something else.

#### Dark strip at the right edge, Forge Lands (#8)

Seen in the Forge Lands courtyard (Z1_OS_08_01, `goto=Z1_OS_08_01/28666,8068,13377`, the arched door; DirectX 9): at
some camera angles the columns right of x 2500 went nearly black, the edge always at x 2500. On a 16:9 screen at 2560
wide that is a 60 px strip and easy to miss; at 3440x1440 it is 940 px, a large part of the picture (#8).
- Reproduced at camera yaw 46 / pitch -5: right of x 2500 luma 4.5 against 45 left of it. At 3440x1440 the edge stays at
  x 2500, also while the camera turns (the scene moved ~330 px, the edge didn't) and deeper in. Sunlit surfaces in the
  region stay lit: only the ambient light is missing.
- The camera is inside two ambient volumes: A (27667,8672,14422) and B (31439,10877,14024), B only ~70-110 units inside
  two of its faces. A is drawn as its box; B is drawn as one DrawPrimitiveUP screen quad (FVF XYZRHW|TEX1, identity
  gWorldViewProj c62-65, stencil off) through the quad helper 0x14074C4A8. With the camera moved out of B: no strip.
  The game's SSAO and the point-light draws: no change.
- Where the game picks the quad: the volume loop 0x140766CE8 (light type 13): `test eax, eax; je` at 0x140766FBC after
  the box's near-plane test (eax != 0: the box reaches the near plane), then the camera position inside the light's
  bounds (+0x1F0 / +0x200) -> quad, outside them -> the volume left out; eax = 0 -> the box path.
- Why the quad stops at x 2500 is not found: the viewport, scissor, render targets and depth surface are full size, no
  clip plane is on, and the quad's vertices span the full width (x up to 3439.5 at 3440). Not followed further, since
  the box path doesn't have it.
- Forcing the box path at 0x140766FBE (je -> jmp) removed the strip at 2560 and 3440, and it came back when
  undone; with that and DS2Fix's ambient volume fix off the area is lit too, so the quad path is the game's.
Fix (envvolume.cpp `OnVolumeQuad`, patch `envvolume.volumeQuad` at 0x140766FBC): eax = 0 at that test when the camera is
inside the volume's bounds (the quad case only; a box reaching the near plane with the camera outside stays left out as
in the game), so the volume takes the box path and the camera-inside rule draws it everywhere. Dev `sw=volbox=0|1`.
Log: `EnvVolume: an ambient volume round the camera drawn as its box ...` (once).
Checked: at the spot, yaw 46, right of x 2504 luma 48.3 with the fix (41.1 left of it), 17.0 without; at 3440x1440 no
dark region at four views of a turn; cave_cull (Z2_OS_08_06) with and without: the same mean (28.2). Not checked yet:
the other shadow test spots with the fix.

#### Zones seen through a doorway (Tree of Death entrance)

At the Tree of Death entrance (Z2_OS_Tree/-8114,53568,6260) the whole sun shadow and the ambient light switch while the
camera turns. The shadow map is drawn every frame; what flips is the camera's zone type (next section) and with it the
zone's environment: every ambient volume draw samples another cube map pair and the sun comes without its shadow.
How the type-2 zone joins: the zone update 0x1409BB778 marks the zones containing its lookup point
(portals, zone +0x38) **in the view frustum** (portal vtable +0x20 with the frustum at manager +0xD0) into the
neighbour zone and combines it too (call at 0x1409BC0ED). The camera's turn brings the Tree's doorway in and out of
view.

Not fixed. A first try skipped a zone behind a doorway when one side was outdoors and the other an interior (r8 = 0 at 0x1409BC0CF, the
game's own "no zone behind it" branch). That kept the Tree's outdoor look at every angle, but it also skips the zone's objects: in the
Cauldron (Z0_CF_Rm04, Rm05, Rm06) whole rooms, floors, rocks and an enemy behind the doorway were gone and the sky showed. Removed. A fix
would have to keep the zone and leave out only its light environment.

#### Whole sun shadow on / off: the camera's zone type

The view's +0x14 is the camera's zone type: 1 in every shadowed frame, 2 in every flat one.
Writers (render thread, once per frame each): 0x1409BB888 sets 2, then
0x1409BBE25 sets [mgr+0x18] when the zone manager (function 0x1409BB778) found zones round the camera. 0x1409BBEAC
combines the types (zone vtable +8: 0 / 1 / 2) of every zone containing the camera: the first zone's type, a second
zone of another type makes it 2. So view+0x14 = the camera's zone type, 2 = "mixed / none": at the Tree entrance a second
zone (its type differs) joins as the camera turns, and the game then renders the sun without its shadow. The sun setup
only checks view+0x14 != 0 (0x1407CC91E); no other reader of it was found in place. The type comes from the zone
environment's +0x102 (outdoor ones: 1; the extra zone: 2, environment id 2, light mask +0x108 = 4). Forcing the view's
value, the manager's [mgr+0x18] or that zone's environment type to 1 doesn't stop the switch: it comes from what the
zone does when it joins, not from the type value.

#### How meshes and lights are culled

Static path of mesh and light visibility, read from the exe:
- zone update 0x1409BB778: occluder volumes from the manager's +0x50 list (WorldOccluder / WorldPlaneOccluder, item =
  object +0x90, vtable +0x18 in view, +0x20 builds 4 eye planes + the quad's plane, 0x14096571C); then the zone combine
  0x1409BBEAC per zone (zone objects +0x28: lights and box lights, frustum test 0x1409BAAA8; the zone's visual lists +8 /
  +0x18 pushed to the frame list manager +0xA0 by 0x1409BD7AC / 0x1409BD878, then a job per visual 0x1409BAFEC: box =
  visual +0xC0, frustum + occluder test 0x1409BAC78 -> +0x70 bit 2); portals: vtable +0x18 test, +0x20 adds 4 planes
  (0x14093A4D8);
- frame list pass 0x1409BD924: vtable +0x48 (0x14093D958: cull distance, fades -> +0x70 bit 5 = skipped), then +0x38
  (in view: mesh parts into the view's per-layer lists +0x158) or +0x40 (not in view);
- box lights (type 13) have bounds centre +- size * 0.5 (0x1408C0A24); for two cave volumes these are c103 +- c115.

Dev diagnostics (installed only in test sessions): `envlog=<n>` (logs changes of the ambient volumes drawn, the zones
combined and the objects the combine adds to the view), `visin`, `objin`, `sw=occluders`, `drawdiff`,
`sw=portalclip=0|1` (the doorway frustum clip, hook shadows.zonePortalClip at 0x1409BC0B0).

#### Every shadow switch at every candidate spot

One 360-degree turn and a pitch sweep per spot with every shadow fix toggled (2560x1440, FOV x1.70, 60 FPS; flagged = held
steps).
States: base (doorway off, envvolume on, cubeless on: the defaults), door1 (doorway on), env0 (envvolume off), cube0
(cubeless off); last: the sun cascade camera fix off with doorway on.

| spot | base | door1 | env0 | cube0 | cascade fix off |
|---|---|---|---|---|---|
| tree | switch x0.85 (yaw 68) | clean | switch | switch | clean |
| tree2 | switch x0.90 | clean | switch | switch | clean |
| crag_inB | clean | clean | switch x1.54 | clean | - |
| shadowdir | clean | clean | switch x1.30 | clean | clean |
| handover | clean | clean | switch x0.84 | clean | clean |
| meadow | clean | clean | switch x2.06 | clean | - |
| cave_cull | x1.18 (a pillar passing) | clean | clean | wall black x0.86 (yaw 149) | - |
| vulgrim, vulgrim_report, weepingcrag, courtyard, lava_cave, dungeon (Z1_LD_Rm02) | clean | clean | clean | clean | clean (outdoor ones) |
| runedoor | x0.87 in every state: the camera passes through a wall (content) | | | | |

Results: every fix removes the switch it was made for and none adds a step at another spot. With the doorway fix the
Tree kept the outdoor look (tree mean luma 56.6 vs 61.1, tree2 77.9 vs 82.3).
(`door1` was the removed doorway fix, see "Zones seen through a doorway".)

### Darkening detector

`src/diag/darken.cpp`, decision in `src/darkenlogic.h`, `test_darken`. A report of a
darkening names its place and box: at every Present (before DS2Fix's overlay and post passes) the back buffer is
StretchRect'ed (linear) to a 32x18 render target; 4 frames go side by side into a 128x18 target, copied back once per 4
frames with an event query behind it (3 batches
in flight); a batch is read (average Rec. 709 luma per frame, 0-255) once its query is done, never waited for (dropped
after 8 frames; a frame with every batch in flight is left out). Copying every frame cost 0.14 ms of GPU time, batched
0.04 ms; CPU 0.010-0.019 ms per frame. `darkenlogic::Detector`: a sample one or
two frames after the last one whose brightness is under 0.6x / over 1.6x of it (both over 6), with the camera moved at
most 60 units and turned at most 4 degrees per frame, starts a candidate; it is logged when the next samples stay under
0.75x / over 1.33x of the level before for 8 samples (flashes don't hold) without a camera cut; not in the first 120 samples (~2 s) of an
eligible stretch; at most one per 10 s, 30 per run. Only in gameplay (gamestate::InGameplay, not loading / paused /
camera editor freeze / F2 / photo mode, the
rendered camera known). fixes/envvolume notes every ambient volume draw with the camera inside its box (with the fix
on or off) and the draws it changed; the line lists the boxes of the step's frame (and the frame before when they
differ). The last 5 go to summary.txt ("Screen darkening events"); the Perf line has the check's CPU per frame and
the GPU line `brightness check`.

**Steps while turning and dark states.** The detector also reads the 32x18 tiles (Sample::tiles, filled
from the same read-back) and: (1) a step whose camera turned over 4 but at most 15 degrees per frame (moved at most 60
units) counts when, at the shift of the old picture that matches the new one best (least spread of the tiles' log
ratios; searched up to 0.6 tiles per degree turned + 1, at most 12 x 9 tiles), at least 80 % of the compared tiles
(old tile >= 4, at least 120 compared) went darker than 0.75x (brighter than 1.33x): a turn slides the picture (the
matching shift shows no change), a lighting switch changes every tile; the hold then allows turns up to 15 degrees per
frame. (2) A dark state: a running level (moving average over ~480 samples, from the end of the settle time, frozen
while dark) and a sample under 0.4x of it starts one; logged ("stayed dark") when it lasts 180 samples with the camera
within 400 units of where it started; over at 0.55x or when the camera leaves (then the level restarts there); not
when a darker step already logged it. Every line has the turn per frame (yaw / pitch) and the tile share with its
shift.

**The shaded half.** A lighting switch can leave the sunlit rock and the sky as they are, so the whole picture stays
above the 0.6x step and under the 80 %-of-tiles share. Each sample therefore also has
`shade`, the mean of the darker half of its 576 tiles (`SetShade`, the median tile as the cut), and a fourth check
(`kShaded`): with the whole picture not stepping and the camera still (60 units, 4 degrees a frame), the shade steps
under 0.7x / over 1/0.7 of the frame one or two before (both over 3), at least 60 % of the old picture's shaded tiles
(at least 100 compared, at the best-matching shift) changed by 20 %+ the same way, and it holds beyond 0.8x / 1.25x
for 8 samples with the camera still. Logged as `Darkening: the picture's shaded half went darker 33.0 -> 19.8 (x0.60)
... (whole picture 53 -> 42) ...; 100% of 288 shaded tiles darker by 20%+ ...`. Unit tests: the step at 0.6x while

**Flash rule and the smaller shaded step.** Earth's lightning (Z3_Earth_07, x1.8-2.7 for ~0.2-1 s) outlasts the 8-sample
hold, and the Tree switch (shaded half x0.77 / x0.81) is under the step thresholds above. So:
(1) flash rule: a candidate that held kHoldSamples is logged only when it still holds kFlashSec (1.25 s) after it
began; coming back before that = a flash, dropped. A camera cut or a menu after the 8 samples logs it at once (can't
wait out the time on a new view). The step's new level must also be beyond the hold ratio against the level kFlashSec
before it (a ring of the last 256 levels), so the end of a flash (back to the level before it) isn't a step either.
(2) the smaller shaded step (`Event::wide`): shade under 0.85x / over 1/0.85 in one or two frames, the camera still,
at least 75 % of the shaded tiles 8 %+ changed the same way at the best shift, held beyond 0.9x / 1.11x.
The log line lists the ambient volume boxes of the step's own frame (the step is confirmed 1.25 s later) and the tile
step used; the smaller step adds "the smaller step: most shaded tiles together". Turning the volume fix on while the
frame is dark logs one `brighter` step when it first engages. Open: with the volume fix on, one darker step was logged on
foot at the crag (42.5 -> 22.1, camera 15307,-705,13030, yaw -19, pitch 17) and not seen again on the repeat.

**Not every line is a light.** In DLC2_Rm10 (6976,-1664,195), between the pillars at the top of the stairs, a camera turn logs steps of x1.8 to x2 at yaw
126 and -126. Pictures around the step: the game's camera moves past the pillar in one go (57 to 59 units between two pictures half a degree
apart), so a dark pillar that filled a third of the picture is gone; the light on the walls is the same before and after. One zone was active
over the whole turn. The line itself said "camera moved 2 units": the camera is read at the present, up to two frames ahead of the
picture on screen. Since then a step within three samples after a camera jump (30 units or more in one frame and over four times the frame
before, `Snapped`) is left out. Checked at that place: the picture jumps twice in a turn as before, no line.

## Camera

### How the camera turn speed works

`src/fixes/turnspeed.cpp`, numbers in `src/turnspeedlogic.h` (unit tested). The walking and riding camera (read at 0x14017C2AB) and the wall climb camera
(0x1401E2389) get the look axes from 0x14014DB50. A stick goes through 0x14014D4A4: after the dead zone the camera turns at 150 x |x| degrees a second
(tilt 120 y |y|), so half a stick is a quarter of the speed, eased by 900 a second. The mouse turns it by counts / 7. Nothing in
there reads an option: Aim Sensitivity is used by the aim camera only (0x1401C7DC4). The setting scales the stick by its root and the step's time by
itself, which gives the game's own motion that many times as fast, and the mouse counts of these two cameras.

The stick step is hooked in the middle (registers restored): the climb camera goes on using rdx and r9 after the call, and with an ordinary
inline hook its camera stood still. Measured at 60 fps, 1x / 2x / 3x: full stick on foot 120 / 240 / 359 degrees a second, riding
120 / 240 / 364, climbing (0.7 of the stick) 35 / 69 / 103, 400 mouse counts 60 / 120 / 181 degrees; aiming the same at all of them. On a construct the game uses the aim
camera all the time, so nothing changes there either (about 247 degrees a second at every setting). Locked on, the camera stays on the enemy.

### How the camera editor works

`src/menu/cameditor.cpp`, drawn by the F2 menu's ImGui overlay. Opening sets a request; the overlay's Present tick then
closes the F2 menu and gets the game back to gameplay; once it has been there for a quarter of a second the panel opens
(logged as `CameraEditor: ...`). Direct closing (`src/menu/menuclose.h` / `src/menucloselogic.h`, shared with
"Appearance...", each with its own Closer; always on, an in-game check switches it off for its Esc-way reference): the
menus get the Back their own Esc runs, called in the movies on the game thread with no key event (`gfx::SendKeyUp`:
`_root.handleInput` with a `keyUp` details object made from an empty movie clip; the Mod Settings page (Options movie)
gets code 27 `DSConst.KEYBOARD_ESCAPE`, which plays its sound and calls `A parent onExit`; the pause list
(genericselection) code 8 `DSNavigationCode.CANCEL`, which calls `A parent returnCancel`). The pause list that the game
brings back after the page is hidden (`_root._visible = false`, from its first draw, a young movie told by its `_url`)
for the whole closing (set again at every draw: the game shows the control again after setting the list up) and shown
again if it outlives it. The list's Back waits for its intro to end (`_root.g_AllowSound`, set by `OnPageLoop`): a
Cancel during the intro resumed the game but left the list on screen with no gameplay HUD. The Back calls wait until
Enter / Space / left mouse / pad A are up (CLIK's `Button.handleInput` clicks on any Enter `keyUp`, so a release
reaching the pause list would choose its highlighted row), the F2 menu is closed and no DS2Fix input block is held
(native.cpp drops `returnCancel` then); each is retried after a second if its menu stays. If neither the page nor a
pause list is seen for 1.5 s (2 s after the request) while the game is still paused, Esc taps take over (the old way).
With the switch off: Esc taps once a second as a player would (Back on the page, then resume; at most 5 taps in 12 s),
which showed the pause menu (with its intro) for about a second. Each user has a `menuclose::Closer` (Arm at the click,
Begin when the request is taken, Step every frame, End when back in gameplay or given up); one closes directly at a time
(`menuclose::Owner`; a second one meanwhile gets the Esc presses). "Appearance..." (fixes/appearancemenu.cpp, game
thread) ends it once back in gameplay, before it presses the Chronicle Menu key. Values are applied live without the
ini: `fov::SetScaleLive` and `camera::SetLive` change what the existing hooks use, so the camera reacts exactly as it
does with those settings (distance through the camera state, height / side offset through the rendered camera matrix).
The orbit preview turns only the rendered copy of the camera matrix around the platform camera's focus point (Death),
like the height / side offset, so the game's camera never moves. The HUD is hidden through the HUD module's hide flag,
and the freeze holds one pause count of DS2Fix's own (as the pause menu does), given back when the editor closes or a
loading screen starts. Save writes each value whose text differs from the ini through the settings registry (as the
menus do); Cancel puts the opened values back exactly. Input to the game stays blocked until Esc / Enter are released,
and their release is hidden from the game.

Screenshots with the panel go to `DS2Fix_camedtest_captures\`, the result to `DS2Fix.log` (`Check: RESULT
PASS|FAIL|SKIP`). `delay=<s>` waits longer before starting. It needs Death on open ground with no wall right behind the
camera. See an in-game check.

### How aim higher works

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
`src/aimpitchlogic.h` (unit tested). Always on at 80 degrees; the aim pitch probe can switch it.

### How the lift, horse aim and arena fixes work

- **Lifts** (`src/fixes/camera.cpp` "Moving platforms", decision in `src/liftlogic.h`, unit tested): the on-foot camera
  is carried with Death's moving ground object (the character physics' contact under his feet). Rail cameras
  (`TrackCameraState`, elevator rides) get no height / side offset. Always on (dev `sw=liftride=0` for comparisons).
  Ground detection: the game's own ground record (physics component +0xA0, set in the contact handler 0x140735A9C) only
  takes actors of type vtbl[0x258] == 0x40 whose normal points against the caller's cast direction; on the Z2_MD3 room
  10 lift it never fired. The hook (`camera.groundContact`) takes any actor contact with a nearly vertical normal (|z|
  >= 0.75; the log line `Camera: Death stands on <class> (body kind, normal z ...)` shows it, once per object). Adding
  the platform's step to the camera overshoots, as the game's follow and clamp move the camera too, so `liftlogic::Hold`
  sets the camera and look-at back to Death's height plus their offsets from before the lift moved (history ring, rate
  limited) before the game's step.
- **Aiming on Despair** (`camera.cpp` "Aim on the horse", `src/horseaimlogic.h`, unit tested): the horse aims with the
  same `TargetCameraState` as on foot. Centred behind Death (the on-foot aim view: no side offset) the reticle's aim ray
  ran through Death into the horse, so while the gear owner's mounted flag is set (`gearscroll::Riding()`) the game's
  side / up offset stays (`ruintargetcamerastate`: side 60, up 0; the ray runs that far beside Death at any distance).
  The zoom and FOV change are left out like on foot: the aim camera's distance and FOV are the riding camera's just
  before the aim (the game's aim camera: 150 / 55); focus height and pitch limits are the game's, no aim higher.
- **Riding a construct** (#7; `camera.cpp` AimBlendDetour, `appearance.cpp` ConstructPlayer, `sacrificescript.cpp`
  Poll, `cheats.cpp` top-up): while the construct's arm aims, the game's getPlayer returns the construct
  (`construct_ridable/construct_ridable`, class chain `Construct_Player`, `Mount`, `Player`), not Death; the gear
  owner's mounted flag stays off. An aim state whose player's class name has "construct" is left to the game.
  Walking the construct as Death faults (access violation at exe+0xfc40c). Appearance, the Sacrifice watcher and the god
  mode top-up therefore skip a construct player.
- **Arena fights after the last wave** (`src/fixes/arena.cpp`, `arenalogic::PointSet`, unit tested): the game empties a
  `SpawnMonsterEventModule`'s spawn point list right after its last spawn (0x1406B47D1, after output 2 "Done Spawning"),
  and the fight's area came from that list, so a stuck last enemy was never brought back. The spawn-step hook now reads
  the list before every step and the fight keeps every point it saw.

### How the black bars work

`src/fixes/blackbars.cpp`, layout in `src/patches.h` (`kBarsDrawCinematic`). The bars are neither a HUD movie nor a narrower viewport: the gameplay camera (StateCamera, World +0x1D8) keeps two bar sets and draws them itself, as two black rectangles over the finished 3D picture in its overlay draw (vtable +0x70). Each set is 0x14 bytes: flag, amount (0..1), size, rate, and the bar height the draw keeps. The cinematic set (+0x70, size 1.0, 1.5 per second) is switched on by in-engine scenes whose director has ShowBars and by AnimCameraState descs with ShowCinematicBars (finishers, some interactions); its flag is also what the script function `isPlayingCinematic` reads. The lock-on set (+0x84, size 0.4, 4-5 per second) is switched by FocusCameraState (and ForcedFocusCameraState) as the lock-on camera starts and ends. StateCamera::Update moves each amount toward its flag; the draw (0x1402D9D70) computes the height (`blackbarslogic::BarHeight`: a 2.35:1 crop, 16:9 on screens narrower than 1.7:1, none on 21:9 and wider) and draws with alpha = amount. No projection, FOV or viewport depends on the bars, so the picture under them is always rendered in full. The only other reader of a kept height is the lock-on camera's on-screen check (0x140290710), which keeps the target out from under the bars.

With `[Camera] NoLockOnBars` / `NoCutsceneBars` on, a mid hook at the set-up of that set's draw call skips the call and
sets the kept height to 0 (so the on-screen check uses the whole screen). Flags, amounts, `isPlayingCinematic` and the
HUD hiding in scenes stay the game's. Pre-rendered Bink videos are not touched.

### How photo mode hides Death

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
into the world stay.

The pause menu photo mode opens again on leaving is built (ShowDialog) a few ms before photo mode sees the game paused
and goes back to idle; `photomode::Available()` counts that reopen state as idle (`photomodelogic.h`, unit tested), so
that menu has its Photo mode row too (it was the one menu without it).

## Movement and combat

### How smooth keyboard movement works

The player controller's update (`0x1402D3A28`) asks its active input map for the move stick (vtable slot `0x70`), then
applies a 0.35 radial dead zone and turns it into a camera-relative move. With a controller that is the pad map, which
reads the left stick. With keyboard and mouse it is the keyboard input map's `GetMoveStick` (`0x14016B66C`), which
builds a digital stick from the bound keys: x = Move Right - Move Left, y = Move Back - Move Forward, each -1, 0 or +1.
DS2Fix hooks that function and, only when it is called from the player controller, turns the direction it returns toward
the keys' direction at the turn speed (keeping the keys' length), in `src/smoothmove.h` (unit tested). Releasing the
keys returns zero at once; turns of 135 degrees or more are not eased. An in-game check (an in-game check flag file)
presses W, W+D, D, W, S with the setting off and on and logs the direction the game gets over time.

### Deathgrip swing points at low frame rates

Player report: at 20-40 fps "as soon as I try to swing, Death either does a wall run or swings backwards or to the side,
never forward". Result of eight passes: the swing itself doesn't depend on the frame rate. Two real low-frame-rate
effects were found and fixed: short presses dropped between two input reads, and a hook's release window stepped over in
one frame. The wall runs were not reproduced.

How a swing works (static, Steam exe, and `scripts.obsp` state data). The "swing points" are the Deathgrip hooks placed
in the levels as `z*_trv_gh_nub_c` (ceiling hooks, e.g. the chain in Z2_OS_RN02a); `_nub` / `_nub_d` are wall hooks.
The swing point classes `gear_ghosthook/ghosthookpoint_swing` / `_mosswing` (visual GH_Swing, SwingPhantom) are placed
nowhere, and the grab states' `OnSwing` (state 5004) names no state: the old swing is unused. The chain is all state
machine data (Death's GhostHook / Traversal state lists):
- gear button with a target (gear target record +0x4A0, type 7 for a hook): `GhostHook - Grab` / `Grab Air`
  (PlayerGhostHookGrab, vtable 0x1415D5670: update 0x1406FE818, transitions 0x1406FEAEC) turn Death to the hook, then
  `OnZip` -> `GhostHook - Zip` (PlayerGhostHookZip, vtable 0x141585800: enter 0x140639C94, update 0x14063A17C sets the
  velocity to the target direction times the zip speed each frame, its slot 0x98 0x14063A4D0 measures the speed
  actually moved (distance / dt), slot 0xF8 0x14063A590 decides arrival by target type: type 3 within 60 units or
  passed, type 4 the creature's radius + 30, else 5 units or a stall);
- during the zip the transition `--(OnBeamNub)` (TraversalConditional, evaluate 0x1404BA358: an overlap sphere of
  radius 25, 10 units ahead of Death, against traversal type 69 phantoms) leads to `Traversal BeamNub - ZipSwitch`:
  `--(OnBeamNubCeiling)` (the same sphere, hit normal facing down, dot > 0.7) -> `Traversal BeamNub Grab Ceiling`, any
  other hook -> `Traversal BeamNub Grab From WallRunV` -> `Traversal WallRunV` (a wall hook ends in a wall run by
  design); a zip that ends without a hook -> `Jump - Double - No Speed`;
- `Grab Ceiling` -> `Traversal BeamNub - CeilingJump` (PlayerJumpDesc: Impulse 375, JumpImpulse 350, MoveControl
  false, FaceOnStart 1: Death faces the stick direction, which is camera-relative, when the jump starts; with the
  stick free he keeps the zip's heading, i.e. along the chain). The next hook is grabbed by pressing the gear button
  during the jump (the press is kept until the next hook is in reach).

What the measurements showed (keyboard, mouse and virtual pad; 60, 30, 20 fps, 20 / 40 alternating, frames of 100-500
ms):
- The same state chain, the same grabs and nearly the same path at every cap. The engine clamps dt to 0.1 s, so a hitch
  of any length is one 0.1 s step. The zip runs at a constant ~1100 units/s.
- The only integration effect is gravity's Euler step: a running jump at 20 fps peaks 6 units lower than at 60 (53
  against 59) and lands 8 units shorter; a long swing is 16-21 units lower at 1-1.5 s.
- Jumps go where the stick points relative to the camera, at any frame rate: with the camera off the chain, or behind
  Death, he jumps sideways or backwards. A wall hook ends in a wall run by design, and the jump off a pillar with the
  stick free is `PoleClimb JumpBack`, back the way he came (see the pole jump help below).
- Pressing the gear button in the jump with no hook in reach starts `GhostHook - Grab Air`, which stops Death in the air,
  then `Grab Air Miss` and a straight fall, at every cap.
- Death has no glide, long jump or on-foot double jump.
- Reach (`player.getActiveGear()` -> `death_ghosthook`'s PlayerGearGhostHookDesc): MaxHookDistance 600,
    MinHookDistance 10, MaxHookAngle 20, MaxHookGrabDistance 600, MaxHookGrabAngle 180, ZipMaxAllowedAngle 20,
    SwingMaxAllowedAngle 35, SwingAngleMinDistance 300, SwingLength 350, ExtendSpeed 10000, GenericGrabSpeed 3000.
    The targeting pass (0x14044AC5C, static): a sphere query of radius desc +0x494 around Death; a hook is dropped
    when closer than +0x49c, farther than its own scale (hook desc +0x34) x +0x494, or more than +0x4a8 degrees off
    Death's heading (character GetHeading, vtable +0x268, not the camera), or off screen (0x140441270 against the
    view); the rest are scored by angle, distance and height. Nothing per frame or per dt in it. (The Rm10 ledge miss
- **Ceiling or wall: decided by the hook, not by the approach.** The OnBeamNub / OnBeamNubCeiling conditional
  (0x1404BA358) runs the overlap (0x140694478: sphere radius conditional +0x34 at the point 10 units ahead), keeps the
  first phantom of the wanted traversal type (+0x20), stores it on the character (+0xDC8 / +0xDD0 / +0xDD8) and then,
  for the ceiling / wall variants (+0x24 = 1 / 2), reads the hook phantom's own world transform (0x14014E710 on
  phantom +0x60) and tests -axis.z > 0.7 (0x1404BA766..0x1404BA794: constants -0, -0, 1 and 0.7): the hook's axis
  pointing down = ceiling. No contact normal and nothing from the approach, the frame step or Death's position enters
  it, so a ceiling hook cannot turn into a wall run because of a big step: the same hook always gives the same
  branch. (Ceiling hooks are placed with rotation (0, 90, x): the axis points down; wall hooks (0, 0, yaw): flat.)
  The state data (scripts.obsp) lists the zip's transitions as `--(OnBeamNubCeiling)` (its parameter is named
  `Orientation`), `--(OnBeamNub)-(OnWallRunL)` / `-(OnWallRunR)` (a WallRunConditional picks the side of a horizontal
  wall run at a wall hook), `--(OnBeamNubLeft)` and `--(OnBeamNub From WallRunV)`: every wall run that follows a zip
  starts at a wall hook (the CeilingJump's own transitions were not traced; no try ever left it into a wall run).
- Wall hooks (`z*_trv_gh_nub`, `_nub_d`) are no Deathgrip target from the ground or a fall; they are taken during a
  vertical wall run, by themselves, without a button.
- Test pitfalls: a teleport while Death is in a hook, jump or pole state keeps that state's direction (he turns ~160
  degrees and misses, or hangs in `Traversal PoleClimb Idle` deaf to Jump); let him stand still first (`rest=`). The
  game looks for pads only at startup (0x140744D25), so a virtual pad must be plugged in before that (an in-game
  check::InstallEarly`).
- Not covered: a jump to a ledge grab, a long horizontal wall run, a real pad.

#### Traversal checks and the frame step

**Static audit** (Steam exe). The state classes were mapped from their class-id getters (vtable slot 0x08): PlayerClimb
0x141570B30, PlayerTraversalWallRun 0x141592160, PlayerTraversalLedgeGrab 0x1414EE100, PlayerTraversalGrab
0x141591100, PlayerJump 0x1415A2F48, PlayerFall 0x1414E37A8, PlayerLand 0x141523400, PlayerMove 0x1414B0C20,
PlayerGhostHookZip 0x141585800 (slots: 0x70 enter, 0x88 pre-update, 0x90 update(dt), 0x98 post-update, 0xF8
transitions); conditionals evaluate at slot 0x60 (TraversalConditional vtable 0x14150CE30, WallRunConditional
0x14150CFE0, ...). The float compares in those functions and their callees with at most 3 callers were listed and the
ones against constants or parameters read in context.
Death has no glide, long jump or on-foot double jump (`Jump - Double Jump` transitions belong to the zip and the rope
crawl; a second Jump press in the air does nothing at any cap); jumps and falls are PlayerJump / PlayerFall states run
by the shared PlayerState update 0x1406195E8 (the velocity goes to the character proxy, which moves with collision).

| What | Where | Compared | Scales with dt? | Bigger frame step (low FPS) |
|---|---|---|---|---|
| Climb stuck check | 0x14060B0DC (PlayerClimb update 0x140609F84) | distance moved this frame^2 < 1.5, 11 frames in a row locks the direction | no (per frame) | more lenient; the bug is at high FPS (#32/#33, fixed) |
| Move stuck check (walk, fall, jump, land, ledge) | 0x14061A0A0 (slot 0x98) | distance moved this frame^2 < 0.1, 11 frames | no | more lenient (fixed above 60 FPS) |
| Grab zones: hooks, ledges, poles, beams (TraversalConditional) | evaluate 0x1404BA358, overlap 0x140694478 | one sphere (radius cond +0x34, 25 for the hooks) at a fixed offset from Death (+0x28..+0x30, 10 ahead) each frame, first phantom of the wanted type (+0x20); not swept | the zone doesn't, the step does | can step over a zone thinner than the step: a 0.1 s step of a 1100 u/s zip is 110 units; measured hook grabs 90-217 units before the hook, the pole catch at 20 fps and with a 500 ms frame: no miss seen |
| Wall to run on (WallRunConditional) | evaluate 0x1404B9DD4 (query 0x140695C54 layer 0x16, hit filter 0x1404B9B78, 5-unit probe 0x1404B9AD0) | per-frame sphere at an offset point; hit normal z in -0.05..0.25 (a steep face), angle between Death and the wall in [cond +0x30, +0x34]; hits on objects of one class are also checked (+0x8C >= 0.5, +0x53 != 7; likely the CanSupportWallRun actors, not traced) | point sampled | entry spot measured the same at every cap (y -1523) |
| Wall run turn blend | WallRun update 0x1406570FC (0x14065777A) | dot(wall direction now, last frame's) < 0.9961 (~5 degrees) -> character vtable +0x3E8 with 0.1 | no | fires more often (a 0.1 s blend, cosmetic) |
| Wall run start side | WallRun enter 0x140656B94 | heading vs wall normal +-90 | n/a (once) | none |
| Ledge hand check | LedgeGrab update 0x140458BE4 (0x1404598CA) | each hand / foot node vs its grab point > 15 units (225 squared) clears +0x182 | positions, not steps | none found |
| Ledge enter | 0x140458360 | heading difference vs +-20 degrees | once | none |
| Zip arrival | slot 0xF8 0x14063A590, speed slot 0x98 0x14063A4D0 | measured speed (distance / dt) < 0.75 x zip speed = done; target type 3 within 60 or passed, type 4 radius + 30, others 5 units or the stall | yes (speed) | none (the 5 units can't be hit with 55-unit steps; the stall / pass branches end the zip) |
| Jump / fall "hanging in the air" | 0x1406808B8 (jump slot 0x88), 0x14043E080 (fall) | vertical speed dz / dt below desc +0x560 for 0.25 s (time summed from dt) | yes | none |
| JumpApexConditional / PlayerVelocityConditional / CharacterMoveBlockedConditional | 0x140362BE8 / 0x14036327C / 0x1403636F4 | velocities (+0x474, +0x90..) against their parameters | yes (velocities) | none (only the frame the apex is seen moves) |
| DistanceToLedgeEdgeConditional | 0x1404BAE14 | stored hand distance (+0x1C0) vs parameter | positions | none |
| Gravity | 0x14051E4FC | v -= gravity x scale x dt, then the move by v x dt (semi-implicit Euler) | yes, with a step error | the apex is lower by about v0 x dt / 2: measured above |

#### Short presses

The game reads its input once per frame (the pad with
one XInputGetState call, keyboard and mouse folded into a held state), so a press made and let go between two frame
starts is dropped. At 20 fps that is about half of the quick taps (20-35 ms), and in a frame spike (100-150 ms) an
ordinary 80-120 ms press. In a swing a dropped press means no `Grab Air`: Death flies on and falls.
The keyboard device keeps a state byte per key (0x140752060: `+0x28[vk]`, an event 3 / 4 queued at +0x228 on a change),
and the game acts on the state once per frame. A press seen in one frame only is enough: the zip needs no held button.

Fix (`src/inputlatchlogic.h`, input.cpp "Short presses", always on; dev
  `sw=shortpresses=0` switches it off for comparisons): a press that starts and ends between two of the game's reads is kept for one frame.
  Raw Input: a release that arrives in the frame of its press (frame counter `framelimiter::Frame()`; auto-repeat
  keeps the first press's frame) is taken out of the event (keyboard Message 0, which the key handler skips; the
  mouse button's up bit cleared) and posted back to the game window as a WM_INPUT with a made-up handle (tag
  0x1A7C...) once the frame counter has moved on (or after 150 ms), answered by the GetRawInputData hook from a small
  list without running DS2Fix's filters again (they saw it the first time); DefWindowProcA never sees the handle.
  Pad: a thread polls the slots the game reads (every 4 ms, only slots the game read successfully within 1 s) and
  notes buttons / triggers (over 30) that went down after the game's last read; the game's next read gets them as down
  once. A held button, a press the game already saw and every later release keep their timing.
  Measured with the latch off / on at 20 fps: pad 20 ms taps 3 / 6 -> 6 / 6 acted on; middle click 10 / 20 / 35 ms 1 / 5 / 3
  -> 6 / 6 / 6 of 6; Space 10 / 20 ms 2 / 1 -> 6 / 6. Longer presses are unchanged.

#### The hook's release window

Seen with frame spikes: Death stays in `Traversal BeamNub Grab Ceiling` for its whole 2.3 s animation instead of being
released into the `CeilingJump` (normally 0.45 s after the grab), then `Pushoff FaceAway` turns him round and he falls
backwards.
- Cause: the release is a transition
  with an input window. A window (CharTransitionDesc InputWindowID) has a transition frame +0x20, start +0x24, end
  +0x2C and fire frame +0x30, in 30 fps frames. The conditional update (0x14035F864) evaluates the condition until it
  is true inside [start, end] (+0x11 "seen", 0x14035F97C..0x14035F9B3); once seen it counts as true without
  evaluating while the state animation's time is at most the fire frame (0x14035F93B..0x14035F95C), and the
  transition's evaluate (0x14035FB70) takes it only in a frame whose time is at least the transition frame. So a seen
  transition fires only in a frame whose time falls in [transition, fire]; past the fire frame the update evaluates
  again, fails the window check and the transition is gone. `Traversal BeamNub Grab Ceiling` has two windowed
  transitions: 0 = the `CeilingJump` (window 0..15, seen in the grab's first frame, fires in frames 13..15 =
  0.433-0.5 s) and 1 = `Traversal Fall From Nub Ceiling Dismount` (window 14..15, a fallback that normally never
  comes: transition 0 fires first). A frame longer than 0.067 s that starts before 0.433 s and ends after 0.5 s loses
  both, and the grab runs to its animation end (`OnActionComplete`, PlayerTraversalGrab transitions 0x140655C44: time
  >= length -> desc +0x78 = `Traversal Fall`), then `Pushoff FaceAway`. A steady 10 fps lands on 0.5 exactly (no
  hang, 0 of 3); a steady 12 fps steps 0.419 -> 0.502 (hangs 2 of 3, 1 of 3); spikes of 100 ms or more (dt clamped to
  0.1) do it whenever they fall there. Other states use the same windows (combos, other traversal): the fix covers
  all of them.
- Just accepting a window that was stepped over in one frame is not enough: it lets the fallback (transition 1) through
  and Death drops off the hook.
- Fix (`src/fixes/animwindow.cpp`, decision in `src/animwindowlogic.h`, unit tested): two mid hooks
  in the conditional update. `animwindow.windowCheck` (0x14035F97C) notes each windowed conditional's animation time;
  `animwindow.fireCheck` (0x14035F946, the fire check of a seen conditional) compares this frame's time with the last
  frame's: stepped from before the transition frame to past the fire frame inside one frame -> the game is shown the
  fire frame's time, keeps the transition true and takes it in this frame (one frame later than a smooth frame rate
  would). Nothing changes for a frame that lands in the range. Dev toolkit `animwindow=0|1`, log `AnimWindow: transition
  frames 13..15 (window 0..15) of ... stepped
  over in one frame (time 0.501, dt 0.100): taken|lost (switch off)` (first 40).
- With the fix, 0 hangs in 43 grabs with spikes or a steady 12 fps; without it 3 of 7 and 1 of 3.

### How the pole jump help works

`src/fixes/polejump.cpp`, decision in `src/polejumplogic.h` (unit tested, tests/test_polejump.cpp). What the game does
(static, Steam v1.0 exe): on a pole (Traversal PoleClimb, vertical pillars
and chains) the only jump off is `--(OnPoleClimb)-(JumpBack)`: DirectionalStickConditional (vtable 0x14148EED8,
evaluate 0x1403602F0) direction 5 = the controller's stick quadrant (its input state +0x110) is 3, the stick's
camera-relative world direction 135..225 degrees from Death's facing, i.e. away from the pole, with the stick past the
0.75 dead zone (+0x2C), plus Jump. The pole update (0x140653230, the vtable entry at 0x141590448) reads the character's
copy of the state (+0xA00 x, +0xA04 y) in the same frame: |y| > 0.5 climbs (byte +0x105 = 1 / 2 and the move along the
pole), |x| > 0.9 moves around the pole (bytes 4..7 after a sweep test, which `PoleClimbTransStateConditional` matches
for the side jumps SwingLeft / SwingRight = quadrants 2 / 1 + Jump). With the camera along the chain "away" is stick
up, which climbs; Jump with the stick at rest matches no transition at all.

Two mid hooks:
- `polejump.inputBuilt` (0x1402D43DE): the player controller's update (0x1402D3A28) after its input map built this
  frame's controller state at [rbp-0x70] (+0 / +4 dead-zoned stick, +8 / +0xC the map's stick, +0x14 its length,
  +0x82 jump down, +0x110 quadrant) and after the press suppression counter (+0x988). The camera basis the stick was
  turned with is still on the stack: [rbp-0x90] right, [rbp-0x80] forward (both horizontal, unit; world = x * right +
  y * forward); Death = [rsi+0x10], his facing vector +0x510 (the quadrant's reference); the previous state
  [rsi+0x40]. `polejumplogic::Step` runs here: "on a pole" = the pole update ran for this Death in the previous
  controller frame; a Jump press there opens a 0.25 s window. B: a press with the stick at rest (dead-zoned length
  below 0.2) writes the stick that points behind Death into +0 / +4 / +8 / +0xC, length 1 and quadrant 3, every frame
  while Jump stays held in the window and the stick stays at rest. With the stick at rest the game skips its camera
  basis (the dead zone branch at 0x1402D3F4E jumps past it and sets quadrant 4 = none; the stack slots hold stale
  values), so the fed stick is turned with the rendered camera's axes (`camera::RenderedAxes`, made horizontal):
  `AwayStick`: x = dot(-facing, right), y = dot(-facing, back), unit length (stick y = -1 is forward, as W). A: in the window, a frame whose quadrant is 3 (the real stick away, or the fed
  one) is marked.
- `polejump.poleStick` (0x140653317): the pole update right after it loaded the stick (xmm11 = y, xmm1 = x;
  rbx = character): in a marked frame A reads y as 0 (B's fed stick hides both), so no climb starts and the game's
  JumpBack fires. x stays with A, so a lean keeps its own Jump move (below).
  Every other direction is left alone (the side jumps need quadrants 1 / 2), and nothing happens without a fresh Jump
  press, so stick-only climbing and the game's stick + Jump moves are unchanged.
Keyboard and controller share the controller state (the keyboard map's GetMoveStick fills +8 / +0xC like the pad's
stick), so both get the help. Dev toolkit `polejump=<A><B>` (e.g. `polejump=00`); log lines `PoleJump: ...` (first 40
presses).

- **Why A leaves x alone**: the wall run off a pole beside a wall is the game's lean: sideways stick over 0.9 in the pole
  update gives `Traversal PoleClimb LeanLeft / LeanRight`, and Jump from the lean gives `Traversal WallRunL / WallRunR
  From Pole Start` (the intro's Z0_CF_Rm04 pillar, where stick left = quadrant 3 = away). v0.7.2 zeroed x as well, so the
  lean fell back to `Idle` and the intro couldn't be finished.
- **Why A only acts for a stick that left rest in the press frame or after it** (`kLead` = 0; dev `polejump=<AB>/<ms>` sets
  another lead): one frame of stick already starts the climb, and JumpBack is not reachable from a climb. With a longer
  lead the climb was blocked for 0.25 s and no jump came (a stutter).
- Not covered: Steam Input, chains (only pillars were tried), frame rates under 60 for the lead rule.

### Deathgrip on creatures

The game's only Deathgrip marker outside aiming is the GhostHookPoint effect, spawned by the scripts of grab points
(traversal nubs, flip walls, heartstones, Dead Lord / Archon / Construct boss weak points). Creatures get none. The
Deathgrip gear keeps a target record (+0x490..+0x528: type +0x4A0, target-valid flag +0x520, objects at +0x4B0 /
+0x4B8); the game's GhostHookConditional pulls only when both type and valid are set. an in-game check logs that record,
the interact prompt and the aim reticle state. On the Swarm's phantoms (swarm/swarm, body PhantomBody) the record is
type 4 with valid always 0, also while aiming with Deathgrip (record type 0 then, reticle state flickering 1 / 3), and
no pull happens. The Swarm is not among the creatures with a "grabbed by Deathgrip" state (MonsterGhostHookGrab in
scripts.obsp: constructs, skeletons, makers, human ghosts, vengeful spirits, ...), so the game sees the phantom as a
candidate but never validates it: vanilla behaviour; DS2Fix doesn't touch Deathgrip targeting.

Only two places run the targeting pass (0x14044AC5C): GhostHookConditional (the contextual Deathgrip of any gear, with
its condition's flag +0x30) and the Deathgrip state's enter (0x140454210, flag 0: the active gear's own Deathgrip).
The conditional needs type and valid; a creature candidate leaves valid clear. So with Soul Splitter selected over
Deathgrip next to a large enemy (Samael's arena Z4_LD_08Pst: the log never said "Deathgrip target
in reach") DS2Fix took the click for Soul Splitter although the gear under it would have pulled. Now
`splitterclick::EnemyTarget`: Deathgrip under Soul Splitter (the real active gear's radial slot) and a record type
with valid clear give the click to the game (`kEnemyTarget`; always on, dev `sw=enemywins=0` for
comparisons: at the Z2_MD2_Rm14 mummies on = `GhostHook - Grab`, off = split with the same type 4 record). GearScroll logs the record (type, valid, Deathgrip under it) on every change while Soul Splitter is selected.
At Samael the record is type 4, valid 0 too. It fills only while the camera faces him within Deathgrip's reach (the
targeting pass looks along the camera) and clears within ~0.5 s when it turns away. A press on that record runs
`GhostHook - Grab` -> `GhostHook - Zip`, so a creature without a "grabbed" state is still pulled to. The Swarm itself was
not tried.
Trade-off: with Deathgrip under Soul Splitter, the camera on any enemy in reach gives the click to Deathgrip, so a
split then needs the camera off the enemy (or another gear under Soul Splitter).

### How Teleport Slash picks its target (src/fixes/tpslash.cpp)

Static research. The skill is the script class
`death/skill_teleport_slash` (scripts.obsp, package @0x80009D; method names and bytecode strings read around it):

- **onUse** takes `getOwner().getCurrentTargetActor()` and dashes to it at once if `isValidTarget(t)` (the script's
  `getDashPositionForTarget` found a spot: line of sight, `pathExists`; and `!t.isDead()`), `getTargetScore(t) > 5`
  and `-50 < t.z - death.z < 50` (bytecode: int literals 5, 50, -50; op 0x14 = `>`, 0x13 = `<`, 0x0D = and).
- **getCurrentTargetActor** (native 0x14043EC00 -> Character 0x1404A3B88): `[this+0xAAC] ? [this+0xAB0] :
  [this+0xC30]`. +0xAAC / +0xAB0 are the lock-on flag and target: the lock-on code (vtable function 0x1401C560C)
  sets them and hands +0xAB0 to the focus reticle's focus begin (call at 0x1401C69CE, the reticle's +0x1C8 that
  `enemyinfo::LockedTarget` reads). +0xC30 is the auto target. So locked on, the first try IS the locked enemy; it
  fails mostly on the 50-unit height test.
- Otherwise it clears `mFoundTargetArr` and plays `mTargetEffect`: an **AOESelectorCEffect** (Radius 1200, Height 60;
  class defaults 150 / 50) with one **EventCEffect** `onTeleportSlashFound`. Its handler appends each target that is a
  `Monster`; a timer then runs **doDelayedDash**: `bestScore = -1`, for each found target `isValidTarget` and
  `score > bestScore` (strict, so the first of equal scores wins), then dashes, or `doNoTargetDash` if none.
- **getTargetScore**: 1000 if the target has no `death/enhancement_teleport_slash_marker` (Duration 3 s, container
  `TeleportSlashMarker`, added to every target the skill hits), else the marker's `Age`; -1 if the target has
  `NoTargetTeleportSlash`. So among enemies not hit in the last 3 s all score 1000 and the search order decides.
- **AOESelectorCEffect** (desc 0x70 bytes, vtable 0x1414CCBA0; +0x10 / +0x18 child effects, +0x54 EffectSource,
  +0x5C Radius, +0x60 Height, +0x64 / +0x68 angle range, +0x6C max targets 20). Apply = vtable +0x60, 0x1403FFCB8:
  world query 0x140695DF0 into a stack array, a loop that keeps hostile, in-angle targets in a list ([rbp+0x100]
  pointer, [rbp+0x108] count, object pointers), then for each list entry in order the children run (vtable +0x68);
  with more than the max it picks at random instead.

Fix: a mid hook at 0x14040015E (`kAoeTargetsBuilt`, right after the list is built). For the selector matching
`tpslashlogic::IsTeleportSlashSearch` (1200 / 60 / one child: unique among the game's scripts) while the focus camera
is on and the player's +0xAAC is set, the +0xAB0 target is moved to the front of the list (`MoveToFront`, the rest keep
their order). The script's checks still decide (valid, NoTargetTeleportSlash, the 3 s marker). Logged as `TpSlash:`
(first 40 searches: found count, where the locked target was, whether the reticle's target is the same object).

Shown in game (Z1_OS_RN01A, the stairs at 21590,1415): the locked construct 55-60 units up the stairs, a second one lower and
nearer to the skill's first pick. Fix off: `lock-on target was at index 1 of 2`, Death dashes to the other one (4374 damage) and
the locked one isn't hit. Fix on, same setup: `moved first`, he lands on the locked one. The skill needs Death on the ground and
not reacting to a hit.
Open questions: whether `Age` is seconds (then a recast within 3 s still prefers an unhit enemy, by the skill's
design) and whether bosses (boss reticle) set +0xAAC the same way.

## Soul Splitter

### Soul Splitter on the controller

DS2Fix's gear stepping (then D-pad left / right on the pad by default, hidden from the
game) includes Soul Splitter, which can't be the game's active gear (instant use: the setter uses it on the spot), so
DS2Fix keeps it as its own selection and only its middle click used it. On the pad the gear button is the right
trigger (the pad map, input owner +0x60, vtable 0x1414419F8, builds the gear "down" byte, controller state +0x8D, from
its layout; the game has no other pad layout), and RT went to the game: its gear-button handler is held back while
Soul Splitter is selected (GearButtonDetour answers the state's "no gear" transition), so RT did nothing.

Fix (gearscroll.cpp `OnPadState`, an `input::AddPadStateFilter` on the XInput read): a press of RT (over
`XINPUT_GAMEPAD_TRIGGER_THRESHOLD`) with Soul Splitter selected on the body you control, in gameplay, not riding,
no aim up and `splitterclick::Decide` = take (no carried object, Deathgrip target or state that uses the button) goes
the middle click's way (`g_useQueued`: split, or rejoin when split, after the keyboard move stick's short stop) and
RT reads 0 to the game until it is let go; any other press passes unchanged (`splitterclick::PadStep`, unit tested in
test_splitterclick). Another gear selected, menus, the horse, the aimed gun's fire: RT untouched. Always on (SplitAimTest's pad round
proves it). Clearing the gear down byte in the player's controller state after the build (patches::kPlayerInputBuilt)
instead never saw a press; why wasn't followed up.

**While split, the Deathgrip record decides.** Type 3 (valid 0) fills 0.1-0.5 s after every split (what Deathgrip sees
of the split: the other body / the stone form in view) and clears to 0 at every rejoin. So `splitterclick::EnemyTarget`
reads the player data's split flag (+0xE18 -> +0x11, as photo mode reads it); unsplit, an enemy in reach still gets the
press. While split, the record's target object decides: types 3, 4 and 13 keep it at record +0x10 (the target position
getter 0x140446DA8 asks that object for its position). The soul not in control (the DeathSplitter, player data +0x18,
holds the souls at +0x20 / +0x28) or no object read: rejoin, as above. Anything else (Death's stone body, a creature):
the press goes to the game's Deathgrip (`splitterclick::EnemyTarget` with `SplitTarget`; dev `sw=splitgrip=0` for the
old rule). The record log line names the target (`target the other soul`, `target <script class>`, `(the press goes to
Deathgrip)`). Not found in the code: what the game itself uses to draw the Deathgrip mark (the HUD's key symbol,
HudKeySymbol, is another control: it shows held items such as dungeon keys). Holding B after a pad split is the pad's
Switch Forms (the game's player changes, the camera turns to the other body); the gear owner DS2Fix captures (the last
getActiveGear caller) doesn't change with it. In the regression launch (`splitpad`).

### Soul Splitter and the wheel follow Key Bindings

A player with rebound keys: the ability "ignores the bindings and uses the default scheme". Cause:
DS2Fix's Soul Splitter selection (the wheel steps to it; it can't be the game's active gear) was used only by a
hard-coded middle click. With Use Gear (GAMEPLAY_POWERATTACK, 0x1B) moved to another key, that key went to the game,
whose gear-button handler DS2Fix holds back while Soul Splitter is selected (GearButtonDetour), so it did nothing, while
middle click (now bound to something else, or nothing) split anyway.

GameplayCommandId names, from the table builder 0x1402685F8 (ids in its order): 0 UP .. 3 RIGHT, 4 JUMP, 5 CONTEXT,
6 BLOCK, 7 FOCUS, 8 FOCUS_TOGGLE, 9 WRATH_DISPLAY, 0xA-0xD WRATH_LEFT / UP / DOWN / RIGHT, 0xE SECONDARY_SWITCH,
0xF WATCHER, 0x10 CHRONICLEMENU, 0x11 CHARACTERMENU, 0x12 PRIMARY_ATTACK, 0x13 GEAR_DISPLAY, 0x14 GEAR_LEFT, 0x15
GEAR_UP, 0x16 GEAR_RIGHT, 0x17 AIMMODE, 0x18 YAXIS, 0x19 XAXIS, 0x1A ACTIVATE, 0x1B POWERATTACK (the gear button), 0x1C
HAVOC, 0x1D MOUNT, 0x1E DRAGGABLE_TOGGLE, 0x1F DROPDOWN, 0x20-0x22 FIRE_WEAPON / _SECONDARY / _TERTIARY, 0x23
WALK_TOGGLE, 0x24 / 0x25 GEAR_SCROLLUP / DOWN (Num+ / Num- by default), 0x26 / 0x27 SWIM_UP / DOWN, 0x28 / 0x29
MOVE_FOCUS_RIGHT / LEFT (the wheel), 0x2A-0x2B HOTKEY_CONSUMABLE1-2, 0x2C-0x33 HOTKEY_ABILITY1-8, 0x34-0x37
HOTKEY_GEAR1-4. (Some older probe comments call 0x13 the gun aim.)

Fix (gearscroll.cpp): twice a second the game thread reads the gameplay context's bindings of 0x1B from the live input
map (keybinds::ContextInputs: keys as VK codes, mouse left / right / middle as VK_xBUTTON). The raw mouse filter takes
a press of whichever of the five buttons is bound (no longer always the middle one), a new raw key filter
(input::AddKeyFilter, both added after keycombos' filters so a combo's spare key is seen as the game sees it) takes a
bound key's press (its repeats and release hidden with it; Shift / Ctrl / Alt matched by side). Same rules as the
middle click and RT (splitterclick::EventStep on PadStep, SplitterInputTakeable shared with the pad). Nothing readable
or nothing bound: the middle click, as before. The wheel: DS2Fix's own gear stepping uses the wheel only while its
gameplay commands are just MOVE_FOCUS_RIGHT / LEFT (the default; keybinds::CommandsOn on mouse codes 0x19 / 0x1A,
splitterclick::WheelFree); with another command on it (the game's GEAR_SCROLLUP / DOWN, anything else) the wheel is the
game's. Always on (SplitAimTest's key round proves it). The key and
mouse filter arrays grew to 16 / 8 (the mouse one was full).

The other keyboard paths are the game's: the gear hotkey with Soul Splitter in its slot splits and pressed again rejoins
(the game's own setter: instant use); while split, holding E (CONTEXT) switches the soul in control ("E Switch Forms
(Hold)", `[HUD] SplitterPrompt`, Auto by default, as without it a new player had no hint). Picking Soul Splitter in the
radial menu is untested.

### Soul Splitter split and the camera distance

In the game itself, when Death splits, the camera moves in closer. Measured at 7 spots, every frame (StateCamera +0x6C FOV,
+0xA0 matrix, +0x180 state, state +0x40 desc, +0x140 focus):
- A split gives the body you control (the new soul, spawned ~50 units beside Death) a **new PlatformCameraState**
  (one frame of FocusObjectCameraState in between). The camera stays where it was, but the focus jumps ~50 units to
  the soul, and the new state only clamps the distance to min..max. With the camera on the side the soul appears on
  (the normal pose after a rejoin, turned 120 deg): 161-163 -> 120 (the min), pitch -10.6 -> -14.4 deg, held for the
  whole split, at every open / indoor spot (meadow 162.9 -> 120.0, crag 161.2 -> 120.0, courtyard 161.1 -> 120.0,
  lava cave 161.0 -> 120.0, room 155 -> 139). From the other side the distance grows instead and is clamped at the
  max (200 stayed 200). Near walls (tree 120 -> 102, cave 120 -> 76-79 at first) collision takes it in further.
  FOV unchanged (45, DS2Fix scale on top).
- A rejoin runs a FocusObjectCameraState for ~0.4 s that snaps the camera behind Death (yaw jump up to 180 deg), then
  a new PlatformCameraState for Death whose first desc has min 150 (then 120..200): the camera ends at ~160, pitch
  -10.6, whatever the view was before.
- Why writing the pose did nothing (static RE 2026-12-13): the StateCamera update (0x14028B934) runs its state
  (+0x180) through the CameraState base update 0x14014D238 with the camera's own matrix (+0xA0). While the state's
  transition timer (+0x6C, counting down from the duration +0x68, ~0.3 s, > 1e-4) runs, the base update gives the
  state's update (vtbl[0xD8], for PlatformCameraState a jump to its Update vtbl[0xD0]) a copy of the camera matrix,
  then moves the camera matrix toward the state's pose by min(1, dt * duration / timer^2) (0x14014D784: position
  lerp, rotation slerp): ~5 % on the first frame (2.7 of 50 units), and the next frame starts from the blended matrix.
  So a one-frame write was lost; the state then clamped the distance to the new body from the old place again.
- Fix (splitcamlogic.h Keep / Freeze, camera.cpp SplitKeepStep / OnStateCameraUpdated, always on, dev
  `sw=splitcam=0|1` for comparisons): on the first platform-camera frame of a new state whose focus
  body changed while Soul Splitter splits / is split (within 1.5 s, the body moved at most 400) the camera position
  before the clamp (aerial hook 0x14017A53E, rsp+0x50) is set to the old one moved with the body, and on every later
  frame of that state while its blend runs (max 1 s) to the same target moved with the body since; the blend glides
  there and the state carries on from it. The new state's min distance is capped at the old one's for 3 s. Rejoin:
  a mid hook right after the base update call in the StateCamera update (kCamStateCameraUpdated, 0x14028B9FC, rdi =
  camera, rsi = +0xA0) holds the gameplay camera's FocusObjectCameraState at the last platform-camera matrix (max 1 s), so
  the view doesn't turn behind Death; the new platform state then keeps the pre-rejoin view moved to Death. The split
  flag can't mark the rejoin (+0x11 is still set when the focus camera starts and clears when it ends), so the freeze
  keys on the camera's focus object +0x170 being one of Death's bodies (or the splitter) while +0x11 is set (camera.cpp
  SplitFocusBody).
- FocusObjectCameraState is only 0x98 bytes (created by its desc's vtbl +0x150, 0x1401CA774;
  vtable 0x141426568, Update vtbl +0xD0 = 0x1401CA9A4; +0x84 DistToActor, +0x88, +0x8C CloseDistToActor, +0x80
  DoCollision, +0x90 timer). It holds no target: Update reads the StateCamera's focus object, camera vtbl +0xA8
  (0x14028A580) = camera +0x170 (set by vtbl +0xA0, 0x14028D748; StateCamera vtable 0x1414552A8).
- splitcam::Near (camera.cpp, same hook): for 0.6 s after a rejoin keep, a frame within 30 units of the focus point (state
  +0x140) keeps the last frame that wasn't (the kept pose to begin with), moved with the focus: some rejoins dropped to
  1-7 units from Death for 0.22-0.25 s even with the freeze.
- With all three on, a split keeps distance and pitch at every spot, the freeze fires on every rejoin (swing 0 deg, off
  37-178) and the rejoin's minimum distance is >= 84 (11 at the rune door, the split's own distance there). On by default.
- The rejoin's focus object camera also passes through / right next to Death at walls (tree, cave: 0.1-1.2 from the
  focus during the 0.4 s), the game's own (switch off too).

### How a Soul Splitter split works and what it costs

   *How the split works.* splitApart (0x1404EFA08; this = the DeathSplitter) looks
   up the soul class's template (0x1400AAB38, by the name at the splitter desc +0x448) and builds the two souls with
   0x1404EF868 (they go to DeathSplitter +0x28 / +0x20; Death himself, turned to stone, stays at +0x18). Per soul:
   the template's vtable +0x30 instantiates it (cheap: 0.4 % of the samples), 0x1406DA3C8 hands it Death's player
   data (+0xE18) and his VisScriptEventHandlers and sets body +0xE24 bit 0 ("split clone"), vtable +0x1B0 binds it to
   the world (Death's world setup 0x1406D5C6C, which calls 0x14049D5D8), then 0x1404EF630 deep-copies Death's
   **Inventory** component onto it (0x1400BD9E0, the engine's generic clone: a clone context with an old -> new
   std::map, a new object of each node's class, then the node's vtable +0x50 copies its fields and recurses: the
   AddRef / map lookup / best-fit allocator samples) and adds it (0x14095F9DC, which registers every item). Nothing is
   loaded from disk and nothing is kept: each split builds both souls anew, every time alike (~1,000 fresh pages).
   The rejoin (0x1404F0900, under 1 ms; the DeathSplitter's) builds nothing: it tears each soul down (0x1404F0AE4: control
   back to Death, the soul taken out of the world, no inventory read), drops both soul references and then walks only
   Death's Inventory, re-raising each equipped item's equip (item slot 0x558 for items with +0x3D0 bit 2). Nothing of a
   soul's inventory is merged back. The next split instantiates two new souls.

   A body's "store player data" (vtable slot 0x748, 0x1406DA8E4) forwards to Death for a split clone (+0xE24 bit 0:
   +0xE18 -> +0x18 -> +0x78), and Death's store (0x1406DA90C -> 0x1404A19E4) deep-copies his Inventory,
   QuestComponent and GiftComponent into the game app's player record (app singleton 0x141EEC2C0 -> 0x14011D704 ->
   record class 0x1414BCA18; level / XP / stats with them): the record that carries Death across map loads. It runs
   when a body is bound to the world (0x14049D5D8 ends with it, so once per soul), from a controller (0x14058EC8C,
   +0xE08 = the body) and from the record's getter (0x1404A22E0, which stores before it returns the record; its
   readers are the map loader "LoadMap" and "StartLoadRegion"). The binding reads the record only for a body with
   +0x9C4 set (vtable +0x730), not for the souls.

   *Souls keep every item: a partial copy is not safe.* While split the game keeps the
   three bodies' equipment in step. Death's class handles an inventory's "item added" / "item removed" (the Inventory
   container calls its owner's vtable slot 0x558 from 0x1405FFC90 / 0x560 from 0x1405FFEF4; Death's 0x1406DCBC0 /
   0x1406DD008, only while split, for items whose description has +0x263 set): an item added to one body is cloned into
   the others (0x1406DD40C, or the stack count matched, 0x1406DD4B4), a removed one is looked up by class / name in the
   others and removed there (0x1406DD5E0 / 0x1406DD698). Slots 0x650, 0x658, 0x700 and 0x790 (0x1406DD9EC, 0x1406DDD38,
   0x1406DE064, 0x1406DD748) pass item actions on the same way: each finds the matching item in the other bodies'
   inventories (by class or name) and skips a body that has none. In game the character menu opens while split and shows
   Death's inventory; Equip, Drop and Upgrade work there, and equipping the Possessed Double Scythes on Death while split
   put them into the controlled soul's hands at once (the soul's own copy found by the equip pass-on). A soul without
   Death's spare weapons and armor would keep its old weapon or armor after such an equip (and its stats with it). So
   every equippable item is needed in each soul; the copy cost (measured per soul, hook around 0x1404EF630: 7.8-10.0 ms,
   ~17-18 ms of a ~36 ms split) stays. Other readers of a soul's inventory seen while split (getInventory / the
   Inventory getComponent hooked, souls only): the copy's own addComponent (0x14095FAAC), the counted-item pass after it
   (0x1404EF6EC, via the wrapper 0x1405471E8) and 0x14053AFD8; the save and the player record read only Death's (the
   store forwards a soul to Death). Left out: a lazy copy (clone an item into a soul only when a pass-on misses it, as
   0x1406DD40C does for adds) would have to cover every pass-on slot above and the menu's direct readers; not attempted.

   *Where a split's time goes* (Ivory Citadel hatch, 432 items in 35 bags, with one record store; splitApart 32.8-33.5 ms,
   frame 53-62 ms against 11 ms usual; rejoin 0.28 ms):

   | Step | ms | What |
   |---|---|---|
   | Record store (once, splitstore) | 7.9-8.1 | 0x1404A19E4: three clones (Inventory, Quests, Gifts) into the app's record, the old copies freed |
   | Inventory clone, 2 souls | 10.4-10.8 | 0x1400BD9E0, ~5.3 per soul; 16,378 allocations and ~15,400 frees per clone (first launch) |
   | Inventory add, 2 souls | 7.0-7.7 | addComponent 0x14095F9DC -> onAttach 0x140600E6C -> 0x1405FF6F4 -> per item 0x14066E9E4 (item attachments, some in the D3D driver) |
   | Death-class world setup without the store | 2.4-2.7 | 0x14049D5D8 (0x14053AFD8 body setup, small clones) |
   | Generic world add without the above | ~1.9 | 0x14095E7B4 (incl. 0x14049E3A4 -> 0x14053BDBC) |
   | Template instantiate, transforms, small component | ~2.3 | 0x1404EF868's own calls (vtable +0x30/+0x68/+0x78) |
   | splitApart's rest (effects, control, stone Death) | 0.17 | 0x1405223E8, 0x1404A79EC, 0x1406DA094 |

   Across those steps the game allocator 0x1400C2D00 takes 20 %, the free 0x1400C2EFC 6 %, the reflection field copy
   0x1400FEE44 / 0x1400FF0A8 19 % and the interned-string table 8.6 %.

   **No record store inside the split** (`fixes/splitstore.cpp`; inline hooks on splitApart, `patches::kSplitApart`, and the
   store, `patches::kStorePlayerData`, 0x1406DA90C). The game stores three times per split: in both souls' world setups
   (through 0x1406DA90C), then once more right after splitApart in the same frame, through the record's vtable. The copies
   are only read by saves and map loads (a hardware watch on them; 27 of the 101 call sites of the record accessor
   0x14011D704 were not followed statically, and the watch saw none of them touch the copies), so the two stores inside
   the split only cost time.
   `smallfix::SplitStoreDefer` (unit tested): no store inside the split
   (each skipped one's gilt add replayed); if no store of the game's came by the frame after the split, one catch-up
   store runs then (its own gilt add held back, `r15d = 0` at 0x1404A1D95). Always on; the "once per split" mode stays in
   the logic for the unit tests only. splitApart 24.9-27.0 ms with it (~40 ms vanilla).
   - The gilt add: the store's add (0x1404A1D95, `add [rsi+0x30], r15d`) goes to the **player's live gilt**: rsi is the
     same player
     data object as `cheats::PlayerDataObject()` (+0x30 = gilt, what addCurrency changes, what the HUD shows and the save
     keeps). r15d = the summed values (float, truncated) of category-0 entries (+0x108) of the world's
     MonsterFlySplineManager list (class global 0x141EEDF20, looked up on world +0x170; list +0xD0, count +0xD8, value
     +0x90): pickups still flying to Death. Category 1 / 2 sums go only into the record's health / wrath (+0x38 / +0x3C,
     plain copies).

   **More buckets for the interned-string table.**
   The table (one global, pointer 0x141FF4838, built by 0x1400FA3D4): +0x00 bucket count (3,001), +0x08 buckets
   (int32 node index, -1 empty), +0x10 node array (32-byte nodes: +0x00 next index, +0x08 uint64 key, +0x10 string,
   +0x18 reference count with bit 31 = owned), +0x18 its size, +0x20 free list, +0x24 string count, +0x28 spinlock
   (0x1400C3A74 takes it, `xchg` releases). Bucket = (uint32)key % count (`div dword [table]`). Every reader of the
   count / buckets takes the lock: find 0x1400FA47C, intern 0x1400FA510 (insert 0x1400FAC54 inside it), AddRef
   0x1400FA674, release 0x1400FA71C; the only other reader is the exit teardown 0x1400B4924 (walks the buckets, frees
   the array with the game's free). All rip-relative references to the global were checked: they only lazily build
   it and pass it to those functions. Fix (`fixes/stringtable.cpp`, logic `src/stringtablelogic.h`, test_stringtable):
   on a game-thread tick (every 60 frames), when the strings outnumber the buckets, a prime-sized array (at most one
   string per two buckets: 49,157 at startup with 24,143 strings, 98,317 for the ~46,600 in play) is allocated with the
   game allocator (0x1400C2D00, heap 1, as the constructor does; the old one freed with 0x1400C2EFC), every chain is
   checked (index range, no loop) and relinked under the table's lock, count and array swapped. Nodes, indices and
   strings stay where they are. Relink time under the lock: 1.1 ms at startup, 1.8-4.4 ms for 46,580 strings (once;
   later only if the strings double). Nodes visited per lookup: 8.8 -> 1.2 (5.0 -> 1.2 at startup).
   Always on. splitApart's median went from 22.2 to 20.4 ms. Not measured: the game-wide effect outside the split.

   **Looked at and not done:**
   - Prebuilding the souls' inventory clones on quiet frames would save about 13 ms, but a stale clone must never reach a
     soul and nothing proves one fresh: Death's inventory changes through the container's add / remove (0x1405FFC90 /
     0x1405FFEF4) and also without it (equip flags, upgrades, level scaling, any property a script sets), and 269
     distinct game functions wrote into the clone's sources in ~10 minutes of play. A hash over the ~0.94 MB read set costs
     0.17-0.30 ms, but it was not shown to be complete.
   - Copying the second soul's inventory a frame later: that soul then holds the wrong weapon.
   - Keeping the souls between splits: nothing keeps a parked soul's inventory in step with Death's, and it changes the
     bodies' lifetime.
   - Copying on another thread: the clone reads Death's live inventory (a race with the game thread).

## Scenes and conversations

### How the in-game scene skip works

`[CutsceneSkip] Enabled` (Mod Settings General > Intros and scenes "Skip in-game scenes", on by default, read live) switches it
all: off, no key or click skips, the key / mouse filters pass everything to the game, no ride skip, and the game's
prompt is suppressed in every in-game scene: the `kCineSkippable` mid hook, which normally jumps eligible scenes into
the prompt block, sends scenes with the game's own Skippable flag past it instead (to the target of the hook's
`test r8b, 1; je` at +0x0C, `kCineSkippableJe`, where a scene without the flag goes), so the prompt never shows and
never sets the instance's skipped flag. The pre-rendered videos are Skippable scenes and are handled the same.
`[CutsceneSkip] ShowPrompt` ("Show skip prompt", on, greyed while skipping is off) off hides the prompt the same way
(`cutscenelogic::GamePromptAllowed`) while skipping stays: Enter joins Space / a left click as a skip-at-once key
(`SkipsAtOnce`), and the game's own Skippable scenes, whose prompt was their only skip, are skipped by DS2Fix on those
keys by setting the instance's skipped flag before its update (`HandlesGameSkippable`): the game's own skip path, whose
onSkipped their scripts handle (logged `skipped <scene> ... with the game's own skip (skip prompt hidden)`).

**Keyboard in the game's own Skippable scenes** (seen in
game): with both options on, those scenes keep the game's prompt routine (0x14030AF0C), and its key check misses
keyboard presses for the show there as in DS2Fix's scenes: CS03 (`scene=Z0_CF_Rm09_Cutscene_3_Cinematic`) Enter, W,
Enter showed nothing, a left click showed "Skip" and Enter then confirmed it; Nathaniel's spawn scene (Z3_AO_05) W, W
nothing. Its confirm still takes any key held. Fix (always on; dev `sw=gamekeys=0` turns it off for comparisons):
while such a scene updates, the raw keyboard filter notes fresh presses (they still reach the game); after the game's
update, a press (not Esc) with the prompt down and its delay passed shows it (`ShowPrompt`, logged once per scene
`<scene>: skip prompt shown by DS2Fix ...`). A confirm the game makes counts only from a controller or when Enter, Space
or a left click was pressed after the prompt came up and within 0.6 s (`cutscenelogic::GameSceneConfirmCounts`); else
(the held key that showed it, a movement key) it is undone as in DS2Fix's scenes (logged once: `... confirm from a key
that isn't a confirm undone`). Checked with the fix: Enter showed it (its own held confirm undone), W kept it without
skipping, Space skipped; Nathaniel: W showed it, W didn't skip, Space did.
Esc in the three video scenes: CS03 has the video subtitle window (`ui_core/videosubtitles`) up from its first frame,
and Esc there opens no pause menu (nor skips or shows anything), as during the load's story video: a game limit, not
changed. A scene object played twice by `scene=` keeps its prompt's confirmed state from a skip by the game's prompt
(nothing clears it in Skippable scenes), so the replay ends at once: a dev-tool effect only (the story plays each once).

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
   show check asks the active input device and missed keyboard presses in a test (Enter at 2.4 / 3.0 s in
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
   the game confirmed it) left no prompt, and every later Enter showed and lost it again. Space and a
   left click skip at once as before.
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
   game functions (not found), the skip waits for the table's time as before, and the game's skip prompt isn't shown until then (or at all
   for a scene that can't be skipped).
5. The skipping press is kept from the game (a raw keyboard filter; a left click, which skips too, by the raw mouse
   filter): while such a scene plays, the skip key's and the click's press and release never reach it.
   **Esc pauses in every scene and never skips** (a design decision). Esc
   always reaches the game, is never a skip key (`cutscenelogic::SkipsAtOnce`), never shows DS2Fix's prompt
   (`ShowsPrompt`) nor confirms it (`IsPromptKey` = Enter only). The game's own
   prompt routine (0x14030AF0C) reads the keyboard device itself (0x14026B798: any key pressed shows the prompt,
   0x14026B72C: any key held confirms it; both ask the keyboard (+0x70) and mouse (+0x68) devices of the input
   manager, the pad branch only for a non-PC button platform), so the `kCineSkippable` hook passes the prompt block
   over (for the game's Skippable scenes to the `je` target, DS2Fix's scenes aren't sent into it) while Esc is down
   and 0.15 s after its release (`cutscenelogic::PromptKeptFromEsc`; Esc state from the raw keyboard filter, checked
   against the physical key for a release lost to a focus change). The scene then runs that moment as with the prompt
   hidden, where the game opens its pause menu on Esc's release (confirmed in play with the prompt hidden). Other keys,
   the click, Enter and Space and the pad work as before.
   **The prompt's key picture.** The prompt is `_root.cinemaHelper.internal_mc` of hudcanvas.swf (the text
   `$UI.HUD.SkipCinema` next to the external image `!button_cancel-nopack`; the movie's other use of that image, the
   DS1 wrath menu, never shows); the HudButtons control runs it with fadeIn / fadeOut only (0x14030AF0C invokes `fadeIn`
   every frame while shown, `fadeOut` on confirm / time-out). An external image gets its texture once, when the movie
   loads: the image loader (0x140A0D68C, by image name) asks the texture replacement list's item
   (`UITextureReplacementItem`, vtable entry 0x1401F1904; item +0x10 image name, +0x18 texture name, +0x20
   GameplayAction, +0x28 UIAction). The button platform (`PlatformHelper` +0x38, set every frame by 0x14026DD20: 1 = PC
   unless a pad is the active device, then 4 / 5) picks the package (`ui_buttons_pc` / `_xbox` / `_ps3` / `_x360` /
   `_steam`); consoles and a pad take the item's own texture, while on PC a UI action gets its key picture by name
   (UI_ACCEPT `button_ui_accept_64`, UI_CANCEL `button_ui_cancel_64` = the Esc key, UI_CONTEXT1 / 2), and a gameplay
   action the picture of the key bound to it (`button_context`, `button_activate`, `button_attack` (crossed scythes)
   by key code, else `button_generic_64` with the key's name). Checked in game: the item
   is asked once per movie load (title preload, `ui_core/...` navigation bars, `ui_hud/...` hudcanvas at every level
   load) and never while the prompt shows, so a choice "while a prompt is up" never applied. `kUiCancelPicture` (mid
   hook right after `lea rdx, "button_ui_cancel_64"`, 0x1401F1B16) finds the image's file a few frames up the stack (a
   Scaleform String: a stack slot points at an object whose first field is the String's data, text at +12;
   `[rsp+0x1E8]` then; the first 0x100 slots are searched for a text ending in `-nopack.dds`, every read guarded) and
   for `ui_hud/!button_cancel-nopack.dds` (`cutscenelogic::PromptShowsClick`) hands the lookup `mouse_button1` instead
   (the mouse with its left button lit, in the same PC package: the text prompts' `M_1` icon). The menus' Back
   (`ui_core/...`) keeps Esc; a pad never reaches this branch. Logged for the first lookups: `CutsceneSkip: UI_CANCEL
   picture for <file>: the left click (skip prompt)` / `the game's (Esc)`.
6. Esc / Start after any scene (Esc now only pauses, so for Esc this covers a press meant for the pause menu whose scene
   ended before its release, and leaving an NPC dialogue): the game opens its pause menu on the pause key's release, so
   a press that skips a scene the game handles (its own skip prompt, in its cutscenes or in these; a video; leaving an
   NPC dialogue) and is let go after the scene ended opened the pause menu in gameplay (v0.6.0, a scene in Z4_LD_04). A
   release whose press came during a scene (cinematic or NPC dialogue camera, a Bink video) and that arrives after the
   scene ended is kept from the game (Esc: raw keyboard filter; Start: pad filter, which keeps reporting the button
   held), and a press within 0.3 s of that end, when the key was pressed in the scene within 0.5 s of its end, counts as
   the same skip. The game then still thinks the key is held: it gets the release at the next scene or loading screen,
   or the player's next press settles it. Decision logic in `src/escguardlogic.h` (unit tested).
7. Control back after a skip. The table in 4 followed only Delay chains, but the level scripts hang the "walk Death
   into the room" chain off `enablecharactercontrolmodule`'s third output (InputDisabled, fired by the scene start's
   "control off"; its events in `scripts.obsp` are Out, InputEnabled, InputDisabled). v0.6.0, Z4_LD_08 `Intro_Cine`
   (the Samael boss intro, 12 s): start -> control off -> 5 s -> Death `Special - Walk Forward`; the scene's own
   VisScript event `EndWalk` at 12.0 s sets him back to `Idle - Move`. Skipped at 3.3 s, `EndWalk` fired in the
   fast-forward, the finish gave control back and 1.7 s later the walk started with nothing left to end it: Death
   stuck in a slow scripted walk. A local script over the level data lists the scenes whose start chain (through those outputs)
   sets Death's move state later than the table says; the seven where that state holds him or ends such a hold were
   raised / added (`Intro_Cine` waited until 5.3 s; now the walk's delay runs in the skip itself, see 4). As a
   safety net for any scene (`cutscenelogic::AfterSkip`), from the skip until the scene's natural end + 1 s, while
   no other scene, dialogue camera or video plays: Death in a move state only scripts set and that holds him
   (`Special - Walk Forward`, `Idle - Cinematic`, the cinematic idles) while the player has control is put in
   `Idle - Move` with `Character::stateByName` (`0x1405437E4`, what the scripts' `setcharactermovestate` calls; the
   state they end those holds with), and control switched off after the skip and still off at the natural end is
   switched on (`Game.setEnableCharacterControl`, `0x14014351C`: game object +0x1E0). A hold with control off is left
   alone (a scripted sequence walking Death into the next scene).
   Logged `CutsceneSkip: control given back after the skip of <scene>: ...`. Always on: checked in game
   with the dev command `cutlate=1` (skips without the delay run or hold, so the 5 s walk comes after a skip at
   1.2 s): on, `'Special - Walk Forward' ended 3.7 s after the skip`; with the switch off (since removed) Death kept
   walking until he fell into the kill region. The cutscene probe checks after each skip that nothing holds Death once the
   scene's natural end has passed (it waits for the scene's skip point + 1 s before calling a press unanswered, and
   closes the F2 menu before pressing). To reach the boss intro again, a `DS2Fix_devtest` next to `Darksiders2.exe`.
   The intro starts when Death enters `Z4_LD_08_StartFight_Trig` (a box around (-5, 5251, 3517)) while
   `Z4_LD/Z4_LD_08_BossFightStarted` isn't True; the level load sets that flag True again, so it is cleared after
   arriving. A `pos=` jump into the box didn't start it, so Death is walked in with `walk=` (small steps every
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
   Skip at once (Space / click, from 1 s): the skip runs right away; the log shows `script delay of 5.0 s done
   in the fast-forward, at scene time 5.0` before the finish, and Death must stand free at
   `Z4_Boss_DeathStart_Present` (no `control given back` line needed). Without the delay hooks (fallback) the skip
   waits until 5.3 s (`skip (key) held until 5.3 s`).

### Dialogue line skip with Space

Player report: Space skipped dialogue lines in Eideard's and Thane's talks, but no line of Alya's first talk right after
Thane's; after her topic wheel the next talk skipped again. It is the game's own bug, no DS2Fix input path was in the way.

How the game skips a line (exe, all vanilla):
- The skip is per DialogVO action, not per talk. `DialogVO` (class 0x141EEDAC0) has AllowSkip (+0x31), WaitForComplete
  (+0x30, both 1 by default, ctor 0x1403DF3FD), DisableDialogWheel (+0x38) and a skip request (+0x49). Its update
  0x1403DFC88 ends the line when AllowSkip and the request are set. No data sets AllowSkip, WaitForComplete or
  DisableDialogWheel: their name hashes (gearlist::NameHash) appear nowhere in scripts.obsp or worlds.bin, so every
  line of every talk is skippable by data. Alya's and Thane's dialogs differ in nothing that matters (both OneShot,
  stage, cameras, VO lines).
- The request comes from the DialogVO's `onButtonUp` handler 0x1403DFD70 (registered at 0x1403D9DDD). Button 1 always
  sets it; button 0 only while the dialog manager's "early wheel" flag (+0x38) is 0 (`41 83 F8 01 74 42 45 85 C0 75
  41 48 8B 05`, unique). The buttons come from the input map (0x14026A008): GameplayCommandId 4 (JUMP, Space / pad A)
  = button 0, 5 (CONTEXT, the interact key E / pad X) = button 1.
- The dialog manager is a singleton (pointer 0x141FF7158, ctor 0x1405A3F60; +0x70 the conversation, +0xB8 / +0xC0 the
  dialog frame stack). Its update 0x1405A6454, after starting the next action of a dialog, shows the topic wheel
  early when at most one VO line is left (or none) and an enclosing dialog holds the DialogOptions: 0x1405A6A1C sets
  the flag (0x1405A6AEA) and fires onEarlyShowDialogOptions. While the wheel is up early, Space / A picks a topic, so
  it doesn't also skip the last line; the interact key still does.
- The flag is cleared only by DialogOptions' execute (0x1403E0660, at 0x1403E07FC: the wheel step is reached) and
  by picking a topic (0x1403E0CF4, at 0x1403E0F54). Ending the conversation (0x1405A4DD8, also what the DialogExit
  action calls, 0x1403E03A8) clears the frames but not the flag.

So a conversation that ends while the flag is set, without reaching the wheel step or a topic pick, leaves it set:
in every later talk Space / A skips nothing until a topic wheel shows (which clears it); the interact key keeps
working. Thane's last topic before Alya's talk was the sparring one (DLG_Z1_MAKER_WARRIOR_OPTION_FIGHT_START), whose
actions are only `onStartDeathFight` and DialogExit: no VO line, so the early-wheel check runs once DialogExit has
started (its end waits for the stage camera) with the outer topic list still on the stack. That fits the report:
Thane's talk ended into the fight, Alya's intro (the next talk) didn't skip, her wheel cleared it, the talk after
skipped. Not yet checked in game.

The fix (`src/fixes/dialogskip.cpp`, always on): the flag only means something while a dialog runs, so every frame
(game thread) DS2Fix reads the manager (pointer from `dialogskip.managerRef`, the `mov rax, [rip+X]` in the onButtonUp
handler; the pattern ends on its `cmp [rax+0x38], 0`) and, once the flag has been on for 0.5 s with no dialog frames
(+0xC0 == 0), sets it back to 0 (`dialogskiplogic::Watch`), logging `DialogSkip: ... cleared` (at most one line a
minute, the clears in between counted). While a dialog runs it is never touched, so the early wheel works as in the
game. Not checked in game yet.

### Leaving a conversation while the NPC still speaks

The topic wheel comes up early, over the NPC's last line (the early wheel above: after Thane's greeting on a first talk,
after a topic's answer). Until that line is over the game ignores every Back: NPCDialogMenu's onExit script in
scripts.obsp does nothing while its `DisplayingEarlyOptions` is set. The press is lost, not delayed: the conversation
then stays up until the player presses again. DS2Fix's right click calls the same Back, so it is ignored there too.

Measured with Thane (dialog manager read from memory; conversation over / free camera, from the start of the press,
which is held 0.08 s, B 0.15 s; the game acts on the release; the E rows with the virtual pad connected):

| Press | NPC's line over | While he still speaks (early wheel) |
|---|---|---|
| Right click (DS2Fix) | 0.16 s / 0.04 s (6 of 6) | ignored; still up 16 s later, the next click ended it in 0.16 s |
| E (keyboard) | 0.16 s / 0.1 s (3 of 3) | not measured (same command as B) |
| B (virtual pad) | 0.25 s / 0.17 s (6 of 6) | ignored; skips the line; still up 12 s later |
| Esc | not measured | opens the pause menu, isn't a Back |

The one difference: E / B is also the interact command, which skips the line, so a second press leaves at once; a right
click doesn't skip it, so a second click works only once the line has run out. The topic choice itself has no timeout.

## HUD

### How HUD hiding works

`src/fixes/hud.cpp`, logic in `src/hudhidelogic.h` (unit tested). The whole HUD (HideAll / the toggle key) is the
game's own hide-UI flag (UIManager +0x08, what cutscenes use), forced on before `Hud::Update` reads it. Controls with
their own movie (health bars, gilt counter, gear icon) then are not drawn at all. The clips of the hudcanvas movie are
different: a FlashMovieRoot control sets its clip's `_visible = !flag` only when the flag changes, and the movie's
ActionScript sets `_visible` itself: the boss bar's fade-in (`onBossInterval`) and the potion slots' (`onGearInterval`)
turn it back on, and the ammo pips, overheat meter and Soul Splitter prompt belong to no control. So with the HUD
hidden a gear change brought the pips back and a boss fight the boss bar. After `Hud::Update`, every frame, these
clips are kept at `_visible = false` while a reason holds (the flag, or the part's row at Hidden) and given back once
none does: the boss bar and potion slots as the movie's fade state says (`boss_state.currentState`,
`currentGearState`: DSConst 0 = invisible), the rest shown.

Per-part rows (`[HUD] <Part> = Auto / Always / Hidden`, `hudhide::kParts`): parts that are a control of the Hud
(minimap, button prompts, boss health, combo counter, gilt counter, reticle, gear icon: IDs at Hud +0x1D0...+0x21C)
are hidden with the control's SetVisible(false); the potion slots (`_root.gearmenu`), the wrath quick menu
(`_root.wrathmenu`, HudWrathMenu, vtable 0x1414306D8; Hud +0x1E8 HudWrathID is logged at the first update) and the
health bars (HudHealth movie `_root`) with `_visible`. The gear icon takes the pips, the overheat meter and the
Splitter prompt along; the gilt row takes the gem / Boatman coin counter along (a second HudSouls control, found as the HUD layout finds it: `FindBoatman`), for Hidden and Always. The minimap control's SetVisible only stops its marker pass (HudMinimap draw); the map picture and ring are the hudcanvas clip `_root.hudminimap` (faded by its timeline's alpha), so Hidden also keeps that clip at `_visible = false`. Always = the always-show path (top of hud.cpp). While a row's key is missing, the settings
registry reads the older `Hide<Part>` / `AlwaysShow<Part>` keys (`hudhide::ResolveMode`; Hide wins); writing the row
removes them. Dev toolkit for tests: `hudcall=_root.wrathmenu.gotoAndStop(on)` forces the wrath menu on,
`hudget=_root.wrathmenu._visible` reads it back.

#### HUD only in fights

`[HUD] ShowWhen = Fights` (`hudhide::FightView`, `UpdateFightView` in `src/fixes/hud.cpp`). The game fades the health bars, potion slots and gilt counter
by itself, so only the gear icon (with its pips) and the minimap are hidden, through the same paths as their Hidden setting. What counts as a fight:

- `isInCombat` (`kIsInCombat`): bit 7 of the player's +0x9F0. The player's update (`0x1404A06D8`) sets it while the countdown at +0xB60 runs, which
  counts down with the time, so it ends by itself when Death gets away.
- a registered boss that is alive (`enemyinfo::RegisteredBoss`), and a lock-on (`enemyinfo::LockedTarget`)
- an enemy that notices Death or starts an attack on him: the AI hooks of the sound captions (`captions::WatchThreats` / `LastThreat`), also with the
  captions off. The game's flag is still off when an enemy has only noticed him.

It stays for 5 seconds after the last sign and after entering the world (the layout is worked out from the parts as drawn). A gear change or aiming shows the
gear icon for 3 seconds; under 30 % health the bars and potions are kept up through the always-show path. A part set to Always is left alone.
Checked in the game: exploring, a gear change, the minimap set to Always, an enemy noticing Death, a fight, a lock-on, leaving, low health.

### How the boss name works

The game shows an enemy's name, level and health only on the lock-on reticle (HUD control `HudFocusTargetID`, movie
`reticule_focus`, whose ActionScript hands its text fields to the game with `REGISTER`), while locked on. A boss (the
script's `registerBoss`: bit 10 of the monster's +0xCE4, kept by the boss manager singleton at +0x70) gets its own
reticle without text and the health bar (hudcanvas `_root.bosshealth`, bottom centre) without a name, so its name shows
nowhere. With `[HUD] BossName` Top, DS2Fix adds a text field to the HUD movie (hudcanvas) and, after every HUD update,
shows the registered boss's name (its description's text key, looked up in the player's language) while the boss bar
is visible, centred on the stage at the top, at a fixed size (lining it up with the top HUD row and scaling it with the
HUD layout was tried and dropped). If that place overlaps a HUD part as the layout last placed it (`hud::Measured`, the
parts' rects on screen, converted to stage units through the movie's ShowAll mapping: health part, potions, gear icon,
minimap, or the ammo pips / Splitter prompt / overheat meter while shown) or the boss bar, it moves down right under
it (`PlaceLabel`). Its TextFormat is the reticle's `txtName`
(DefineEditText in `reticule_focus.swf`): `$MenuFontMedium`, #FF0000, centred, no filters, plain case, size 34 (the
reticle's name as it looks on screen, 21, plus about 30 %). The reticle's own clip can't be attached:
it is a symbol of another movie. A glyph check ("MMMMMMMM" must lay out wider than "iiiiiiii"; a font the movie lacks
draws boxes) keeps a label of boxes off screen. Regular enemies are not touched. Decisions in `src/enemyinfologic.h`
(unit tested), game side in `src/fixes/enemyinfo.cpp`.

### The HUD in its layout from the first frame

After Continue the HUD used to show in the game's layout, then jump to the preset about a second later (also with
Custom). Cause: the layout needs things the game gives only once its HUD movies were drawn: the viewports the game
passes to SetViewport (where it puts each part) and, with a preset, the X / Y / Scale worked out from those for this
screen (`hud::PresetLayout`, from `Measure`, which needs Health and the gear icon drawn). `UpdatePresets` measured once
every 60 frames: the measure in the first HUD update failed (nothing drawn yet) and the next came 60 frames later. Until
then a preset not yet worked out showed the game's layout, and the own-SWF parts (health, gear icon, Souls) were placed
from their whole stage, not their content (not measured yet); the potion slots and ammo pips follow where the health
bars / gear icon were drawn the frame before. Fix (`hudstartlogic.h`, `hud.cpp` HoldNow / Forward): the content of each
own-SWF part is read in the first HUD update (`UpdateLayoutMovies`, before its first draw); the parts are measured every
update while the layout is not known; and the HUD's movies (hudcanvas, the own-SWF parts, the gem counter) are drawn off
screen (viewport moved past the right edge: nothing drawn, the movies' show / hide state untouched, so H and the hide
rows are not touched) for the first update in the world, while a preset is pending for the screen being drawn (also a
resolution or HUD corner change), in the update that applied it, while a moved part has no content yet, and on a new
screen size; at most 30 frames in a row (then shown anyway, logged). On a travel and when the pause menu closes the HUD
keeps updating (no `HUD: in world`), but the parts' movies are set up again: their first SetViewport is their full size
(gear icon 0,0 1280x720, Souls 0,0 550x85 on 550x85, Health 0,0 2560x1440), not their place; stored as "where the game
puts it", the ammo pips followed that box for a frame and Souls lost the gem counter's box (22 px jump). Such a viewport
(`OddViewport`: the whole buffer, or another buffer than the hudcanvas movie's) is drawn off screen and not stored,
whether the HUD updates or not (`hudstart::OddRun`, also at most 30 frames in a row). Logged: `HUD: shown after N
frame(s) off screen until its layout was known (...)`. Always on. Unit tests: `tests/test_hudstart.cpp`.

**The giant coin** (issue #9: a big blurry gilt coin at the middle left after a level-up). It is a counter (HudSouls, 550 x 85) drawn at the size of the
screen: forced to that viewport it has the size and place of the player's picture. The game destroys the HUD's movies when a menu opens and
makes them again when it closes. A new one gets the viewport 0,0 of the whole screen (from 0x140A05883), then its place (from its draw,
0x140A047AF) in the same frame, but the first picture shown is the movie as it was before that: the coin, no digits. `OddViewport` kept that off screen
only for movies the layout already knew, by address. Mostly a new movie gets the old one's address; it did not at the first load, after the Skills menu, when
some Skill Point Awarded windows closed and after a checkpoint restart. Measured with every presented frame searched for the coin and every counter viewport logged,
2560x1440, the same recorded steps: v0.7.9 2 coins in 2.5 min; v1.1.0 plus the later work 3 in 7 min, 14 new counters at another address; with the fix
12 such counters, all held, 0 coins in more than 18000 frames (and 0 in 5 min at 3440x1440, 8 held).
The coin seen this way was up for one frame. It can come late: a counter made while a subtitle is up stays invisible until the line ends, and its first
drawn picture is the giant one, then beside a finished HUD. And it can stay: the game's draw (0x140A0458C) shows the movie's last captured picture, which only the
control's update (0x140A05AB4: Advance with capture) renews, and that does nothing while the control's byte +0x178 is 0 (the movie's fscommand "stop",
HudSouls `stopUpdate`). Forced on a new gem counter (`setAllowToDisplay(false)` and `stopUpdate` at its first draw) the coin stayed until the next menu, with the
gilt counter in its place and the gem counter missing, as in the player's picture; with the fix no coin, only the gem counter missing. What stops
a counter like that in play was not found. With `[HUD] Gilt` = Hidden the giant picture stayed stored and came up for a frame at the end of
subtitles; with the fix 0 in 13 rounds (40 new counters held).
`NewCounterHeld` (fixes/hud.cpp) knows a new counter by its clips `soulDisplay` / `soulDisplayHL`. The set-up viewport comes three times, first on a 550 x 85 buffer
before the clips are there, so a movie is asked up to six times. Log line: `HUD: new gilt / gem counter at ... drawn off screen`.

### DS2Fix's own viewport coming back as the game's

MovieImpl vtable `+0x60` (`0x140A21060`, the movie's scale
mode) rebuilds the viewport from the one stored in the movie (`+0xA0`) and hands it to SetViewport again. The UI re-init of a
live resolution change (`0x140A05A44`) and a movie's set-up call it. Stored there is what DS2Fix handed out: the moved
place, or
the place off screen (width + 16) of a held draw. Parts on screen get the game's place again in their next draw; the gilt
counter, shown only when gilt changes, kept `2576,0 2560x1440` as "where the game puts it" and the presets worked out Souls
values from it (-466,-84 at 2560x720). `hudstart::ViewEcho` (per movie: the game's last viewport and ours) turns such a
viewport
back into the game's. `Measure` skips a part last drawn on another screen size, and a preset worked out while a part with
its own movie wasn't on screen (`g_presetMissing`: its ini values are kept) is worked out again once it was drawn, so a bad
Souls value in an ini with a preset is replaced the first time the counter shows. All the parts with their own movie

### The gear icon's measured content

The HUD layout scales the gear icon movie about an anchor from its measured content. getBounds of its `_root` is not
steady: clips drawn at alpha 0 still count, and some take other poses for a few seconds after a menu closes (measured:
the hidden `activeDisplay.iconSecondary` reaching out to 76.8,92.9 instead of 115,126; after other pause
menus the whole content at 84.7,0 instead of 91,4), which moved the gear box 2 px after some pause menus (y 57 -> 55
at 1440p, HudStartTest). The icon art (`activeDisplay.iconGear.iconMC.iconMCSub`, 143,48..207,112 in every pose) never
moves, so the content is now that art with the margins the gear icon and the Ruin bar have around it at rest
(`hudpresets::GearContent`, unit tested with the measured values): 91,4..300,276.3 after the cut to the stage, instead
of the old 91,4..300,280 at rest (the bottom edge only: a gear icon scaled to s in a bottom corner moves by
(1 - s) x 3.7 HUD units; at 100 % nothing moves).

### The gear icon's companions and the potion slots on wide screens

`hudpresets::GearDrift`, `GearSquare` in hud.cpp: at 2560x1080 the game's box for
the gear movie is 400 x 300 units at x 1042 (16:9: 300 x 300 at 941.5), with the square stage in its middle, so the icon is 150.5
units further right; the ammo pips, the overheat meter and the Soul Splitter prompt are hudcanvas clips and stay. Their distance is
now taken from the 16:9 place, and the prompt's anchor from the square.

**The potion slots' distance** (`hudpresets::HealthDrift`): they stay in the middle 16:9 area while the health movie's box starts at the
left edge, so beside the bars they drift right as the screen gets wider (170 px at 2560x1080). Docked slots (a preset or values
that move the bars) and the combo counter take that back; the game's own layout is left as it is.

### Movies drawn lately (`hud::RecentMovies`)

The SetViewport hook keeps every Scaleform movie it saw with its last frame (dev commands `movies` / `movieget` / `movieset`,
`fixes/transition.cpp`). A frame count can't tell whether one still exists: a closed menu's movie is destroyed within a few
frames, and reading it crashed in DS2Fix (first-chance faults in `gfx::GetValue` right after a menu closed). An inline hook on
GFx::MovieImpl's destructor (`0x140A1F594`, `patches::kGfxMovieDtor`; its only caller is the deleting destructor, vtable
`0x141678978` slot 0) drops the movie from the list before it goes. `movies` logs how many were dropped. Without the hook the
list stays empty.

### How the damage numbers guard works

Floating damage numbers are Scaleform clips built by `HudDamageIndicator` (spawn at `0x1402A1598`). The game
calls into the HUD movie (`_root.addDamageIndicator`, `AttachMovie`, `GetMember("_parent")`) and dereferences
the returned `GFx::Value` without checking that the call worked. If the HUD movie can't respond (loading, menus,
cutscenes during combat) that is a null read. DS2Fix mid-hooks before each of the four dereferences
(`0x1402A1DFC`, `0x1402A240E`, `0x1402A25CC`, `0x1402A1B61`) and, when the value is invalid, jumps to the game's
own cleanup path so only that number or digit is skipped. Blocked cases are logged to `DS2Fix.log`.

### How the high-damage fix works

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

### How the UI memory fix works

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

It costs nothing measurable. `AddMemSegment` is O(1): it aligns the range and puts one free-block node into the
`SysAllocStatic` object itself (`+0x60` of the segment entry, via `0x140ACB800`), so it writes no page of the block. The
allocator (`0x140ACB970`) takes the best fit from a size tree, so the game's own 10 MB block is used first.

Telemetry: about once a second during HUD updates, DS2Fix reads the HUD heap's footprint and the total footprint of
the heaps in its arena (pGlobalHeap's children, under its lock). It logs a `UIMemory:` line once a minute and
whenever arena use crosses a new 10% step of the game's block size (above 100% is where the game would have
crashed), with the live, created (`_root.damageNumberID`) and skipped damage-number counts.

## Map and minimap

### How the world map fix works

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
limit. The spread now uses the game's icon size, and it is measured once at the map's own scale
(`mapiconlogic::SpreadAtGameZoom`: MapParams ViewWidth `+0x50` across the viewport, without the game's Zoom /
ZoomMultiplier or DS2Fix's zoom; `worldmap::GameIconParams`, read each frame in the zoom hook), so the groups and the
offsets are fixed in world units and no icon moves against the map at any zoom or pan. Zoomed in, spread icons sit
further apart; zoomed out, they may overlap. The map state log line names the icon
scale (1.00 on Z3_Earth at 2560 px: the quest marker is 24 px), the viewport, the quest marker's size in pixels and
world units, the map's ViewWidth and the game's own zoom (Zoom * ZoomMultiplier).

Icon size at high resolutions (a player at 4K: "the icons on the map are veeeery tiny"): `size * scale^2 / 2` pixels is
the same number of pixels at every resolution, so at 1440p the icons had 3/4 and at 4K half their 1080p share of the
screen. A mid hook in the quad drawer (`patches::kMapIconSize`, `0x14091A253`, right after `xmm6 = MapParams +0x30`;
rcx = rsi = the map object, rdx = rdi = the icon; the viewport rect the drawer just fetched is at `[rsp+0x50]` left,
`[rsp+0x30]` top, `[rsp+0x40]` right, `[rsp+0x58]` bottom) multiplies that scale by `sqrt(viewport height / 1080)`,
never below 1 (`mapiconlogic::ResolutionFactor` / `ScaledIconScale`), on the full map only (map `+0x10 == 0`): every
icon drawn there (the game's markers, Death, the fast travel points, DS2Fix's collectibles and waypoint) keeps its
1080p share at any size, read per draw, so a resolution change applies at once. The zoom hook stores the same scaled
value (`ecx` = viewport height there) for the collectibles' spread and the log, so the spread grows with the icons
(the same share of the screen apart). The map state line names both (Z1_OS: `icon scale 1.00 (game's 1.00),
viewport 1920 x 1080 px (quest marker 24 px`, `1.15 ... 2560 x 1440 px (quest marker 32 px`, `1.41 ... 3840 x 2160
px (quest marker 48 px`: 2.2 % of the height each). The minimap has no such problem (screenshots at 1080p / 1440p /
4K: the quest marker, Death and the waypoint keep their share): its in-picture icons are drawn into the minimap's
render (map `+0x10 != 0`: left alone) and the indicator icons in the HUD pass (vtbl[0x250]) in the hudcanvas movie's
pixels, which scale with the HUD. (A 3840x2160 Video Resolution on a 2560x1440 monitor gets a 3620x2036 back buffer
while the game's viewport says 3840x2160: Windows caps the window the game sizes; the game's own, not this fix's.)

Log lines for map reports: `WorldMap: opened (zoom Z)`; a second later `WorldMap: map shown: ...` or `WorldMap: the game
shows NO map here: ...` with the map area (`+0x50`), the map region the view draws (`+0x110`) and its tile count,
whether the game drew the full map's icons with map data (the waypoint icon pass hook sees `+0x160 == 1`), the view
size, center and zoom; `WorldMap: the game's map appeared N s after opening` if it comes later; `WorldMap: zoom A -> B
(wheel, N notches)` once the wheel rests; and `closed (zoom Z)`, noting a map that never showed.

Collectibles legend and hover panel rows (`src/fixes/collectibles.cpp`, row logic in `src/legendrowlogic.h`): a row
shows only for a type with spots in the shown map and its dungeons, and the rows close up. The map screen re-creates
DS2Fix's text fields on the same movie (reopening the map, another map shown), so after the fields are built again
every shown row is laid out and written again; a cache of "already written" text that survived the rebuild left
rows with a badge and no text. Every 0.5 s the shown rows' fields are read back; one without its text is written
again and logged (`CollectTest` fails on it). Both lists sit on a dark translucent rounded panel (`ds2ColBack` /
`ds2ColPBack`, below the rows) sized to the badges and the text shown, redrawn when the rows or their text change.

**Where the missing ones are** (`RefreshHints`, texts and rules in `src/collecthintlogic.h`): a missing collectible of the shown map without an icon
counts as unexplored (its room isn't revealed), on another floor (revealed, floor not shown) or in a side area (its map has no entrance
icon). A dungeon goes by its entrance icon on the
overworld map: RegionInfo `+0x28` is the object name of that icon (0 = none), and the icon is a tile of the overworld region with its object name at
`+0x50`, its label's localization key at `+0x180` and the revealed flag (1) at `+0xF4`. Revealed: the label's translation is the dungeon's name. Not
revealed: an unexplored area. No icon: a side area (Z1_OS_RN05, Z2_OS_RN03B, Z2_OS_RN06D and Z2_RN06A). Two exceptions: the Breach (Z2_TNS) names an icon that
doesn't exist, and the levels of the Soul Arbiter's Maze (Z2_MD5_RmNN) have no RegionInfo.

**Which tiles are rooms** (`mapiconlogic::RoomMeshTile`): the most frequent class among the tiles with a room number, leaving out icons (they share
the HUD draw at vtbl `0x288`, `0x140969de0`, whatever their class). Without that exception the Forge Lands map took its icons as rooms (19 chests, doors and vendors with a room number, 18 room meshes): 8 rooms instead of 15, and 21
of its collectibles got no icon with every room revealed.

**What is revealed, without the tiles** (`AddSavedRooms`): the map's tiles are only loaded near Death. The Forge Lands map opened in the Foundry has none of
its rooms, and the dock below the Gilded Arena (Z2_OS room 5000) is missing from the Kingdom's map elsewhere. The player data keeps a record of
every map: `+0x70` -> `+0x10` array of map regions (`+0x10` Name, `+0x18` array of tiles: world Name `+0x10`, RegionID `+0x18`, LayerID `+0x1C`, ObjectID
`+0x20`, flags `+0x5C` as MapTile `+0xF4`). Checked for Z2_OS: the entries of its loaded rooms have the tiles' flags. `kRoomTiles` in
`collectibles_list.h` (from `tools/collectibles.py`) has the keys of the rooms with collectibles; loaded tiles and the record are joined.

**Toggle Hints**: the hints are off until the player turns them on in the map's bar (`navbar::SetExtra`, the bar's `r3` slot as for Sell junk; K, right
stick click, a click; `[Collectibles] Hints` keeps it). The prompt shows only while a shown row has a hint. `navbar::ClearExtra` takes away only the prompt
with that label, so the inventory's stays.

### The final boss freeze

`src/fixes/focusfreeze.cpp`. Players: the picture stands still after the scene at 50 % health, the sound goes on; "unequip Redemption" helps. Reproduced
2026-12-26 (level 30, Redemption, lock-on, 60 fps) in a test build with every fix off: 5 of 5 fights, 0.5 to 4 s after a scene (four times the one at 50 %, once the one at 75 %). The main thread spins.

| Step | Where | What |
|---|---|---|
| 1 | `0x14069716C` (target handle -> point), from `0x1404A7CD8` <- `0x1404A47E8` | Death's move state turns him to his target: the middle of the target component's collision box. After the scene the box has no place yet: x, y = NaN (the boss's own position +0x110 is fine) |
| 2 | creature vtbl 0x270 `0x14053A5F0` | the NaN yaw is taken (+0x160, rotation +0x120); the turning function `0x140718088` only checks the yaw he has |
| 3 | lock-on camera state update `0x1402184E8`, search `0x140219A66`..`0x140219B47`, test `0x140290710` | "do both fit on the screen?" else 50 units further. With a NaN bone never yes; at 2^30 adding 50 no longer changes the float: endless |

Proof: sending the thread to the end of the search by hand and giving Death a valid yaw let the game go on (30 times in a row; the yaw turned NaN again while
the box had no place). The fix hooks each step: the actor's position instead of an invalid point, no turn to an invalid yaw, at most 1000 search steps.
With only this fix added to the same test build the fight went on to the end; its log line came three times, the first right after the scene. Steps 2 and 3
were not needed there.

The box without a place also gives the world's zero point (0, 0, 2.3; or 1) for a while after the first scene, every frame: a direction away from the boss.
A point more than 2000 units off the actor is replaced too (`focusfreeze::OnTarget`).

**Why v1.1.0 doesn't freeze: the gear switching (`fixes/gearscroll.cpp`)**. Parts switched off in groups, the same fight each time (lock-on, Redemption and
attacks held through the scenes). With everything else on and only gearscroll off the NaN came 31 s into the fight, and without this fix the game hung 4 s
after the scene at half health. The NaN or the hang came in all 11 fights with gearscroll off, in none of the 16 with it on (nine of them, the six with v1.1.0
among them, would only have shown a hang; four stopped before the scene at half health). Not the cause: the camera part alone, the field of view (v1.1.0 at 1.0), the worker
threads. How gearscroll prevents it isn't known (it hooks the active gear's setter and getter, the gear button's state and the pad's trigger); so this fix
stays, whatever happens to that part. Not checked: v1.1.0 with the shipped controller settings, the game without DS2Fix.

### How the minimap markers work (wide screens, #20)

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
`tests/test_minimap.cpp` for 16:9, 16:10, 4:3, 21:9, 32:9) into the four fields for the call and the game's values back
right after, so the init / deinit pair (`0x140289624` divides `+0x1A0` by the width again) keeps working on its own
numbers. It writes only when the result differs from the game's by more than half a pixel, so at 16:9 and narrower the
draw is the game's own (1366x768, a hair wider than 16:9, is 0.2 px apart and also left alone). The game keeps the
init's values over a live resolution change (Options > Video; seen at 2560x1440 -> 1920x1200), so after one its markers
sit where they sat at the start size, at any aspect; the fix places them for the new size, which at 16:9 and narrower
equals the game's own init at that size (`minimaplogic::FreshGame`, unit tested). The waypoint is drawn in the same pass
and follows. The probe switches it off for comparison. an in-game check also reads each marker's place on screen through
a mid hook in the base MapTileIcon HUD draw (`kMinimapIconPos`, installed only for the probe).

#### The minimap's place on wide screens

Measured (an in-game check at 2560x1440, 3440x1440, 2560x1080, 2560x720, before any DS2Fix move): the game places its
HUD by two rules. The clips of the hudcanvas movie (minimap, potions, button prompts, boss bar, combo counter, ammo
pips, overheat meter) stay in the middle 16:9 area. The parts with a movie of their own (health bars, gear icon, gilt
and coin counters) have boxes scaled with the screen's width (health `-84, 1200 wide` at 2560, `-112, 1612 wide` at
3440), so they end up between that area and the edge. Right edge of the minimap to the screen's: 111 px at 2560x1440,
551 at 3440x1440, 403 at 2560x1080, 696 at 2560x720; the gear icon 77 / 207 / 152 / 227.

`minimapmove::CornerShift` (`src/minimapmovelogic.h`, `tests/test_minimapmove.cpp`) is the room beside the stage in stage units;
with Original, Compact and Large (`InCorner`) `hud.cpp` ApplyMinimap moves the clip by it and hands the same transform to the
markers (SetMove). 0 at 16:9 and narrower: nothing written there. The presets write no MinimapX for it, so nothing is left
behind when the screen changes. Going to Custom from such a preset writes MinimapX once (`TakeMinimapCorner`, whole units), so
the minimap stays where it was like the other parts; a value the player has is kept. For the overlaps the presets check, the
minimap's and the prompts' places in the game's own layout stay the reference (485x75 px at 1440p), and its place on screen is
what they are checked against (`hudpresets::Extra::at`); HUD corner Bottom right puts the health bars left of that.

#### Minimap door icons (#21, not fixed)

The door icon is the script class `ui_core/maptileicon_door` (members Door,
Locked, LockedTexture / UnlockedTexture, PlayerHasKey; handlers onDoorLocked / onDoorUnlocked, onKeyForDoorAdded,
onTileRevealed, refreshKeyIcon). The door's own script (base door, `updateMapTile`) calls
`getComponent(MapTileComponent).getTile().onDoorUnlocked()` (state Unlocked) or `onDoorLocked()` (Locked /
LockedFromKey save value) from its setState and init, also for the second map tile of two-sided doors. A door
unlocked while its tile doesn't exist yet would leave the icon on its default; this was not confirmed, and the one
report cited for it could not be found (see [known bug #21](#known-game-bugs-research-list)).

## DS2Fix's menus and the game's menus

### How the menu works

The menu is a Dear ImGui overlay drawn at `IDirect3DDevice9::Present`. It is the developer menu: only the Dev tab
(the toolkit, test switches and diagnostics); it shows no settings (every setting is on the Mod Settings page, the
few the page leaves out, `Setting::page` false, only in `DS2Fix.ini`). Mouse input comes from the game's Raw
Input stream (`GetRawInputData` is hooked and blanked for the game while the menu is open). The Mod Settings page is
generated from the settings registry in `src/settings.cpp`; unit tests fail if the shipped `DS2Fix.ini` and the registry
differ (keys or defaults). The registry holds only player choices: fixes and confirmed behaviour have no setting, and
tuning numbers are constants (possessed carry-over 10 %, voice limit 256, 20 backups per slot). Developer switches
live in the F2 Dev tab (`src/menu/devmenu.cpp`): Testing (session-only toggles for behaviour still being tried) and
Diagnostics (`[CrashLog] Enabled`, `[Debug] VerboseLog`, still read from the ini when present, not in the shipped one).

### How the Mod Settings page works

The game's Options screen (movie `CharacterMenu_Options`) is laid out and run by its own ActionScript: four panes of
rows (checkbox rows and slider rows from the game's shared UI library), four tab icons, and calls to the game only to
read options and to report changes (`setOption`). When **Mod Settings** is chosen, DS2Fix gives the game its own
Options choice and takes the screen over as it opens: it copies the Game pane once per DS2Fix tab, fills each copy with
copies of the pane's checkbox / slider rows and of its heading (one row per setting, a heading per section), points
the tab icons at the copies and lets the movie's own code wire up focus, tabs and listeners. Changes reaching the game
as `setOption` for DS2Fix's rows are kept from the game and written through the settings registry
(`settings::Write`). The page is a grid: up to three columns that fit the visible part of the screen, every row of a column with its body (the dark backing) at the same left and right edge (checkbox rows at the game's size, slider rows narrowed to that width and flattened to a slot with `_xscale` / `_yscale`, their pointed ends reaching past the column; a checkbox row can't be narrowed, CLIK's scaled Constraints would shrink its label field), every row and heading one slot (43.75 px) on the same lines in every column, every column's first slot a title slot (a heading, or empty where the column goes on with a section, so every column's rows start on the same line), no lone row of a section in a column, sections whole where they fit (the tab strip without its upper box and raised 36 px, so the list has 9 slots); a tooltip (a `createTextField` with its own TextFormat in `$MenuFontLarge`, as a new field's default font draws boxes) shows a setting's short help (`settings::Tip`) right below its row (above it near the bottom, never over the row's text; at its left edge) while the mouse rests on it (0.5 s) or, when the controller was used last, while its row has the focus (1 s, gone when the focus moves; `TipFor`), and a tab's name above its icon; long tabs scroll with the mouse wheel (the page reads it itself; `fixes/menuscroll` sends no arrow presses then), by dragging the scroll indicator, and with the focus. Tabs past the game's four get one of the character menu's category icons (`CategoryIconMC` from `SH_CLIK_Library`, attached on `m_PageMC`; Controls `movelist`, Accessibility `character`, Cheats `stats`; the Controller tab has the game's controller icon) over an invisible copy of a game icon that does the click; the strip's box (x 19..531) holds the seven icons 46 px apart (the game's are 55; the last ends at x 501, where six 55 px apart ended; an eighth would need a smaller step, unit tested). The Controller tab's button rows show the game's controller glyphs (see Controller remapping). The layout maths (grid, headings, scrolling, tooltip placement, and the on-screen / grid / overlap check the in-game probe also uses) is in `src/modpagelogic.h`, unit tested for every tab at 16:9, 16:10, 21:9 and 4:3; the movie's positions are the SWF's constants, never read back from the copies while they are built. Details in `src/menu/modpage.cpp` and [The game's menus behind the Mod Settings page](#the-games-menus-behind-the-mod-settings-page).

**DS2Fix version line**: in the top right corner of the screen, white and bold (`m_PageMC.ds2fixVersion`: the tooltip's
font drawn twice 0.8 px apart over a dark copy) shows "DS2Fix <version>" (`diag::DisplayVersion`, `src/versionlogic.h`: a release build shows its tag, "0.7.4";
any other build "<newest release> dev <commit>", plus " modified" for a changed working tree). The release tags live
on main, so on another branch `git describe` finds an old tag; `tools/version.cmake` therefore also writes the newest `v*`
tag (`DS2FIX_NEWEST_TAG`). Placed by `modpagelogic::VersionPlace` (log
`Mod Settings: version line '...' at ..., top right`, the text read back from the fields). The F2
window's title shows the same version (`DS2Fix <version>###DS2Fix settings`: the ImGui ID stays, so its saved place
does too).

### The game's menus behind the Mod Settings page

Reference for `src/menu/native.cpp` (the rows in the pause and title menus) and `src/menu/modpage.cpp` (the page).
Tags: **[C]** confirmed (decompiled AS, disassembly or script bytecode), **[L]** likely, **[U]** unverified. Sources:
the decompiled movies (`<dumps>\as`, `<dumps>\as2`; `<dumps>` is a local folder of SWF dumps made with
`DS2Fix_dumpswf` and their decompiled ActionScript, not part of the repo), `media\scripts.obsp` and `Darksiders2.exe` (VAs, ImageBase
0x140000000).

#### The pause menu

**Movie: `ui_core/genericselection`** (SWF `038_genericselection`, export prefix `ui_GenericSelection`). It is a
generic list dialog, and the pause menu is just one of its users. **[C]**

- The pause menu is the script class **`PauseMenu`**, window `ui_core/pausemenu` (scripts.obsp around 0x9F567A). Its
  `realSetupPauseMenu` does `WindowManager.setOverlayWindow("ui_core/genericselection")` and then sets fields on the
  overlay. **[C]**
  - `TitleText = "$UI.Paused"`.
  - `ButtonText[idx] =` `$UI.PauseMenu.Resume`, `$UI.PauseMenu.Save` (only if `getShowSaveOption`, not in dialogue or
    a cinematic), `$UI.PauseMenu.Options`, `$UI.CombatMove.Header.Remappable` (Key Bindings; PC button platform
    only), `$UI.PauseMenu.Quit`. Each button's index is stored in `ResumeButton`, `SaveButton`, `OptionsButton`,
    `KeyBindingsButton` and `QuitButton`.
  - `DefaultButton`, then `overlay.initFlash()`.
- **The item list comes from script, not from the SWF.** The `GenericSelection` script class (scripts.obsp around
  0x9D3165, a `UIFlashControl` with `FlashFile` `genericselection`) runs `initFlash`, which invokes into the movie through
  `invoke1P0R` / `invoke2P0R`. **[C]**
  `Callback_SetTitleText(text)`, `Callback_SetButtonCount(n)`, `Callback_SetButtonText(i, text)` for each button,
  `Callback_SetDefaultButton(i)`, `Callback_ShowDialog()`. The strings are the raw `$` keys. The movie puts them into
  CLIK `ListItemRenderer` labels, and GFx's translator localizes them. **[L]** (raw keys passed: [C]; translation at
  text assignment: [L])
- **Movie → game.** `OnListClick` calls `ExternalInterface.call("A","parent","returnSelection", selectedIndex)`, on
  highlight `"onSelectionChanged"`, and on Back (CANCEL keyUp) `"returnCancel"`. **[C]**
  `GenericSelection.returnSelection` plays a sound and calls `WindowManager.dialogResult(index)`. That reaches
  `PauseMenu.setDialogResults(result)` (C++ binding name at 0x1414202B0), which compares the result with the stored
  button indices. **[C]**
- **Native dispatcher.** Every `ExternalInterface.call` goes to the game's `GFx::ExternalInterface::Callback` at
  **0x140A12FE8** (vtable 0x14140A850, slot 1). Its arguments are `(this, MovieImpl* movie, const char* method,
  const Value* args, unsigned n)`. **[C]**
  - It handles the methods `REGISTER`, `EVENT`, `A`, `B`, ….
  - `A` → 0x140A137A0. That function resolves `args[0]` (`"parent"`, `"this"` or a global script object such as
    `Sound` or `Platform`) with 0x140A1339C, looks up the script function named by `args[1]` (0x1400FC418), and
    calls it with the remaining args (0x140A1486C).
  - The movie's `AS2::MovieRoot` (the `root` that `gfx::Invoke` takes) is at `movie+0x18`.
  - DS2Fix hooks this function as `gfx::InstallExternal` / `gfx::AddExternalFilter` (patch `gfx.ExternalCall`).
- **Layout.** In `m_PageMC`, five row clips `m_Renderer1..5` (x 472 px, y 256 / 293.25 / 330.5 / 367.75 / 405, row
  text field 41 px tall) feed the `ScrollingList` `m_List` through `inspectableRendererInstanceName = "m_Renderer"`. A
  list with more items than rows scrolls. There is no scroll bar and no description field. The only other text is
  `m_TitleText` (htmlText, at y 177). **[C]** (SWF tags of `<dumps>\swf\038_genericselection`)
  - Depth 1: a full-screen dim shape.
  - Depth 3: the **frame**, an unnamed clip of sprite 16 holding one shape: a single 658 x 386 px rectangle filled
    with a clipped bitmap from `ui_img_PopUp_texturesheet` (external image). No 9-slice pieces. Its registration point
    is its **bottom-left corner** (shape bounds x 0..658, y -386..0).
  - `m_PageMC` frames 1-11 are an intro of the frame: zoom from scale 1.18 at (235.8, 531.95) down to scale 1.0 at
    (299, 501) **and a fade from alpha 0** (frame 1 places it with colour multiplier alpha 0/256, frames 2-9 raise it
    174, 211, …, 255, frame 10 clears it). The dim at depth 1 fades from alpha 10/256 to 102/256. Frame 11 runs
    `OnPageLoop` and stops; frames 18-22 zoom / fade it back out. So the frame finally covers
    x 299..957, y 115..501. The old note "reaches down to about y 532" was the first intro frame.
  - With five rows the last row (y 405) ends at about 442, 59 px above the frame's bottom edge. A sixth row at
    y 442.25 ends at about 480, on the frame's bottom border.

#### The Options screen (the game's own)

- Pause → Options does the following. **[C]**
  - `WindowManager.clearOverlayWindow()`
  - `pushWindow("ui_core/transitionscreen")`
  - `pushWindow("ui_inventory/charactermenu_optionsfrompausemenu")`
  - `setUITransition("Inventory")`
- That window (class `CharacterMenu_OptionsFromPauseMenu` → `charactermenu_optionsbase` → `charactermenu_base`) has
  these children. **[C]**
  - A `UIFlashControl` named `optionsFlash` with `FlashFile` **`ui_inventory/CharacterMenu_Options`**.
  - `SH_NavigationBar` and `SH_CategoryHeader`.
  - The C++ `OptionsMenu` control (`mOptionsMenu`). It is a `DSFlashFocusManager` with the script methods
    `updateOptions`, `refreshOptions`, `setOption`, `commitOptions`, `resetOption` and `hasDifficultyChanged`
    (strings around 0x141427D38).
- The Options movie lays out and runs its rows in its own ActionScript and only talks to the window through
  ExternalInterface (`updateOptions`, `setOption`, `onExit`, ...); the C++ focus items below exist in the exe, but
  the movie doesn't depend on them.
- Rows are script **OptionNodes** (`ui_inventory/optionnode_*`: `game_rumble`, `audio_musicvolume`,
  `video_gamma`, …). Each node has `getValue`, `setValue`, `getDefaultValue` and **`getFocusManagerID`** (for
  example `"game_gamepadlayout"`), and reads and writes `Game.getOptions().<Field>`. **[C]**
  - The C++ focus items are `OptionsFocusItem`, `OptionsSliderFocusItem`, `OptionsToggleFocusItem` and
    `OptionsButtonFocusItem`. They use the clip members `sliderInternal`, `sliderToggle`, `button` and
    `txtDescription`, and the IDs `PanelID` / `OptionsID` (around 0x14142F0C8).
  - So each row is bound **by name/ID to a clip that is laid out in the CharacterMenu_Options SWF**. It is not a
    data provider. **[L]**
- Value changes: the focus items call `OptionsMenu.setOption(optionName, value)` and the node's `setValue`.
  `commitOptions` runs on exit and writes the options file. **[C for names, L for flow]**
- Back from Options runs `onExit` → `commitOptions` (plus an autosave if the difficulty changed); from the pause
  menu it returns to the pause menu, from the title menu to the title menu.
- The `Page_Options` / `ControllerSettingsMC` in `041_CharacterMenu_MoveList` is a leftover page of the move-list
  movie, not the real Options screen. **[L]**

#### The title menu entry

As built: the row's item is an empty movie clip made with `_root.createEmptyMovieClip` (an object with `label` and
`action` members is all the list and the click handler need; no `Object()` call), inserted with
`g_MainMenuDataProvider.pop` / `push` before Exit to Desktop. Choosing it doesn't open the F2 menu: DS2Fix keeps
`handleMenuAction "ds2fix_settings"` from the game and calls `handleMenuAction "options"` itself (`gfx::CallGame`), so
the game opens its Options screen, which becomes the Mod Settings page (below).

- **Movie:** `ui_dlc/DLC_MainMenu` (dump `<dumps>\swf\022_DLC_MainMenu`, AS in
  `<dumps>\as\022_DLC_MainMenu`). It is the `FlashMenu` child of window `ui_dlc/dlc_mainmenu` (scripts.obsp
  around 0xDDD72D). There is an older `ui_shell/mainmenu` window with `ui_shell/MainMenu` (around 0xA3576F) with
  the same script methods; the Deathinitive Edition shows the DLC one ("Additional Campaigns"), but which one runs
  should be confirmed from the log (see below). **[C]** for both windows, **[L]** for which one is used.
  `001_startmenu` is only the "Press Start" screen.
- **How the rows are built: in ActionScript, not by the game.** `OnPageStart` (root frame 2) pushes
  `{label, action}` objects into `g_MainMenuDataProvider`: `$UI.MainMenu.ContinueGame` / `ContinueGamePlus`
  (`continuegame` / `continuegameplus`, picked by `A parent getGameClassification`), `$UI.MainMenu.Options`
  (`options`), `$UI.MainMenu.Credits` (`credits`), `$UI.MainMenu.DLC` (`campaignmenu`, only when one of the three
  campaigns is unlocked, `A Game isDLCUnlocked`), `$UI.MainMenu.ExitToDesktop` (`exitdesktop`, `A Platform isPC`).
  It assigns it to `m_PageMC.m_MainMenu.m_Menu.m_List.dataProvider` and hides unused row clips. **[C]**
  So unlike the pause menu there is no `Callback_SetButton*` traffic from the game to rewrite.
- **Click → game:** `OnMenuListItemClick` reads `selectedItem.action` and calls
  `ExternalInterface.call("A","parent","handleMenuAction", action)` (except `campaignmenu`, which switches to the
  sub-list in the movie). The window script's `handleMenuAction` maps the strings to `continueGame`,
  `displayOptions`, `displayCredits`, `showExitConfirm`, …. Esc (keyUp, `DSConst.KEYBOARD_ESCAPE`) on the main list
  calls `onReturnToStart`. **[C]**
- **Layout:** `m_PageMC.m_MainMenu` (sprite 22, at (318, 509), slides in on its `show` label) → `m_Menu`
  (sprite 21) with **five** row clips `m_Item1..5` (x -201, y -109 / -67 / -25 / 17 / 59, 42 px apart) and the
  `ScrollingList` `m_List`. Five rows are exactly what a PC player with campaigns unlocked already has, so a sixth
  row needs a duplicated row clip (the same `duplicateMovieClip` + `setUpRenderer` + `renderers.push` trick as the
  pause menu, here at y 101) or the list scrolls. There is no frame behind this list, so no frame to resize; check
  that y 101 + 509 = 610 doesn't collide with the ticker (`m_TickerMC` at y 627.5) or the navigation bar movie.
  **[C]** positions, **[U]** visual fit.

Dumps: `<dumps>\swf2\CharacterMenu_Options.swf` and `SH_CLIK_Library.swf` (AS in `<dumps>\as2`).

#### The Options movie **[C]**

- `m_PageMC` (sprite 82 `Page_Options`, at 0, 0 on a 1280 x 720 stage): `OnPageStart` on frame 1, `OnPageLoop` on 7.
  Children: the header clip (depth 5, sprite 54: `mc_menuHeader1BG` + the text "$UI.Character.Header.Options"), panes
  `m_OptionPane1..4` (Game sprite 69 at (320, 419), UI 67, Audio 66, Video 65), tab icons `m_OptionPaneSelector1..4`
  (`Button_Game`, `Button_UI`, `Button_Audio`, `Button_Video`, exported, at x 161 / 216 / 271 / 326, y 189),
  `m_LeftCategoryButton` / `m_RightCategoryButton` (112 / 390, hidden on PC), `m_LegalText`.
- Rows are imported from `SH_CLIK_Library`: **`ClickableSubHeader`** (class `com.darksiders.components.ClickableSubHeader`
  extends `gfx.controls.Button`: `text`, `enableToggle`, `toggled`, dispatches `toggle` on click; row art 314 x 48,
  label field 17..265 px, checkbox `m_Toggle` at x 271), **`SliderSubHeader`** (extends Button: `text`, `sliderMin`,
  `sliderMax`, `sliderValue`, `sliderInterval`, `CustomSliderText(row)` for the value text, else "v / max";
  dispatches `change`; label above a `gfx.controls.Slider` `m_Slider`), and **`Header`** (`gfx.controls.Label`, the
  pane title, 24 px). In the Game pane: title at y -259, toggles 39 px apart from -160, sliders about 62-64 px.
- `OnPageStart`: fills `g_OptionLookup` from the Game / UI / Audio rows, calls `A parent querySupportPCOptions` (the
  game answers `CallbackSupportPCOptions(bool)`), then (PC) the Video rows and `queryGraphicsSettings`, `updateOptions`
  (`CallbackUpdateOptions(obj)` sets every row by its option name), listeners (`onToggleOptionChange` /
  `onSliderOptionChange` → `A parent setOption (optionName, value)`), counts `m_OptionPaneSelector<n>` into
  `g_LastCategory` with click listeners, `changeCategory(1)` (shows `m_OptionPane<n>`, `displayFocus` on its icon,
  focuses `defaultSelections["m_OptionPane" + n]`), and adds `focusIn` → `onFocusIn` to everything in `g_OptionLookup`
  (`onFocusIn` → `updateNavItem` → `A parent updateNavigationButton accept/cancel/context1`).
- `handleInput`: Esc keyUp / CANCEL / START → `A parent onExit`; L2 / R2 → previous / next tab; the rest goes to the
  focused row (left / right to sliders), then CLIK's `FocusHandler` moves the focus with `Selection.findFocus`.
- From the pause menu the window is `charactermenu_optionsfrompausemenu`, from the title menu
  `charactermenu_optionsonly`; both use the same movie and the same calls.

#### The takeover

- Request: the pause menu's Mod Settings row reaches the game as its Options row; the title menu row as
  `handleMenuAction "options"`. `modpage::Request` arms the page for 20 s.
- At `querySupportPCOptions` (mid `OnPageStart`, every name lookup of the game rows already done) DS2Fix:
  copies the Game pane once per tab (`duplicateMovieClip`, depth 300+), renames the game's panes `ds2fixGamePane<n>`
  (hidden) and the copies `m_OptionPane<n>`; hides the copy's own rows; duplicates its `m_Rumble` (checkbox) and
  `m_AimSensitivity` (slider) rows and its Header (section headings) inside the copy; sets the rows up (text, toggle /
  slider values, `optionName` `ds2fix_<index>`, `g_OptionLookup` and `g_ToggleOptions` entries, the movie's own
  listeners, `defaultSelections`); renames / copies the tab icons; sets the header text to "Mod Settings"; and drops
  the query, so the movie takes its console branch (no PC video rows, whose default selection `m_Vsync` the copies
  don't have). The rest of `OnPageStart` wires the tabs and focus listeners for us.
- Title: the header's own text field reads "Mod Settings: <tab>" and follows the open tab (`TitleTick`), the tab's name in the
  chosen icon's blue (`ColourTabName`, `setTextFormat` on that part). The black band behind it ends too early
  for the longest name, so `WidenTitleBand` measures the longest title over all tabs, puts a masked copy of the band's left part behind and moves the
  original right by the same amount on every tab (`modpage::BandShift`). Measured at 2560x1440: 135 px longer, "Mod Settings: Accessibility" ends at x 519.
- Slider value text: the row's `_label` holds DS2Fix's text and `CustomSliderText` is set to the row's inherited
  `Button.__get__label` (returns `this._label`), so every redraw of the row shows it. Sliders run over whole steps
  (`settings::StepIndex`, `m_Slider.snapping = true`).
- Long labels: the rows' CLIK `Constraints` would reset the text field at each redraw, so `disableConstraints` is set
  and `constraints` nulled; the label is then scaled down (to 60 % at most) to fit 250 px (checkbox rows) / 400 px
  (sliders).
- Scrolling: rows outside the pane area (y -195..214 in the pane) are hidden, except the next focusable row above and
  below, kept visible at alpha 0 for `Selection.findFocus`; at every `updateNavigationButton accept` (each focus
  change) the focused row is scrolled into the area. A change on a row that was such a stand-in within 0.6 s of
  getting the focus (a mouse click on the empty space below the list) is undone.
- `setOption ds2fix_<i>`: kept from the game, `settings::Write` (ini + apply), log line
  `Mod Settings: '<label>' = <value> (DS2Fix.ini [section] key = <ini text>)`. Key rows capture the next key on the
  frame tick (input blocked, Esc / pad B cancel, blocked until the key is released). Action rows run their action.
  Disabled settings (`Setting::enabled`) get `disabled = true` and are refreshed after every change.
- `onExit` passes to the game (it commits its own, unchanged, options and goes back). Back returns to the pause menu or the title menu.

### How Restart from checkpoint works

The pause menu row is added like Mod Settings (`src/menu/native.cpp`). Choosing it hands the game a Quit choice, so the game opens its own Quit confirmation, which DS2Fix retitles; No and Back go to the game as usual. Yes is kept from the game and runs, through the game's own ActionScript-to-script bridge, the same calls as the game's "Load Last Save" script module: `Save.loadContinueGame()` (queues a load of the active save slot, the save the main menu's Continue loads), `WindowManager.setWindow("ui_core/loadingscreen")` (closes the pause menu, shows the loading screen) and `WindowManager.setUITransition("ui_hud/hud", "Hud", 3)`, the same sequence as the game's own in-game Load Game. Each call, its result, the load as it goes (save manager, game state, new player object, window in front) and the return to gameplay (with the player's position) are written to `DS2Fix.log`.

The box itself (`ui_core/genericpopup`, also the game's Quit, shop and sacrifice questions) has one layout for the longest
text. At its `ShowDialog` DS2Fix moves Yes / No up under the question and ends the frame below them
(`src/popuplogic.h`, unit tests in `tests/test_popup.cpp`). The movie is recognised by where its title and question are. A
text field's `_y` is its top edge, and the fields' bounds start 2 above their place in the SWF's tags, so it reads
175 / 247, not the tags' 177 / 249.
A box that isn't recognised is logged. Which row is lit is the game's
choice (Yes); only the pause menu's test modes preselect a row.

### The pause menu on wide screens (issue #5)

The pause menu and the other lists (window `ui_core/genericselection`) have a fixed `Size` in scripts.obsp, where the
Yes / No popup (`ui_core/genericpopup`) has `AnchorRelSize`, the screen's size. The engine scales that Size by the
screen's height and puts it at 0,0, so the movie's viewport is a 16:9 box at the left edge: 1920x1080 at 2560x1080 and
3840x1080, 2560x1440 at 3440x1440 (read in the SetViewport hook before DS2Fix changes anything, on the first opening, at
every wide size, with the pad). At 16:9, 16:10 and 4:3 it is the whole screen. The popup's viewport is right, but the
shade of both movies is a 1280 x 720 rectangle, so it ends at the stage's edges. `fixes/dialogwide.cpp`
(`src/dialogwidelogic.h`, unit tests in `tests/test_dialogwide.cpp`), called from the SetViewport hook: the list gets
the whole screen as viewport and centres itself; its UIFlashControl (MovieImpl +0x13A0) and the window above it get the
same width (+0x11C, times the scale at +0x130), because the engine's hit test (0x140C9AE24) only gives a control the
mouse inside that rectangle, which at 32:9 ends in the middle of the centred menu; left / top stay 0, as the game hands
the movie screen pixels. The shade's sides are drawn in the list inside the shade's own clip (`m_PageMC` depth 1, fades
with it) and in the popup on `m_PageMC` (its shade is a static 60 % black), with the clip's edge smoothing off
(`edgeaaMode` 2): with it on, a lighter 1 px line showed where the pieces meet. Always on.

The item popup (`ui_core/InfoDialog`, issue #6) has the fault one level down: its window has `AnchorRelSize`, the movie's
control in it a fixed `Size` of 1280 x 720. A scan of scripts.obsp for that Size (bytes 0B 02000000 03 1280.0f 03 720.0f) gave the
other windows built that way; the full-screen dialogs among them are `dialogwide::Kind::Panel` (viewport and control
widened, no shade: they have none). Any other movie given the 16:9 box at the left edge is named once in the log
(`Menus: '...' has a 16:9 area at the left edge`).

Other movies there (`dialogwide::KindOf`, all in `fixes/dialogwide.cpp`): the menus' background (`Menu_BG`, kind Cover) and the
wipe as a menu closes (`MenuTransitionOut`, kind Stretch, also given the 16:9 box) get a bigger `_root` (`Fill`). The character
menu's pages (kind Page, Mod Settings is one) have a 50 % black rectangle of their own over that background, -7..1283 wide
(0..1280 on Skills), a plain shape at `_root` depth 1: the same is drawn beside it in a clip at depth -16384, with the one
pixel under the rectangle's soft edge at the opacity that evens it out (`SeamAt`). The map screen's plain background is a
`_UIControl` with the material `ui_chronicle_solidbkgrnd`, first child of the movie's window, drawn H * (16/9) / aspect high:
setting its size (also through setSize, vtable +0x150) changes nothing, its vertical scale (+0x134) does. `dialogwide::Forget`
(from the movie destructor hook) drops what is known of a movie: the wipe is made at the address of the menu just closed.

The title's screens: the save list, the autosave notice and the credits have their background as `_root`'s clip at
timeline depth 1, 1280 x 720, which is made bigger about the stage's middle (kind Backdrop, `SpanLayers`); the Start Game screen
(`startmenu`, kind Start) has everything but the button in that clip (`whatever`), so the logo grows with it: enlarging only its
picture layers left the middle brighter. The credits also get the 16:9 box and an 83 % black layer over the background (measured,
17 % of it shows), the death screen the box and solid black: both get the same beside the stage (`TopSides`). The title menu's
fade (`m_PageMC`, depth 31) gets its black drawn wider inside the fading clip. Seen at 2560x1080: these, the loading screen, options,
a conversation, Vulgrim's shop and Respec popup, the boss bar, the tome's page, the three-panel tutorial popup and the picture popup
("New Campaign"). The shop's "Random Item" and quest reward popups (`genericitempopup`, `merchantquestrewardpopup`, kind ShadedPanel)
were centred, but their own shade (60 % black, measured) is as wide as the stage: they get the question popup's sides (`ShadeSides`).
The scripts open the first group through `Info` (class InfoWindowManager: createInfoWindow, create3PanelWindow, createImageWindow,
createShardInfoWindow, createWeaponUpgradeInfoWindow, createChallengeWindow). media.upak has no movie named ShardDialog or
WeaponUpgradeDialog (name hash search; the shard window opened without a movie), and worlds.bin has no use of the challenge popup or
its result screen (only a sample script has). InfoDialog's Accept takes no click at any size
(`navbar.cpp` leaves popups alone).

**The menus' bars on wide screens** (`BarsOf` in dialogwidelogic.h, `ExtendBars` in dialogwide.cpp): the button bar is a plain shape of
SH_NavigationBar (x -43.8..1315), the title bars are shapes of each page's movie, so none can be stretched alone. Black with a rough edge
is drawn from the bar's solid part to the screen's edge, in a clip of its own under the rest (`ds2fixBars`; on the character pages inside
`ds2fixSides`, in the save list inside m_PageMC, above its background). The heights were measured at 2560x1080; Options and Mod
Settings have their title 37 units lower. The self-check sees that they reach the edge, not that they line up: look at a picture.

**The Level Up box of possessed items** (`LevelUpSides`): the box (`_root.m_LevelUp` of the inventory's movie, placed at 638, 319) lays a white
rectangle over the page, 1284 units wide from x -1; its timeline ends at 51 / 256 opacity. Changing that shade's own transform makes it opaque
white, so the same white is drawn beside the stage inside the box (`ds2fixSides`) and comes and goes with it. The title bar's end is drawn
again on top. That clip sits above the game's shade (`kLevelUpDepth`): below it, the shade's first unit showed as a pale line in the black bar.
The feeding page's label `m_PossessedFeedInterface.m_PossessedMaxLevel` stands at x 1308,
just outside a 16:9 picture, and showed as a red spot on wide screens; it is hidden there. Seen at 2560x1080: the same brightness on both sides of x 320 and 2240 (within 4 of 255 at three heights), no line. Not seen at 32:9.

**Wide-screen self-check** (test sessions, `SelfCheck` in dialogwide.cpp): one line per movie and showing, `Menus: check
'<movie>' 2560x1080: ok`, from the background's bounds read back from the movie; the regression run counts them for the
screens in its list. The Level Up box's line comes as soon as the inventory opens (the box is there, hidden).

### Pause menu rows after a resolution change while it is open

Changing the resolution with the pause menu up (dev `res=` through a DS2Fix_devcmd file, 2560x720 -> 1920x1200) left
only the five rows of the SWF's own row clips on screen; Mod Settings and Quit Game, which sit in the row clips DS2Fix
duplicates (m_Renderer6 / 7), were not drawn, the frame kept its seven-row height. Read back from the movie in that
state: both clips there, `_visible` 1, `_alpha` 100, their text set, the list with 7 renderers and 7 items, rowCount 7.
Hiding them for one draw and showing them again brought them back. So after a device reset (d3d9hook before-reset
listener) the pause menu's draws count down (menu/native.cpp RedrawRowsAfterReset): two draws for the UI re-init, one
with the added rows hidden, one with them shown (log: "Native menu: N added pause menu row(s) drawn again after a
device reset"). Seen in game: all seven rows at 1920x1200 and back at 2560x1440. The title menu's duplicated row was
not checked.

### The health block on the Character Stats panel (wide screens, issue #3)

The character menu's Character and Inventory pages draw a second copy of the HudHealth movie (medallion, XP / health /
wrath bars) over the Character Stats panel. The panel is part of the menu's own movie, shown whole and centred; the copy
is a control with its own viewport, which the game takes as fractions of the window: 1669,388 960x409 at 2560x1440,
1669,291 960x307 at 2560x1080, 1669,194 960x204 at 2560x720, 1251,324 720x341 at 1920x1200 (= 834.5, 194, 480 x 204.8 of
a 1280 x 720 screen, each axis scaled on its own). So it leaves the panel on every screen that isn't 16:9: ~220 px to
the right at 2560x1080 (~300 at 3440x1440), beside the whole menu at 32:9, ~10 px too high at 16:10. The game's own bug:
these are the viewports as the game hands them over, before DS2Fix changes anything (the HUD layout only moves the HUD's
copy). `fixes/hud.cpp` `MenuHealthViewport` (in the SetViewport hook) gives a HudHealth movie that isn't the HUD's the
same stage rectangle mapped as the menu is shown (`src/menuhealthlogic.h`, unit tests in `tests/test_menuhealth.cpp`);
16:9 keeps the game's numbers. Always on. The shops draw no such block (the Buy / Sell pages of Vulgrim's shop: only the
merchant and navigation bar movies), nor do the other character menu pages. The HUD layout presets and corners don't
change it. `res=` at launch doesn't hold a 21:9 size under borderless (the back buffer stays the monitor's), so 21:9 is
tested by the live change.

### How the menu text size and the item name tags work

Gate: `fixes::menutext::kItemTagsAvailable` (`menutext.h`; false keeps RarityName() / LevelMarker() off and greys the
rows). The menu text size was never gated.

`src/fixes/menutext.cpp` (settings, the list dialog zoom), `src/fixes/itemhelp.cpp` (item screens),
`src/menu/modpage.cpp` (tooltips).

- **Why not every menu:** the game's menus are fixed layouts of fixed-size text fields (the inventory's property cells
  236 px wide in two columns, the Options rows, the character stats at the screen's right edge); larger text there is
  cut or runs into the next element. Scaling whole screens (the inventory page) would push the panel over the grid and
  the stats off screen. So only these grow: the More Info description (`ScrollingTextBox.m_Text`: after each new text,
  `setTextFormat` with the TextFormat that `getTextFormat()` gives for the whole text (only what is the same across it,
  so DS2Fix's coloured spans stay) and size = the first character's size x k; then the component's own reset: `_y` 0,
  `m_Scrollbar.setScrollProperties(1, 0, height)`, position 0, shown when taller than `m_BaseHeight`); DS2Fix's panel
  text (`ds2Ability`, `ds2Help`: base size x k, then the usual step down to 75 % of that and the backing); the Mod
  Settings tooltip (font size and width x k; `TipPlace` keeps it on screen, unit tested at 150 %); and the list dialog
  `ui_GenericSelection` (pause menu): `m_PageMC` zoomed about its frame's centre, at most as far as the frame stays
  on the 1280 x 720 stage, once its intro (frames 1-10) has played and not during its outro (18+); the size is read
  every draw, so a change in Mod Settings or with the dev toolkit's set= applies at the next open. The frame's box is
  the unnamed clip at depth 3 of `m_PageMC` plus native.cpp's lower piece `ds2fixFrameLow`, not `m_PageMC`'s own
  bounds: the full-screen dim is `m_PageMC`'s depth 1, so those bounds are the whole screen and nothing was zoomed. Not
  zoomed: logged once per open with the reason (`MenuText: list dialog NOT zoomed: ...`).
  With More Info open above 100 %, the item's name line under the box (`m_ItemHeader`, `m_LevelRequirement`), which
  shows through faded and ran into the larger first line, is hidden until More Info closes.
- **Item name tags:** in the item list entry builder hook (every item screen), for entries with `isEquipment`: the
  entry's `name` gets " (<rarity>, level too high)" (`itemhelplogic::NameWithTags`); the rarity word only when the
  entry's `container` is a weapon, armor or talisman container (`itemhelplogic::RarityContainer`: gear such as
  Redemption is equipment with rarity 0 and showed "(Common)"; other containers logged once each). Rarity = the entry's `rarity`
  (item+0x308, else the description's Rarity): 0..3 named after the item generator's tiers `LevelRange_Rarity_Common /
  Enchanted / Rare / Elite` **[L]** (order not confirmed against the frame colours), 4 = legendary (every legendary's
  Rarity) **[C]**, 5 = possessed (RarityLevels[5] carries the Possessed pickup title) **[C]**. Too high = the entry's
  `levelRequirement` above Death's level (`leveldefer::PlayerLevel`); the inventory's own red level text
  (`m_LevelRequirement`) is unchanged. Order of the rarity words **[C]**: every weapon's `RarityLevels` in
  scripts.obsp lists the PickupTitles `...Common`, `...Enchanted`, `...Rare`, `...Elite`, `...Legendary`,
  `...Possessed` in that order (index = the entry's `rarity`). The game has no localized rarity words (only whole
  per-item PickupTitles like `$Item.Weapons.Heavy.Hammer.Rare.PickupTitle`), so the words are DS2Fix's English ones;
  tiers 1 and 3 are shown as Uncommon and Epic (a design choice). A name that starts with the same word
  (any case, whole word + space: the game's "Possessed Double Scythes") loses it in front
  (`itemhelplogic::DropRarityPrefix`), never a UserCustomName (`rename::CustomName`; rename not ready: nothing dropped);
  in other languages the game's names don't start with the English word, so nothing is dropped. RarityName is on by
  default, LevelMarker off. Only the list
  entry's `name` changes: a renamed possessed weapon's UserCustomName (item+0x358, 32 characters) is not touched, and
  the rename editor starts from UserCustomName, not from the shown name.
- **Possessed names in red** (always on): the game colours names from
  ActorGlobals (scripts.obsp, package base/actorglobals) `ItemNameRarityColors` = Common (0.8, 0.8, 0.8), Enchanted
  (0.25, 1, 0.25), Rare (0.3, 0.6, 1), Elite (0.6, 0.25, 1), Legendary (0.93, 0.89, 0.49), Possessed (1.0, 0.89, 0.63)
  **[C]**: ActorGlobals+0xC8, read by 0x140717D2C (rarity -> colour), which the list entry builder (written as
  `0x%02x%02x%02x` of value x 255 into the entry's `color`) and the HUD item pickup popup's title (HudItemPopup,
  itemTitleMC) both call. The red is `ItemEdgeRarityColors[5]` = (1.5, 0.25, 0.25) (ActorGlobals+0xE8, read by
  0x140717DF0 for the outline of a pickup on the ground); `ItemActorRarityColors` (+0xD8) has (1.5, 0.35, 0.25). The
  translated pickup titles have no colour markup ("Possessed Double Scythes"). itemhelp sets the
  entry's `color` to "0xff3f3f" (the edge colour clamped) for rarity 5 (`itemhelplogic::EntryNameColour`); the movies
  colour the header and rows with it. The pickup popup is native and left as it is.
- **Possessed tile frames in red** (`fixes/possessedframe.cpp`, `possessedframelogic.h`): every item tile is
  SH_CLIK_Library's `InventorySlot` (sprite 253; dump
  `<dumps>\swf2\SH_CLIK_Library.swf`, AS `<dumps>\as2\SH_CLIK_Library\...\InventorySlot.as`). Its
  `updateAfterStateChange` sends `m_Frame` (ui_IconFrameMC, sprite 251), `m_HL` (HighLightMC, sprite 172, placed on the
  button's "over" frame only) and `m_Equipped` (sprite 244) to frame `rarity + 2`; labels 1 blank, 2 common, 3
  enchanted, 4 rare, 5 elite, 6 legendary, 7 possessed **[C]** (SWF). `m_Frame`'s frames are one shape each (245..250),
  all bitmap fills of the same texture (bitmap 2, `ui_IconFrame.dds`), each from its own region (shape 249 at texture
  x 64, shape 250 at x 128): 7 is a pale grey-green, outline median ~(175, 167, 131) with no transform.
  `m_Equipped` colours its border by timeline colour offsets on its child (multipliers 0; legendary 255/204/0,
  possessed 255/102/0); `m_HL` by multipliers (possessed 256/64/3: already orange-red, left alone). Neither `m_Frame` nor
  `m_Equipped` is moved by the slot's timeline after frame 1, so a scripted transform stays. DS2Fix: every draw of
  the inventory movie (`itemhelp::InventoryRoot`) or the merchant movie (`shop::MerchantRoot`) reads each shown tile's
  `m_Frame._currentframe`; on 7 it sets `m_Frame`'s `transform.colorTransform` to `_root.ds2PossRed` (multipliers =
  the names' red 0xff3f3f / the art colour: ~1.46, 0.38, 0.48; offsets 0; measured outline ~(207-241, 65-84, 61-79)
  like the name's) and `m_Equipped`'s to `_root.ds2PossRedEq` (multipliers 1/0/0, offsets 0/63/63: its flat orange
  becomes exactly 0xff3f3f), on any other frame back to
  `_root.ds2PossPlain` (identity) if DS2Fix had tinted it. The movie never tells the game when a tile changes item
  (CLIK lists hand renderers new data on scroll / refresh in ActionScript), hence the per-draw read; state per tile in
  C++ plus a marker `m_Frame.ds2Red` for a movie seen again after a window switch. Tile lists: inventory grid
  `m_PageMC.m_ItemSelection.m_Inventory.m_InventoryListRenderer1..21.m_Slot` (gate `m_ItemSelection._visible`),
  overview `m_PageMC.m_CategoryList.m_Renderer1..8.m_Slot` (LargeCategoryButton; gate `m_CategoryList._visible`),
  sacrifice `_root.m_FeedableInventory.m_InventoryListRenderer1..21.m_Slot` (gate its `_visible`), merchant
  `m_PageMC.m_Renderer1..N.m_Item` (MerchantListItemRenderer, 4 in the SWF). `EquipSelectorDropDown` also holds
  InventorySlots but is placed in none of the dumped movies. Not covered: HUD gear icons (HudActiveGear /
  hudcanvas `frame.gotoAndStop(rarity + 2)` on their own clips). Logged: `PossessedFrame: colour transform ready`,
  `first red frame ...`, per tile changes (16), and per screen `closed: N draws, X us per draw (max Y)`. Dev toolkit
  `possframe=0|1` (the switch) and `possct=<rm>,<gm>,<bm>[,<ro>,<go>,<bo>]` (the frame transform, live) run in menus.
- **Fitting a tagged name:** the name fields have no auto-size and cut a longer text (inventory header
  `m_ItemSelection.m_ItemHeader.textField` 379 units at size 24; sacrifice screen `m_PossessedFeedInterface.m_ItemHeader`,
  `m_PossessedName` 333, `m_TitleText`). With a tag setting on, itemhelp's inventory draw listener measures each of
  these fields when its text changes, at the game's size (the first character's size, read before DS2Fix changed it);
  wider than the field minus its 2-unit gutters: `setTextFormat` + `setNewTextFormat` with the size
  `itemhelplogic::FitSize` gives (base x room / width, rounded down, at least 60 %). The next text is measured at the
  game's size again. Logged: `ItemHelp: name "<text>" in <field>: W wide, room R[, size a -> b (W' wide)]` (40 per
  session). Not while the rename editor is open (it measures the header itself; `itemhelp::HeaderToGameSize` puts the
  size back before it measures).
- **Merchant screens** (ui_merchant/MerchantMenu.swf: merchants, Vulgrim, the trainer; `shopnamelogic.h` has the
  fields and the font): list rows `_root.m_PageMC.m_Renderer1..4.m_ItemName.m_Text` (character 48, `$MenuFontLarge` 22,
  460 px: room 456) and the highlighted item's header `_root.m_PageMC.m_Merchant.m_ItemName` (character 75, 20, 532.65
  px: room 528.65); no autoSize / wordWrap / maxLength, nothing in the AS shortens a name. The trainer's header
  (`m_Trainer.m_ItemName`, 24, 530 px) shows skills only (never tagged). In ems at the game's size the rows give 20.7
  and the header 26.4 against the inventory header's 15.8, so every name that fits the inventory fits there; only a long
  name with both tags gets too wide for a row ("Scepter of the Deposed King (Legendary, level too high)" 500.6 at 22:
  size 20). itemhelp's draw listener runs the same fit on these fields while `shop::MerchantRoot()` is drawn (fixed
  paths only); the rows get `setTextFormat` only (no `setNewTextFormat`), so the next item's name the renderer sets on
  scrolling comes in at the game's size. The font: `$MenuFontLarge` is Ascender Serif (font_default.swf, DefineFont3 id
  1); the game's textWidth is its advances' plain sum at the size, without kerning (matches every width logged in the
  inventory within 1 px; unit tested). The tome (`ui_tome/tomemenu`, TomeMenu.swf):
  items have a name only in its Share view (the item picker for sending a gift; the gift view shows a gift's items as
  icons, `m_GiftItemMC.m_Item1..5`): `_root.m_PageMC.m_ShareMC.m_ItemHeader.textField`, SH_CLIK_Library's `Header`
  Label (sprite 258, character 257, `$MenuFontLarge` 24, -40..7619 twips = 382.95 px; read back in game: `_width`
  382.95, "Chaos Fang (Legendary)" textWidth 238.6) = the inventory header's field; `OnInventoryItemChange` sets
  `.text = name` and the textField's colour. itemhelp fits it like the inventory header while the `ui_tome/` window is
  in front (the movie found by its URL `tomemenu`; log `ItemHelp: tome movie found`). The Share view opens with
  `moviecall=tomemenu|_root.toggleMode(share)` (it lists Steam friends to send to: never press Select there).

## Inventory, items and loot

### How the item panel explanations work

`src/fixes/itemhelp.cpp`: the explanation of each named special ability (and "Scales with Death's level.") under
the inventory panel's property rows and in the More Info description of every item screen; also the comparison
rows dropped for properties only the other item has, menu scrolling off in the inventory grid, wheel scrolling of
More Info and the equipped "E" in the grid. Tags: **[C]** confirmed from code/data, **[L]** likely, **[U]**
unverified.

#### Where the property rows come from

- `getItemDetails` is a callback the movie calls; the CharacterMenu registers it at 0x1401984D1, handler
  **0x1401A3CF8** **[C]**. The handler looks up the item (0x1401A4998), calls the **item details builder
  0x1402BE52C** and then calls `MovieRoot::Invoke(path, nullptr, &rows, 1)` (MovieRoot vtable slot 0x160, the same
  function DS2Fix's `gfx` hook sees) with the callback path the movie passed in **[C]**.
- The same builder is used by the getItemDetails handlers of ChronicleMenu (0x14022D660), MerchantMenu
  (0x1402504C8), TomeMenu (0x14027B0D4) and two others (0x14019B8E8, 0x140298F64; QuickMenu registers one too)
  **[C]**. One hook covers all item panels.
- **Builder 0x1402BE52C** `(owner, item, GFx::Value* out, movie, bool, bool)`, `movie+0x18` = MovieRoot **[C]**:
  1. `root->CreateArray(out)` (vtable 0x110).
  2. For each item modifier `i < min(item+0x340, 10)` (modifier object from 0x14024AC14): creates an object
     (`root->CreateObject`, vtable 0x108) with
     - `name` = the modifier's `ModifierLabel` (string at modifier+0x330), a **localization key** such as
       `$Item.Attributes.CriticalDamage` (labels are passed as keys; the Stat builder below does the same with
       `$UI.Character.PlayerStats.Level`) **[C]**;
     - `attributeID` (int, from 0x1402BC560; -1 when unknown), `value` (string from 0x1402BC560, e.g. `64-84`
       via `%i-%i`, `+150%`), `possessable` (bool, only for possessed weapons), `diff` (int, vs the compared item);
     - pushes it (`ObjectInterface::PushBack`, vtable 0x78).
  3. A second loop adds rows for properties of the compared item.
  For the Special Ability row the `value` is the modifier's `DisplayedValueOverride` (key
  `$Item.Attributes.Legendary.<Name>`) or its translation **[L]** (not traced; the code handles both).
- **Item list entry builder 0x1402BD550** `(item, GFx::Value* outObject, movie)` **[C]** (17 call sites: the
  character/inventory, chronicle, merchant, tome and quick menus). `root->CreateObject(out)` then members `name`
  (item vtable 0x4F0), `description` (item vtable 0x4B0), `isNew`, `image`, `rarity`, `levelRequirement`, `color`,
  `container`, `containerIndex`, `canFeed`, `equipped`, `isEquipment`, `canEquip`, `canDrop`, `possessed*`,
  `consumable`, `quantity`, `transactionQuantity`. Both strings go through 0x1400C1BFC (name string handle -> C
  string) and are set as plain type-6 strings.
- Item modifiers, as the value helpers 0x1402BC560 / 0x1402BCFF0 read them **[C]**: `item+0x338` = modifier
  pointer array, `item+0x340` = count; modifier `+0x330` = `ModifierLabel` handle, `+0x350` / `+0x358` =
  attribute modifier array / count. For the row value the game uses the first attribute modifier: when its
  `+0x38` handle (`DisplayedValueOverride`) is set, the value is that string, else a number. So the Special
  Ability row value is the key `$Item.Attributes.Legendary.<Name>` (the movie translates it).
- **Localization lookup 0x1400BAB90** `(const char* key, Entry** out) -> bool` **[C]**: strips a leading `$`,
  looks the key up in the language table (0x141EEC708, tries the platform-specific variants first); `Entry+8` is
  the translated C string. The script function `Game.getLocalizedString` (binding 0x140146528) is a wrapper.
- 0x1402BF9A8 builds the player stat block `Stat0..Stat9` + `Label`/`Diff` (Level, Experience, weapon DPS) **[C]**.
- GFx 4 `ObjectInterface` slots used: release 0x10, GetMember 0x20, SetMember 0x28, GetArraySize 0x50,
  GetElement 0x60, PushBack 0x78. 0x10/0x20/0x28/0x78 are confirmed by the game's own calls (GetMember on clip
  names like `txtValue`, PushBack in the builder); 0x50/0x60 follow the GFx 4.1 header layout that those match
  (InvokeClosure at 0x38 shifts everything after Invoke by 8) **[L]**.

#### Does the game have its own descriptions?

- **Per property: no.** There are no `$Item.Attributes.*.Desc` / tooltip keys in the exe or in `scripts.obsp`
  (all 83 `$Item.Attributes.*` keys are labels only) **[C]**. No codex/tip entries for stats were found.
- **Per item: yes, for legendary/unique items.** `$Item.Weapons.Legendary.<Class>.<Item>.Description` and
  `.PickupDetails` (e.g. `...Scythe.BheithirsTalons.Description`), `$Items.Talismans.<Name>.Description`. These go
  into the item's `description` (builder 0x1402BD550) and are probably what "More Info" shows **[L]**. The
  translated text is in `media.upak` (compressed), so its wording (lore vs mechanics) is not known **[U]**.
- So DS2Fix writes its own English explanations, kept in tables in `itemhelp.cpp`.

#### Special abilities: what the data says

The 25 `$Item.Attributes.Legendary.*` keys: Absolution, Arcing, BheithirsFire, BlackenedHeart, Blademaster,
Bloodlust, DarkTalons, Defile, Demonfire, Demonheart, Execution, Fate, GazeOfSaron, Gnomad, Grim, Hoardseeker,
LichLightning, Lifebane, MidasTouch, MightOfSaron, Mortis, SearingVenom, Shielding, Skeletal, StaticShock.

Source: `media\scripts.obsp` decoded with a local decoder script (item packages `weapons/...`, `items/talisman_*`,
enhancements `items/enhancement_*`), plus the strings of each item's script bytecode (method and member names).
Every special ability row is an `ItemModifier { ModifierLabel = $Item.Attributes.SpecialAbility,
AttributeModifier { Attribute, Value/ValueTable, DisplayedValueOverride = $Item.Attributes.Legendary.<Name> },
WeaponCombatEffectModifiers [...] }`.

| Ability | Item | Data / script | Conf. |
|---|---|---|---|
| BheithirsFire | Bheithir's Talons (scythe) | +FireDamage (weapon Damage table); every hit applies fire damage (HitInfo 1108); `Chance = 10` and `ApplyOnCritOnly` both apply `enhancement_elemental_fire_bheithirtalons` (burn: Duration 5, tick 0.5 s, Damage 20 + 2/level) | C |
| Demonfire | Demonflame Renders (scythe) | +FireDamage; crit applies `enhancement_elemental_demonfire` (burn 5 s) whose script plays `DemonfireAOECEffect` (radius 900, Damage 100) with a fire burst | C (burst trigger timing U) |
| Lifebane | Lifebane (scythe) | +IceDamage; every hit applies `enhancement_elemental_lifebane`: slow +0.1 per hit up to 0.7, `mFreezeEffect` (4 s), `mHealthMaxRestore 0.2` (meaning U) | L |
| Absolution | Absolution (axe) | +IceDamage; `Chance = 20` → `enhancement_elemental_absolution_frost` (4 s, slow to 0.65 time scale, extra ice damage, `sBlastEffect` radius 300) | C |
| DarkTalons | Dark Talons (claws) | Its Ice Damage modifier has `Chance = 15` FreezeCEffect; script: hit on a target in state `Frozen` plays `mSmashCEffect` | C |
| Arcing | Demon Storm (scythe, 10%), Spear of Storms (polearm, 20%) | +LightningDamage; `Chance` → AOE radius 400, MaxTargets 2, beam + lightning damage; crit → `enhancement_elemental_storming` (4 s) | C |
| StaticShock | Static Blades (scythe) | +LightningDamage; crit → `enhancement_elemental_static_shock` (3 s, tick 0.4, 40% impact, 10% `staticShockTransfer` to 1 enemy within 900) | C |
| LichLightning | Lich Spines (tonfa) | +LightningDamage; crit → extra damage (1-3), `enhancement_elemental_shock` + `enhancement_lich_spines_buff` on you (Arcane, 5 s, max 3) | C |
| Shielding | Sunder (polearm) | crit → `enhancement_sunder_buff` on you: Defense + Resistance (armor table) for 7 s | C |
| Defile | Barbed Defilers (scythe) | crit with `Chance = 50` → `enhancement_elemental_defile` (10 s, enemy `DamageMod` reduced by `DefileDmgReduction`) | C |
| Skeletal | Skeletal Axe of Rending | script: on hit, if `IsCritical` → `addHealth(Damage...)` | L |
| SearingVenom | Achidna's Fangs (claws) | FireDamage 30; script: crit on a monster → `addHealth(Damage...)` | L |
| Bloodlust | Savagery (gauntlets) | `Attribute = HealthDamageRange, Value = 150`; no script effect | U (read as a damage-range widening) |
| Execution | Executioner's Hooks (claws) | script: hit with `IsMaxDamage` on a monster → adds `enhancement_executioner_buff` (CriticalChance 100) until the next crit, `bonusCooldown` timer | L |
| Fate | Guillotine (scythe) | equips `enhancement_guillotine_buff` (CriticalChance from `GuillotineCriticalChance`), `updateMods` with `getCurrentComboCount` on each hit | L |
| MightOfSaron | Fists of Saron (gauntlets) | each hit on a monster adds `enhancement_might_of_saron_buff` (CriticalChance +3, 5 s, container MightOfSaron); crit clears the container | L |
| GazeOfSaron | Fists of Saron | crit with stacks → `GazeCEffect` (ApplyDamage, fire HitInfo 1100) scaled from `BuffStack` / target `HitPoints` | U |
| Gnomad | Gnomad (scythe) | script rolls on hit and plays one of `sProcEffects`: fire, frost, shock (each with damage) or DamageMod 200 ("Item - Gnomad - Knockback Blast"); chance not decoded | L |
| MidasTouch | Goldbringer (scythe), Belial's polearm | script: hit on a Monster → `goldRoll`, spawns `item_coin_lurcher` based on damage / max health, laugh sound | L |
| BlackenedHeart | Black Demise (scythe) | onEquip/onUnequip set `MainPlayer.DisableWrathRegen`; item also has HealthSteal + HealingBonus | C |
| Mortis | Mortis (buckler) | script fires `death/mortis_projectile` (homing) on a roll when hitting, and while in `Melee - SP - Buckler - Guard` | L |
| Grim | Grim talisman | onEquip sets `MainPlayer.AltFormEnergyOnHitOverride` (value not decoded) | U |
| Demonheart | Demonheart talisman | onEquip sets `MainPlayer.CommonWeaponsGenerateAsPossessed` | L |
| Hoardseeker | Hoardseeker talisman | on kill: drops loot from `sLootTableMap[enemy class]` (Loot_Hoardseeker_Fodder/Soldier/Elite/Brute) | C |
| Blademaster | Blademaster talisman | onEquip adds `Item_Trainer_*_Temporary` move items (Quickfall, scythe and heavy moves, ...) | C |

#### Design

- **Hook** the item list entry builder (inline, `patches::kItemListEntry`, RVA 0x2BD550). After the game fills
  the object, find the item's special ability: the modifier labelled `$Item.Attributes.SpecialAbility`, key from
  its first attribute modifier's `DisplayedValueOverride` (plain memory reads + the game's own handle-to-string
  function 0x1400C1BFC, resolved from the builder's call at +0x8D). No special ability, or no explanation for it:
  the entry is not touched.
- **Append one paragraph to `description`**: `<game description>` + blank line + `<ability name>: <explanation>`.
  The ability name is the game's translation of the key (0x1400BAB90, `patches::kLocalize`), the explanation is
  English (table in `itemhelp.cpp`). If the game's description is a `$` key, it is translated first (the movie
  could not translate key + our text); if that lookup fails, or `description` is neither a string nor undefined,
  the entry is left alone. An empty description becomes just the explanation.
- No manual line wrapping: the description box is the panel's multi-line text (scrollable, "Scroll description"
  control), so it wraps at its real width in every language and resolution, and long text scrolls instead of
  being cut.
- Extra property rows don't work: the rows are fixed-width cells in a two-column grid, so a sentence is clipped and
  split; the Special Ability row's value cell is narrower still.
- Unmatched ability keys are logged (`ItemHelp: no explanation for special ability "..."`, max 20).
- Crash guard: the post-processing runs under SEH; on an exception the entry stays as the game built it (logged
  once).

Several special abilities: an item has one "Special Ability" modifier per ability (Fists of Elhazar: GazeOfSaron
shown as "Elhazar's Glare" and MightOfSaron as "Elhazar's Might"; a possessed weapon one per carried-over ability),
and the panel shows one row each. Every one is explained, one paragraph each with its gold name, in the item's
order, repeats once (`SpecialAbilityKeys`, `itemhelplogic::UniqueAbilityKeys`). All
25 `$Item.Attributes.Legendary.*` keys in scripts.obsp have an explanation (unit test).

#### Comparison rows

- The details builder's second loop (0x1402BEDCB) runs when the highlighted item is compared with another item
  (`r15` = compared item, not the highlighted one): for each of its modifiers whose `attributeID` is not in the
  first loop's ID list (`rbp+0x1A0`), it adds a row with the compared item's label, value 0 and a negative `diff`
  ("Health Per Kill 0", red arrow) **[C]**.
- DS2Fix hooks the builder again (`patches::kItemDetails`) and drops only the second loop's rows: `name` is not
  one of the highlighted item's own modifier labels (first 10 modifiers, `item+0x338[i]+0x330`), **and** `value` is
  zero ("0", "0%", ...), **and** `diff < 0`. (v1 dropped every row whose label was not a modifier label; that also
  removed the base rows such as "Damage (Fast)" / "Defense", which the builder makes from the item itself, not from
  a modifier. They have a real value, so they stay now, with their arrows.) The kept rows are copied into a new
  array (`root->CreateArray`, vtable 0x110, then GetElement / PushBack) and the new array replaces the old one only
  when complete; rows without a readable name are kept. Dropped labels are logged (first 10 panels). SEH guard.

#### Active menu window (menu scrolling off in the inventory)

- Script `WindowManager.pushWindow` / `swapWindow` / `popWindow` (bindings 0x140232D74 / 0x140232F08 /
  0x140232DF8) all end in **set-active-window 0x140233930** `(wm, WindowRef)`; push and swap first get the window
  with **get-window-by-name 0x140232F70** `(wm, WindowRef* out, const NameHandle* name)` **[C]**.
- DS2Fix hooks both (`kWindowByName`, `kWindowActivate`): it remembers the window objects returned for
  `ui_inventory/charactermenu_inventory` and which window was activated last. `itemhelp::InventoryOpen()` is true
  while an inventory window is in front; `menuscroll` then sends no arrow presses (mouse wheel, W / S, right
  stick), so the wheel no longer moves the item grid under "More Info". Pointers are only compared.

#### The inventory movie

Dump: `<dumps>\swf2\CharacterMenu_Inventory.swf` (+ `SH_CLIK_Library.swf`, which holds the shared components),
decompiled to `<dumps>\as2\CharacterMenu_Inventory`. Movie layout **[C]**:

- Root timeline frame 2 script; everything under `_root.m_PageMC`. The item panel is
  `m_PageMC.m_ItemSelection` (sprite 134): `m_ItemHeader` (-37.7, 405.4), `m_ItemStat1..4` at x -34.7 and
  `m_ItemStat5..8` at x 201.3, y 439.4 / 461.4 / 483.4 / 505.4 (two columns of four, class `SubHeader`: `text` =
  label, `subText` = value, `indicatorType` = diff), `m_LevelRequirement`, `m_MoreInfoMC` (-48, 438),
  `m_Inventory` (the grid, class `Inventory`), `m_PosssessedLevelUp`.
- `CallbackItemDetails(rows)` fills `m_ItemStat1..8` from the rows array (so at most 8 rows show; rows 9-10 of the
  builder are never visible) and hides the unused ones.
- `OnInventoryItemChange` (grid `itemChanged`): sets the header from `name`, `m_MoreInfoMC.m_DescriptionText.text`
  from `description`, then calls `getItemDetails` (-> details builder -> `CallbackItemDetails`).
- More Info: CONTEXT2 key-up toggles `m_MoreInfoMC._visible`. `m_DescriptionText` is a `ScrollingTextBox`
  (`m_Text` htmlText/autoSize/wordWrap, `m_BaseHeight`, `m_Scrollbar`); it scrolls on DPAD_DOWN / DPAD_UP input
  only (gamepad), by moving `m_Text._y` within `[-(m_Text._height - m_BaseHeight), 0]` and setting
  `m_Scrollbar.position`. The navigation bar hides the `dpad13` prompt on PC.
- Grid slots: `m_Inventory.m_InventoryListRenderer<i>.m_Slot`, class `InventorySlot` (SH_CLIK_Library sprite 253):
  `m_Frame` / `m_HL` / `m_Equipped` all `gotoAndStop(rarity + 2)` (the orange border of the equipped item is the
  `m_Equipped` clip in the rarity colour, shown when `equipped` and `displayStates`), `m_New`, `m_CanEquip`, and
  `m_TextField` at (11, 39): right-aligned `$MenuFontSmall` 18 px white, shows `data.text` (or `data.quantity`).

What DS2Fix does with it (all on the game thread, from the draw listener `hud::AddDrawListener`, only while the
inventory window is in front and only for the movie that has `_root.m_PageMC.m_ItemSelection.m_MoreInfoMC`, found by
probing drawn movies; the found root is forgotten on every window switch, and drawing proves it is alive):

1. **Wheel scrolls More Info**: while `m_MoreInfoMC._visible`, each wheel notch moves `m_Text._y` by a quarter of
   `m_BaseHeight` (min 12 px) within the box's range and updates `m_Scrollbar.position` exactly as the component
   does. menuscroll stays off in the inventory.
2. **Ability text in the panel**: a text field `m_ItemSelection.ds2Ability` (createTextField in the rows' own
   clip, at `getNextHighestDepth()`): multi-line, word wrap, `autoSize = "left"`, not selectable, with the property
   row label's own TextFormat and font embedding (`m_ItemStat1.m_TextField.getTextFormat()`, kept as
   `m_ItemSelection.ds2AbilityFmt`; the More Info description's format is the fallback). Placement, from the
   measured row clips and the panel background (unnamed clip; from the SWF: x -69..452, bottom 566 in
   `m_ItemSelection` coordinates):
   - first choice, fewer than 8 rows shown: the free part of the right column (from row 5's top when no right row
     is shown, else under the lowest shown right row), up to x 411;
   - else (or when the text doesn't fit there even at 75 %): under all shown rows, across both columns, up to x 411;
   - both down to y 542 (`itemhelplogic::InventoryAreas`, `kInventoryTextRight` / `kInventoryTextBottom`): the
     background shape reaches 452 / 566, but its frame covers the outer ~29 / ~20 units (screenshots: Guillotine's
     text on the right frame, Possessed Double Scythes' second line under five rows cut by the bottom frame).
   If the text is taller than that, the font size steps down to 75 %; if it fits in no area, the last one is used
   and a backing clip (`ds2AbilityBg`, the panel's black at 90 %) covers from y 542 (the frame's lower strip too)
   down under the text, so nothing is cut. The sacrifice panel's note goes beside the candidate's name on the header
   line first when it doesn't fit under six rows, and only then does the same (`ds2SacrificeBg`, from its
   background's bottom 652 - 24).
   Re-laid out when the item or the number of shown rows changes. Visible when the item has a special ability, a
   row is shown, the panel is visible and More Info is closed.
   Logged: rows, background, parent path / depth / format, area and final field bounds per layout, and the
   field's `_visible` / `_alpha` on show / hide.
3. **Equipped marker**: in the item list entry hook (inventory only), an entry with `equipped = true` and no
   `quantity` / `text` gets `text = "E"`, which the slot shows in its corner text field (where stack counts go).
   The movie's own border is unchanged.

#### Items that scale with Death's level

- An item's level is the object level `[item+0xA4]` (getLevel = vtable slot 0x250, the base 0x140131890 in every item
  vtable; setLevel slot 0x248). The panel's "Level" is `ItemDesc.LevelRequirementOffset (desc+0x270) + getLevel`,
  at least 1 (0x1405C3810). Nothing native re-levels an item afterwards. The ways an item gets its level:
  - **Rolled when it drops / is bought** (all generated loot): the item generator (0x14059A87C) calls setLevel with
    the generated level when the ItemDesc's `UseGeneratedLevel` (desc+0x278, default true) is set. Fixed afterwards.
  - **Template level**: `UseGeneratedLevel = False` items (legendaries, DLC gear) keep their template's `Level`
    (e.g. Bheithir's Talons 15).
  - **Once on pickup**: `SetToDeathsLevelOnPickup` (item+0x30C, Item property) makes Item::onPickup (0x1405C27E4)
    call `setLevel(owner.getLevel())` once. Set on `weapon_dlc_hammer_p01`, `weapon_dlc_hammer_q01`,
    `weapon_dlc_axe_p01` (false on `weapon_dlc_mace_p01`, `armor_gloves_dlc_c01`). Levelled once, not scaling.
  - **Keeps scaling: the item's own script.** A few item script classes (scripts.obsp bytecode) do, in `onAttach`:
    `this.Level = getPlayer().Level; for (mod in this.Modifiers) mod.Level = this.Level + mod.LevelOffset;` and
    `MainPlayer.attachEventHandler(this)`. onAttach runs whenever the item object is set up: when it is picked up /
    given, and on every save load. `armor/armor_abyssal_base` (all Abyssal armor pieces) also has an `onLevelUp`
    handler doing the same with `MainPlayer.Level`, so it follows each level up at once; the weapons have no
    onLevelUp in their class chain (weapon_base / weaponclass_*), so they catch up with Death on the next load.
- There is no item flag for this: it lives in the class scripts, so DS2Fix uses a list generated from scripts.obsp
  by a local script (bytecode pattern `this . Level = (getPlayer() | MainPlayer) . Level` in an item
  package, inherited by subclasses) into `src/fixes/scalingitems_list.h`, and matches the item's script class name
  (object vtable 0x08 -> class, class vtable 0x10 -> Name) against it.
- **Chaos Fang** is the second kind: `weapons/weapon_scythe_chaos_fang` has no template Level, `UseGeneratedLevel =
  False`, no SetToDeathsLevelOnPickup; its script's onAttach sets it to Death's level. It keeps scaling, updated on
  every save load.
- Possessed weapons do not scale (their level comes from feeding); no talisman scales.

The list (items and classes) is in `src/fixes/scalingitems_list.h`, generated by that script; the player-facing list is
in features.md.

#### Merchants and the other item screens

More Info has the paragraph everywhere (one list entry builder for all screens); the panel text (see The inventory movie)
needs the movie's layout.
- The item details builder hook gets the screen's MovieRoot (`movie+0x18`), the item (help text) and the rows it sent
  (their labels, keys and translations). Outside the inventory window this goes to a per-movie state (3 kept).
- The rows are not searched for by walking the movie's clips: that walk faulted inside the game's Invoke (exe+0xC5A17E, a
  null read in the clip lookup) when Vulgrim's shop switched to Sell and with the tome open.
- Only the panel layout of the dumped inventory movie is looked for, at fixed paths
  (`_root.m_PageMC.m_ItemSelection` / `_root.m_ItemSelection` holding `m_ItemStat1..8`, `m_MoreInfoMC`), with plain
  variable reads (`_currentframe`, the rows' text fields), and only 0.5 s after the screen's last details build or
  window switch (its lists are built by then). The rows' clip must hold a row whose label is one of the sent rows
  (itemhelplogic::PickRowParent). A screen without that layout gets no panel text, only the More Info paragraph.
- Where found: a text field `ds2Help` in that clip, under the lowest shown row, across all rows' width, with the row
  label's TextFormat. Hidden when the item has no help, no row is shown, or the layout's `m_MoreInfoMC` is shown.
  Looked for again after window switches and when the panel's clips are gone.
- Logged: `ItemHelp: panel rows in <path> (...) in <movie url> (window <name>)`, `no known item panel layout in ...`,
  `panel text field ...`, `panel text for N rows at ...`, `panel text shown|hidden in ... (window ...)`.
- Not covered: the possessed weapon upgrade's sacrifice list (inventory movie, `_root.m_PossessedFeedInterface`)
  already shows DS2Fix's carry-over note in the free right column of its rows (sacrifice.cpp, sacrificelogic::PlaceNote; under the rows it ran onto the panel's lower frame); its More Info has the paragraph.

#### Formatting and fit

- The help is built as html (itemhelplogic.h `AbilityParagraph` / `ScalingParagraph` / `Colorize`). The More Info
  description shows it as html (`ScrollingTextBox`: `m_Text.htmlText = text`, decompiled SH_CLIK_Library; that field
  comes from the SWF with its own font). DS2Fix's own panel fields (`ds2Ability`, `ds2Help`) are **not** html fields:
  `itemhelplogic::HtmlToSpans` turns the html into plain text plus colour spans, the text is set with the row label's
  TextFormat (`setNewTextFormat`, `.text`) and each span gets `setTextFormat(begin, end, format)` with its colour
  (`SetHelpText` in itemhelp.cpp). Why not `htmlText`: Scaleform's html parser starts a created field's text
  from the field's creation defaults, not from `setNewTextFormat`, so the text was in a font the movie doesn't embed
  and in black: the plain words were invisible and the coloured ones drew as rows of small boxes. Colours, from the game's
  UI: the ability name in the gold of legendary item names (#EDE27C, measured in the inventory and merchant
  screenshots), the "Scales with Death's level" label in the row label colour (#8B88B9), Fire / Ice / Lightning /
  Arcane words in element colours (#FF9A4D / #9EE6FF / #8FB4FF / #C99BFF), numbers, chances and durations ("10%",
  "10-20%", "+3%", "5s") in a softened stat-arrow green (#8CF08C), key terms (critical hit, Critical Chance, Wrath,
  Life Steal, Defense, Resistance, heal, kill, gilt, combo count, loot, ...) in a light accent of the label colour
  (#BEBBEA). The body of DS2Fix's panel text takes the row value colour (`m_SubTextField.textColor`, white); in More
  Info it keeps the description's colour. `&`, `<`, `>` are escaped.
- The game's own "Special Ability: <name>" row value (plain text field `m_SubTextField`) is recoloured gold with
  `textColor` while the row shows the Special Ability label (inventory and run-time panels; re-applied every frame,
  since the movie refills the rows on each highlight).
- Fit: the inventory panel's right column is 209.7 x 120.6 px at the row font ($MenuFontSmall 14 px, ~17.7 px per
  line; measured in game): from row 5 (x 201.3) to x 411 (`itemhelplogic::kInventoryTextRight`), where the game's
  "Level" text ends. Wrapped at the row cell's edge (433.9) the text touched the panel's ragged frame (in-game screenshot,
  Guillotine), whose dark inner area ends near x 423 although the background shape reaches 452. The sacrifice panel's
  note keeps the same inset from its background's right bound (`kFrameTextInset`, 41). A unit test wraps every
  explanation (with the game-style name) plus the scaling line at 29 characters per line (7 px a character,
  conservative; about 6 measured) and requires at most 6 lines (5 for the ability alone).
  Demonfire was shortened to fit. Beyond that the field still never cuts: it shrinks to 75 % and the panel's backing
  extends below it; with 5+ rows it spans both columns; More Info scrolls.

### How the inventory size works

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

Once Death is in gameplay it logs every container (`Check:` lines), adds temporary copies of an item to the fullest gear
category until it is 2 past 21, checks they went in and removes exactly those copies again in the same frame. Then it
waits for the inventory to be opened (up to 3 minutes; `openkey=<hex VK>` in the file presses that key), shows every
category tab (gear: 42 slots, indicator shown), checks and logs the layout (indicator right of the grid, panel shift,
screen rectangles), the empty slots (no clicks, selection sticks at the last item, Accept opens nothing), then in the
fullest category adds copies until 2 items are past one screen and checks the list, the scroll to the last item, the
scroll indicator and a wheel step before removing the copies and checking the list is back. For `watch=<s>` seconds
afterwards (default 600) it logs the layout again whenever the inventory shows at another resolution. `Check: RESULT
PASS|FAIL|SKIP` sums up both parts. Nothing is saved. File content `logonly` only logs the containers. Every run also
lists every item of every container (`Check: item <container>[<index>] <class>`, with `equipped`, `new` and `NOT SAVED`
when the save writer's +0x314 / +0x318 fields are set) at the start and again at the end, so a report of missing items
can be checked against what the containers hold. For a saved game without the game running, a local save reader gives
the per-category counts.

### How turning Death in the inventory works

`src/fixes/dollrotate.cpp`, logic in `src/dollrotatelogic.h` (tests `tests/test_dollrotate.cpp`), hook
`patches::kPaperDollUpdate`.

The hint under Death (`Hint`): a clip of its own in `m_PageMC` with the word, two drawn arrows and, while the game shows controller prompts, the
picture of the right stick (`ui_Button_R3` of the pad package in memory; the other packages' pictures come back 1 x 1). A press on an arrow turns
him at the game's stick speed while it is held; it starts no drag. Hidden while items are sacrificed (`_root.g_FeedMode`).

**The game's own turning.** The inventory's 3D Death is the CharacterMenu's PaperDoll (vtable `0x1415DB718`, made by
the script native createPaperDoll `0x14019E938`, kept at menu+0x208). createPaperDoll copies the menu's
`PaperDollInitialZoom` (menu+0x1E0) to doll+0x1D8 and `PaperDollInitialYaw` (menu+0x1E4) to doll+0x1D4. The
CharacterMenu's update (`0x14019DB78`) calls PaperDoll::update (`0x14071D264`, `(doll, float dt)`; its only caller)
every frame. If doll+0x1D0 (a byte the constructor sets) is on, the update asks the active input map (the getter
`0x1404A7C68`) for vtable +0xC8 / +0xD0 / +0xF8: on the pad map (`0x1414419F8`) right stick X / Y and a button, on
the keyboard map (`0x141414CE0`) GAMEPLAY_XAXIS (0x19) / GAMEPLAY_YAXIS (0x18), the mouse look axes. Yaw +=
X * desc+0x58 * dt, zoom -= Y * desc+0x5C * dt (clamped 0..1), the button starts a 0.25 s turn back to the front
(doll+0x29C..0x2B0). After that, always: the yaw goes onto the visual's root node (`[[doll+0x1F0]+0x20]` +0x68, flags
+0x40), and the camera is set to eye (0, lerp(desc+0x48, +0x4C, zoom), h), target (0, 0, h) with
h = lerp(desc+0x50, +0x54, sin(zoom * k)) (doll+0x20..+0x38): a level camera in front of Death. The desc is the
PaperDollDesc at doll+0x1E0. The CharacterMenu's activation (vtable +0x28, `0x14019D52C`) clears doll+0x1D0 when the
platform singleton (`0x141FF7168`, built by `0x14026DCB0`) has mode +0x38 == 1, which its init (`0x14026DD20`) sets
on PC. So the console's right-stick turn and zoom exist, and PC switches them off; turned on, the keyboard map would
turn Death with every mouse movement.

**What DS2Fix does.** An inline hook on PaperDoll::update changes doll+0x1D4 before the game's code applies it
(game thread; the hook checks four instructions of the function for the offsets it uses). The amount comes from:
- the mouse: a hud draw listener on the inventory movie (itemhelp::InventoryRoot, while itemhelp::InventoryOpen and
  the DS2Fix menu is closed) follows the primary button (`input::KeyDown`). A press starts a drag only if the pointer
  (`_root._xmouse` / `_ymouse`) is on the picture (the quad x 490..1002, y 100..612 of m_PageMC, mapped with the
  page's `_x` / `_y` / `_xscale` / `_yscale`), the item popup is closed and no visible clickable clip is under it
  (`hitTest(x, y, true)` on m_ItemSelection, m_CategoryList, m_Stats and the header backdrop). While held, the
  pointer's x movement turns Death: the picture's width (512 page units) is one turn (360 degrees), drag right = the
  yaw grows = his front turns to the screen's right. The press still reaches the game; nothing is under it there.
- the right stick X (`input::ReadPad(0)`, XInput dead zone 8689, scaled to 0..1) times the desc's own speed
  (+0x58, 125 degrees a second; 180 if unusable) times dt, the game's own sign, only while doll+0x1D0 is off (on, the
  game would turn him itself). Right stick Y stays with menuscroll (grid up / down); the game's zoom is not used.

**The yaw is in degrees.** The update's turn back to the front multiplies doll+0x1D4 by the float at `0x141F0CC20`
(set at startup by `0x140002B34` to `[0x141F0CC10]` (4 * atan(1) = pi) / 180), and the yaw goes onto the root node
(+0x68, next to +0x60 / +0x64 cleared) as is; the desc's stick speed is 125.
An angle added in radians turned Death by about 3 degrees at most. Measured: `_root._xmouse` follows the pointer while
the button is held, and the added yaw is on the root node the same
frame.
Each open makes a new doll, so Death faces front again. One log line per doll (`DollRotate: inventory doll ...`)
gives the game's values: input flag, yaw, zoom, the desc's camera distance and height ranges and speeds.

**Room above the head (horns cut at the top).** The doll is a View (base constructor `0x1407F31D8`): +0x0C vertical
FOV in radians, +0x10 near (0.1), +0x14 far, +0x20 eye, +0x30 target, +0x70 the render target, +0x170 aspect (1.0).
PaperDoll setup (`0x14071C84C`) sets the FOV from PaperDollDesc +0x40 (degrees, times pi / 180 at `0x141F0CC20`) and
far from +0x44; the view's render (`0x1407F4204`) builds the projection with `0x14074F938` (cot(fov / 2) vertical,
divided by the aspect horizontally) and the viewport from the render target's size. PaperDollDesc's camera fields are
not in the data (DeathDesc's PaperDollDesc in scripts.obsp sets only the equip animations, HiddenNodes
`Reaper_Dark_Arms`, item flash, lights and CLUT), so they are the defaults its factory sets (inlined constructor at `0x14039B825`): FOV 45, far 1000,
distance 90..60, height 30..45, stick speeds 125 / 1. Read in game (2560x1440): FOV 0.7854 rad, aspect 1,
render target 1024 x 1024, viewport 0 0 1024 1024, eye (0, 90, 30), target (0, 0, 30); every doll zoom 0 (the PC
never changes it). So the picture shows heights 30 +- 90 tan(22.5) = -7.3..67.3 at Death's plane, on the 512 x 512
quad (1024 pixels at 1440p: one texel per pixel there). The top edge is that frustum's top, not the quad or a mask: a
camera moved back shows the rest of the same model.

What reaches the top is not Death's own mask: it is a part of the **Abyssal shoulders** (`abyssala01_shoulder` has two
mesh sub-visuals, one on `Bone_Shoulder_L` (the pauldron) and one on `Bone_Head` (the horns on his head)). Default
look = the save's equipped items (Abyssal shoulders) and the whole Abyssal set both have them; Angel of Death, Crow,
Maker and the Darksiders shoulders have no part on the head and nothing reaches the top (head top 41 px below it at
1440p). With the game's camera the horn tips end exactly at the picture's top (flat); with 25 % more room above they
end 177 px below the top, so about 3..4 units (5 % of the view) were cut. The fix (`Frame` after the hooked update,
dollrotatelogic.h Headroom): eye distance and height so that the view's bottom edge stays (h - d tan) and its top
goes up by 10 % of the view's height (d 90 -> 99, h 30 -> 33.73 at zoom 0); the camera is set again every frame after
the game's own, so it holds at any zoom. Measured with the fix: horn tips 47 px below the top (front view; turned
left / right / back they are lower), feet 36 px above the bottom (40 px without), Death 9 % smaller. Checked: default
look, Abyssal set, Angel of Death, Crow, Maker, Darksiders shoulders; turned right / left / back. The picture is the
same at every resolution and aspect: the render target is a fixed 1024 x 1024 and the quad is in movie units (a
2560x1080 test size gives the same 2560x1440 back buffer under borderless, so no other aspect could be shown).
The camera's writes in the update are checked at +0x916 (`patches::kDollUpdateEyeWrite`).

**Blurry inventory model (#76).** The render target is 1024 x 1024 at 2560x1440 (the quad is 1024 pixels there, so
sharp); above 1440p (4K: 1536 pixels) it is stretched. Where the target is made (the render manager singleton
`0x141EEC2C0` +0x210, shared, copied into doll+0x70 by the constructor `0x14071C1E4`) is not found yet; sizing it with
the resolution needs that.

**Hide head piece (`[Appearance] HideHeadPiece`, `fixes/appearance.cpp`, `headpiecelogic.h`).** An armor piece is
merged into Death's visual (SkinMeshVisual::merge `0x1408DBEDC`, `(deathVisual, pieceVisual, Name* mergeSlot, Name*
attach)`): every mesh sub-visual of the piece's visual is cloned (`0x14023F938`), the clone gets the merge slot Name at
+0x10 (`Shoulder` for every shoulder piece) and, when the merge has an attach name, that node at +0x148 (static mesh
`0x1404AC5D0` cast; skin mesh `0x140465AAC` cast also +0x150; cloth through `0x14093CFA8`, also +0x148); otherwise the
clone keeps the source's node. The clone is appended to Death's visual's sub-visual list (+0x28, count +0x30;
`0x1408DB910`). So the Abyssal horns are a direct mesh part of Death's visual with slot `Shoulder` and node `Bone_Head`
(+0x158: its mesh, `abyssala01_shoulder`); the pauldron is the other part, on `Bone_Shoulder_L`. Death's node tree is
the same 259 nodes with every look (the parts are skinned to his bones), so the game's node hiding (PaperDollDesc
HiddenNodes: node +0x48 scale 0, `0x14071CE29`) can't take only the horns.

The hide takes those parts out of their scene, as photo mode's hide does (Scene::remove `(scene, renderObject)`, the
render object embedded at part +0xA0, its scene at +0xA0 +0x78). Every frame (tick listener, and right after the
inventory doll's setup and DS2Fix's preview refresh) for each of Death's bodies (`deathbodies`: split, both souls and
his stone body): each mesh part whose slot is `Shoulder` and whose node is `Bone_Head` (names compared without case
through the name table, else by hash) is taken out of the scene it is in. The inventory's 3D Death (addVisual /
removeVisual move every part into the doll's scene and back) and a rebuilt visual (re-load, look change, map load, a new
player after death) put parts back or make new ones: the next frame takes them out again (`Appearance: head piece: ...
taken out, ... again after the game put them back`). Only pointers of the parts it took out are kept (no references);
one is touched only when found in a body's list again. Off: those parts go back with Scene::add into the scene the rest
of that body is drawn in (world or doll), not while photo mode hides Death (photo mode's own put-back then leaves them
out). With the setting off and nothing taken out the pass costs nothing. The inventory preview's part count (an in-game
check's check) leaves the hidden head piece out.

Which looks have a head piece (all 51 shoulder looks of `appearancelist.h`): only **Abyssal**
(`Shoulder/Bone_Head/abyssala01_shoulder` beside `Shoulder/Bone_Shoulder_L/abyssala01_shoulder`). The others hang on
Bone_Shoulder_L (Angel of Death, Ghoul, Crow, Maker, DLC F), Bone_Clavicle_L (Darksiders, Slayer D, Wanderer D),
Bone_Spine2 (Slayer A-C, Necromancer, Wanderer B-C, DLC E, DLC G) or their own cloth / cape nodes (Necromancer A / D,
Wanderer A / B, DLC E / G). Death's own head is merge slot `head` on Bone_Head (`death_head`, four parts): not a
shoulder part, so it stays.

### How the armor and weapon appearance works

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
visual again (its own unload / load, which also rebuilds the weapon's trail effects). After a trip to another area Death's worn pieces load before their container has its
owner, so an equipped piece without one counts as his; a piece that still ends on the wrong look is loaded again (`src/lookretrylogic.h`: at most three
fails in a row). The looks (201 armor pieces in
51 sets, 194 weapon models) come from the item descriptions in `scripts.obsp` (`src/appearancelist.h`). Details in
`src/fixes/appearance.cpp`.

Soul Splitter: each soul is an object of its own with its own items (the item records DS2Fix keeps per item object were
dropped while split and found again at the rejoin, so every rejoin loaded Death's pieces again). Before, only the
player's items (the soul in control) got the look; with a gloves look set, the soul not in control was drawn without
hands. Now an item whose owner shares the player's player data pointer (+0xE18, the data Death shares with both souls)
counts as the player's, and while split the inventory scan also walks the other soul's items (re-loads logged with
`on the other soul`) and Death's stone body (only to keep his records: his pieces are never loaded again while split).

### How weapon renaming works

`src/fixes/rename.cpp` (rules in `src/renamelogic.h` with doctests). The console's possessed-weapon naming is still in
the PC game (`UserCustomName` at item+0x358, saved per item); only the popup row and the keyboard are dead on PC. DS2Fix
switches both back on:

- **Popup row**: at the inventory movie's `Platform.isJapaneseBuild` call (from `fixPopupColors`, right after the popup
  array is built; the same point appearancemenu adds its rows at) the greyed **Upgrade** row (id `upgradefail`, which
  the movie adds only when `possessedLevel >= possessedLevelCap`) becomes `{label:
  "$UI.Character.Navigation.Popup.ChangeName", id: "changename", white, allow 1}`, after checking the selected grid
  entry's item (container / containerIndex looked up in the player's containers) is an EquippableItem with a
  PossessedItemComponent at level >= cap. The row count doesn't change, so the 5-row budget with appearancemenu's rows
  stays as it was. If the language table has no text for the key (`patches::kLocalize`), the label is plain "Change
  Name" (logged once: `Rename: popup row label`). A weapon is named once: on a named weapon at its cap the greyed row is
  taken out of the array instead (the rows after it move up, the array is one shorter; `renamelogic::UpgradeFailRow`,
  logged `Rename: item popup: greyed Upgrade removed (named weapon, ...; N rows)`). The component hands the array to its
  list only after the movie's handler (`showInventoryPopupCallback`: `dataProvider = m_SelectionPopupDataProvider`, then
  `validateNow`), so the popup is built and sized for the rows left; appearancemenu's rows then have one more slot of
  the five. Always on. an in-game check checks the named popup: no Change Name, no greyed Upgrade, one row less than the
  unnamed popup, Cancel last.
- **nameWeapon**: a click on the row is the movie's own path (`onSelectionPopupClick` -> `showNameWeaponKeyboard` ->
  ExternalInterface `parent.nameWeapon(container, containerIndex)`). DS2Fix's external filter takes that call (the
  script's keyboard stub never runs). It also sees `parent.selectPossessedOption(this, cb, container, index, choice)`
  right before the movie's automatic `nameWeapon` after a level-up choice of an unnamed weapon; it notes the item's
  level and cap then, and opens the editor only when that level-up made the weapon maxed
  (`renamelogic::OpenEditor`: level before < cap, level after >= cap, no name yet). The level-up itself
  (0x1405A0964) sets the component level from the chosen level record, so the level before the choice is the old one.
  Every other automatic call is dropped (today's PC behaviour: nothing happens).
- **Name window** (`OpenBox`): `attachMovie` of the movie's level-up box (linkage `PossessedFeedInterfaceLevelUp`) as `_root.ds2NameBox` where the movie
  has its own; its unnamed texts are reached with `getInstanceAtDepth` (title 5, line 39, Accept 6, each - 16384), the stat rows hidden, the typed name and
  Cancel are text fields with the formats of the title and Accept. Clicks go by `_xmouse` / `_ymouse` in the box. The class hides itself in `onLoad`, so it is
  shown again every draw. If the copy fails, the text goes into the header as described next, which also gives the width a name may have.
- **Editor** (next inventory draw, game thread): the item header (`m_ItemSelection.m_ItemHeader`, its own font and
  size) shows the text plus a blinking `|`; the header's old text is kept for Esc. It starts with the current name
  (empty for an unnamed weapon). Keys: `menu::SetTextListener` hands the game window's WM_KEYDOWN / WM_KEYUP /
  WM_CHAR to the editor and keeps them from the game (the game's raw keyboard registration has no RIDEV_NOLEGACY, so
  Windows sends them); WM_CHAR adds a character, Backspace (repeats) removes one, Enter accepts, Esc cancels (auto
  repeats ignored); pad A / B (read unfiltered, edges after the editor opened) do the same. Input in the first
  0.15 s is dropped (the press that opened it). While it is open: every raw key press is hidden from the game (and its
  release, also after the editor closed), mouse buttons and the wheel likewise (the pointer still moves), the pad reads
  as idle (pad buttons still held when it closes stay hidden until released), and `input::SetTextEntry` makes
  `input::KeyDown` / `HotkeysAllowed` report nothing, so no DS2Fix hotkey (F2, H, photo mode...) fires. It closes
  (name unchanged) when the inventory window goes. Narration reads the controls.
- **Controls in the bottom bar** (`navbar::SetPrompts`, `renamelogic::BarPrompts` / `BarText`): while the editor is
  open the menu's own button bar (SH_NavigationBar) shows only the editor's prompts, in the bar's own clips (glyphs,
  font, layout): the `accept` prompt labelled Accept (`$UI.GenericPopup.Accept`) wearing the `context1` glyph on
  the keyboard (Enter; the clip's `m_ButtonActionName` names the frame of its glyph clip `m_Buttons`, then
  `UpdateButtonImage`), its own glyph on a pad (A); `cancel` labelled Cancel (`$UI.Character.Navigation.Popup.Cancel`,
  else `$UI.GenericPopup.Cancel`; Esc / B); `r3` with no glyph (`m_Buttons._xscale` 0) labelled "Empty: original
  name" (no game text for it). English when the language table lacks a key (log `Rename: bar prompts ...`). With
  Steam's keyboard open only Cancel. navbar "takes" each shown bar: it saves every prompt's state
  (`m_NavBar.m_ButtonLookup.<name>.visible`, the clip's `_label` = the key the game gave, the glyph's `_xscale`),
  turns the others off and its own on through `m_NavBar.SetNavigationButton(name, label, enable, false)` +
  `UpdateButtonPositioning`, and checks that every draw (the glyph follows the game's prompt mode, `input::GamePromptsPad`). The game's own
  `SetNavigationButton` calls on a taken bar (gfx invoke filter) go into the saved state and are dropped; when the
  editor closes (`ClearPrompts`) the bar's next draw puts the saved state back through the movie's
  `_root.SetNavigationButton` (log `NavBar: DS2Fix's prompts in ... (game's were: ...)`). A click on Accept / Cancel
  is navbar's clickable prompt with the override's key (Enter / Esc, which the editor takes): rename's mouse filter
  leaves a left press on a prompt (`navbar::PointerOnPrompt`) to navbar.
- **Rules** (`renamelogic.h`): only the 290 characters font_default.swf draws (below), no `<` `>` `&` (the
  sacrifice screen uses htmlText), no `$` or space first, no non-breaking space, at most 32 characters and 40 bytes
  UTF-8 (the save's string length: >= 256 reads as a string-table index), and no wider than the room the name has. The header
  `m_ItemHeader` is a CLIK Label (its `.text` reaches its TextField only at the Label's next draw, and the Label has
  no `textWidth`: the first build read nothing there and a 32 x W name ran out of the header, 21.5 W shown at
  2560x1440). The candidate text is put straight into `m_ItemHeader.textField` and its `textWidth` compared with the
  room: the field's `_width * 100 / _xscale - 4`, or less if the sacrifice screen's name field (PossessedFeedInterface
  `m_PossessedName`, DefineEditText 332.9 wide at font size 24 in CharacterMenu_Inventory.swf) is narrower at the
  header's font size (from the field's `getTextFormat().size`). Logged once: `Rename: header room ...`. If the field
  can't be measured, names are capped at 18 characters (logged). Steam's keyboard text is cut to the same room.
  Merchant lists (movies not dumped) aren't measured. A refused character plays the movie's `UI_Error`. On accept the text is trimmed; empty clears
  the field (the weapon shows its own name again).
- **Writing** (`SetName`): the object must be an EquippableItem (vtable slot 0x4F0 == getName, `patches::kItemGetName`,
  whose `lea rdx, [rdi+0x358]` gives the field offset) with a PossessedItemComponent, and the UTF-8 must pass
  `renamelogic::Valid` and the byte cap again. Then, under SEH: `Name tmp; ctor(&tmp, utf8, false)` (kInventoryFind
  +0x4A, 0x1400C183C; skipped for ""), `assign(item+0x358, &tmp)` (`patches::kNameAssign`, 0x1400C1A4C: releases the
  old name, references the new), `dtor(&tmp)` (kInventoryFind +0xB9, 0x1400C19E4), read back. Then the movie's own
  `refreshItemInventory` and `refreshInformation` (gfx::ForwardInvoke), the header set to the selected entry's new
  name, `UI_inventory_item_activation`, and narration says the name. Every screen asks getName, so lists, headers,
  the sacrifice screen and the HUD pickup show it; narration's item names come from the same entries.
- **Pad**: with the pad as the last device (`input::PadUsedLast`), `SteamAPI_ISteamUtils_ShowGamepadTextInput`
  (steam_api64, `SteamUtils()`; single line, 32 characters, the current name) is tried first; it opens only in Big
  Picture / on Steam Deck. The result comes as callback 714 (GamepadTextInputDismissed_t) on a `CCallbackBase`-shaped
  object registered with `SteamAPI_RegisterCallback` only while the keyboard is open (unregistered when it answers or
  the editor closes; it is a static object, so a game exit while it is open leaves nothing dangling). The text
  (GetEnteredGamepadTextInput) goes through `renamelogic::Sanitize` and the same write. When Steam's keyboard isn't
  available the in-place editor opens: a pad-only player can open and close it (A / B) but can't type a name; an
  on-screen picker for the pad is left out for now.
- Log lines: `Rename: installed (...)`, `Rename: item popup: Change Name shown (row N, level L of C)`, `Rename: the
  movie asks for a name (...)`, `Rename: editor open for <container> <index> (...)`, `Rename: character U+XXXX
  refused (...)`, `Rename: weapon named "..." (now shown as "...")` / `name cleared`, `Rename: editor closed (...)`.

#### The game already has weapon renaming; only the PC build switches it off

The console version names possessed weapons, and nearly all of it is still in the PC exe and data:

- **Native field** `UserCustomName`: a script property of EquippableItem, a Name handle (64-bit CRC of the string;
  the string itself sits in the global name table) at **item+0x358** [C]. Property descriptor init 0x14066C6B0 (name
  "UserCustomName" 0x14159CAB0, default ""), its copy slot 0x140325CB8 (`lea [r8+0x358]` / Name assign
  0x1400C1A4C), property vtable 0x141599B88, static property object 0x141F4CDA8.
- **The name getter uses it** [C]: EquippableItem::getName (item vtable slot 0x4F0, 0x140673EE0, in 37 item vtables)
  returns item+0x358 if it is set (`cmp qword [rdi+0x358],0`); only otherwise the generated name (name generator
  desc+0x3B0, skipped for possessed items: 0x14059FEF8 = "has a PossessedItemComponent") or the per-rarity PickupTitle
  (0x14056E53C). Possessed weapons therefore all show the same generic name today ("$Item.Weapons.Doublescythe.Possessed.PickupTitle" etc.).
- **Saved and loaded by the vanilla game** [C]: EquippableItem::Save (vtable 0x510, 0x140674078) writes, after the
  base item and bool +0x330, u32 +0x368, u32 +0x334, u32 +0x34C: the save string +0x358 (UserCustomName) and +0x360,
  then the modifier count and modifiers. The loader (vtable 0x518, 0x1406744A0) reads +0x358 / +0x360 back with
  0x1400FAB38. So nothing new goes in the save format.
- **The menu flow is in the inventory movie and script** [C]:
  - `CharacterMenu_Inventory` frame 2 (as2\CharacterMenu_Inventory\scripts\frame_2\DoAction.as):
    the item popup builder adds `{label:"$UI.Character.Navigation.Popup.ChangeName", id:"changename"}` for every
    possessed weapon **only `if(!ExternalInterface.call("A","Platform","isPC"))`** (line 321-324);
    `onSelectionPopupClick` id "changename" -> `showNameWeaponKeyboard(item)` (line 380) ->
    `ExternalInterface.call("A","parent","nameWeapon",container,containerIndex)` (line 956-960).
  - After a possessed level-up choice, `onWeaponUpgradeClick` calls `selectPossessedOption`, then, if
    `g_PossessedItemNeedsCustomName` (from the feed result's `needsCustomName`), `showNameWeaponKeyboard` (line 424-428;
    set in showPossessedWeaponUpgrade line 943). The C++ feed result handler (CharacterMenu 0x1401A3F28, QuickMenu
    processFeedItem 0x1402A87D8) sets `needsCustomName = (item+0x358 == 0)` (0x1401A44B7) - no PC check.
  - Menu script `ui_inventory/charactermenu_inventory` (scripts.obsp package @0x51ED68): `nameWeapon(containerName,
    containerIndex)`: `mWeaponToName = getItem(...)`, `title = Game.getLocalizedString("UI.Character.Navigation.Popup.ChangeName")`,
    `Game.showVirtualKeyboard(title)`. `onVirtualKeyboardStatus(keyboardText, status)`: if `mWeaponToName != null &&
    status == 2` -> `mWeaponToName.UserCustomName = keyboardText`; then `mWeaponToName = null`,
    `flashMenu.refreshItemInventory()`, `flashMenu.refreshInformation()` (bytecode at 0x521030..0x5211B0).
  - **The PC stub**: script binding `GameHelper.showVirtualKeyboard` (registered 0x14013AB94, binding object
    0x141FFED40, native pointer at **0x141FFED68 = 0x14009B670 = `xor al,al; ret`**) does nothing and returns false.
    The GameHelper tick (0x140141AF4) polls a keyboard object at helper+0x60 (vfuncs +0x10, +0x18 status, +0x20
    getText(std::string*)) and raises `onVirtualKeyboardStatus` (0x14014B958) for status 2/3/5...; on PC that object is
    never created.
  - So on PC today: after every possessed level-up of an unnamed weapon the movie already calls `nameWeapon`, the
    script calls the stub, nothing happens (`mWeaponToName` stays set until onDeInit). Harmless, but DS2Fix must not
    turn that into a prompt after every level-up.

Consequence: a renamed weapon keeps its name **without DS2Fix too** (vanilla reads and shows it); DS2Fix is only
needed to set or clear it.

#### Where the name comes from and where it shows

Source: one function, getName (item vtable 0x4F0 -> 0x140673EE0 for EquippableItems). Setting item+0x358 changes
every place that asks it; no per-screen substitution is needed. Callers of vtable slot 0x4F0 (19 call sites, scan of
`ff 9x f0 04 00 00`):

| Where | Code | How the text gets there | Conf. |
|---|---|---|---|
| All item lists and item panel headers (inventory, merchant/Vulgrim buy/sell/buyback, chronicle, tome, quick menu) | item list entry builder 0x1402BD550 (`name` = vtable 0x4F0 at 0x1402BD5CB), 17 call sites | inventory movie `OnInventoryItemChange`: `m_ItemHeader.text = name` (DoAction.as:176) | C (builder), L (shop movies not dumped) |
| Sacrifice / feed screen | same entries | `PossessedFeedInterface.as:92` `m_PossessedName.htmlText = m_PossessedItem.name`, `:288` `m_TitleText.htmlText = ...name`, `:173` candidate header `.text` | C - **htmlText**: `<`, `&` in a name would be markup |
| Pickup / loot popup on the HUD | 0x140248EE4 ("itemName", "itemTitleMC", "Error: missing HUD item desc") | getName | C (call), U (on screen) |
| Something with "$UI.None" (equipped-gear / quick slot name) | 0x1406C7550, 0x1406C7B50 | getName | U |
| Script `getName`, interact prompts, sorting etc. | 0x14065106C ("onActivate"), 0x14053F554, 0x14053F78C, 0x14058F4A0, 0x140434E58, 0x1404CF6E4, 0x1402AAC04, 0x1407168AC, 0x140248EE4 | getName | U (what each is) |
| DS2Fix itself | narration::NoteItemName (from itemhelp's entry hook), appearance::ItemName (vtable 0x4F0) | follow automatically | C |

The "comparison panel" and stats panel show no item name (rows / player stats only). The equipment wheel shows icons.

#### Fully upgraded, and which weapon

- Possessed: `0x14059FEF8(item)` (has PossessedItemComponent, class 0x141EEEA80); component via 0x140673E60(item)
  (sacrifice.cpp ComponentRaw / patches::kPossessedPickupComponentCall); component +0x18 XP, **+0x1C level, +0x20 cap**
  (sacrifice.cpp kCompXp/kCompLevel/kCompCap). `possessedLevel` in the entry = 0x14059FFEC (component +0x1C or the
  item level), `possessedLevelCap` = component +0x20 (entry builder 0x1402BDF26 / 0x1402BE06D).
- Fully upgraded = `level >= cap`, the same test the movie uses to grey out Upgrade (`possessedLevel <
  possessedLevelCap`, DoAction.as:313). Vanilla pickup re-sets the cap to item level + 5 (vanilla exploit);
  DS2Fix's pickup fix keeps a maxed weapon maxed, so "maxed" stays true after drop/pickup with DS2Fix.
- Identity: **not needed**. The name lives on the item object, so each copy (two of the same weapon) has its own; it
  moves with the object through equip / container moves and is written per item in the save. NG+ carries the inventory
  through the same save path. Object copies use the property copy slot (copies +0x358) [C], so a cloned item
  (merchant buyback, if it clones) keeps it [L]. onPickup (0x14066E54C) does not touch +0x358 [C]. Drop -> world pickup
  -> pickup again: same object expected [U, test].
- Save format notes (containers, items "variable length"); the item record
  layout above (after the class name: base item, bool, 3 x u32, string UserCustomName, string, u32 modifier count,
  modifiers).

#### Where the name is stored

**In the save, in the game's own UserCustomName field (item+0x358).** No DS2Fix file, no identity key. Follows the
slot when it is copied, deleted, synced by Steam Cloud, carried to NG+, and survives uninstalling DS2Fix.

Hard limits from the string reader/writer (0x1400FAA40 / 0x1400FAB38) [C]: a u16 length, and **a value >= 0x100 is
read as an index into the save's string table**; the reader also uses a 256-byte stack buffer. A name of 256+ bytes
would corrupt the load. Cap the name far below that (e.g. 40 bytes UTF-8, also limited by on-screen width).
Clearing: set the Name to empty (hash 0) - getName falls back to the normal name.

How to set it (game thread only - the name table is global): `Name tmp; 0x1400C183C(&tmp, utf8, 0)` (Name from C
string, CRC64 of the raw bytes, case-sensitive; flag 0 = keep the string, as the property init does), `0x1400C1A4C(item+0x358, &tmp)`
(assign), `0x1400C19E4(&tmp)` (release). Then refresh the movie: `_root.refreshItemInventory()` and
`_root.refreshInformation()` through gfx::ForwardInvoke (what the console script does after the keyboard).
Alternative: run the script line (`UserCustomName` setter 0x140325C8C) - not needed.

#### Fonts

`font_default.swf` (the font library for the Latin/Cyrillic languages) embeds 'Ascender Serif' and
'Ascender Sans', 290 glyphs each [C]: U+0020-007E, U+00A0-00A3, 00A5, 00A9-00AB, 00AE, 00B0, 00B4-00B5, 00BA-00BB,
00BF-00F6, 00F8-00FF, 0104-0107, 010C-0110, 0118-011B, 0141-0144, 0147-0148, 014D, 014F, 0151-0153, 0158-015B,
0160-0161, 0164-0165, 016E-016F, 0179-017E, 03BC, 0401, 0410-044F, 0451, 2013, 2018-201A, 201C-201E, 2026, 20AC,
2122. Japanese uses `font_ja` (name in manifest.bin; not dumped).

### How the sacrifice carry-over works

An item's properties are `ItemModifier` objects in a list on the item; a special ability is the modifier labelled
"Special Ability", and what it does (extra elemental damage, on-hit and on-crit effects) is in that same modifier.
Possessed weapon level-ups add their new stats to the weapon the same way, and the game saves every modifier of an
item in full, so a modifier added there stays in the save. DS2Fix hooks the game's feed function (it gets the
possessed weapon and the items being sacrificed): it notes their special ability modifiers first, and when the game
reports the sacrifice as done, rolls for each one (not when the possessed weapon already shows 4 attribute rows:
the item panel lists a modifier when it has a label and an attribute modifier, 0x1402BCFF0, stats and special
abilities alike). Nothing tells the player the result; the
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
call. A failed start
is tried again every 10 s. A watcher checks the equipped items of the body in control four times a second, so this
also comes back after loading a save. Soul Splitter switches the body in control (each split body has its own gear);
the body left behind keeps its stand-in, so a switch only parks the running ones (no calls into them) and takes them
up again when their body, weapon and container are back in control. A load parks everything; parked stand-ins whose
weapon isn't back after it, and the oldest beyond 8 parked, are dropped without calling into them (container pointer
cleared, released), as are all parked ones when a different Death object appears (death and respawn). Stand-ins run
only on Death himself (his class's vtable slot 0x708 is `addBoatmanCurrency`, as in `cheats.cpp`): the split bodies
share Death's inventory, and a stand-in started on one added its buff there for good. Fate's buff item
(`items/enhancement_guillotine_buff`, `sacrificelogic::EquipBuff`) is saved with the inventory, so every `onEquip`
without its `onUnequip` left one more in the save. A start notes the buff its `onEquip` added (the one new item of that
class), and `Dedupe` takes every other
one out of Death's inventory with the game's `Container::removeItem` (what Fate's own `onUnequip` uses; `kContainerRemove`
+0xA7) right after a start and every 10 s, logged with the counts (`Sacrifice: 135 items/enhancement_guillotine_buff
items in the inventory: 134 extra removed (N of them equipped), 1 kept`). Each buff gives Critical Chance from
`base/Misc_Modifier_Values` `GuillotineCriticalChance` at its own Level (the combo count when it was last updated: 10 at
levels 1-4 up to 18 at 40). The minute line of Fate also gives the crit count, to compare before and after. The panel line is a text field DS2Fix adds to the sacrifice panel of the
inventory movie, in the rows' own font: in the free right column or under the candidate's property rows; with all six
rows shown there is no room left inside the box under them (about 10 px above the frame; a backing drawn past it showed
as a strip below the box), so it goes on the header line beside the candidate's name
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
copy `0x14067B040`; the first 5 hits log both). The handler call it makes for every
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
(`PossessedFeedInterface.onSelectionPopupClick`) calls the inventory script's `needsFeedConfirmation(container, index)`
(`ui_inventory/charactermenu_inventory` in `scripts.obsp`: `getItem`, then `Game.isPossessed(item)`); on true it calls
`confirmFeedOperation`, which opens the game's `ui_core/genericpopup` with `$UI.FeedItem.Header` /
`$UI.FeedItem.Confirmation` (MenuMode `FEEDCONFIRM`), and Yes runs the movie's `onFeedConfirm`, the sacrifice. A
legendary (special ability, not possessed) got no question, since only DS2Fix lists them. DS2Fix works its question out
with the highlighted candidate's rows (`WarnFor`, by container index), answers `needsFeedConfirmation` with true for it
(ExternalInterface filter; `gfx::SetExternalResult`, the AS2 MovieRoot's SetExternalInterfaceRetVal, vtable slot 0xE0:
GFx clears the return value before the handler runs and hands it to ActionScript after, 0x140C85643 / 0x140C85671) and
asks the native menu to show its text in place of `$UI.FeedItem.Confirmation` for that one popup
(`menu::native::SetPopupText`; the popup is fitted to the text as the other game popups). Title, buttons and the Yes
path stay the game's. The game's own text is logged once (`Sacrifice: the game's sacrifice question: ...`). Always on
(an in-game check's question checks); dev `sw=sacwarn=0` switches it off for comparison.

See an in-game check.

### How Blackroot's combinations work

`src/fixes/stonetable.cpp`, table and rules in `src/stonetablelogic.h` (`test_stonetable`).

**The trade.** `base/merchant_blackroot` (`media/scripts.obsp`) `onTrade` turns the three stones into indices, sorts them
and looks the reward up in its table of `items/item_br_buff_<a>_<b>_<c>`, so only the mix counts. Each of the ten rewards
is an item in the container `BlackrootBuffs` with one ItemModifier: AttributeID 60 Strength 5, 62 Arcane 5, 64 Resistance
20, 70 critical chance 2, 71 critical damage 10, 72 / 73 the arcane ones 2 / 10, 63 Defense 20, 31 Wrath 20, 30 Health 30.
All ten were traded in the game and gave these values; the character stats went up by the same amounts.
Repeated trades add up.

**The window.** `ui_merchant/blackrootmenu` loads `ui_merchant/BlackrootMenu.swf` (not MerchantMenu.swf). The slots' contents
are `_root.g_StoneSlots[0..2].data` (null when empty; `.image` is the stone's icon), the held stones
`m_PageMC.m_Stones.m_Stone1..3`, the button `m_PageMC.m_Button1` (enabled, and with text, only with three stones in). After
a trade `m_PageMC.m_CharacterUpgrade` covers the lower part with the bonus the game names.

**What is added.** At the first draw of the window's movie: two text fields for the bonus line, `m_Button1` moved from y 463.9
to 475 for it, and the clip `ds2fixStones` with the list. The slots are read at every draw; the fields only change with them.
- **The prompt.** The movie's `updateNavBar` asks its owner for four prompts (`updateNavigationButton`, accept / cancel /
  context1 / context2) and always for an empty context2. An ExternalInterface filter replaces that one with "Combinations"
  while the accept label is one of picking stones (`$UI.Blackroot.Nav.AddStone` / `TradeStones`, not `Confirm`). The movie
  ignores the key itself (CONTEXT2), so DS2Fix only listens for Y and Tab; a click on the prompt sends Tab (navbar.cpp).
- **Text.** The bonus names are `$Item.Attributes.*` keys translated by DS2Fix (`rename::Translate`). A field whose whole text
  is a key is translated by Scaleform, but then drawn in a font this movie doesn't have (only stubs of letters).
- **With `[Vision] StoneLetters`** the stone the player is on (`m_StoneN.focused`) is named where the bonus goes later, not while the bonus of a trade is
  shown (`g_IsUgradePopupActive`, the movie's spelling).
- **Telling the stones apart.** They have one shape; with red or green blindness (Machado 2009 matrices) red and yellow differ
  in brightness only, without colour red and blue hardly at all. `StoneLetters` (off by default; also on with a colour-blind filter)
  puts P / M / R on them. The Accessibility tab holds more rows than its 3 x 9 places at 16:9 and scrolls.
- **Text size.** `PlaceList`: the list is scaled as a whole by `[MenuText] Size` and moved up to stay between the name bar and
  the prompts; the line under the stones takes the largest size that fits.
- **Pictures.** Stones: `img://ui_icons_small/ui_blackroot_icon_red / _blue / _yellow`, 64 px. The list's box is the window's own:
  the box (306 x 359 at 624,610) cut out of the 1024 px texture the movie draws it from (`ui_BlackrootMenu_I8`) and stretched
  to the list's width; a plain black box stays if that texture doesn't load or has another size.

Logged: `Stones: window set up ...`, `Stones: <n> red, <n> blue, <n> yellow placed: <bonus>`, `Stones: list of combinations
opened / closed`.

### How the Soul Arbiter's Maze book works

`src/fixes/mazebook.cpp`, table and rules in `src/mazebooklogic.h` (`test_mazebook`), drawing helpers shared with Blackroot's window
in `src/gfxdraw.h`.

**The maze.** `z2_world` has one `plinthmanager` per level (regions `Z2_MD5_Rm02`, `Rm04` ... `Rm20`): `PortalNames` are its four
portals in the order north, south, east, west; `Sequences` holds two lists of portal numbers, one with the next level's
waypoint, one with the secret room's. `zone02_md5/plinthmanager` (`media/scripts.obsp`) adds each portal used to
`currentSequence` and compares it number by number. The scrolls (`$Item.Quest.MazeScroll_LevelNN[_Special].PickupDetails`)
say the same for 19 of the 20 ways; level 5's secret scroll says W S N, the level data W N S. Published guides have W N S too;
that way was not walked in the game for this.
Secret rooms hold a `chest_normal_loot_large`, on level 5 `legd_pickup_blackdemise`. The Soul Arbiter: `items/talisman_gold`
(given by the level script) and the table `Loot_Boss_SoulArbiter` with the Executioner's Hooks.

**The book.** Window `ui_arbiter/arbiterbookbase`, movie `ui_arbiter/ArbiterBook.swf`. Its rows `m_PageMC.m_Item1..10` get
`{level, levelComplete, secretComplete}` from the script's `getLevelStatusString` (save flags `Z2_MD5_RmNN_Unlocked` and
`_PlayerGotSecret`).
- **The marks.** `ArbiterListItemRenderer.updateAfterStateChange` sets `m_LevelComplete` / `m_SecretComplete` visible or not only
  `if (m_Background != null)`, and the row's sprite has no part of that name, so both words always show. The data is right;
  DS2Fix applies it to the rows at every draw (each change of a row's look puts fresh texts in). The movie marks a level when
  the next one is reached, so the last one never; there the flag `Z2_MD5_Rm11_Enc_Complete` counts.
- **The list.** A clip `ds2fixMaze` over the two boxes on the right. A way is shown if its scroll
  (`items/item_arbiter_maze_scroll_level_NN[_special]`) is in the inventory, looked up when the book opens: the scrolls have no
  container, so no menu shows them, but they stay in the inventory and in the save. All 20 are placed in the worlds. The way letters come from level 1's two scrolls, so they are
  the ones of the game's language; the order is always the table's.
- **The prompt.** The window's script sets only Accept and Back on the bar and its movie ignores CONTEXT2, so all three prompts
  are shown through `navbar::SetPrompts` while the book is open.

**The minimap** is hidden while Death's region is one of the levels (`mazebook::NoMap`, `UpdateNoMap` in hud.cpp, looked at twice a
second), the same way as with `[HUD] Minimap = Hidden`: the widget for its markers, the clip for its picture.

Logged: `Maze: level <n>: <way> | <secret> | <reward>`, `Maze: levels (C complete, S secret found): ...`, `Maze: directions opened /
closed`, `HUD: minimap hidden (the maze's levels have no map)` / `back (...)`.

### How possessed armor works

`src/fixes/possessedarmor.cpp`, rules in `src/possessedarmorlogic.h`. The end of the game's item creation (0x14059A87C) asks whether the new item can be
possessed (0x14059F978: equippable, not a usable item, not legendary, container PrimaryWeapon or SecondaryWeapon). If so it becomes possessed when Death
wears Demonheart (player data +0x35) and the item was rolled as Common, or when `int(rand * 101) <= PossessionChance` of its loot table (5 in the
Weapons table, none for armor). `possessItem` (0x14059FB48) then adds the PossessedItemComponent (level, cap = level + 5), sets rarity 5 and makes its attribute
modifiers PossessedAttributeModifiers. DS2Fix lets the question answer yes for armor and fills in the missing chance. Sacrifices, level-ups, the red frame
and the save need nothing: they go by the component. The name does: `getName` gives possessed items the title for their rarity, which armor
doesn't have, so armor keeps its generated name (always on, for pieces already in a save): a text key per combination
(`$Item.Armor.Pre3Rank4.FeetType3.Suf0`), whose text gets "Possessed" in front, like the game's "Possessed Mace".

Rolled in the game: 101 of 2000 pieces possessed (5.0 %); from two chest tables 93 / 84 Common pieces left with the setting off / on, 0 with Demonheart. A legendary
piece forced through offers "INVALID ID" at the level-up (it has no attribute table), which is why legendary armor stays out. Special abilities of
sacrificed legendaries don't carry over to armor: they belong to hits with a weapon (`sacrifice.cpp` IsArmorPiece).

### How the relic rewards work

`src/relicrewardlogic.h` (table, texts; `test_itemhelp`), `AddRelicRows` in `src/fixes/itemhelp.cpp`. Ostegoth's
`onItemSold` (`media/scripts.obsp`, `base/merchant_ostegoth` and its copies) pays per relic: scarce 3000 gilt, rare one
`enhancement_bonus_health_increase` and one `enhancement_bonus_wrath_increase` (named as 35 health and 10 wrath),
extremely rare 1 skill point; with the last of a kind (quest `quest_z2sq3_lost_relics`) 20000 gilt, two more of each bonus, or one
more skill point. A sale takes the whole stack. Sold in the game: 5 scarce 15000 gilt, 5 rare 175 and 50, 2 extremely rare 2
skill points; the last-of-a-kind extra is read from the script only. The game's item details builder gives no rows for relics; the
hook adds them (objects with `name`, `value`, `diff` made with MovieRoot::CreateObject, vtable 0x108, as the builder makes its own),
so the shop's panel shows them where a weapon's values go and offers More Info for the description.

### How the shop popup fix works

`src/fixes/shop.cpp`. Vulgrim's shop (window `ui_merchant/merchantmenu`, not a VenderMenu) and the trainer
(`ui_merchant/trainermenu`) load the same movie, `MerchantMenu.swf`.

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
right after the call. For a purchase that rolled nothing the
popup's `_root._visible` is set to false at once and at the next frame `dialogResult(1)` is called with a stand-in
script value (vtable slot `0x48` = the int) while that window is still the overlay: the popup closes as with its Accept
button, before it is drawn. The rule is the game's own: a result is random when the merchant script rolled it from a
loot table for that purchase.

Buying several at once was dropped: show it with the game's own UI or not at all. Searching the merchant movie's clips at
run time while it is still being built crashes the game (a virtual call on a null object under `GFx GetVariable`
`0x140B9F088`).

Logged: `Shop: item popup for a fixed / rolled result[: skipped]`, `Shop: item popup answered ...`, `Shop: no item
popup after the purchase ...`.

**Shop keys** (Q / E for the Buy / Sell tabs "as the controller does", A / D for the item categories). What the
controller does, from the movie (`frame_2` script, `com.darksiders.DSNavigationCode`) and checked with the virtual pad:
`_root.handleInput` on key up of **L1 (81) / R1 (87)** calls `setMode("buy")` / `setMode("sell")` (only when not already
there and `m_Merchant` is visible; LB / RB in the prompts beside the tabs); **L2 (69) / R2 (82)** (LT / RT, on the
category bar) reach the shared `Inventory` component (`SH_CLIK_Library`, `m_PageMC.m_Merchant.m_Inventory`), whose
`handleInputEvent` (an InputDelegate listener) on key up calls `onCategoryButtonClick` with the left / right arrow
button: one category back / on, wrapping, not while its selection popup is open; `handleInput`'s key down of L2 / R2
sets `g_CategoryChange`. CONTEXT2 (83) is More Info, CANCEL (8) leaves. The keyboard reaches none of it: Q, E, A, D, W,
R, Left / Right and Page Down changed neither `_root.g_Mode` nor `selectedCategory` (dev `movieget`), the pad's LB / RB
/ LT / RT did (Vulgrim: Buy has 1 category, Sell 9). The game passes the movie its own codes, not raw keys (81 is also
VK Q, but Q does nothing). In `controls.dcon` none of Q / E / A / D is bound in the menus' context (1): the movement
keys have the arrows there, Q (aim) and E (interact) have 0xFB / Esc. DS2Fix (`shop.cpp`, `shopkeyslogic.h`): a raw
keyboard filter on the window thread takes a new press (not key repeat) of Q / E / A / D while the merchant movie is
known, its window is the active one, no overlay window (the Buy? / Sell? question, an item popup, the trainer's message)
is up, no DS2Fix text entry is open and the key is not bound to any command in the menus' context
(`keybinds::ContextInput(cmd, 1)`, commands 0..55); at the movie's next draw (game thread) it sends the pad button's key
down and key up to both handlers: an empty clip `_root.ds2fixKeyEvt` (created once, depth 16321) serves as the event,
its `details` is itself and it carries `code` and `value`, so `_root.handleInput(evt)` and
`m_Inventory.handleInputEvent(evt)` read it as they read a pad press. The keys still reach the game (it ignores them
there). The mode and category are read every 10 frames and around each key (`fixes::shop::ShopShown`). Blackroot's
window (`blackrootmenu`) was not opened in a test; it is handled the same way only if it loads `MerchantMenu.swf`.
Logged: `Shop: key Sell (as RB): mode buy -> sell, category 0 -> 0 (of 9)`, `Shop: key <X> is bound to menu command N:
not used for the shop tabs`. The key boxes beside the tabs (`m_Merchant.m_LeftCategoryButton` / `m_RightCategoryButton`,
a click on them is `setMode`) and the category bar (`m_Inventory.m_LeftCategoryButton` / `m_RightCategoryButton`) are
SH_CLIK_Library pictures the game swaps per platform (`!button_catleft` / `catright` / `subcatleft` / `subcatright`;
PlatformButtonReplacement in `scripts.obsp`: UI_CAT_LEFT / RIGHT, UI_CAT_SUB_LEFT / RIGHT = LB / RB / LT / RT). With
keyboard prompts the game draws a key cap with the key of that UI action, and on PC none has one: empty caps. Every 10
draws of the merchant movie DS2Fix keeps a text field `ds2fixKey` (depth 16300) in each cap clip: the movie's small sans
font (`$MenuFontSmall`), centred on the cap's face, the key letter. On PC the Inventory component hides the category
bar's left box (`getButtonPlatform` = PC: `m_LeftCategoryButton._visible = false`, twice; the right one stays); while A
goes on it DS2Fix shows that box, moved to the mirror image of the right box about the centre of the category icons
(`m_CategoryListRenderer1..9`), and hides it again when the letter goes (pad prompts, switch off); a box the game shows
itself is left alone. Shown while the shop keys are on, the game itself shows keyboard prompts
(`input::GameButtonPlatform`, below; not DS2Fix's last-device tracking) and the key is not bound in the menus' context;
hidden otherwise (`Shop: the game shows controller prompts (button platform 4)`, `Shop: key Q on its cap shown (keyboard
prompts)` / `hidden (pad prompts)`). **The game's prompt mode** (`input::GameButtonPlatform` / `GamePromptsPad`,
`gamepromptslogic.h`; in one test run the virtual pad was plugged in at start, the game showed LB / RB / LT / RT, but
the test's Q / E / A / D made `input::PadUsedLast` say keyboard, so the letters sat on the pad caps). The movies ask the
game with ExternalInterface `Platform.getButtonPlatform`; its native (PlatformHelper, natives registered at 0x14026D1C0)
returns the singleton's +0x38 (pointer at 0x141FF7168, patch spec `gameprompts.platformHelper`).
PlatformHelper::UpdateButtonPlatform (0x14026DD20) sets it: 1 = keyboard prompts, 4 = a controller, 5 = a PlayStation
controller (consoles 2 / 3), and the byte 0x141EEC712 = (platform == 1). Its only callers are the singleton's creation
at startup, so per the code the game's prompts don't follow the device used last. Things drawn beside the game's prompts
follow this (shop caps, the rename bar's glyphs); `PadUsedLast` stays for which device pressed (cutscene skip's confirm)
and DS2Fix's own screens (photo mode, F2).

**Merchant dialogs and the list's focus** (DLC3 merchant and Vulgrim, mouse: after
an item was clicked in Buy or Sell and the question answered with No, the wheel no longer scrolled the list).
From the screen script's strings in `scripts.obsp` (`ui_merchant/merchantmenu`): `showTransactionPopup` opens
`ui_core/genericpopup` as the overlay window (`$UI.Merchant.Buy.*` / `$UI.Merchant.Sell.*`, mode `CONFIRMTRANSACTION`);
the popup's Yes / No / Esc call `returnTrue` / `returnFalse` / `returnCancel` (decompiled genericpopup), and the
script's `setDialogResults` clears the overlay, starts `setFocusTimer` and, only for Yes, invokes
`Callback_TransactionConfirm` on the merchant movie (`FlashMenu`), which rebuilds the list and focuses it. After No the
movie gets no call. What that leaves (the focus lines below): the list is the CLIK component
`_level0.m_PageMC.m_MerchantList`, its rows are separate clips `m_PageMC.m_Renderer1..N`. The mouse press on a row
puts the keyboard focus on the row clip (`m_Renderer2`), the question opens, and after No the focus stays there. Up /
Down (DS2Fix's wheel is arrow presses, menuscroll.cpp; the arrow keys the same) go to the row, which doesn't handle
them, so CLIK's `FocusHandler.handleInput` falls back to `Selection.findFocus` and moves the focus to the next clip in
that direction (`m_Renderer3.m_MouseBarrier`, `m_Merchant.m_Inventory.m_RightCategoryButton`, ...) instead of the
list's selection: the list never scrolls. A vanilla bug with the mouse.

The fix (`src/fixes/shop.cpp`, plain reads only): while a merchant window
(`ui_merchant/...`, `ui_vulgrim_menu/...`, not the popups) is in front and no overlay is up, the list movie (found by
`_root._url`: merchantmenu / vendermenu / blackrootmenu / trainermenu) has its focus read every 10 frames:
`Selection.getFocus()` and `_global.gfx.managers.FocusHandler._instance.currentFocusLookup[0]._target`. A focused clip
whose own name ends in `List` (`m_MerchantList`, `m_Merchant.m_Inventory.m_InventoryList`) is remembered as the list.
Overlays over the merchant are logged opening and closing with the answer the popup sent. 0.3 s after one closes (or at
the first wheel notch before that), if the focus is not on a list (a row, a row's mouse barrier, a category button, a
header, nothing), the remembered list gets it back: `Selection.setFocus(path)`, which CLIK's FocusHandler hears as
`onSetFocus`; `FocusHandler.setFocus(clip, 0)` when only CLIK lost it; retried until 2 s. After Yes the game has
focused the list again by then and nothing is done. The same check runs at every wheel notch in the merchant (the
notch is noticed at the start of the frame, the list movie's draw in the same frame gives the focus back). After Yes the item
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

### How the game rolls loot

Read from the exe and `media/scripts.obsp` (no DS2Fix change). The loot data are `BOD` records in scripts.obsp (an
inline-string object format that the decoder script doesn't parse: `<u8 flag><class string><u32 n><fields>`, strings
`01 <hash8> <u16 len> <chars>` = new, `00 <u32 index>` = seen before; their names come from the directory after the
name table at the file's start, which maps each record's offset to its package name). A parser for them is not part of
the repo.

**Who rolls and at which level.** Every drop is a script call `dropLoot(<generator id>, <level>, ...)` (or
`generateItemsWithAttributeLevelTable` for shops): enemies (`dropLoot(lootTable, MainPlayer.Level)`, the table picked
by the enemy's class, `ItemGeneratorIDOverride` on a spawn), chests (`onDerivedOpen`: `dropLoot(this.ItemGenerator,
getPlayer().Level)`), breakables, merchants (`generateInventory`: `LootTableName`, `MainPlayer.Level`,
`AttributeLevelRangeTable`), Vulgrim's boxes (Gilded / Jeweled / Ornate / Possessed box ->
`Vulgrim_Enchanted_Loot` / `Vulgrim_Rare_Loot` / `Vulgrim_Elite_Loot` / `Vulgrim_Possessed_Wepaon_Loot` at
`MainPlayer.Level` with the merchant attribute table). So the level is always **Death's level at the moment of the
drop / the opening**: a chest opened early holds early gear, and nothing ties loot to the area's level. Difficulty and
New Game Plus don't enter the loot code (no input for them in the generator; NG+ only through Death's higher level;
difficulty scales enemy health / damage, `DifficultyLevel*Scales`).

**The tables** (`ItemGeneratorTable`, 159 of them; `base/itemgenerators` lists them, `extended_base/itemgeneratorsex`
the DLC ones). Entries are links to other tables (`ItemGeneratorLink`), items (`ItemGeneratorItem`: an item class
plus its `ModifierTable`) or nested tables. Every entry has `MinLevel` (default 0) / `MaxLevel` (100), `MinRarity` /
`MaxRarity`, `Rarity` (-1 = inherit: sets the rarity passed down), `PossessionChance`, `Chance` (default 100),
`Filters` (e.g. "has no health potion"), `ExclusiveGenerationKey` (boss legendaries: given once).
Entry constructor 0x140597498 (fields +0x18 MinLevel, +0x1C MaxLevel, +0x20 / +0x24 Min/MaxRarity, +0x28 Rarity,
+0x2C PossessionChance, +0x50 Chance; item: +0x68 sub-generator, +0x70 ModifierTable, +0x7C / +0x80 quantity).
- Table generate 0x14059B6AC: first every entry decides if it is valid for this roll (0x140599514: level inside its
  Min/MaxLevel, rarity inside Min/MaxRarity, filters pass). **Type 0** (the default): every valid entry rolls on its
  own, `int(rand * 101) <= Chance`, i.e. (Chance + 1) / 101 (no Chance = always). **Type 1**: one valid entry, picked by
  weight among the valid ones only (`r = int(rand * (sum + 1))`, the first entry whose running sum reaches r), so
  entries filtered out by level don't leave a "nothing" gap: their share goes to the rest.
- Item generate 0x14059A300 -> item creation 0x14059A87C. Up to 5 tries: a result equal to an item Death already has
  or one made in the same batch (0x140599FB8: same class, same +0x1D8, ...) is rolled again.
- **Item level** (0x14059A87C, when the description's `UseGeneratedLevel` is set): the drop level clamped into the
  rarity's `LevelRange_Rarity_*` row and the container's `LevelRange_Container_*` row (0x14059BC10). The rows are
  level-1 .. level+1 and cap at 30, so the item gets **exactly Death's level** (30 at most). If the player's own level
  is 20 or lower, the item level is also capped at 20. Legendaries (`UseGeneratedLevel = False`) keep their
  template level. The item's rarity goes to item+0x308.
- **Rarity** is set by the tables (0 Common, 1 Enchanted, 2 Rare, 3 Elite; 4 Legendary and 5 Possessed come from
  the item data / PossessionChance).
- **Which base item** (Weapon_Axe etc., Type 1): every model has a level band (`weapon_axe_d01..f01` 1-8,
  `g01..i01` 9-16, `j01/k01` 17-23, `m01..o01` 24-30); armor likewise (Wanderer / Slayer / Necromancer, the latter two
  from level 3-6 on). Everything stops at 30.
- `Weapons`: double scythe 60, each of the 8 secondary kinds 10, each with PossessionChance 5 (about 6 % of generated
  weapons are possessed). `Gear`: armor 50, weapons 40, talismans 10 (from level 2). `Gear_Common`: armor 50, the
  common weapons 40 (levels 1-2 only).

**Modifiers (the "random stats").** The item's `ModifierTable` (`base/mod_weapon_axe`, `base/mod_armor_body`,
`base/mod_talisman`, ...) is a FloatTable: one column per attribute (Damage, DamageRange, Cost, Strength, Arcane,
Defense, Resistance, CriticalChance, the elemental damages, the on-hit / on-kill / on-crit gains, Health, Wrath, ...),
rows `<ModType>`, `<Chance>`, `<MinLevel>`, `<MaxLevel>`, `<LevelOffsetChance>`, then **the value at each level 1..40**.
- Columns with Chance -1 (Damage, DamageRange, Cost on weapons) are always added (0x14059AF38 loop).
- Then `min(rarity, 3)` random ones (0x14059B096): Common none, Enchanted 1, Rare 2, Elite 3. Each is a weighted pick
  (the Chance row) among the columns whose Min/MaxLevel contain the item level, never the same column twice.
- Each modifier gets a **level** (0x140599A80): it starts at the item's level; with 75/101 it walks up, else down;
  each further step happens with LevelOffsetChance/101 (80 in the shipped tables, so ~79 % per step) while it stays
  inside the attribute level range for the item level. That range is `LevelRange_Attributes` for drops and chests
  (Low = the item level, High about 1.33x: 10 -> 10..14, 20 -> 20..27, 30 -> 30..40), so a "down" walk stops at once
  and about a quarter of the modifiers stay at the item level; the rest average about +3.5 levels. Shops and Vulgrim's
  boxes pass `LevelRange_Attributes_Merchant` (Low = level + 2..3, High about 1.33x + 3: 10 -> 12..16, 30 -> 33..40):
  their modifiers start 2-3 levels higher, which is why the best gear tends to come from vendors.
- The **value** is the table's cell for that modifier level: no random number within a range. Two items of the same
  base, level and rarity differ only in which attributes they got and how many levels each walked up.

**Rates** (per kill / chest, from the tables and the code above; gear = weapons, armor, talismans):

| Source (table) | gear per kill / chest at Death level 15 (Common / Enchanted / Rare / Elite) | gilt piles |
|---|---|---|
| fodder (`Loot_Enemy_Fodder`) | 0.05 (0.027 / 0.015 / 0.005 / 0.002) | 0.40 |
| soldier | 0.10 (0.054 / 0.030 / 0.011 / 0.005) | 0.50 |
| elite enemy | 0.21 (0.114 / 0.063 / 0.022 / 0.009) | 0.52 |
| brute | 0.75 (0 / 0.38 / 0.30 / 0.075) | 2.8 |
| mini boss | 1.23 (0 / 0.67 / 0.41 / 0.145) | 4.8 |
| small chest | 0.46 (0.38 / 0.055 / 0.02 / 0) | 2.5 |
| medium chest | 1 (0 / 0.85 / 0.11 / 0.03) | 2.8 |
| large chest | 1 (0 / 0.06 / 0.74 / 0.20) | 2.9 |
| Death Tomb large chest | 3 (0 / 0 / 2.26 / 0.74) | 3 |

Below level 3 / 6-10 the low tiers' entries are invalid and Type 1 hands their share to Common. Common / plain gear
from the many fodder and soldier kills is what fills the inventory.

**Data oddities (possible bugs in the game's data):**
- Chest level bands repeat: in `Loot_ChestSmall` / `Medium` / `Large` the bands 21-25, 26-28 and 29-30 are copies of
  1-9, 10-16 and 17-20. A medium chest opened at level 21-25 is 85 % Common (at 17-20: 75 % Rare), a large one 75 %
  Enchanted (at 17-20: 60 % Rare / 40 % Elite); `Loot_ChestSmall` 26-28 has no Enchanted entry. Late chests are worse
  than mid-game ones.
- `LevelRange_Rarity_Default` rows 31-40 have Low > High (31 / 30, ...); harmless while levels stop at 30.
- Base-item bands skip `weapon_axe_l01` and `weapon_claws_l01` (see Cut content; the option "Cut weapons in chests" adds them to chest rolls).
- `Merchant_Vulgrim_Z1` (Links valid at 3-13 only) is not what Vulgrim sells: his `genInventory` only lists
  `Vulgrim_LootBoxes` (respec, the boxes).

The copied chest bands are fixed (next section). Items with fixed stats would need every modifier at the item's level (no
walk): a hook in 0x140599A80 after LevelOffsetChance is read (0x140599BFC, r13d = 0); not built.

### Chest loot bands (src/fixes/chestbands.cpp)

The fix for the copied chest bands above. Every chest calls `dropLoot(this.ItemGenerator, getPlayer().Level)`; the
generator is found by ID with the item generator lookup 0x140599680 (`(Handle* out, const Name* id)`; PatchSpec
`chestbands.generatorLookup`, called, not hooked; every ItemGeneratorLink resolves its target the same way). A loaded
`ItemGeneratorTable` (nested tables are the same class, same vtable) has the entry fields (+0x18 MinLevel, +0x1C
MaxLevel, +0x28 Rarity, +0x50 Chance), +0x58 Type and its entries at +0x60 (pointer array) / +0x68 (count).
- A tick listener (in gameplay, every 3 s) looks up `Loot_ChestSmall`,
  `Loot_ChestMedium` and `Loot_ChestLarge`, reads their bands (nested tables and their entries) and hands them to
  `chestbandslogic` (doctest `test_chestbands`): the band whose levels end at 20 (Small: the range on the nested table;
  Medium / Large: on each link) is stretched to the top of the bands from 21 on (30), wherever its 20 bound sits, and
  those bands are switched off (the nested table's MaxLevel = MinLevel - 1, so 0x140599514 never counts it). The
  bands from 21 on must start at 21 and be contiguous, and exactly one band must end at 20, or the table is left as it
  is (logged `ChestBands: <table>: left as it is (<why>)`). No odds are in the code: from 21 on the chest rolls the very
  entries it rolls at 20.
- Only ints of the loaded objects change (Small 4, Medium 6, Large 5); nothing is allocated or freed. Every level load
  loads the tables anew (seen in game: after the
  goto and every travel); the first gameplay frame after a load looks again, so the new copy is changed before a chest
  can be opened. Game files and saves are untouched.
- Log once per table: `ChestBands: Loot_ChestMedium: levels 21-30 now roll the 17-20 band [100 | Enchanted 3, Rare
  75, Elite 10] (were 21-25 [...], 26-28 [...], 29-30 [...]); 6 values changed` (`[band chance | rarity weight, ...]`).
- A real chest opened at 21+ is not part of it (the rolls go through the same entries the probe reads).

### Cut content

Items in `media/scripts.obsp` that no loot table, script or level (`worlds.bin`) refers to (references counted
outside the item's own package):
- **Weapons**: `weapons/weapon_axe_l01` (model `axel01`, icon `AxeL01`, axe name generator: a full generic axe, left
  out of `Weapon_Axe`'s level bands), `weapons/weapon_claws_l01` (`clawsl01`, only in the test potion
  `consumable_loot_claws`), `weapons/weapon_noss_hammer_c01` (`Noss_HammerC01`, icon `DLCHammer_Noss_C01_legend`),
  `weapons/weapon_noss_polearm_a01` (`Noss_PoleArmA01`, the model the legendary Belial uses),
  `weapons/weapon_noss_tonfa_a01` (`Noss_TonfaA01`, the Ice Dragon model). All have a description, name generator,
  rarity icons and an item actor; the generic ones get their stats only from a ModifierTable (a plain `give=` makes
  one without modifiers). Their looks are already in DS2Fix's appearance catalog with **Offer every look** ("Axe
  L01", "Claws L01", "Hammer NC01", Belial, Ice Dragon).
- **Move trainers**: `items/item_trainer_heavy_sp_{axe,hammer,mace,polearm}_basic`,
  `item_trainer_melee_sp_{buckler,claw,gauntlet,tonfa}_basic`, `item_trainer_{heavy,melee,scythe}_crossover_special` /
  `_temporary`, `item_trainer_sp_{heavy,melee}_advanced_temporary`: per-weapon special moves bought from the trainers
  (container `Trainer`, text keys `$Items.Trainer.*`; one still has the placeholder label "Kickin Some Ass"). Whether
  the moves' animations / move lists exist is not checked.
- **Gear / collectibles**: `items/item_mistwalk` (`$MistWalk.*`, container GearPassive, icon `ui_hudicon_mistwalker`),
  `items/item_healthstone` ("Lore Stone", container HealthStones, up to 11), `items/enhancement_unending_fury`,
  `items/enhancement_elemental_gaze_of_saron`, `items/consumable_bonus_{health,wrath}_increase`,
  `items/consumable_weapon_unlock`, the gun ammo types `items/ammo_type_{basic,fire,ice,lightning}`, breakable gilt
  pots `items/item_z{1,2}_breakable_gilt_{small,large}`.
- Death's cut voice lines are in the Wwise banks inside `media.upak` (packed), not looked at.

**How they could be made obtainable**: the five weapons are built (below, "Cut weapons in chests"). The trainers and
Mistwalk need their moves / gear behaviour to exist first (unknown; research before any promise).

**Legendary or generic?** All five are **generic** base models. Field by field against real legendaries
(`weapon_polearm_belial`, `weapon_tonfa_icedragon`, `weapon_noss_hammer_b01` = Masher of Karkinos) and generic models
(`weapon_axe_m01`, the Weapon_Axe / Weapon_Claws entries):

| | the five cut weapons | generic (axe_m01, ...) | legendaries (Belial, Ice Dragon, Masher) |
|---|---|---|---|
| Rarity | not set (rolled: Common..Elite, possessed) | not set | `Rarity = 4` |
| Modifiers | none; stats only from a ModifierTable | none | fixed `Modifiers` list (Damage, ..., `$Item.Attributes.SpecialAbility` with a `$Item.Attributes.Legendary.*` ability; Belial Midas Touch, Ice Dragon freeze) |
| Name | `NameGenerator` (base/NameGenerator_Weapon<Kind>) | NameGenerator | none: fixed PickupTitle / Description keys |
| Icons | one icon per rarity level (6); the Noss ones' default icon is the `_legend` DLC icon | per rarity | per rarity, legendary title |
| Cost / actor | 43, the kind's item actor | 43, the kind's actor | 1112-1483, `ItemActor_LegendaryAutoPickup`, `CanPlayerDrop/Delete = False`, `DisallowGift = True` |
| Granted by | nothing | Weapon_<kind> level bands | boss tables with `ExclusiveGenerationKey` (Masher: Loot_Boss_Karkinos), world pickups (`legd_pickup_*`, Belial in worlds.bin), scripts |

So they go into chests (no legendary among them). `weapon_noss_hammer_c01` is not the Masher (that is `_b01`).

**No cut armor or talisman**: a scan of all 463 weapon, armor and talisman packages for references in scripts.obsp and
worlds.bin left only the cut weapons above and test items. Limits: maps.upak / media.upak are packed and not searched; an
item reached only by a name built at run time would look unreferenced.

**The gift letters ("anonymous messages"?).** The game's gifts are a `GiftComponent` on the player (player record:
Inventory, Quests, Gifts; GiftComponent +0x20 Gift** / +0x28 count; Gift +0x30 GifterName, +0x38 Location, +0x40
Letter, +0x48 Item** Items; `addGift` 0x140369970). Scripts build one (`Gift.GifterName / Location / Letter`,
`Items.addElement(item)`) and call `MainPlayer.getComponent(GiftComponent).addGift(gift)`; the player opens the letter
at a mailbox / the Serpent Tome and gets the items. Users: the Gnomad scythe (GnoMAD letter), the fourth tarot card,
Absolution in New Game Plus, and every legendary world pickup when the inventory is full
(`itemactor_legendaryautopickup`, `legd_pickup_*`: `IsLegendaryFromFullInventory`, GifterName
`$Item.Tome_Legendary_Giver.TomeGifterName`). Their English:
legendary giver "Vulgrim", letter "Careful what you leave behind, rider. If an item this powerful were to fall into
the wrong hands...", location "Tri-Stone"; the fourth tarot card's letter (`$Item.Tome_TarotCard_04_Devil.
TomeGifterName`) comes from **"Anonymous"**; GnoMAD's from "GnoMAD". So the "anonymous message" is the tarot card
gift letter; legendaries arrive as letters from Vulgrim. Not used for the cut weapons (none is a legendary).

### Cut weapons in chests (src/fixes/cutweapons.cpp)

Option `[Loot] CutWeapons` (off by default; Mod Settings > General > Shops and loot). Decision logic in
`src/cutweaponslogic.h` (doctest `test_cutweapons`).
- **Chest rolls only**: an inline hook on the table generate 0x14059B6AC (`patches::kItemTableGenerate`, vtable +0x68;
  every table, link target and nested table of a roll goes through it) counts the depth inside one of the six chest
  generators (Loot_ChestSmall / Medium / Large, Loot_DeathTomb_Chest*), whose loaded objects are looked up by ID
  (0x140599680) every 3 s and on the first gameplay frame after a load (each load makes new table objects).
- **The swap**: a mid hook in the ItemGeneratorItem generate 0x14059A300 right after `lea rdx, [r14+0x60]` (the
  entry's item class Name, passed to findClass with load; `patches::kItemEntryClass`): when the entry is a sibling of a
  cut weapon's band (`cutweaponslogic::CutFor`) and the roll is a chest's, with 1 / (siblings + 1) rdx points at the
  cut weapon's class Name (made once with the Name constructor, kept) for this call. The entry's ModifierTable,
  rarity, possession and level rules stay; the loaded tables are not written.
- **Bands** (a choice, not data): axe_l01 / claws_l01 with J01 / K01 (17-23: hammer, polearm and tonfa already have an
  L01 there); the Noss hammer / polearm / tonfa with M01..O01 (24-30). Each model of the band, the cut one included,
  then comes out 1 / (n + 1) of the band's picks.
- Rates: a chest weapon is an axe 10 / 140 of the time (`Weapons`: double scythe 60, each secondary kind 10), so a
  large chest at 17-23 gives an axe L01 about 1 % of the time (one gear roll x 40 % weapons x 7 % axe x 1/3).
- Logged: `CutWeapons: installed (...)`, the first 20 swaps `CutWeapons: Axe L01 instead of weapons/
  weapon_axe_k01 in a chest roll (3 of the band's base models)`.
- With an in-game check `tabs=SecondaryWeapon` for the panels.
- In game (level 30): with the option off none of 50 rolls was replaced; forced to the band, each cut weapon took its share
  (23-35 %) and all five came out of 92 large chest rolls; given, shown in the inventory with rolled names, rarity,
  level and stats, equipped and swung. A hit on an enemy was not proven.

## Input and controller

### How key combos work

The game binds one key per action, so a combo (Shift + 1, Ctrl + Mouse 4, ...) is bound through a spare key nobody
can press, F13 to F24: in the Key Bindings prompt DS2Fix hands the game that spare key instead of the key or button
pressed while a modifier is held, and remembers spare key -> combo in `[KeyCombos]` (and a copy next to
`controls.dcon`). In play, the raw input key filter turns a combo key's press into the spare key's press while its
modifier is held and pairs its release with it; the raw mouse filter does the same for the middle button and Mouse 4 /
5 (their button flag is cleared, the spare key is sent with `SendInput`; movement and the wheel are untouched). Left /
right are never combos: they click the menus and the prompt, and Windows' swapped buttons would break the lost-release
check. While the prompt waits for a key, its empty second warning line shows "For a combo, hold Shift / Ctrl / Alt and press
a key, middle mouse or Mouse 4 / 5" (`keybinds.cpp`; not "mouse button": left / right don't combine). The modifier's own action (Wait: on a tap's release or after 50 ms held) is
in `src/keycombologic.h`, unit tested with the mouse button pairing in `tests/test_keycombos.cpp`; the details are at
the top of `src/fixes/keycombos.cpp`.

### Controller bindings

`src/fixes/padbinds.cpp` (the layout, the game's pad map, `[Controller]`), the screen in `src/fixes/keybinds.cpp`
(Controller Bindings section), the pause row in `src/menu/native.cpp`; decisions in `src/padbindslogic.h` (unit tested,
`tests/test_padbinds.cpp`).

**The game's pad map.** The input owner (global `0x141FF71A0`, the object FindConflict reads; `+0x58` the keyboard
map) holds the pad input map at `+0x60` (vtable `0x1414419F8`, checked by its slot `+0x68` = the controller state build
`0x14023795C`, `patches::kPadStateBuild`). Its init (`0x140237500`) writes one XInput device button id per slot:
`+0x28..+0x34` the sticks' axes, `+0x38` LT (4), `+0x3C` RT (5), `+0x40` A (0x14), `+0x44` X (0x16), `+0x48` Y
(0x17), `+0x4C` B (0x15), `+0x50` RB (0x19), `+0x54` LB (0x18), `+0x58` RS click (0x1B), `+0x5C` LS click (0x1A),
`+0x60` Start (0x1C), `+0x64` Back (0x1D), `+0x68` D-pad up (0x1E), `+0x6C` left (0x20), `+0x70` down (0x1F), `+0x74`
right (0x21) (ids as the device query `0x140752C84` reads them). The state build asks the device (vtable `+0x38`)
whether each slot's id is down and fills the state byte of a command; matched with the keyboard map's build
(`0x14016AFB8`, command -> byte): `+0x38` -> `+0x99` GAMEPLAY_FOCUS, `+0x3C` -> `+0x8B` GEAR_DISPLAY (Use gear: the pad's
gear button, gearscroll's Soul Splitter filter), `+0x40` -> `+0x82` JUMP (and `+0x97` SWIM_DOWN), `+0x44` -> `+0x89`
PRIMARY_ATTACK, `+0x48` -> `+0x8D` POWERATTACK, `+0x4C` -> `+0x84` CONTEXT (and `+0x95` SWIM_UP), `+0x50` -> `+0x7E`
BLOCK (evade), `+0x54` -> `+0x9B` WRATH_DISPLAY, `+0x58` -> `+0x9F` AIMMODE, `+0x5C` -> `+0x9D` WATCHER (Dust), `+0x68`
-> `+0xA1` GEAR_UP, `+0x6C` -> `+0xA3` GEAR_LEFT, `+0x70` -> `+0xA5` SECONDARY_SWITCH, `+0x74` -> `+0xA7` GEAR_RIGHT
(command ids: the name table `0x1402685F8`). Another query (vtable `+0x138`, `0x140237F4C`) reads the same slots by a
navigation code (0 -> `+0x40`, 1 -> `+0x4C`, ...): moving Jump would move "accept" there too, so the layout is only in
the map outside the menus.

**Applying.** Every game tick (`framelimiter` tick listener) `padbinds` makes the 14 action slots hold the layout while
`[Controller] Remap` is on and `!gamestate::InMenu()` (gameplay, cutscenes, dialogue), and the game's ids otherwise;
nothing is written while remapping is off and the map was never changed. The raw pad isn't changed, so DS2Fix's own
pad readers that stand for an action follow it: gearscroll's Soul Splitter filter takes the button `padbinds::GearButton()`
names (Use gear's button while applied, else RT; `padbindslogic.h` `ButtonNow`, `Down`, `Clear`). The game's button
prompts are text tokens, not checked against this map yet.

**The model.** 14 actions on the 14 buttons other than Start / Back, one action per button (`Valid`). DS2Fix's gear
stepping (`gearscroll`, `[Gear] ControllerNext / ControllerPrev`, None = off by default) is a `Gear` (two
`pr::Button`s, `kNoButton` = none): the action sitting on a gear button never reaches the game in gameplay, so its row
*is* the gear stepping row (`StepOf`: 1 next, -1 previous; "DS2Fix: next gear"). Pressing button b for row a:
`Same` (no change), `Taken` (another action has it: the screen asks, `Assign` swaps the two), `Menu` (Start / Back,
refused) or `Trigger` (the swap would put a gear button on LT / RT, which gearscroll's XInput button filter can't
read; refused). `Assign` moves the gear with the actions: a's row was a gear row -> that gear button is b now; the other
action's was -> it goes to a's old button (next onto prev's button swaps the two gear buttons).
Remapping off (the gear rows replaced the old Gear section's "Pad next / prev gear" choices and
must work without the master switch, as those did): `Changeable` lets only the gear rows change, and the layout in use
and on the screen is `Shown` = `GearOnly(gear)`: the game's defaults with Gear right / Gear left moved onto the gear
buttons (`Assign` from the defaults), so the action that had the new gear button by default goes to D-pad right /
left and no action is lost under gear stepping; everything else keeps the game's button. padbinds' tick writes the
pad map whenever that layout isn't the default, remapping on or not. The same move is made in the player's stored
`[Controller]` layout (`FollowInStored`: the stored action under the old gear button moves to b), so turning remapping
on later keeps the gear row and hides no other action. A gear button no action has (Back) gets no gear row (the switch
turns it off). Reset also writes None to both gear keys and is not greyed with remapping off.
The switch (issue #4): D-pad left / right are the game's potions: GEAR_LEFT / GEAR_RIGHT use what ability
hotkeys 4 / 6 hold (the HUD's two potion slots; the game's radial menu shows D-pad left on the health potion, right on
the wrath potion; with the virtual pad D-pad right took a wrath potion, 3 -> 2, with the gear buttons on None, and
nothing with them on; D-pad left took a health potion with health missing, gear buttons off and on LB + D-pad). Gear
stepping sat on them by default and no row could turn
it off. Now None is the default and the row **DS2Fix gear buttons** ("Gear buttons"; `[Gear] ControllerButtons`, a
Choice Off / Hold / Buttons without an ini key: `Setting::get / put`; `GearMode`) calls `padbinds::SetGear`: on =
`TurnGearOn` (the buttons the potions are on: D-pad right / left,
or the player's with remapping on; a potion on a trigger goes back to the D-pad first), off = `TurnGearOff` (None; with
remapping off a potion that had moved with its gear button in the stored layout goes back to the D-pad). Since 14
actions fill the 14 buttons, each gear button always hides one action: the two potions, wherever the gear rows go. The `[Gear]` keys stay page-less settings (`set=` works).

**Gear and potions together: LB + D-pad** (the default, `[Gear] ControllerHold`, `gearcombologic.h`, gearscroll
`OnPadCombo`).
What the game does with these buttons (virtual pad in game, the player's state bytes, health, wrath and potion counts read
from outside; code where it says so):
- The Wrath button (LB) is a pure modifier. Tapped or held alone it does nothing: no wrath spent, no menu, no slowdown, and
  nothing when it is let go. The game's own uses are LB + X / Y / B / A (abilities on hotkeys 0-3), LB + RB (Despair) and
  LB + RT (Reaper form).
- The D-pad ignores LB. Code, the pad map's hotkey query `0x140237EB8` (vtable `+0x130`): with WRATH_DISPLAY down and no
  BLOCK, attack / power attack / context / jump pressed = hotkeys 0-3; then, whatever LB does, GEAR_LEFT / UP / RIGHT pressed
  = hotkeys 4 / 5 / 6. In game LB + left / right used a health / wrath potion, as without LB. So the pair had no use of
  its own; it needs only the potion press kept from the game.
- A held D-pad left / right / up is one press (one potion, one ability). D-pad down (SECONDARY_SWITCH) opens the radial
  menu, tapped or held, with LB or without; it stays open until B or down again, and the stick + A uses a potion there.
Other held buttons were not needed: LT locks on, RB evades and RT uses the gear on the press, the stick clicks aim and
call Dust, Back opens a menu (code and the pad map; not tried one by one).

How it works: a pad state filter reads the buttons Wrath, GEAR_RIGHT and GEAR_LEFT are on now (`padbinds::ButtonOf`, so a
remapped pad and triggers work). Each potion button's press belongs to one side from its first read to its release: DS2Fix's
(one gear step, hidden from the game) when Wrath is down in that read or was in the one before, else the game's, at once. So
letting go of LB first, or both changing within one read, never gives a potion; a D-pad press that came a read or more
before LB is a potion, since the D-pad alone must act at once. New presses are taken only in gameplay (gearscroll's
`InGameplay`); a taken one stays hidden if a menu opens meanwhile. On Despair a taken press steps nothing. Buttons named in
`ControllerNext / ControllerPrev` win over `ControllerHold` (`ModeOf`), so an existing DS2Fix.ini keeps its behaviour.
Not changed (code only): with Soul Splitter selected RT is DS2Fix's split also while LB is held, so LB + RT doesn't reach
Reaper form then.

**Ini.** `[Controller] Jump = A`, `Attack = X`, ... (one key per action, `pr::kNames` values, registered as page-less
Choice settings so `set=` works). Missing / unknown values keep the default; a layout with two actions on one button
falls back to the defaults (logged). The keys of the earlier per-button design (`A = Same`, ..., `DPadRight = Same`)
are read once at load: when no action key is set and they only rearrange the action buttons (`ConvertOld`: every
target a button, none sent by two, Start / Back untouched) they are written as action keys; in any case they are
removed. Their `None` / `AutoRun` targets have no counterpart. `Swap sticks` stays the raw stick swap of `accessinput`.

**The rows.** Mod Settings > Controller (`src/menu/modpage.cpp`, "Controller action rows"): one Choice setting per
action with `Setting::padAction`, shown as a checkbox-style row (label; the button's icon at the right,
`modpagelogic::PadIconOfToggle`, the game's pad icon or a drawn glyph as for the other pad icons). Choosing it (the
toggle event; the checkbox is put back) starts a capture: input blocked (the game and the page get no pad or keys),
DS2Fix reads the raw pad (`input::ReadPad`) and takes the first press after every button was up. `Check`: Same ends it,
Reserved shows a popup saying why, Taken shows "X is used by Attack. Press X again to swap" (a popup in the tooltip's
look: a dimmer, a dark box with a light edge, the tooltip's text format at 22 px, centred on the visible stage); the
same button again calls `padbinds::Assign` (ini written, layout stored, applied on the next game tick). Back / Esc
cancel. The pad buttons down at the end stay blocked until released. Rows on a gear stepping button read "Next gear" /
"Previous gear" (`modpagelogic::kGearStepText`, at most `kPadActionChars` so the text
stays left of the icon) from the page's first draw; the popup names a gear row the same way. Rows greyed out:
`padbinds::Changeable` (remapping off: all but the gear rows). Each row's icon shows `padbinds::Current()`'s button
(with remapping off: the buttons the game uses). With a controller plugged in the pause menu has no Key Bindings row at all.

**Move guides.** The Move List's rows show moves through the game's text button replacement (scripts.obsp
TextReplacementList: per platform package `ui_buttons_x360 / _xbox / _ps3 / _pc / _steam`, items
PlatformButtonTextReplacementItem `Btn_Jump` -> `ui_Button_Face_3` + GAMEPLAY_JUMP, `Btn_Attack` -> `ui_button_face_0`,
...). A pad token always gets its fixed icon (the action is for the keyboard's key names), so the pad map isn't
consulted. `src/fixes/padbinds.cpp` puts in the icon of the button the action is on: `kButtonTextIcon`, a mid hook in the item's
text builder (0x140212848) where the icon's name is known (rbx) and the item has a GameplayAction. This covers the Move List and
texts such as "Switch Forms (Hold)", which the HUD builds once, while it loads. The HUD's picture prompts (`!button_context-nopack`
over Talk, `!button_attack-nopack`, `!button_activate-nopack` for the gear button) come from UITextureReplacementItem:
`kButtonPicture` hands its lookup the other button's texture, for images with a GameplayAction in `ui_hud/` movies and for the gear
icon's movie (HudActiveGear, whose files count as `ui_core/`: the button beside the icon, and LB + RB under the horse icon, which
use the menus' `button_catleft` / `button_catright` and are told apart by the order of its requests, `padbindslogic.h HudPictures`). The HUD movie is loaded again
after each menu (seen in the log for the pause menu and a shop), so changed bindings show once back in the game. Menu buttons are
pictures with a UIAction and keep A / B / X / Y, as the menus do.

### How the accessibility input options work

Gate: each `[Controls]` feature has a constant in `accessinput.h`; false = off until checked in game (row greyed out, value
read as off); all are on: `kLockOnToggleAvailable` (no controller state hook), `kHoldToMashAvailable` (no mash hook),
`kAimAssistAvailable` (strength 0, AimAssist() returns at once), `kAutoRunAvailable` (no stick filter),
`kCameraKeysAvailable` (no tick listener while auto-run is off too), `kRemapAvailable` (controller remapping,
`[Controller]`, itself off by default: see [Controller bindings](#controller-bindings)).

`src/fixes/accessinput.cpp`, decisions in `src/accessinputlogic.h` (unit tested, `tests/test_accessinput.cpp`). All off
by default (`[Controls]`, `[Controller]`).

**The controller state.** The player controller's update (`0x1402D3A28`) has its active input map build the frame's
controller state into a local copy (`[rbp-0x70]`, map vtable `+0x68`): the keyboard map asks the input map for each
GameplayCommandId (`0x14016AFB8`, e.g. AIMMODE 0x17 -> `+0x9F`, FOCUS 0x07 / FOCUS_TOGGLE 0x08 -> `+0x99`), the pad
map reads its layout's buttons (`0x14023795C`; layout ids at map `+0x38..+0x74`, set by `0x140237500`: LT focus, RT
`+0x8B`, A jump, X primary attack, Y `+0x8D` gear, B interact, RB evade, LB wrath, RS click aim, LS click Dust, D-pad
`+0xA1..+0xA7`; the XInput device's button query `0x140752C84` maps the ids 4 / 5 to the triggers, 0x14..0x17 to A B X
Y, 0x18 / 0x19 to LB / RB, 0x1A.. the stick clicks, Start, Back and the D-pad). Each button has a pair of bytes, "down"
and before it "pressed"; right after the build the update sets pressed = down now and not down in the previous state
(`[rsi+0x40]`). The player keeps the state at `+0xA00`, so `+0xA81 / +0xA82` are jump pressed / down, `+0xA83 / +0xA84`
interact, `+0xA88 / +0xA89` primary attack, `+0xA8C / +0xA8D` gear, `+0xA98 / +0xA99` focus, `+0xA9E / +0xA9F` aim.

**Aim is already a toggle.** Every reader of the aim button uses its pressed byte (`+0xA9E`, seven places), none the
down byte, so aim mode starts and ends on a press (on foot and on Despair). Focus is read as held (`+0xA99`); the
keyboard map's FOCUS_TOGGLE (F) flips a latch on the key's release (`0x14016B5FC`) and fills the same byte, the pad
has no toggle. Despair's dash reads the evade press (`0x1406FAB40`, `+0xA7D`): a press, not a hold.

**Lock-on toggle (controller).** A mid hook right after the build call (`patches::kPlayerInputBuilt`) runs
`latch::Step` on the focus down byte while the active map is the pad map (its vtable slot `+0x68` is
`patches::kPadStateBuild`), in gameplay, not riding. Elsewhere the byte passes and the latch drops.

**Hold instead of mashing, or no mashing** (`[Controls] ButtonMashing`: Press, Hold, Automatic). `CharacterDoInteractiveDesc` (grabs, finishers, struggles) has `ButtonMash` (`+0x2A4`
bit 22), `ButtonMashButton` (`+0x1E0`: 0 interact, 1 jump, 2 primary attack, 3 gear, 5 any), `MashIncrement`
(`+0x1EC`), `InitialMashValue`, `MashSuccessValue`, `MashDecayArray`. Its state's update calls the mash update
(`0x1404AF690`, `patches::kMashUpdate`) every frame while ButtonMash is set: decay of the value (`+0x180`), then
`+MashIncrement` for a press of the button (the player's pressed byte), or the struggle partner's path. DS2Fix hooks
it: while the button's down byte is set (Automatic: always) and no real press came this frame, every `mash::kPeriod` (0.1 s) it sets the
pressed byte for the length of the call and puts it back, so the game counts the press its own way. Measured with
Gorewood's roots (`Ensnare Start`): nothing pressed = 3 s, then the hit; Hold and Automatic = `Ensnare Player Win` after
0.9 s. Mashing is the only prompt of this kind in the move states (mud golem, Moss Noss, Samael, War, the Mad Smith,
the ice block that freezes Death).

**PlayStation buttons.** `src/fixes/buttonart.cpp`, `src/buttonartlogic.h`. The exe knows a PlayStation button platform (3, `ui_buttons_ps3`), but
manifest.bin has that package without data (pack 255, offset 0): with platform 3 set before the start every button was a black box in game.
So the pictures of `ui_buttons_x360` are changed instead. The texture manager's lookup (vtable +0x80: package Name, texture Name) gives the
texture object, its vtable +0xA0 the `IDirect3DTexture9`; all button textures found are managed, one level, DXT5 or DXT1. 18 of them are
repainted in place (LockRect): the A / B / X / Y discs get a dark face and the PlayStation shape, on the shoulder keys and the pressed sticks only
the second letter is replaced. Seen in game on the map, inventory, gear icon, horse icon and a portal's prompt, switched live both ways and after
travelling. A picture is only painted when its data has the hash of the game's own. DS2Fix's own texts follow
(`padremap::Label`, `Shown`: LB -> L1, A -> Cross). Checked four times a second (the package comes and goes with
the device in use).

**Controller button icons.** The Mod Settings **Controller** tab's rows show the game's own pad icons, textures of
its button packages (`TextReplacementList` / `DSTextureReplacementList` in scripts.obsp: `ui_Button_Face_0..3` = X, Y,
B, A clockwise from the left, `ui_Button_DPAD_0..3` likewise, `ui_Button_Shoulder_L1_text` ..., `ui_Button_L3` / `R3`,
`ui_Button_Arrow_0` / `_1` = Back / Start; `padremap::kIcons`; one package per platform, `ui_buttons_x360` for a pad on
PC, `_steam`, `_xbox`, `_pc`). The game keeps only the package of the device in use loaded (its PlayerContextMan loads
them by platform), and an `img://` load from a package that isn't loaded gives the engine's 1 x 1 stand-in (texture
manager +0x80: package index -1 -> +0x88, a 1 x 1 texture): in game on keyboard all four packages gave
1 x 1. So at each build one hidden probe clip per package loads the A icon; the first package bigger than 1 x 1 within
1 s gives the icons (`loadMovie("img://<package>/<texture>")`), else they are drawn with the movie's drawing API
(`padremap::GlyphOf`: A / B / X / Y as discs in the Xbox colours with the letter, the D-pad as a cross with the arm lit,
the rest as key caps with the short name; text in the tooltips' font). Logged once per build: `Mod Settings:
controller icons from <package>` / `drawn (no pad icon package loaded)` with the probes' sizes. Each icon is scaled
by the part of its texture that is drawn (`PadIconDrawn`, the rest is clear) into a 40 x 30 px box (the tall trigger keys 40 x 40) at the row's end (`PadIconOfToggle`),
undoing the row's squashed scale. The gear row shows its choice as icons at its end (`padbinds::IconsOf`, `PadIconOfGear`).
The tab strip's box (sprite 50's lower box) is dark from 0.19 to 0.81 of its image's width; `WidenTabStrip` places and stretches it so that
part holds the seven icons and, with controller prompts, both arrow buttons (`modpagelogic::StripSpan`; logged `tab strip box ...`). The game's
own icons are nearly black while not selected and the character menu's are bright with a purple light: `Tint` makes them alike. The
Interface tab shows the character menu's 'quest' category icon; the Options screen's own crosshair is the Camera tab's.

**Auto-run and camera keys.** Auto-run holds the move stick of the device it was started from forward: the keyboard
through `keymove::SetStickFilter` (the player's GetMoveStick read), the pad in the state filter. Camera keys send
relative mouse movement (`input::Send`) while held in gameplay (`camkeys::Counts`, 500 counts per second at speed 1).

**Aim assist.** In the aim camera's update hook (`camera.cpp`, before the game's step) `AimAssist` takes the lock-on
reticle's target (`enemyinfo::LockedTarget`: while aiming the game puts that reticle on the enemy the aim is over; if
locked on before aiming, that enemy) and its position (WorldObject vtable `+0x70`), checks that the previous camera
matrix was built from the state's yaw / pitch (`+0xA0 / +0xA4`; back row `(sin p sin y, -sin p cos y, cos p)`), and
eases them toward it (`aimassist::Step`). The game's look step then adds the player's own input.

## Sound, subtitles and narration

### How the sound fix works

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

#### XAudio2 device-loss hang (issue #1)

A player's game froze for good the moment they turned their controller back on (paused, window in the background,
v0.7.4 on Vulkan). The hang watchdog's thread list, resolved with Microsoft's public symbols for XAudio2_7.dll
(9.29.1962.0, DirectX June 2010, the only build there is):

- main thread: `0x140DE19C0` (Wwise's command queue: full, so `WaitForSingleObject` for the audio thread to drain it),
  called from the sound manager's volume update (`0x1409E65AC` -> sound system vtbl `+0x130` -> `0x140DA9890`);
- Wwise's audio thread (`0x140DF5DF0`): `CX2Engine::DestroyPendingFilters` -> `CLeapSystem::DestroyFilter` -> engine
  lock;
- a thread pool thread: `CEngineRendererConnection::OnSessionDisconnected` (Windows' audio session said the device is
  gone) -> `CLeapSystem::OnCriticalError` -> `StopGraph`: holding the engine lock (and the graph lock), sets the stop
  event and waits INFINITE for the mixing thread to exit;
- XAudio2's mixing thread (`CGraphManager::ThreadProc`): its pass failed too (device invalidated), and on its way out
  it reports through `OnCriticalError` (`0x32908`), which blocks on the engine lock: it never exits.

It is XAudio2 2.7's own lock order: the session's report has to come first and the mixing thread has to fail during it.

Fix (always on, `src/xaudiopatch.cpp`, gate in `src/xaudiogatelogic.h`): CLeapSystem's engine-callback vtable slot
(RVA `0x224E8`) gets a gated `OnCriticalError`. A report from the mixing thread (`[this+0xC8]+0x18` = its thread id) is
skipped while another thread's report for the same engine runs (that one already stores the error, tells Wwise and
waits for the mixing thread, which now exits); a report from another thread waits while a mixing-thread report is
inside (that one never waits). Only that DLL build is patched (time stamp, size, the function's bytes and the slot
checked); `fixes::audio`'s tick checks once a second, so a DLL loaded later or again is patched too. The log gets
"XAudio2 2.7 device-loss hang fix in place" and one line per critical error.

Checked with the real DLL by `tools/xaudiorepro` (built with the tests): it holds the mixing thread's renderer call
(`CEngineRendererConnection::QueuedFrames`, slot `0x22830`), makes the session's report from a second thread, then
fails the held call with `AUDCLNT_E_DEVICE_INVALIDATED`: without the fix it hangs every time, with it it doesn't
(2 errors, 1 mixing-thread report skipped). Not reproduced in game: that needs the playback device to go away.

#### Mono audio

Gate: `fixes::audio::kMonoAvailable` (`audio.h`), on since the check below. Windows' level meter for the game, stereo output:
left and right equal in 1.6 % of the samples with it off (12 to 14 % apart on average), in 100 % with it on, apart
again after turning it off.

Wwise's XAudio2 sink (init `0x140E1C760`) loads XAudio2 2.7, creates the mastering voice with the device's channel
count (sink `+0x68`) and one source voice (sink `+0x70`, its channel count at `+0x58`, its AkChannelConfig at `+0x10`)
that the whole Wwise mix is submitted to. Each sink links itself into a list whose head is a global
(`patches::kAkSinkList`; `+0x50` = next). `[Audio] Mono` sets an output matrix on that source voice from the frame tick
(IXAudio2Voice vtable slots: GetVoiceDetails 0, SetOutputMatrix 16, GetOutputMatrix 17): every output speaker gets
the same weighted sum of all input channels (front left / right 0.5, centre 0.707, surround 0.354; the LFE channel
only feeds the output's LFE; `audiologic::MonoMatrix`, unit-tested). The matrix the voice had is read first and put
back when Mono is turned off; a new sink (output restarted) is noticed by its voice pointer and gets the matrix again.
The channel counts are checked against Wwise's own (a mismatch leaves the sound alone and logs `Audio: mono NOT
applied`). XAudio2 serialises voice calls, so setting the matrix from the game thread while Wwise's audio thread
submits buffers is safe.

#### Sound captions

`fixes/captions.cpp`, logic in `captionlogic.h` (unit-tested, `tests/test_captions.cpp`). Two sources.

**Combat, from the game's AI** (every enemy and boss, no per-enemy names). Monsters act through AI behaviour actions
(AIBehaviorAction; the creature desc's CombatBehavior ComponentActions in `scripts.obsp`, e.g. Absalom's `AttackSwipe`,
`AttackJump`, `AttackSwipeEnd`, `TurnR`, `EvadeBack`). Hooks (all mid hooks, `patches.h`):
- `kCaptionActionBegin`, the entry of AIGenericAction::beginAction (0x1402F6C74): vtable slot 0x278 of AIGenericAction and
  its subclasses (the script binding `beginAction`, 0x1402FAAFC, is `jmp [vtbl+0x278]`). It registers the action's
  attack with the combat manager (AttackType +0x1A0, 1/3 melee, 2/4 ranged, Pressure +0x1A4; the same calls as the
  script `registerMeleeAttack`) and sends OnBeginEvent (+0x210) to the monster (+0x190) and its target. Read: the
  monster, its current target (Monster +0xA40, the `getCurrentTarget` binding 0x1402EBAD8), the action's ID (+0xD0,
  AIBehaviorAction) and MoveState (+0x1E0) Names, AttackType. Offsets from the property copy functions (each follows
  its property's registration, e.g. `lea rcx,[r8+0x1E0]; add rdx,0x1E0; jmp NameAssign` after MoveState's).
- `kCaptionTargetAcquired`, in the monster's target scan (0x14057DE94): with no target before and one found (+0xC00) it
  raises onTargetAcquired (`lea rdx` of that event's Name, 0x14057E076, hooked): rbx = monster, rdi = &found target.
  MonsterDesc's AlertSound is the sound of this moment.
- `kCaptionScriptAttack`, the script functions registerMeleeAttack / registerRangedAttack (0x1405B7910, rdx = actor),
  which scripted monsters call themselves (dead_lord_champion).
- Encounter spawns: `arena::SetSpawnedListener` (the SpawnMonsterEventModule step hook, new entries of its alive list).

The hooks copy the monster (a reference held), the names and the type into a queue; the frame tick (game thread)
classifies (`ClassifyAction`: the ID's words first, then the MoveState's: attack / atk / swipe / ... = "Enemy attack",
heavy / slam / jump / leap / charge / ... = "Heavy attack coming", roar / taunt / scream = "Roar", summon = "Summoning",
spawn / emerge = "Enemies appearing"; end / idle / turn / move / strafe / evade / stunned / ... = nothing; a non-zero
AttackType makes an otherwise unnamed action an attack). No unblockable / telegraph flag exists on the action
(IsUnblockable is a HitInfo flag, set per hit), so "Heavy attack coming" comes from the action's name.
**Hostility**: every combat caption needs the game's isEnemy(actor, Death) (`kIsEnemy`, 0x1407199DC, the target of the
script binding `isEnemy` 0x1405233C4, also called by the target scan and the AI): false if either is null, the same or
dead (vtable 0x2A8), else the two faction IDs (0x14052043C: the object's override +0x98, else its description's
FactionID +0x18; -1 neutral, -2 enemy of all) must differ. For an action / attack / alert Death must also be the
monster's current target (`CombatShown`). So allies, NPCs, Death's summons and Despair (Death's faction or neutral)
never get a line. Position: the monster's vtable getPosition (0x70); side from the rendered camera
(`camera::RenderedCamera` / `RenderedAxes`: the view matrix's right row and -back): `SideOnScreen`, horizontal angle,
ahead within 35 degrees, behind from 125. The boss manager's registered boss (`enemyinfo::RegisteredBoss`) gets its
name in front. Log: `Captions: action '<ID>' (move state '<MoveState>', attack type N) of <desc name> -> <caption>`
once per distinct action.

**Sound names** (`kRules`): only the world and the UI (puzzle right / wrong, switches, barriers, relics, Book of the
Dead, level up, wrath full, quest updates, low health), from the PostEvent hook (`fixes::audio::SetCaptionWatcher`).
No enemy sound names: allies, NPCs and Despair play the same footsteps and voices and a sound can't be tied to its
creature. Placed world sounds get their side from Wwise
(`AK::SoundEngine::Query::GetPosition` / `GetListenerPosition(0)`, exported; `SideOf`). `Rule::quiet`: shown once while
the sound goes on (the heartbeat). Coverage of every sound-like name in the game data was listed by a local script (the Wwise banks are packed in media.upak, so the names are the data names with sound naming
conventions: an over-count).

**Display**: `Board` (3 lines, newest at the bottom; a repeat of the same text refreshes its line; a full board drops its
lowest-priority line, the oldest of those, for a new line of the same or higher priority: attacks > alerts / roars >
world > movement; 2 s hold, 0.5 s fade). Text fields DS2Fix adds to the HUD movie (HUD update listener, game thread):
`_root.ds2Cap0..2`, depth 15911.., `$MenuFontMedium` 22 (stage units, 1280 x 720 stage) #CCCCCC as the subtitles, `autoSize` centre,
one box behind them, size and box from the subtitles' settings (`subtitles::LookNow`); glyph check as the boss name's, and an arrow check (`◄►` against U+E000, the missing-glyph
box): `LineText` puts the text in square brackets, `◄` / `►` or `<` / `>` beside them, ", behind" inside. Place (`Anchor`, pixels): bottom of the
lowest line at 89 % of the screen height, where the first subtitle line ends; while a line is up it only moves up, to right above the
subtitle line (`subtitles::LineOnScreen`, drawn in the last 250 ms) or the boss health bar (`hud::Measured` BossHealth) when they overlap the
caption column (middle half of the screen); never above 50 %; an empty board or a new screen size starts over. The button prompts keep off
the lines as off the subtitles (`LinesOnScreen`, `SubtitleZoneNow` in fixes/hud.cpp). If the fields can't be made, the overlay
(`Active` / `Draw`, menu.cpp) draws the lines at the same place.

F2 > Dev > Testing "Captions: log sound event names" logs every event name once. Test aid: after two minutes of
fighting with no caption at all, the sound names heard are logged (`FightNames`).

### How the subtitle options work

`src/fixes/subtitles.cpp`, layout maths and speaker table in `src/subtitlelogic.h` (unit tested). Tags as in the
introduction.

- **Movie** `ui_Subtitles` (dump `<dumps>\swf2\subtitles.swf`, AS in `<dumps>\as2\subtitles`): stage 1280 x 150 **[C]**.
  `_root.subtitleText` (sprite 8, at (144.95, 33.8), scale 1.0 x 0.9577) > `allTxt` (alpha fade on the labels
  `turnon` / `turnoff`) > `mainTxt` > `txtFld`: multi-line, word wrap, centred, `$MenuFontMedium` 22 px, #CCCCCC, drop
  shadow; its box in subtitleText units x 0..1000, y 8.7..112.45 **[C]**. The AS also writes `txt1..txt16` (outline
  copies) and has `bg.turnon` for `showBG`, but this SWF has no `txt<n>` clips and sprite 3 (`bg`) has no shapes, so the
  game's subtitle background draws nothing **[C]**.
- **The dark fade at the bottom with a spoken line** (`[Subtitles] HideShade`) **[C]**: not a
  Scaleform movie. The HUD window (`ui_hud/hud` in scripts.obsp) has a plain `_UIControl` child named
  `CutsceneShadow` (properties `Opacity`, `Visual` = MaterialVisual with `MaterialName = ui_tutorial_gradient`), and
  the `DSSubtitles` script class's `displayText(txt, showBG)` (the class behind `ui_core/subtitles` and
  `cutscenesubtitle`) calls `CutsceneShadow.clearAllActions()` + `fadeTo(...)` after invoking the movie: in with a
  line, out when the text is empty. So every subtitled line darkens the screen (conversations, barks like
  `vo_despair_cannot_use_death_01_b` "This is no place for a horse." when the Mount key (C) is pressed indoors, Dust),
  but not the Bink cutscene subtitles (`videosubtitles`). Measured at Z1_LD_Rm01 (2560x1440, rows as a share of the
  height): the gradient starts at ~74 % and is near black at the bottom, uniform across the width, drawn before the
  minimap (which stays bright); average brightness of the bottom 10 % rows 30.3 -> 4.7 within ~0.5 s, back after
  ~2.6 s. Hiding `subtitles` (`_root`, `bg`, `subtitleText`), `HudQuestText` or `hudcanvas` with dev `movieset` left
  it; `[Camera] NoCutsceneBars / NoLockOnBars` too. DS2Fix (`fixes/subtitles.cpp`, after every HUD update): finds the
  control with the HUD's `getControlByName` (UIElement vtable +0x240, compares the control's +0x48 Name hash; the
  Name made once with the game's Name constructor `patches::kNameCtor`) and keeps its visible flag (+0xF8 bit 0, read
  by ShouldDisplay through vtable +0x70) cleared while the setting is on; the flag it cleared comes back when the
  setting is turned off (`subtitlelogic::Shade`, unit tested). The opacity and its fades stay the game's. In game:
  on 31.3 (text only), off 4.7, off again 4.7, on again 31.3; subtitle text, the subtitle box and the HUD unchanged.
  Logged once: `Subtitles: the game's dark shade under subtitles (HUD control CutsceneShadow) is hidden`.
  The row is in Accessibility > Subtitles.
- **Calls:** `_root.displayText(txt, showBG)`: from C++ (0x140142E56, 0x1401FF750: `MovieRoot::Invoke`, one argument)
  and from the Subtitles script classes (`ui_core/subtitles`, `videosubtitles` for the Bink cutscenes, `cutscenesubtitle`,
  `questsubtitles`, ...; scripts.obsp) **[C]**. The text reaches the field at once (`cycleSubtitles` -> `setText`) or,
  while a line fades out, from sprite 8's frame 14 (`_root.cycleSubtitles()`) **[C]**. So DS2Fix works at the movie's
  draws (`hud::AddDrawListener`): a line is new when `txtFld.text` differs from what DS2Fix left there.
- **Size:** `subtitleText` scaled by k and centred; `txtFld._width` = min(1000, visible width / k) so a larger line wraps
  instead of running off screen; `txtFld._height` = the text's height (no line cut); the first line stays where the game
  puts it while the block fits `Stage.visibleRect`, else it moves up; if it still doesn't fit, k is lowered for that
  line (never below the game's) **[C]** maths, **[U]** whether the subtitle viewport shows anything outside the
  1280 x 150 stage (logged: `Subtitles: layout ...` with the visible area).
- **Background:** an empty clip `allTxt.ds2fixBg` at depth -16384 (under `mainTxt`; if refused, made on top and
  swapped under it), a black rectangle around the text block (`textWidth` x `textHeight` + 8 units), alpha = the
  opacity. Inside `allTxt`, so it fades with the text **[L]**.
- **Speaker names:** the voice of a dialogue line is a Wwise event named after the line (`DialogVO.LocalizationKey`,
  e.g. `vo_z1_mq1_dlg04_line02_maker_eld`; scripts.obsp has 4686 `vo_` names; `DialogVO.Speaker` is filled in only 41
  of them, with `MC` / `Death`, so it is no source) **[C]**; posted through the sound manager's PostEvent wrapper, which
  `fixes/audio` hooks (`audio::SetVoiceWatcher`, events that started). The speaker is the name's last part before an
  optional take number and variant letter (`subtitlelogic::SpeakerOf`; only speakers listed in `kSpeakers`). The game
  posts generic events around a line (`VO_Maker_Warrior_End`, the line, `VO_Maker_Warrior_Start`, lip sync / animation
  markers, all in the same millisecond) **[C]**, so the newest 8 events are kept and a new line takes,
  of those posted within 4 s before it (or 0.8 s after it), the line event (`..._lineNN_<tag>`) first, else one with a
  known speaker, else the newest (`subtitlelogic::PickVoice`); each event once (all up to the newest count as used);
  the next part of the
  same line (the text changes without going empty for more than 0.6 s) keeps the speaker **[U]**: the order and timing
  of voice event and text, and whether the event names carry a prefix, are logged (`Subtitles: voice event ...`,
  `Subtitles: line ... speaker ...`). The Bink cutscenes' voices are in the video files: no event, no name **[C]**.
  The name goes in front of the first word inside the line's opening tags (`subtitlelogic::WithSpeaker`), in the gold
  of legendary item names.
- **Button prompts kept off the line** (the cutscene "Skip" prompt drawn over "...and rot in the
  grip of"). Where things are on 2560x1440: the subtitle movie's viewport is the screen width, 2560 x ~299 px from
  y ~1192 (Stage.visibleRect -2,0 1284x150 in the logs, ~2 px per stage unit; the top from the 150 % screenshots)
  **[L]**, so a line's text starts at y ~1282 (stage y ~45) and runs ~46 px a line, x ~317..2279 for a full-width
  line. The prompts (hudcanvas `_root.cinemaHelper` at 981.8, 561: icon 32 x 32, then the "Skip" field 304 units wide;
  content 981.8,557.6 - 1321.75,595.1 units **[C]**) are at y 1115..1190 px in the game's layout: 90 px above the
  line, they never meet it. Compact (X -42, Y 62, Scale 80: the preset's own values on this screen, scaled about the
  bottom-right and half as far from the bottom edge) puts them at x 2016.., y 1254..1314: on the first line, over any
  line longer than ~1470 px. So it was DS2Fix's layout, not the game's. Fix: `subtitles.cpp` (`Track`, every draw of
  the movie while a line is up, whatever the subtitle options) works out the line's text rect: the field's text
  (`textWidth` x `textHeight`, centred, 2 px inside) through `txtFld` / `mainTxt` / `allTxt` / `subtitleText`'s
  transforms (`subtitlelogic::TextOnStage`), then into pixels through the movie's viewport (`hud::DrawViewport`, the
  viewport the SetViewport hook was given) and the visible area (`StageToPixels`); `subtitles::LineOnScreen` hands it
  out. The HUD update (`hud.cpp` ApplyLayout) joins the lines of a run (`hudpresets::SubtitleZone`: every line since
  the first, until 1 s after the last went; so the prompts don't jump with each line) and places the prompts as the
  layout says, then moves them straight up above the run's area, or down below it when that is the shorter move,
  with a gap of 4 HUD units (`hudpresets::KeepOff`). Also with the game's layout (Original, prompts not otherwise
  touched): placed, moved, and put back once the run ends. The measure for the presets takes the move off as it does
- **Who the speaker parts are** (scripts.obsp): an NPC's description holds `CharacterClass`, `Label` (the
  text key of the name the game shows, e.g. on its merchant / trainer screen) and its `Emotes` (the bark voice events),
  which ties a bark part to a character; quest objective names (`z1sq13_obj3b_return_to_karn_ask_stone`) and dialogue
  stages tie the line parts to the same NPCs **[C]**. Where a key exists the name is the game's text for it, looked up
  at run time (`patches::kLocalize`, logged once per name: `Subtitles: speaker name for ...`), else the English name in
  the table. The translated text is in `media.upak` (encrypted), so the English of the keys is not known offline **[U]**.

  | Part(s) | Name | Evidence |
  |---|---|---|
  | `death`, `deathbod` | Death | the player; `deathbod` = Book of the Dead variant |
  | `maker_eld`, `elder`, `maker_elder` | Eideard | the elder's lines in the opening (confirmed in game earlier) |
  | `maker_sha` | Muria | `MakerShamanQuestGiver` = merchant `base/merchant_shaman`, Label `$Merchant.Muria.Name` |
  | `forge_sis`, `forge_sister` | Alya | `MakerForgeSisterNPC`, Label `$Merchant.Alya.Name`; her line "The name's Alya" |
  | `forge_bro`, `forge_brother` | Valus | `MakerFBrotherQuestGiver`; Alya: "that's my brother, Valus" |
  | `maker_war`, `maker_warrior`, `warrior` | Thane | `MakerWarriorNPC` (`base/trainer_maker_warrior`), Label `$Character.Thane.Name`, emotes `combat_maker_warrior` / `task_*_warrior`; 49 of 60 lines in `DialogStage_Thane_Z1TWN02` |
  | `maker_you`, `youngin` | Karn | `MakerMaleKillQuestGiver`, Label `$UI.Karn`, emotes `*_youngin`; objectives `return_to_maker_youngin` (SQ9/10) and `return_to_karn` (SQ13, where the `maker_you` lines are) |
  | `angel_guard` | Nathaniel | `Nathaniel_QUEST` / merchant `base/merchant_nathaniel`, Label `$Merchant.Nathaniel.Name`, emotes `*_angel_guard` |
  | `blade_mas`, `blade_master` | Draven | trainer `base/trainer_blademaster` (`BladeMaster`), Label `$Merchant.Draven.Name`; `DialogStage_BladeMaster` |
  | `crunch` | Blackroot | `BlackRoot`, Label `$Creature.Blackroot.Name`, emotes `*_crunch`; SQ11 objective `return_to_blackroot`, `DialogStage_Blackroot_Z1OS01` |
  | `mad_smith` | Mad Smith | `MadSmith_DLC60_NPC`, Label `$Creature.MadSmith.Name` |
  | `hunter` | Hunter | `HunterDLC90`, Label `$Creature.Hunter.Name` (DLC 90 lines) |
  | `crucible_champion`, `defeat_champion`, `complete_stage` | Kargon | `Kargon`, Label `$Creature.Kargon.Name`, the Crucible emotes |
  | `ostegoth` / `vulgrim` / `uriel` | Ostegoth / Vulgrim / Uriel | merchant Labels `$Merchant.Ostegoth.Name`, `.Vulgrim.Name`, `.UrielDLC90.Name` |
  | `archon` / `scribe` / `samael` / `crowfather`, `crow_father` / `absalom` | Archon / Scribe / Samael / Crowfather / Absalom | boss name keys `$Boss.Z3_AO_Archon.Name`, `Z3_LD_Scribe`, `Z4_LD_Samael`, `Z0_Crowfather`, `Z5_WS_Absolom` (`archon_npc`, `AbsolomNPC` Labels) |
  | `phariseer` / `judicator` | Phariseer / Judicator | `Gear_Pharisee` / `Gear_Judicator` Labels `$Boss.Z2_MD2_DeadLord.Name` / `Z2_MD3_DeadLord`; `PhariseersTomb` / `JudicatorsTomb` |
  | `chancellor` | Chancellor | `Z2_Chancellor`, `DialogStage_Chancellor_Common`; no name key (title) |
  | `dead_king` | Dead King | `EternalThrone_King`, `DLG_Z2MQ3_THRONE_KING_GREETING`, `DialogStage_DeadKing`; no name key (title) |
  | `throne_gua`, `throne_guard_1/2` | Throne Guard | `Undead_Guard` / `_v2`, emotes `*_throne_guard_1/2`; no name key (title) |
  | `sleep_war`, `sleeping_war`, `sleeping_warden` | Warden | `SleepingGuardian`, `DialogStage_SleepingWarden_*`, MQ6 objective `talk_to_warden`; no name key |
  | `shattered_con` | Shattered Guardian | `DialogStage_ShatteredGuardian_Z1OS05` / `SG_Reformed`, quest items `guardianheart`; no name key |
  | `forge` | Forge | the DLC 60 boss (`forge_dlc`, `Forge_Intro` plays the `_forge` lines, `vo_combat_forge` its taunt); no name key |

  | `player_maker` | Thane | in his Emotes (after `Label $Character.Thane.Name`), no other description has it |
  | `bag_full_sha` | Muria | a typo in her sound list, next to `vo_bag_full_maker_sha` |
  | `wicked_killington`; prefix `cr_killington_vo_` | Wicked K | BossTitle `$Creature.WickedKillington.Name`, the only description with these emotes; the `CR_Killington_VO_*` events sit with the `wicked_k` classes |
  | `belial` / `ghorn` / `construct_boss` / `cotd_boss` / `dragon` | Belial / Ghorn / The Guardian / The Wailing Host / Ice Dragon | each in one boss description only, its BossTitle (the boss bar's name) `$Creature.Belial.Name`, `$Boss.Z1_SD2_ConstructChampionGhorn.Name`, `$Boss.Z1_OS3_ConstructBoss.Name` (boss and its cinema copy), `$Boss.Z2_LD_WailingHost.Name`, `$CreatureDLC.IceDragon` |
  | prefix `cr_kargon_vo_` | Kargon | `CR_kargon_vo_prize` etc. in the Crucible's talk script with Kargon's `$UI.TalkOption.Z5CR.*` |
  | prefix `vo_vulgrim_` | Vulgrim | one list of his (`vo_vulgrim_artifact_return_01`, `Vo_Vulgrim_Greaver_01`, `vo_vulgrim_samael_01`, ...): named after him at the front, so `vo_vulgrim_samael_01` was "Samael" before |

  A take number with a letter (`Vo_Cut_03_Death_10a`) is stripped like a take number.

  **Barks two characters share**: the Hunter's description (`HunterDLC90`, two copies) has Absalom's fight
  lines in its Emotes, as do Absalom's (`absolom/absolom`, the Crucible's `absolom_crucible`, `AbsolomNPC`): the same
  45 events `vo_combat_absalom_*` (18), `vo_low_health_` / `vo_player_death_` / `vo_player_ko_` /
  `vo_reaper_form_absalom_*` (9 each). Thane's (`MakerWarriorNPC`) and the Mad Smith's (`MadSmith_DLC60_NPC`) share
  `attention_warrior`, `no_info_warrior`, `buy_maker_warrior`, `buy_upgrade_maker_warrior` (26). No other event is in
  two characters' descriptions with different Labels except generic enemies'. Where each is placed (worlds.bin, every
  world's packages): the Hunter only in `dlc3_world` (`hunter_dlc90_npc`, `_rm09`, `_rm14`), Absalom in `world` (his
  NPC scenes), `z5_world` (the fight, `absolom/absolom`) and `z7_world` (the Crucible, `absolom/absolom_crucible`), never
  in `dlc3_world`; the Mad Smith only in `dlc2_world` (and the test world `monstervend`), Thane only in `world`. So the
  world Death is in decides (`subtitlelogic::kSharedWorlds`, `SpeakerIn`; `subtitles.cpp` reads it from devtools'
  Where snapshot, `WhereNow().world`), a world with neither (or not known yet) gives no name. The registered boss was
  not used: the Hunter is no boss (no BossTitle), and the barks also play outside a boss fight. Always on. Logged:
  `Subtitles: shared bark '<event>' in world '<world>': speaker <name>` (first 10). Seen in game (`boss=absalom/skip`):
  `vo_player_ko_absalom_02` in `z5_world` (the Where world is lower case there) -> the game's
  text for `$Boss.Z5_WS_Absolom.Name`, "Avatar of Chaos" (also his scene lines' name).

  **Still unnamed** (scan of all 4670 voice event names in scripts.obsp: 4145 named, 80 shared and
  resolved by world, 445 unnamed): generic enemies' taunts, each in several creatures' descriptions (skeleton general
  60, the ice skeleton champion too; undead general 57; undead rider 57, also the Dead Lord champion; corrupted angel
  51; hellguard 69, two creatures; legion 54, the Legion champion and the DLC's Warmaster; lich 70, also the ice lich;
  crow nephilim 9; chain spider 6), the start / end markers (`VO_Maker_Warrior_Start`, ...), `UI_VO_Slider`,
  `vo_sounds`, `vo_player_land`, `vo_crow_reminder`, `vo_level_locked_door`, and `Quest_Z2_MQ1_Chamberlain_VO_01..09`
  (in a description with no Label; who the Chamberlain is isn't in the data).

### How menu narration works

Gate: `fixes::narration::kAvailable` (`narration.h`), on: false = Install() returns at once (no draw / tick listener), Reload()
and Say() do nothing (samples included), the rows are greyed out.

`fixes/narration.cpp` speaks through SAPI 5 (`ISpVoice`, `sapi.h`, no import library: `__uuidof(SpVoice)`) on its own
worker thread (COM multithreaded, below-normal priority), started the first time something is said. `Say()` only
stores the newest text (UTF-16) under a mutex and sets an auto-reset event; the worker purges and speaks it with
`SPF_ASYNC | SPF_PURGEBEFORESPEAK | SPF_IS_NOT_XML`, so the newest focus cuts off the last and no caller ever waits on
COM. Rate, volume and voice are applied by the worker before the next text when their generation changed. Voices: the
Voice setting's choices are built once with the settings (`narrationlogic::InstalledVoices`: the token names under
`HKLM\SOFTWARE\Microsoft\Speech\Voices\Tokens` and `...\Speech_OneCore\Voices\Tokens`, shortened by
`ShortVoiceName` to fit the slider row); the worker finds the token again through an `SpObjectTokenCategory` set to
that registry path (`SetId`, `EnumTokens`; the OneCore voices work through SAPI this way on Windows 10 / 11) and
falls back to the default voice, logged, if it is gone.

Sources of text:
- Mod Settings (`menu/modpage.cpp`): `OnFocus` (every focus change ends in the movie's `updateNavigationButton`)
  speaks the focused row (`narrationlogic::RowSpeech`: label and `settings::Format` value, "button" for actions,
  ", unavailable" when greyed out), with "<tab> tab." first when the tab changed; `Commit` speaks the new value, and for
  `[Narration] Voice / Rate / Volume` a sample sentence even while narration is off.
- The game's list dialogs and the title menu: a `fixes::hud` draw listener (game thread only) reads movies that
  `menu::native` marked in `_root.ds2fixKind` (1 = genericselection, 2 = DLC_MainMenu): the CLIK list's `selectedIndex`
  minus `scrollPosition` picks the renderer whose `textField.text` is the row as shown (already translated; empty
  falls back to the data provider's key as words), the title menu's focused one of `m_MainMenu` / `m_DLCMenu` /
  `m_CampaignMenu`. A change of that text is spoken; a list dialog seen for the first time (or after a second unseen)
  says its `m_TitleText` first.
- Inventory (`fixes/itemhelp.cpp`): the item list entry hook notes each entry's `name` (translated if a `$` key) per
  item while narration is on; the details hook's highlight in the inventory speaks the highlighted item's name when it
  moved to another item (or after 3 s).

Log: the first 30 texts as `Narration: says "..."` (" (sample)" for a Voice / Rate / Volume sample while narration is
off), then `Narration: N texts spoken so far` every 5 minutes when it changed and when narration is turned off.

## Enemies, Dust and puzzle rescues

### How enemy level scaling works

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
register their boss (`registerBoss`, the boss health bar; the only caller of the HUD's boss setup) after it has
spawned; with **Scale bosses too** off, DS2Fix puts it back to its own level (its health rescaled to the same share)
before the game's `registerBoss` runs, so the boss bar and the script event `onRegisterBoss` see the boss's own level.
The enemies DS2Fix raised are remembered by address, and an address is forgotten whenever a new object is initialised
there: the game reuses a dead enemy's memory, and a boss created where a scaled enemy used to be must not be "put back"
to that enemy's old level. Enemies that spawn during a loading screen,
before Death's level is known, are scaled on the first frame after loading (their health raised to the new maximum).
The decision itself is in `src/scalinglogic.h` (unit tested in `tests/test_scaling.cpp`).

Enemies already at or above Death's level are raised by 3 levels for the check. Options in the file: `count=1-20`,
`raise=0-10`, `wait=30-3600` (seconds of play). It also checks the health on the first frame after the change (full, at
the new maximum) and every boss put back to its own level. It needs a save where enemies spawn (walk into a fight or
re-enter an area). The flag file also installs the scaling while it is still disabled (`kAvailable = false`). See an
in-game check.

### How the boss rematch works

`src/fixes/rematch.cpp` (the steps in `src/rematchlogic.h`, unit tested), the list is the pause menu's own
(`src/menu/native.cpp`, "Boss list"; `src/menu/bosslist.cpp` gets there from the Mod Settings page or gameplay). The movie's CLIK list scrolls by itself with
more entries than row clips, so the 31 names go in through `Callback_SetButtonCount` / `Callback_SetButtonText`; best times, position bar and note are fields
of our own. A chosen boss hands the game its Resume row; Back puts the pause rows back.

1. Start: the save guard of `savebackup` goes on (the game's writes to a save slot go to a temp folder, its Steam Cloud writes are
   dropped, loads still read the real file), achievement unlocks are held. Then the toolkit's `boss=<key>/skip` sets the flags the fight
   needs, travels there and starts it as the level script does.
2. Fight: the boss is the object its spawn point made (`randomizer::SetSpawnWatch`: some bosses are never registered with the boss manager
   and have no boss bar), or the registered one. It counts as begun when the start command waits for the boss and he has been there for 2 s
   of gameplay: Gorewood is there, asleep, before Death walks into his trigger. The clock runs in gameplay only.
   The Scribe's trigger is over an edge (Death fell to his death) and so is the spot next to Samael: `kOffers` has a place on the
   floor for them.
   Wicked K comes when Death steps onto his platform; the scene before it leaves Death below, so he is put there 1 s after it. Asked for at his spawn point
   as well, there were two.
3. Won: health 0 for 1 s with no other object of the class alive (phases). Not all of them get there: War is beaten when his script's `Stage` is 3 (Death
   sends him into the ground with health left), Thane when he goes back to `Ambient` or `Dialog`, the Mad Smith in his state `Kill`, both below half their
   health. The one the game registers later in the fight counts from then on (the Crowfather, then War; Gnashor's skull, then his body). The time is shown for 6 s, then the save is loaded as
   "Restart from checkpoint" does. Dying loads it anyway, and "Give up the rematch" in the pause menu is the
   "Restart from checkpoint" row under another name. No reload is asked for while Death is dying: with the death menu's own load at the
   same moment the game hung and crashed (+0x23dbe3).
4. The guard goes off only after a load was taken by the game (`native::SaveLoads`) and Death is back in gameplay, or without a player for
   5 s (the title). The game does autosave when a boss dies: that write went to the temp folder, the slot file kept its hash.

### How War hunts Death

`src/fixes/warhunt.cpp`, rules in `src/warhuntlogic.h` (`test_warhunt`). A clock runs while Death is outdoors (the game's map area ends in `_OS`, the level
region is no Tree of Life and no town). War comes along the way Death walked (his last 48 places, 150 units apart): the newest one 900 to 3500 units away and
about as high as Death is. The nearest spawn point of the area makes him (`randomizer::SpawnAs`: `ClassToSpawn` changed for one call), then he is put there.
His model is asked for once (`respackage`, package `dark_war`).

His script `dark_war/dark_war`, read from its bytecode (8-byte name hashes, `24` string, `23` int, `38` call, `10` jump if false): `onInit` starts two timers
(`onInitTimer` -> state `Emerge`, `onTutorialTimer` -> a hint). `Emerge`, `Stage2Trans` (below 60 % health in stage 1) and `Death` (a blow that would kill him, or a hit
with `WType` 31, a fall) start moves he shares with Death (`interactiveByName`), made for his arena. Seen outdoors: `Emerge` carries both 700 units along at one
height; where the ground is lower they fall, and the fall starts `Death`. Breaking such a move off doesn't work well either: its camera (`AnimCameraState`) stays for
the 27.7 s the move lasts, or until War is gone, and Death goes on with his half of the fight, scythes in his hands, on the horse too. So none begins:
`Character::interactiveByName` (0x14053F48C, hooked) says no when the hunter asks, and only then; the fight at the Crowfather's and the rematch use it as before.
The timers that appeared with him are put off (the world's timer list, `kTimerTick`), and what the end of `Emerge` does is called: `registerBoss`,
`setCurrentTarget(getPlayer())` (without it he walks up and down where he is), `setBehaviorCombat`, then `onStage2`. In state `Death` he is
beaten and dies as in the scene at the Crowfather's, without its camera (his move states `Dead` and `Dead_Transform` do that, but the second one has a camera): move state
`Death`, which plays nothing, with `playAnimationByName` `DarkWar_Dead`, 0.7 s later `DarkWar_Transform` (fire, a dark vortex with crows), and 3.1 s after that, when the dark hides him,
he is taken out; the smoke goes on without him. Meanwhile blows do nothing to him, each would start his state `Death` again.

Off an edge he is caught 250 units down and put back on the trail with the health he had: the regions below the edges take 100000 at once, more than he may have
left, and then his script goes to `Death` first. In that case another one with his health goes on for him. The trail has only places where Death stood or rode
(move state `Idle - Move` or `Mounted ...`), none in the air or on a wall. Without a place on it he gives up.

He only walks, 48 units a second (it is in his animation; `SpeedScale` changes nothing), and Death runs ten times as fast: more than 1700 units
behind for 5 s, he is put on the trail again, 900 units or more away, if the camera faces away from both places. He walks straight at Death: in the
Kingdom of the Dead something held him up 700 units away. After 5 s on one spot he is put on the trail too, 450 units or more away.

The bosses share one table of health and damage by level (level 30: 51148 and 739) and differ by the multipliers of their class: War has 0.8 and 0.3, Argul
2 and 1.5, the Tormentor 0.875 for damage. So the hunter was weak: `levelscaling::Toughen` puts him at Death's level at least, with his class's multipliers
2.5 and 3 times as high for the one recompute of his attributes. At level 30 his health went from 61377 to 153444, as much as Argul has.

### How the junk sale works

`src/fixes/junk.cpp`, `src/junklogic.h`. The item menu gets its row with the look rows (`appearancemenu::OnPopupBuilt`); the movie's list has five row clips
(`m_SelectionPopup.m_Renderer1..5`), a sixth is a copy (`gfx::EnsureListRows`). The Sell junk prompt is the bar's `r3` slot, which no
menu uses (`navbar::SetExtra`): the bar has no picture for it, so DS2Fix loads the blank key (`ui_buttons_pc/button_generic_64`, with the
letter) or `ui_Button_R3`, whichever package is in memory. The question is the inventory script's `confirmFeedOperation` box with other
texts and Yes / No (`native::AskInInventory`); the game is always told No, or it would sacrifice an item. At a merchant's it is his `showTransactionPopup("sell")` box, at 100 %, and the movie's
`setMode` and `GetMerchantInfo` bring the list and the gilt up to date; a trainer (`_root.g_MerchantType`) has no button. The question has to be asked inside a
call the movie makes, and through `ForwardInvoke`, or the box's texts don't reach the filters.

A merchant's price is the item's value (item vtable +0x470, float) times the merchant
script's `getSellItemPriceScalar` (0.2) (0x14024CAE0). Junk pays 40 % of that (junklogic.h, kPercent): checked against Vulgrim's Sell page (8640, 5020,
12320 -> 3456, 2008, 4928 at 40 %). Selling pays first (Player::addCurrency, past the gilt multiplier), then takes the item out with
Container::removeItem, one by one, so an item never goes without its gilt. Equipped = EquippableItem +0x330; whether the game
lets the player drop it = the tile entry's own `canDrop`. Items have no lasting id: a mark is class, name, level, value and a hash of
all stats (`sacrifice::Stats`), for one that grows with Death's level without the numbers. The number shown for a stat is the attribute modifier's
vtable +0x58 (float) called with the item modifier's level (its vtable +0x250), as the item panel's helper 0x1402BC560 does.
`DS2Fix_junk.txt` next to the game has a line per kind, `=<how many>|<key>`; lines of v1.1.0 (no `=`, no stats) are dropped.

**One mark, one item** (`junk::Marks`): v1.1.0 compared class, name, level and value only, so one mark counted for every copy. Now a kind has a
number of marks, and the items picked are told apart by their address while the game runs; after a restart any exact copy stands for the
other. A marked item that is gone since the last look at the inventory (dropped, sold by hand, sacrificed) takes its mark along, but only when
other items are still the same objects (a loaded save makes all of them anew). Checked in the game with three copies of an armor piece: the middle one
marked, one label, "Sell 1 item", two left; the next one marked and dropped, no mark left. A level 30 save had 173 pieces of equipment of 149
kinds, 6 kinds with exact copies (one of them the test's), none that only looked alike.

### How the look sets work

`src/fixes/lookset.cpp`, rules in `src/looksetlogic.h` (`test_lookset`). A set is six look names in one ini line. Saving takes what Death shows: the
slot's look where it fits the equipped item, else the item's own (`Shown`). Choosing writes the six `[Appearance]` keys and calls
`appearance::Reload`, so everything after that is the appearance override above.

On the looks page the bar at the bottom is DS2Fix's own (`navbar::SetPrompts`): Accept, Back, Save look or Delete, and the sets in the places of
prompts that page doesn't need (`select` to `context2`). A prompt can have a picture of DS2Fix's own (`Prompt::key`, `pad`: the game's blank key
with a character on it, or a picture of the pad package in memory) and a fainter label (`dim`). The question before deleting is the game's
Yes / No box, asked from inside a call the movie makes, as for the junk sale. D-pad left / right are hidden from the game there. LB + D-pad up / down
while playing uses the gear buttons' rule (`gearcombo::Step`): the press is hidden from its first read on, and only while the Wrath button is held.

Back on that page: the movie calls `parent.onExit`, which closes the inventory; the call is dropped once and the grid filled with the items again.
The panel's help text field (`ds2Ability`, see The inventory movie) shows the highlighted tile's `description` under its name, over the whole width
(`appearancemenu::TileText`): before, it was only behind More Info. The field copies its format from the first property row; when the inventory
opens on the looks page that row has had no text yet and its format has no font, so the font's name is set (else: small boxes).

### How the enemy randomizer works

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
- of the same size group (small, humanoid, elite, large, flying) and the same tier: the "hard" variants (`*_hard`, the
  ice prowler and stalker, `ice_skeleton`) only stand in for each other. The spawn point looks the new enemy's level up
  in the region table `base/enemy_levels_by_region` (`media/scripts.obsp`: 370 rows, one per area / room, 61 columns,
  one per enemy class) for the class it created, and the hard variants have their own, much higher level there (Forge
  Lands `Z1_OS_01`-`Z1_OS_08_06`: constructs, stalkers and prowlers 2-6, `construct_hard` 17, `stalker_hard` 18,
  `prowler_hard` 17; Kingdom of the Dead overworld: skeletons 13-14, the `_hard` skeletons 17; the crypts: skeletons 13,
  `ice_skeleton` 16), so a swap across tiers would put a level 17 enemy into a level 2 area. Within a tier the area's
  levels differ by at most 3 (stalkers a level or two above constructs);
- in memory: the packages (models, animations) of all listed types and the bosses are asked for once, as early as the title screen;
  until they are in, spawns keep their type.

The original type takes part in the draw, so some enemies stay as they are. Every spawn is a new draw, also of the same spawn point.

**Bosses**: `PickBoss` (randomizerlogic.h) draws one now and then:
outdoors (`_OS_` regions) 1 in 40 walking enemies, 1 in 8 where an elite or large enemy stands, indoors only the latter (room). Never for
named enemies, flying ones or the extra ones of Amount. `kBosses` holds the 13 types that chased, hurt and died in a Forge Lands meadow
without their own arena; its comment names the ones left out and why. Checked: 1 boss among 77 enemies on a tour of the areas; ten forced
ones killed, the story flags of Gorewood, Gharn, Ghorn, the hulk, the Phariseer and the Arbiter unchanged; +0.55 GB private memory.

**More enemies** (`[Randomizer] Amount`): the hook calls the same spawn function again before the spawn point's own call, once
per extra enemy, with `ExperienceValueScale` (+0x158) halved and `NPCName` empty for that call. The own enemy comes last, so
the fight's counter, the respawn and the scripts follow it; extra ones are not counted. Checked: a tomb fight with 9 enemies has
27 at 3x, all killable, same gate states as without; a three-wave arena reports each wave over with extra ones still alive;
extra enemies carry an XP scale of 0.5, the originals 1.

**XP and loot** are the new type's: its class sets the base XP and the loot table, and the spawn point's XP scale and
loot override (where it has one) still apply. Its level is the one the area gives its own type (the spawn point's
`LevelOverride`, else the region table's column for its class, else its template level), so it can differ by a level
or two from the original's; the hard tier rule keeps out the big jumps. Each swap logs the new enemy's level and how
long the spawn took. Quest kill counts are unaffected: the only shipped kill objective (`The Bloodless`) asks for the
Bloodless types, which are not listed (the other `questkillobjective`s with a listed type are test quests).

Limits: an area with only one regular type (many are) stays as it is; types never mix across areas (a Forge Lands
construct won't show up in the Kingdom of the Dead). The few enemies placed in a level as objects of their own
rather than through a spawn point (in `worlds.bin`: some prowlers, a stalker and undead guards, one level each) stay
as they are.

Not randomized: enemies placed as objects of their own (above) and the horde spawners' enemies (`0x140740838` creates
them directly, not through `AISpawnPoint::spawn`).

**The draw** (`[Randomizer] Enabled`): every listed type of the same size and tier takes part, except the three
`*_common` templates, also for spawn points with an `NPCName` (the enemy keeps the name; checked in the scripted arena
`Z1_OS_06_01`: same waves, same "fight over", same gates as without). What a type from elsewhere needs:

1. *Its resource package.* The script class of any type can be created anywhere (1 to 5 ms), but its model, animations and
   sounds are in a resource package (`media/manifest.bin`, one per class package: "legion", "skeleton", ...) that a level loads
   only for the types it lists. Without it the enemy is there, in combat, invisible and unable to move. `respackage.cpp` asks the
   game's package manager for all 42 at once from the title screen on (`kPackageId`, `kPackageLoadUse`, as a picked-up weapon
   does): in the background, with what they depend on. Byte +0x30 of the request turns 1 when they are in (3.4 s); spawns
   before that keep their type. 1.0 GB of memory and 0.5 GB of video memory, until the game closes.
2. *An entrance it knows.* A spawn point's `SpawnEmergeState` (`spawnceiling`, `spawnvertical`, `spawnhollow`) is a move of the original;
   another type waits in it for good (script state SpawnEmerge). For the call the state is cleared, so the type uses its own
   default: from a ceiling point it drops to the floor, from a wall niche it walks out.
3. *The level of the type it stands in for*, in time: health and damage are computed inside the spawn. The spawn asks the region
   level table (0x140502EC4) after creating the enemy; for a swap DS2Fix answers with the original type's level there, gives
   the enemy the original's `ScaleLevelInNewGamePlus` flag (Actor +0xB8 bit 17; many DLC types lack it) and turns its script
   member `ShouldMatchPlayerLevel` off (DLC types: Death's level + 1). Checked in New Game Plus: all types level 22 in the
   Forge Lands, soldiers from four areas 6757 health each.

All 55 types were placed in the Forge Lands with dev `rndwhole=2/<class>,<class>...` (in turn): each one is visible, moves and
attacks. `pkgload=<package>` loads single packages.

### How the skeleton bones fix works

A killed skeleton falls apart into loose ragdoll bones. Until the game removes the dead skeleton some seconds later, each
bone is still a physics body of type 2 (character) that belongs to it, and Death's character physics treats it as an
obstacle. A single bone only slows him for a moment; several together (a kill beside a wall, more than one skeleton) hold
him in place while he runs.

The character physics runs the contacts of each step through a filter (`0x14073559C`) and a handler (`0x140735A9C`);
a contact either of them refuses leaves the list and neither stops nor carries the character. DS2Fix hooks both
(`src/fixes/remains.cpp`) and refuses, for Death only, contacts with a body of type 2 whose object has "skeleton" in its
class name and `HitPoints` at 0 or below (`src/remainslogic.h`). Living skeletons, other enemies, the level and the
bones' own physics are left alone.

Measured in Z2_MD3_Rm09 with four skeletons killed at the wall: speed 0 for over a second with the stick held forward,
every character contact a dead `skeleton/skeleton`; with the contacts refused, 240 units per second (his normal speed)
from the next moment on, through the same bones. The bone pile class `skeleton_common_gibpile` never appeared.

### How the Dust fix works (frozen in the air)

Dust is the script class dust/dust (Crow < Monster < NPC < Character). His Behavior member holds his behavior object:
dust/dustwanderbehavior by default (Filter = the perch label of the area, Target = the dust/dustwaypoint he flies to),
dust/dustplayeridlebehavior after 30 s of Death standing still (he perches on Death), dust/dustplayerforceidlebehavior
from his own forceIdleOnPlayer(). When Death moves, the idle behavior hands back to the wander behavior: OwnerTakeOff,
then TravelToTargetIntro / TravelToTarget to Behavior.Target. The wander behavior picks it from getValidTargets =
CrowManager.getObjectsInSphere(Filter, Owner.Position, radius) (the world component CrowManager; scripts.obsp,
dust/dustwanderbehavior). A far target makes TravelToTarget teleport him (TeleportStart, Teleport_DLC: a 0.5 s hover,
then the Crow native teleportTo 0x1405549E0 moves him; `Behavior._shouldTeleport(distance)` or
`hasForwardCollisionActor()`).
**The bug**: with no waypoint of the filter near Death the list is empty, Target stays null, and in TravelToTarget he
holds the "TakeOff Player" pose at one point in mid-air until Death comes within range of one.
**The fix** (src/fixes/dust.cpp, decision src/dustlogic.h, unit tests tests/test_dust.cpp): Dust is Death's script
member `Crow` (class dust/dust, set as soon as Death is in a world); without it, the dust/dust child of Death in the
world attachment map once he perches (appearance::AttachmentPairs). A reference is held while Death stays in that
world. The perch alone would miss him right after a load, fast travel or goto.
**The Dust call** (GAMEPLAY_WATCHER, Z / LS click; dust/dust onGuidanceButtonDown -> his GuidanceBehavior
dust/DustQuestObjectiveBehavior, whose validate resolves the nearest quest waypoint of its Filter
(getNearestQuestWaypoint); none -> onFindWaypointFailed: the UI_Error sound, he doesn't fly): at Z1_OS_06 UI_Call_Crow +
UI_Error with the fix on and off (no quest waypoint for him there at
that point of the story), so "Dust never came" there was the game's own answer.
Every 0.1 s in gameplay his getScriptState and his Behavior's
Target are read through the script VM (src/scriptvm.cpp: patches.h kScriptExternalA / kScriptCallArgs, the Name
constructor, the function lookup, the argument stack of the movies' ExternalInterface call). Three rules:
- **Hold him on Death**: while he is on Death (PerchOnOwnerIdle / PerchOnOwnerFlip / ForceLandOnOwner /
  OwnerTakeOff, within 250 units of Death) under an idle behavior (no Target member) and his wander behavior's own
  `getValidTargets()` is empty (`()`; it searches round Dust's own position, so it speaks for Death only once he is
  near), and also while he flies in to land on Death, his **DefaultBehavior** member is set to the idle behavior he is in (scriptvm::MemberValue /
  SetMemberValue: member +0x58 set, the original value kept and put back). The idle behaviors' checkPlayerMove hands
  him to the default behavior when Death moves, so he stays put. Set back as soon as a waypoint is in range (he then
  takes off as usual), he is no longer on Death, another crow object appears or the switch goes off. A world change
  drops the references with him.
- **Fallback at the take-off**: OwnerTakeOff under the wander behavior with nothing in range -> forceIdleOnPlayer() at
  once (he has not let go yet). Alone this flaps: in the meadow it restarted the take-off 6 times in 2.4 s
  (OwnerTakeOff <-> ForceLandOnOwner every 0.02-0.66 s), which is why the hold above came in.
- **Send him back** (0.7.1): TravelToTarget(Intro) with a null Target for 1 s in a row -> forceIdleOnPlayer()
  (dust/DustPlayerForceIdleBehavior: ForceLandOnOwner, he lands on Death), once per freeze, not again within 3 s.
  The hold then keeps him there.
Note: a wander Target is kept across forceIdleOnPlayer, so a take-off right after a send-back from a far perch flies
back to that perch (3.8 km, no freeze); the freeze needs the Target to be null (dropped while Death moved away). At the
edge of perch range the game hands him to his wander behavior although DefaultBehavior points at the idle behavior, so a
stray take-off under a hold is possible there; if Death then runs out of range at once, he freezes about 1 s, is sent
back and held. Always on; dev `sw=dust=0` turns it off for comparisons.

### How the stuck puzzle rescues work (push balls, Karn)

Push balls (`src/fixes/rolleyball.cpp`, rules in `src/balllogic.h`, unit tested in `tests/test_balls.cpp`): an inline
hook after the game's rolleyball update (`kRolleyballUpdate`, called every frame per loaded ball) finds the ball in a
table by its Name hash (vtable +0x58; for the Abyssal Forge balls also the world's Name, `dlc2_world`, World +0x10, so a
ball called plain "rolleyball" elsewhere is left alone) and feeds `balllogic::Watch` its position (vtable +0x70),
Death's, whether it is dragged (PhysicsDraggableActor +0x330: the dragging object, set by the player's physics drag
state before it raises onBeginDrag, 0x14043BD99, cleared after onEndDrag, 0x14064BB80; a ball right at Death and above
his head also counts as held) and whether the player is in gameplay. Out of its area (below `minZ` or beyond
`maxFromHome`) for 3 s, or stuck (Shadow Helm: resting inside the bridge's pit, not at the one-way gate, for 60 s with
Death in the room; the other DLC balls: resting away from their start and plates for 90 s in total with Death within 400
of it), it goes back to its placed position with setPosition (vtable +0x68), the game's own call for the Z1_LD ball, and its
physics body goes with it; 5 times per ball and session at most. setPosition alone writes only the object's and the picture's
position: in the next frame the ball is back where its body is (up to v1.0.0 the put-back did only this, so it had no effect). The
body: `kRolleyballBody` 0x14064B604 (ball) gives the RigidBody wrapper (+0x78 hkpRigidBody*, +0xE4 motion kind, 1 = dynamic);
`kBodySetPosition` 0x140F9C680 is hkpRigidBody::setPositionAndRotation(body, position, quaternion), position in Havok units (game
units x 0.03048), both 16-byte aligned (body: position +0x1A0, quaternion +0x1E0); 0x14097685C / 0x140976934 set the linear /
angular velocity to 0 and wake it. Called from the ball's own update, where the game applies its impulses. The waits only count in gameplay and are held (not restarted) in scenes and
menus; a dragged ball restarts them. Dev `sw=ballfort|ballhelm|ballforge=0|1` switch the groups for comparisons. Placed positions, plates, the
bridge and the gate are from `media/worlds.bin` (rolleyball, physicsball_pressureswitch / pressureswitch,
z2_ld_rm03_rotatebridge, blocker / resistancefield objects; known bugs #42, #43). Open question: the rolleyball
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
only sets states that are already set). Karn taking the third stone is what starts the fight in Rm12, so the flag that the
fight is over must not be a condition (it was one before v1.1, and the third stone's fix never stepped in). First: onGround too, but
only for Karn's own script (its onGround also collapses the room). Karn
standing still far from Death (`foundrylogic::KarnWatch`: within 100 units for 120 s of play, Death over 2500 away) is
logged once per level load with his move state and the game's own catch-up flags (`Z1_LD_Karn_Is_Trapped_At_*`,
`_Karn_CatchUp_VSM`); nothing is moved (#37).

### How the three hang fixes work (#48 Phasewalker, #19 stuck scene, #18 invisible menu)

Decision logic in `src/scriptfixlogic.h` (unit tested, `tests/test_scriptfixes.cpp`); each acts only on its exact
state and logs every action.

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
  for 1 s (`hiddenmenu::Watch`), at most 10 closes a session. Closed first with the window's own script `onExit`
  (called by name, 0x140105480 from kExecuteEvent +0x1D): the menu movies' cancel key does
  `ExternalInterface.call("A", "parent", "onExit")`; charactermenu_base's onExit sets Focus off and calls postExit
  (flags the window, +0x213), and the window's own UI update then runs onPostExitConfirm:
  `swapWindow("ui_core/transitionscreenOut")` + `setUITransition("ui_hud/hud", "Hud", 3)` (the transition screen
  loads the Hud UI category back, then setWindow; the menu's onDeInit unpauses). popWindow only when the window has no
  onExit or is still hidden a second after it, and only back to ui_hud/hud* whose movie controls with a movie file
  (+0x168) all have their movie (+0x188). Why: the character menu's transition swaps the Hud UI category for Inventory
  and the HUD window's movie is released; popWindow re-adds the HUD (UI manager pending list +0x118, add pass in the
  UI update 0x140C8F4C4 -> control +0x300 -> +0x2B8), its child controls ask the HUD for its movie (0x140A11A28 via
  the movie getter 0x140A074F4, which can't load the file) and the null movie crashes at 0x140A11AB0 (read 0x18).
  In a test the probe's simulated hidden character menu (HUD unloaded, only counted as shown) crashed
  26 ms after popWindow; popWindow also left the menu's pause on.

## Known game bugs: research list

Web sweeps of 2026-11-30 and 2026-12-01: Steam community discussions for app 388410, PCGamingWiki, GOG forums and
release notes, THQ Nordic's patch posts. Code comments cite rows as "known bug #N". The player-facing workarounds
are in features.md, "Known game bugs and workarounds".

Status:
- **fixed**: DS2Fix fixes it (see the features.md row / source file).
- **partly**: DS2Fix fixes one cause, makes it rarer, or gives a way out.
- **open**: not fixed yet; a cause hypothesis is given.
- **vanilla-design**: the game works as designed.
- **not reproducible**: fixed by an official patch, only on the DX12 beta branch / another store build, or a single
  report too vague to act on.
- **not fixable from a dll**: outside the game process (Steam client, Steam Cloud, driver, config files).

Second sweep 2026-12-01: every Steam thread with posts from Oct 2025 to Dec 2026 (pages 1-13 of the forum, newest
first) and the threads they link, comments included; DX12 "closed" beta threads skipped. New rows from #83.

Steam thread links: `S/<id>` = `https://steamcommunity.com/app/388410/discussions/0/<id>/`.
PCGW-DE = https://www.pcgamingwiki.com/wiki/Darksiders_II:_Deathinitive_Edition,
PCGW-orig = https://www.pcgamingwiki.com/wiki/Darksiders_II. Reports: wide = 5+ threads / reporters or a wiki entry,
several = 2-5, one = a single thread.

The moderator on the Steam forum blames many freezes and logic bugs on uncapped frame rates. DS2Fix holds loading
screens and menus at 60 FPS but leaves gameplay uncapped by default; for the frame-rate rows below, `[FrameLimiter]
MaxFps = 120` (or 60) is the workaround.

### Summary

| Status | Count |
|---|---|
| fixed | 22 (#18, #19, #20, #42, #48 since v0.6.0) |
| partly | 25 |
| open | 18 |
| vanilla-design | 8 |
| not reproducible | 16 |
| not fixable from a dll | 7 |
| **total** | **96** |

### Crashes and freezes

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 1 | Damage numbers / mass-crit crash | Crash to desktop when crits land on many enemies at once (Harvest, Crucible waves, Soul Arbiter's Maze, NG+ crit builds, shooter sections) | wide; S/492378265877213923, S/562533727113348281, S/1291817837628066969, S/1736588252380580890, PCGW-DE | **fixed** (Damage numbers crash: reproduced and fixed, `src/fixes/damagenumbers.cpp`, `uimemory.cpp`) | |
| 2 | Archon crash / soft-lock (Lostlight, Tree of Life) | Stuck or crash at the end of the Archon meeting scene when Death's XP bar is almost full on arrival; tied to the level-up from the XP he gives (workaround: level up first) | wide; S/496880503073164404, S/496880503078728521, S/458604254460610080, S/574933780658195373 (officer: "known issue that occurs when you level up while meeting him"), patch post S/496881136927436269, PCGW-DE | **fixed** (v0.6.0, `src/fixes/leveldefer.cpp`; shown in the game: crash without it, none with it) | Seen in the game: the quest XP comes in the frame the scene ends; the level-up (addExperience) starts Death's LevelUp animation, whose loading asks for the interface's memory block (0x140126B90) while it is taken, and the game sleeps 10 s and crashes on purpose (exe+0x126BBA). Level data (worlds.bin, z3_world): Z3_MQ1_Archon_VSM plays CS14 (Z3_AO_01_cinematic via Z3_AO_01_VSM); its finish calls back "Cutscene14 Done", which in the same frame swaps the cinematic Archon for the dialogue one (Archon_QUEST), completes Z3MQ1_obj1_find_archon (the quest XP), adds the Rod of Arafel quest and autosaves 0.5 s later. Player::addExperience levels up right there: skill point, onLevelUp / onAddSkillPoint events, HUD message and Death's "LevelUp" animation on top of the scene handing back control. DS2Fix holds a level-up back while a cutscene / NPC dialogue camera is up and for 1.5 s after (generic: quest rewards at a scene's end or in a conversation work the same way), keeps the XP, and lets the game's own level-up run (addExperience with 0 XP) once gameplay resumes. Probe: an in-game check. |
| 3 | Frostwyrm crash (Argul's Tomb) | Crash / freeze when hitting the boss during its slow-motion invincible stagger | several; S/358415206088190233 | not reproduced with DS2Fix; the damage number fix (#1) may cover it | At 80, 60, 40 and 20 % health the game sets the boss (Frostbane, `icedragon_dlc`) back to that value and lets no hit count for about 40 s (states Retreat to CometDive). Fought in the game with DS2Fix, damage numbers on and Death attacking through all four staggers to the final blow: no crash. The menu memory went to 9.5 MB of the game's own 10 MB (DS2Fix adds 64), and players report that switching damage numbers off stops the crash. Not tried without DS2Fix. |
| 4 | Other Argul's Tomb crashes | Crash when a Deathstalker dies late in the cave; after the 5th frozen titan in the round arena | several; S/154645214958899846 | arena not reproduced, with or without the fix; the damage number fix (#1) covers its overload; Deathstalker open | The arena is Cave_Rm07 (5 ice giants, 38 small enemies). Cleared in the game with the damage number and menu memory fixes on and, once, with both off: no crash either way (off: 612 numbers, menu memory up to 9.6 MB of the game's own 10 MB). With every hit made five numbers (`DS2Fix_dmgtest`), fixes off: crash after about 2 s at 0x140BB5B64 (a failed Scaleform allocation); fixes on, the same load: over 90 s without a crash, menu memory up to 10.2 MB. The Deathstalker crash was not looked at; no dump. |
| 5 | Absalom fight freeze | Picture freezes, audio goes on | several; S/1738841319809639405 | **fixed** (final boss freeze, `src/fixes/focusfreeze.cpp`) | Workarounds: damage numbers off, unequip Redemption, cap at 30 FPS. The damage-number path is guarded by DS2Fix (#1); a frame-rate cause would need `MaxFps`. See [The final boss freeze](#the-final-boss-freeze). The game's UI memory is nearly full in this fight (peak 9.8 of 10 MB): with five numbers per hit and the damage number fixes off it crashes within 3 s at +0xBB5B64 (#1), with them it goes on. |
| 6 | Final boss freeze | Freeze after the mid-fight cutscene (50% / 75% health); audio keeps playing | several; S/412449431008873361, S/583935635494347500, PCGW-DE, S/2592234299534173853, S/682990896046854228 | **fixed** (the same) | Same workarounds as #5 (damage numbers, Redemption). PCGW's "disconnect from the internet" fits a blocking Steam call (achievement / stats store at the phase change): the exe's only network code besides Steam is Havok's debugger socket, so no game-side server call can hang there. 2026 reports: freezes after phase 2 only when the pistol (Redemption) or big-damage skills are used; without them the fight finishes. |
| 7 | Well of Souls crash | Crash when the cutscene / boss fight starts | several; S/492378806385317190 | not reproducible (beta branch only) | |
| 8 | Maximum shadows / options change crash | Crash after raising shadows, even after reverting | wide; S/496880503064738174, GOG forum thread "crashing after changing graphics options" | not reproducible (Patch 1) | Workaround if it recurs: delete `options.dopt` in both save folders. DS2Fix's `[Shadows]` override sets the map size directly. |
| 9 | Alt-Tab / minimize crash | Crash, or broken movement / graphics after Alt-Tab | several; S/458607699625598484, S/1291816880494828847, S/1752358461526178054 | partly | Borderless window (no device loss) and "keep running in the background" remove the exclusive-fullscreen reset that Alt-Tab triggers. |
| 10 | Steam overlay crash / broken keyboard | Overlay causes crashes and dead keyboard / mouse | several; S/496880503073603518 | partly | Borderless mode makes the overlay a normal window; input loss not reproduced. |
| 11 | "Could not initialize the graphics subsystem" | Startup error, often after switching to or from the DX12 beta | several; S/833873371400849963, S/833873623246904385, S/1696045708652794576 | not fixable from a dll | Stale `Darksiders2.cfg` / `Darksiders2_defaults.cfg`; delete them. |
| 12 | DX12 "closed" beta crashes and stutter | Crashes, shader-compile stutter, input at the title screen | several; S/571539955565759879, S/4702412621944779370, overclock3d.net report | not fixable from a dll | Different exe; DS2Fix targets the default branch. |
| 13 | Random crashes, Epic Games version | Fixed by going offline | one; PCGW-DE (Reddit r/Darksiders 1ehro05) | not reproducible | Epic build only (DS2Fix targets the Steam exe). |
| 14 | Random crashes on Steam Deck | Workarounds damage numbers off, VSync, TDP limit | one; S/7428213661353988871 | partly | Damage-number cause covered by #1. |
| 15 | Shadow Gorge crash | Crash on entering, GOG build | one; S/458607699625598484 | not reproducible | |
| 16 | Freezes needing a PC restart | In cutscenes or gameplay | one; S/837249359736220371 | not reproducible | Too vague. |

### Menus, UI and input

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 17 | Freeze / white overlay after leaving a menu | Leaving inventory, map or pause menu freezes the game or leaves a white panel over 80% of the screen | wide (10+ threads); S/563661399292682471, S/492378806378859971, S/617710833111355939, S/654855914502976358, S/2995422855905115410, S/3034851135424730465, S/574931289648444257, S/590685961608877438, S/685240629822960994, S/685241970578388902, S/757304275016882937, S/677355325413733602 (2025-2026) | **fixed** (menus and loading screens held at 60 FPS, `framelimiter.cpp`; the lost call held, `transition.cpp`) | Cause (static; the reported picture shown by forcing it with dev `transearly=1`, never by itself at up to ~400 FPS): MenuTransitionOut defines `onDesiredUICategoryLoaded` in root frame 2, a call in the movie's first 1/30 s is lost and the window stays on the wipe's white first frame. See Research: the high-FPS menu / loading freeze; logged by `transition.cpp`. |
| 18 | Can't move after opening two menus at once | Opening a second menu as the first opens leaves the first invisible and Death frozen until restart | PCGW-DE | fixed (verified in game) | The first window stays the WindowManager's active window (+0x50, gets the input) but draws nothing. `src/fixes/menustuck.cpp`: the active window is a menu (not ui_hud/hud*) with Scaleform movie controls (its UIFlashControl children, movie +0x188) of which none drew (MovieImpl::SetViewport, every visible control every frame) for 1 s while the gameplay HUD's movie did, outside loading, scenes and videos. Closed first with the window's own script onExit (what Back / Esc calls: the game's transition back to the HUD, which loads the Hud UI category again and unpauses); popWindow (0x140232DF8) only when the window has no exit or is still hidden a second later, and only back to the HUD with its movies loaded (popWindow onto a HUD whose UI category the character menu unloaded crashed the game); at most 10 closes a session; logged `MenuStuck: ...` with the window names. Which menu pair causes it is still unknown: an in-game check mode=race` tries the character + Chronicle keys at gaps of 0-250 ms. |
| 19 | Stuck at the end of the Guardian scene | After the "weapon received" screen the scene sometimes never ends | PCGW-DE, S/1471967615855310870 (objective stays) | fixed (verified in game) | The Guardian is the Heart of the Mountain boss (construct_boss, Z1_OS_03, `boss=guardian`). Its death chain (BossLoad_VSM): Cutscene 9 (Z1_OS_03_Construct_Cinema9), then Cutscene 9.1 (Z1_Boss_Corruption_Cinematic, Z1_OS_03_Cinema_9_1_VSM); only that scene's complete output runs "Cutscene9.1 Done": control back, Z1_LD_BossDead, the reward script (RewardPlayerForDefeatingBoss: objective Z1MQ6_obj4_kill_heart_of_mountain complete, quest MQ7, the Fool tarot card, autosave). A scene that never ends leaves exactly the reported state (objective stays). Every scene ends within a frame of its length, so `cutsceneskip.cpp` now finishes a main scene that still runs after 5 s at its end with no popup or menu window up (a popup resets the wait), through the skip's normal-finish path (module gets onCinematicComplete); logged `CutsceneSkip: scene ... stuck at its end`. Checked off and on with a scene held at its end by the probe (Z1_LD_Rm12_CorruptedC_Scene_cinematic): without the fix still held after 15 s, no control; with it over after 4.9 s, control back 1 s later. Not reproduced: why it hangs by itself (a popup's close event, a track waiting) is unknown; the log line "sits at its end" names the scene in a player's log. Probe an in-game check. |
| 20 | Ultrawide minimap | Minimap icons drawn outside the minimap above 16:9 ("placed off to the right") | several; S/598514698788281455, S/572669961863164758, S/4702412621944779370 | **fixed** (`src/fixes/minimap.cpp`; verified in game) | Cause: HudMinimap's init (0x1402893C8) turns MapOffset / MapRadius / RadiusOffset into pixels for a stage scaled to the window's width (k = W / 1280, centred vertically), but the hudcanvas movie that draws the minimap is shown whole and centred (scaled to the height above 16:9). The marker pass (HudMinimap draw 0x140289688, canvas +0x1C8 / +0x1CC, ring +0x1C4 / +0x1A0) is then 4/3 too large and ~250 px right at 2560x1080, twice the size at 32:9. DS2Fix gives the draw the ShowAll values; 16:9 and narrower keep the game's (unit tests; an in-game check). |
| 21 | Minimap shows unlocked doors as locked | Door icon stays red | none found: the cited thread S/598514698788281455 has no door post (checked 2026-12-02), a web search found no such report | not reproducible | No report to act on. How it works (scripts.obsp): the door's script (base door, updateMapTile) calls getTile().onDoorUnlocked() / onDoorLocked() on its map icon (ui_core/maptileicon_door: LockedTexture / UnlockedTexture) from setState and its init; a door unlocked while its icon doesn't exist yet would keep the icon red. Needs a save with such a door (its name from the Where line) before anything is changed. |
| 22 | Skill tree won't scroll | Upgrade descriptions can't be read to the end | several; S/1291817837628066969 | partly | DS2Fix's menu scrolling (wheel / W S / right stick) and description wheel scrolling cover most text panels; the skill tree panel itself unverified. |
| 23 | Key bindings reset on launch | Changed keys are lost unless the game is left through its own menu | one; S/1631916343904320053 | **fixed** (v0.6.0, `src/fixes/keybinds.cpp`; shown in the game: without it a new key isn't in the file, with it at once) | Cause found: `controls.dcon` is written only by the input owner's shutdown (0x140268554 calls the map's save, vtable +0x150 = 0x14016C99C), which runs only when the game is left through its menu. DS2Fix calls the same save on the tick after each remap and Reset Keys (log: "key bindings saved"). |
| 24 | Key bindings only in the pause menu | Not reachable from Options | PCGW-DE | vanilla-design | |
| 25 | Horse / construct remapping, shooter-mode mouse sensitivity | Keys can't be bound to the horse; aim far too fast | several; S/496881136917315780, GOG hotfix thread | not reproducible (Patch 1) | |
| 26 | Aim acceleration (controller reticle, mouse acceleration) | Reticle speeds up the longer it moves; no option to turn mouse acceleration off | several; S/496881136927436269, PCGW-orig | vanilla-design | Could become a DS2Fix setting later (aim curve), not a bug. |
| 27 | Keyboard and mouse ignored while a controller is connected; no hotplug | Keyboard dead in gameplay (works while paused) | several; S/807973829440724753, S/3487502671137387410, S/496880503072675167 | vanilla-design | The game picks one active device; unplug the pad. |
| 28 | Keyboard locks out entirely | | one; S/583936729654870137 | not reproducible | |
| 29 | Jump on Space doesn't fire while hanging from beams (French layout) | | one; S/598527550147286789 | open | Checked 2026-12-01, no layout path found: the game reads keys as RAWKEYBOARD.VKey (0x140751DA9), and Space is VK_SPACE on every layout. The layout check (0x1400BA1F8: language 0x07 German, 0x0C French) only picks the default bindings (`base/keyboardcontrols`, `base/AZERTYkeyboardcontrols`, `base/QWERTZkeyboardcontrols`, 0x14016CD94), and the three sets in scripts.obsp are identical. GAMEPLAY_JUMP = Space in input contexts 0 (on foot, beams included), 1 (no player) and 2 (mounted); context 3 (one mount class) has no jump, 4 is swimming, 6 a gun (context query 0x14016D30C). Likely the player's own bindings (ZQSD remap, a second action on Space or Z/Q in context 0) or keyboard rollover with Z/Q + Space. Needs the reporter's bindings; no DLL fix planned. |
| 30 | Xbox One controller double inputs | | one; S/583936001036093766 | not reproducible | |
| 31 | Controller button prompts blank | | GOG release notes 18 Nov 2016, GOG forum "blank xbox controls" | not reproducible (fixed Nov 2016) | |
| 32 | Vine walls lock movement | Death can only jump or shuffle on vine walls (Land of the Dead) | several (about 9); S/458606877312563827, S/574931289648535800, S/565867561337577517, S/1700542332314811702, S/583935357196745501, S/583935635494319010, S/585058037498206207, S/687491161632340740, S/574933780658368858, S/807972525953823194 | **fixed** (v0.6.0, `src/fixes/climb.cpp`; shown off / on in game, see below) | Cause (static): the climbing state PlayerClimb (update 0x140609F84) has a "stuck" check: while the stick is pushed (character +0xA14 > 0), a frame in which Death moved less than 1.22 units (squared 1.5) counts up +0xF4, a longer move counts down; above 10 the move direction is stored and every move within ~25 degrees of it is refused (+0x54) until the stick is released or turned. 1.22 units per frame is 73 units/s at 60 FPS but 177 at 144 FPS and 294 at 240 FPS, so a slow climb (vines) or any climb at high FPS reads as stuck after 11 frames: one step, then locked. DS2Fix scales that distance with the frame time: bit-identical to the game at 60 FPS and below, never stricter (unit tests `tests/test_climb.cpp`). The same check in the generic move states (0x14061A0A0: walking, falling, ledge grab, portal exit; 0.32 units per frame) gets the same scaling. It only runs while Death pushes against something, so it hits slow slides along a wall. Shown in game at 60 FPS with both limits weighed as at a higher frame rate (dev `climbsim=<fps>`): as at 240 FPS without the fix every climb direction locks after exactly 11 frames (up 14 units/s instead of 106) and a slow slide along a fence stops after 18 units instead of 106; with the fix both are as at 60 FPS. As at 144 FPS climbing up and down on the roots of Z2_LD_Rm07 still works without the fix, sideways gets worse: the climb moves in bursts (110-230 units/s), so the counter keeps falling back. Real 94-117 FPS never locked. Fits the player workarounds: VSync / 60 Hz and limiting the game to CPU cores 0-1 lower the frame rate; Caps Lock / LB / RB held change the move input the check is gated on (not traced). The earlier suspect, the 0.5-unit snap (+0x263), only feeds a moving-wall smoothing and is harmless. |
| 33 | Climbing fails and menus freeze above ~140 FPS | | PCGW-DE notes, S/1458455461492338760 | **fixed** (climbing as #32, shown in game) | Menus fixed (#17); climbing is #32's stuck check (1.22 units per frame is 170 units/s at 140 FPS, about the normal climbing speed). |
| 34 | Ivory Citadel statue stops at the grate | The soul-split statue stops short in the two-portal room | several; S/687491795858239789, S/1744518133242475566, S/682990896046853433 | not reproduced up to 150 fps; the wall portal has to be charged | The puzzle is Z3_LD_Rm06 (not Rm02, whose hatch with the pressure plates comes earlier and has no portals): Death on Z3_LD_Rm06_FloorGrate_01 splits, one soul on each wall lever (Z3_LD_Rm06_BeamSwitch_01 / _02), the grate opens, the statue (`gear_splitter/splitterstatue`) drops into the floor portal (Prop_PortalSurface_06) and flies out of the wall portal (Prop_PortalSurface_05) over the gap to 34640,46430,750, past the lowered spikes. Played through with the real controls: 30 fps 886 units, 60 fps 888 to 890, 133 updates/s 890 to 892, always the same landing. **With a normal shot at the wall portal the statue only drops 23 units in front of it**: the shot has to be charged (hold the button about 2 s). Death himself through the same portals: 770 to 786 units at 60 and 160 updates/s, move check fix on or off. The flight state is PlayerPortalExit (a PlayerFall; vtable 0x1415D62D0, update 0x140701E9C): it pushes the body out at PortalExitSpeed x portal ExitSpeed / desc ExitSpeed (dt-scaled), then falls with PlayerFall's step. Players' cures (VSync, 60 / 120 FPS cap, reload, charged portals) fit an uncharged portal placed again; above 150 fps not measured (this room's game tick alone takes 5 ms here). |
| 35 | Port complaints | JPEG artefacts on option icons; on Windows 7 the cursor shadow stays off after exit | one; S/496881136917315780 | vanilla-design | Asset quality; the cursor shadow is a system setting the game changes. |

### Progression blockers and quests

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 36 | The Foundry: Karn won't take the second heartstone | Karn never walks to the pulled-down stone; quest stuck | reported in play, S/3374780959384613509 (similar) | **fixed** (`foundry.cpp`) | Checked off and on, on a stuck save: without the fix Karn stands for 60 s beside Death without the stone, with it he is asked again and has the stone 6 s later. |
| 37 | Karn stuck in chains / missing in the Foundry | Near the first rolling construct he is caught or vanishes; also frozen in a wall on the spiral stairs | several; S/3307213006838054003, S/837249543665899602, S/592902428426277819 | open (logged; no safe automatic rescue) | Place (worlds.bin): the "first rolling construct" is the Foundry's Rm02 (Z1_LD_Rm02: Z1_LD_Rm02_RolleyBall1 into Z1_LD_Rm02_PsyBall_Switch lowers the water, Youngin_Rm02_VS walks Karn with aifollowpath / setBehaviorThrow / setBehaviorCatchDoor). The game already has a catch-up for exactly this (_Karn_CatchUp_VSM): while Karn stands in Karn_CatchUp_Rm02_TrgReg (Rm01, Tn02, Tn03 likewise) it sets Z1_LD_Karn_Is_Trapped_At_Rm02, and when Death enters Karn_CatchUp_Check_Rm02_TrgReg with that flag set, Karn is aligned to Karn_CatchUp_Rm02_Wpt. A Karn caught outside those regions (in the chains' geometry, in the stair wall) gets nothing. Not fixed automatically: Karn also stands still far from Death on purpose (guard and wait regions, holding a maker door, waiting at a heartstone room) and DS2Fix can't read his AI mode (follow vs. wait) yet, so "still and far" is no safe signal to move him. `src/fixes/foundry.cpp` now logs it (`Foundry: Karn hasn't moved for 120 s of play, N from Death (... state, catch-up flags)`, once per level load): a log from a stuck save gives his move state and place, from which a rescue (align him to the nearest Karn_CatchUp_*_Wpt, as the game's own catch-up does) can be made safe. Player workarounds: hit him with the construct chain attack (twice), fast travel out and back (three or four times), enter the Foundry from its entrance. |
| 38 | Heart of the Mountain: Karn doesn't pick up the soul stone | Stone disappears, Karn stuck behind the double gate | several; S/3374780959384613509 | **fixed** (`src/fixes/foundry.cpp`, always on, first and third stone checked off and on in the game) | The report doesn't say which stone. All three start Karn's walk the same way: the stone's event -> aifollowpath Youngin_RmNN_HeartStone_Move -> set HasHeartStoneRmNN -> executeEvent(Youngin, setBehaviorPickupHeartStone, stone); an interrupted walk leaves the flag unset and nothing retries (#36 was the second stone). Third stone (Rm12, corrupted): fired from onGround; every listener of it (Youngin_Rm12_VS, Z1_LD_Rm12_GHook_Heartstone_VSM, Z1_LD_Rm12_Construct Fight_VSM) only sets states that are already set the second time, so DS2Fix fires onGround again after 30 s of gameplay with Z1_LD_Rm12_HeartstoneOnGround True, HasHeartStoneRm12 and Z1_LD_BossConstructed not True, Karn not in an HS_ state, and the stone object itself on Rm12's floor (Rm06 resets HasHeartStoneRm12 to False when it takes the stone, so the position is what tells "never picked up" apart). First stone (Rm08, since 2026-12-24): its onGround also starts the room's crumble and the lava (Z1_LD_Rm08_Heartstone_VSM) and a scene (Z1_LD_Rm08_Heartstone_Cine_VSM), so the retry fires it with only the listeners of Youngin_Rm08_VS on the stone's list (`FireOnlyFor`: listener list object +0x70, listener +0xD0 = its module, the script's modules at [+0xA0]+0x38). Checked off and on: Karn stands for 40 s beside the stone, then walks, picks it up in 3 s and follows, no lava. Player report: restarting the game made the stone come back and Karn took it the second time. |
| 39 | Karn won't talk about the carved stone (Russian thread "Шаманское ремесло") | Step "return to Karn" gives no dialogue | several; S/2915472677711604180, S/1631917609749577442 | open (decoded; needs a broken save) | Quest quest_sq13_shamans_craft (Shaman's Craft): obj1 find Karn, obj2 stalker's bone, obj2b return to Karn (ask dew), obj3 mordant dew, obj3b `Z1SQ13_obj3b_return_to_karn_ask_stone`, obj4 carven stone, obj5 return to the shaman. The talk option is DLG_Z1SQ13_MAKER_YOUNGIN_ASK_STONE in base/z1sq13_dialog (scripts.obsp): NPC `maker_youngin_quest`, OneShot, filters HasQuestFilter (quest not completed) and QuestObjectiveState (obj3b, state 1 = active); its only action besides the VO is dialogcompletequestobjective obj3b. So the option is missing when obj3b isn't active (an objective out of order) or when the Karn the player talks to isn't the `maker_youngin_quest` talker (Karn is a different object in the Foundry, in Tri-Stone and at his other locations, Z1_Karn_Location_Waypoint_VSM). Not fixed: which of the two needs a save in that state (the second thread is a different issue: no stingers left for the dew; they come back in the Crucible's wave 6). Way out meanwhile: the dev toolkit's `objective=quest_sq13_shamans_craft/Z1SQ13_obj3b_return_to_karn_ask_stone=complete` should do what the dialogue does (without its VO; not tried in game). |
| 40 | Foundry construct wedged in a corner | The construct brought up from the water (after the sphere goes into its socket) sticks in a corner during the fight there | several (2024); S/7222135213514309989 | open (no safe automatic rescue) | Same room as #37: Foundry Rm02 (Z1_LD_Rm02_RolleyBall1 into Z1_LD_Rm02_PsyBall_Switch, Z1_LD_Rm02_LowerWater_VSM, then the fight Z1_LD_RM02_COMBAT_VSM_01). Not fixed: the construct is not a ball with a resting spot, and a construct standing still in a corner can't be told from one parked there by the player (it is rideable) without its AI / ride state; a put-back needs a repro save to see which object it is and what state it is in. Player workaround: slam the ground with heavy attacks (Y on a pad) next to it. Reload an earlier save otherwise. |
| 41 | Drenchfort entrance ball missing | The blue ball on the Atlas statue at the first puzzle isn't there; the door can't be opened | several (about 5); S/496881136920492710, S/496880503079758418, S/833873371400839357 | **fixed** (`src/fixes/rolleyball.cpp`; works since the physics body moves too, after v1.0.0; shown in the game: without it a ball under its room falls for ever, with it it is back after 3 s) | The ball is `Z1_MD2_Rm01_PushStatue` (class rolleyball) placed at (-6866, -23684, 15846) on `Z1_Statue_Atlas`. The exe already puts two other balls back by hand (rolleyball update: `Z1_LD_Rm11_RolleyBall` below z 13500 -> setPosition to its placed spot; rolleyball init: `Z1_MD3_Rm15_Rolleyball`'s saved position reset when more than 100 units off), i.e. balls falling out and saving that state was a known problem; the Drenchfort balls got no such fix. DS2Fix applies the same put-back to the four Drenchfort balls (rooms 01, 07, 13). A ball missing from the world entirely would not be covered. |
| 42 | Shadow Helm DLC: ball stuck on the rotating bridge | Key-chest gate can't be opened | several (6-7, to 2021); S/154644045354433690 | **fixed** (`src/fixes/rolleyball.cpp`; works since the physics body moves too, after v1.0.0; shown in the game: resting on the bridge it stays there without it, with it it is back on its ledge) | The Shadow Helm is the Abyssal Forge's side dungeon (dlc2_world, DLC2_SD, map DLC60_SD_Dung), room R05: DLC2_SD_Rm05_rolleyball_01 sits on a ledge at (11840, 6208, 768) under DLC2_SD_Rm05_spikes_01; standing on DLC2_SD_Rm05_pressureplate_01 lowers them and the ball drops onto the rotating bridge DLC2_SD_RM05_gratebridge_b_01 (pivot (11584, 6208, 128), crank DLC2_SD_Rm05_switch_crank_01: MaxAngle 180, AlwaysUnwind); turned, it rolls west through the one-way gate DLC2_SD_R05_OneWay_Ball_Blocker (x 11062, flag DLC2_SD_R05_Ball_Exited_Bridge) onto DLC2_SD_Rm05_ConSwitch_01, which brings up the chest. Players: the ball wedges on the bridge, can be stood on but not grabbed or rolled; saving and restarting keep it there; Soul Split / roll-and-shove spam sometimes frees it. Fix: the ball resting (moved less than 40 units) inside the bridge's pit (600 around the pivot, not at the gate) for 60 s of gameplay with Death in the room, not dragged (PhysicsDraggableActor +0x330) or held, goes back onto its ledge with the game's setPosition (at most 5 times per session); the plate drops it again. Logged `Rolleyball: DLC2_SD_Rm05_rolleyball_01 was stuck where it can't be moved ...`. Unverified: whether a wedged ball's physics is still active (the rolleyball script removes its rigid body on onPhysicsDisabled and adds it back on onPhysicsEnabled; if the wedged ball has it removed, a setPosition alone may not make it roll). |
| 43 | Abyssal Forge: ball stuck | "The ball doesn't move", "can't even use it" | one; S/1500126447385703162 | **partly** (`src/fixes/rolleyball.cpp`; works since the physics body moves too, after v1.0.0; shown in the game for a ball that fell out of DLC2_Rm09; place of the report not known) | The thread names no room (a player suggests rolling it with the ramp and pushing / throwing it onto the switch). The DLC's other balls (dlc2_world): rolleyball (DLC2_Rm02, the main quest's get / place objectives, onto DLC2_Rm02_ConSwitch), rolleyball_02 (DLC2_Rm06, stairs, plates DLC2_Rm03_PresPlat_06 / _08 hold gate blockers open, onto DLC2_Rm03_ConSwitch_02), DLC2_Rm09_Rolleyball, DLC2_SD_R03_Rolleyball (drops 1136 to DLC2_SD_R01_ConSwitch); none has a one-way step, so a ball back at its start can always be rolled again. Fix: each goes back to its start when below its room (900 under the lowest of its start and plates) or 4000 beyond its farthest plate for 3 s, or when it rests (40 units) away from its start and its puzzle's plates for 90 s in total while Death stands within 400 of it (trying), never while dragged / held or outside gameplay; only in the DLC's world. A ball that doesn't move because its physics is off (see #42) is put back but may stay unmovable. |
| 44 | Demon Lord Belial DLC: Ash Town doors stay locked | After the human sniper (the Hunter cutscene) all street doors stay red | wide; S/492379439687672953, S/1480982971177137952, S/3315110799607400383, S/801215295918300580, S/757304900494566418 (2026) | partly (the arena fix covers it; its in-game check is pending) | Level data checked (worlds.bin, dlc3_world): "Ash Town" is DLC3_Rm07 (quest quest_dlc_90mq1_towntoash; the sniper is the Hunter NPC's cutscene CS_Hunter). DLC90_Rm07_Combat_VSM turns the three red barriers (DLC90_Rm07_DemonBarrier_01-03, on the doors to Rm04, Rm06, Rm08) off and sets DLC90_Rm07_Combat_Complete only when its AccumulatorModule has counted 5 "All Dead" outputs: Wave_01a, Wave_01, Wave_01b, Wave_02a, Wave_02, all SpawnMonsterEventModules (one spawn point each). So every enemy the doors wait for is spawned, and a stuck one is what `arena.cpp` brings back (onto its spawn point in the street). No placed enemies take part, so no extension was needed. Remaining risk without a repro: wave 2 starts from trigger DLC90_Rm07_Wave_02_TRG, which is only enabled after two wave-1 kills; if Death already stands in it when it is enabled the wave may wait until he steps out and back in. The alley DLC3_Rm05a (barriers DLC90_Rm05a_DemonBarrier_01-03) works the same way (waves Enc_01, 01c, 01d all spawned); its opening legion (Ranged_Legion_Reveal) spawns on a ledge outside the alley and only comes down along a scripted path, so if that path fails it stays out of reach: the arena fix cannot help there (its fight area and only spawn point are that ledge). Moderator: happens (not always) when the Belial DLC is played last, right before the final boss; doing Belial first avoids it. |
| 45 | Soul Arbiter's Maze level 5 gate | With a full inventory, picking up the scythes doesn't unlock the gate | one; S/1291816880494828847 | partly | The pickup fails when the category is full; DS2Fix's 42-slot inventory makes that rarer. |
| 46 | The Bloodless: kills don't count | Quest stuck at 2/3 when a ghoul or crow lands the last hit; that Bloodless never respawns | wide (7+, 2012-2022); S/496881136917259332, S/135513421442137889, S/496881136924809355 | **not reproduced** (safety net since v0.5.0, `src/fixes/bloodless.cpp`) | The quest's kill objective listens to *Death's* onKilled; the creature death code sends onKilled to the attacker (only the horse is redirected to Death). In the game, without the fix, kills by Exhume's ghouls and Murder's crows name Death as the attacker and count (2 / 3, 3 / 3), so summons are not the cause here. DS2Fix sends Bloodless kills by anything else to Death too. Saves where a Bloodless already died uncounted are not repaired. |
| 47 | Pieces / items not arriving or lost after a crash | Book of the Dead stuck at 39/40, a relic or Stone of Power missing, armour pieces gone | several; S/1744480967030427548, S/144512875333723739, S/135513421442137889, S/1291816880494828847, S/569289424252275671 | partly | DS2Fix's collect buttons (Cheats) give only the pieces never picked up (Book of the Dead, Lost Relics, Stonebites read the quest). A cheat, so only a way out. |
| 48 | Phasewalker unusable at the first portal after Lilith | | PCGW-orig | **not reproduced** (safety net in `gearscroll.cpp`; without it the Phasewalker opened the first time portal right after the swap) | Lilith's `onLilithAddPhasewalker` (lilith/lilith_quest) does `getInventory().removeItem(items/death_voidwalker)` then `addItem(items/gear_phasewalker)`. Item vfuncs (exe): attach 0x450 (an item flagged equipped, +0x330, is equipped through 0x540: what a load does), detach 0x458 (an equipped item is unequipped, 0x550, flag kept), equip 0x540 (gear: 0x1403B0F74, hotkey from AutoHotkey, onEquip -> onEquipDelay -> the portal Proxy), unequip 0x550 (0x1403B155C, onUnequip -> removeProxy). Stale until a load: the active gear can stay the removed Voidwalker, or its late onUnload removes the proxy the Phasewalker made; which one is not confirmed. `gearscroll.cpp` sees the swap (one item of a radial slot gone, one new item of that slot, same owner), waits for 1 s of gameplay, then unequips + equips the new item as a load does and makes it the active gear when the old one was active / the active gear isn't owned; logged `GearScroll: gear swap ...` / `gear refresh ...`. F2 Dev > Testing "Gear refresh after a story swap"; an in-game check. |
| 49 | Falling through the ground / stuck in geometry | At level boundaries | several; S/458607699625598484, S/833873371400839357 | partly | Restart from checkpoint (DS2Fix pause-menu row) gets Death out. |
| 50 | Small single-report blockers | Psychameron gate (S/586184898468164649), Uriel's barriers stay up on Earth (S/1291816880494828847; also vanilla, confirmed in game: her walk was cancelled by the scene's finish; fixed in cutsceneskip.cpp, plus a last-resort rescue in barrier.cpp that takes a barrier down 10 s after its flag / scene if it is still up), stuck in the Tree of Life level (S/574933780658195373: the Archon level-up, see #2), Deathgrip missing in the Foundry on NG+ (S/574931717228387090) | one each | not reproducible | Reload fixed most; too little detail. |
| 51 | Missing XP from some enemies | | S/496881136927436269 | not reproducible | |
| 52 | Stuck enemies keep an arena locked | Construct stuck behind the arena wall over lava (Forge Lands) | reported in play | **fixed** (arena fix, `arena.cpp`, in-game check pending) | |

### Achievements

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 53 | GnoMAD | After all four gnome statues the Serpent Tome letter is empty; achievement never unlocks | several; S/4768836821361378388, S/494631967650993359 | **fixed** (v0.6.0, `src/fixes/gnomad.cpp`; shown in the game with an emptied letter: nothing without it, the scythe after 8 s with it) | Decoded (scripts.obsp `gbl_statue_gn/item_gbl_statue_gn`): each statue's onConsumableAdded updates `Z1SQ15_obj1_find_gnomes`, then subscribes `onAddToTome` to the world timer, which adds a GiftComponent gift (letter + `weapons/weapon_scythe_gnomad`); the scythe's own onAttach completes `Z1SQ15_obj2_visit_a_mailbox`. Gift layout from addGift (0x140369970): GiftComponent +0x20/+0x28 gifts, Gift +0x48/+0x50 items. DS2Fix: when obj1 is complete, obj2 isn't, no Gnomad scythe is in the inventory and none waits in any gift (10 s in a row), it gives the scythe through Inventory::addItem, so its onAttach completes the quest as the mailbox would. Works on already broken saves. Not checked in game yet. |
| 54 | BFA (unlock-all) | Doesn't unlock after the last achievement | wide; S/364039785163978820, S/492378265878316701, Destructoid (Xbox patch May 2019) | **fixed** (v0.6.0, `src/fixes/achievements.cpp`; seen working: after the last achievement the game itself left BFA locked, DS2Fix unlocked it) | The game counts its own table of 50 names (0x141C36540, BFA = 48) at stats load (0x140D42D68) and on unlock (0x140D4299C) and unlocks BFA at 49; a name Steam doesn't match keeps that count short for good. DS2Fix checks Steam's own list after both and once a minute: all others unlocked and BFA not -> unlocks BFA (log: "BFA unlocked"). Which name is off is unknown (needs the Steam list of an affected account). |
| 55 | Achievements not unlocking at all (e.g. Crow Carrion) | | several; S/368542844484406321 | not fixable from a dll | Steam client state (restart Steam, admin account). |
| 56 | It's Definitive after NG+ | | one (PS4); S/1319962683445570981 | vanilla-design | Needs a full run on Deathinitive difficulty. |
| 57 | Voidwalker, Epic (level 30), Legendary | Isolated reports | TrueAchievements thread 1465902, S/496881136921092475 | not reproducible | |

### Saves (known bugs)

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 58 | Save loss (Steam Cloud, beta switching, shared folder with the original game) | Slots disappear; the original and the Deathinitive Edition share `Documents\My Games\Darksiders2` | several; S/494632768624526722, S/1291816369119769387, S/583935357196745501 | not fixable from a dll | Steam Cloud sync. DS2Fix copies a slot before the game overwrites it (save backups, v0.5.0). |
| 59 | Saves not created (GOG) | | GOG forum "save files not created" | not reproducible | |
| 60 | Late-game save corruption (original game, "ds2fix.exe" patch) | | PCGW-orig, S (app 50650) 846940248652120544 | not reproducible | Original game only; no Deathinitive reports. |
| 61 | Auto-save corruption, no manual slots | | one; S/833873371400839357 | vanilla-design (no manual slots) | |

### Audio (known bugs)

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 62 | Missing voices, sounds cutting out | No voices in scenes, sparse combat sound, all sound gone after long sessions (Psychameron, Earth, Tri-Stone) | several (about 6); S/496880503071305426, S/154642447922259842, S/2949168687329292211, S/496880503067247199, S/6887737060523011402 (echo on voices and water, silent hits; only a restart helps) | partly | DS2Fix gives Wwise more memory and a higher voice limit (`audio.cpp`, in-game check an in-game check). The 7.1-speaker cases are #63. |
| 63 | Speakers switched to 7.1, crackling | Stereo speakers end up behind a 7.1 setting; no voices, few sounds | several; S/496880503071305426, PCGW-DE | partly | Wwise (XAudio2 sink) mixes 7.1 for a device with 7+ channels and 5.1 from 4, and the game leaves that to the device; on stereo speakers / headphones behind a 5.1 / 7.1 device the centre channel (dialogue) and surrounds are lost. The exe has no code that changes the Windows speaker setting. DS2Fix (`audio.cpp`, at Wwise start) reads the device from Windows and sets Wwise to stereo when it's headphones / a headset or the speaker setup has two speakers; a device not at 48 kHz gets 6 output buffers instead of 4 (crackling). Left: stereo speakers with Windows set to 7.1 for them can't be told from a real 7.1 set; the log line says to set Stereo. |
| 64 | Green screen with subtitles in cutscenes | At some audio formats (384 kHz; 192 kHz / 48 kHz fixed it) | several; S/3274691833024882802 | partly | Cutscene sound is in the Bink files (BinkSetSoundTrack: music / effects and the language's voice track) and Bink times the picture by it; the player decodes a frame only when BinkWait says it is due. When Bink's DirectSound output doesn't run at that format no frame comes due: the frame textures stay empty (zero YUV = green) while the game's subtitles run. DS2Fix (`introvideos.cpp`) turns a video's sound off (BinkSetSoundOnOff) when BinkWait has said "wait" for 2.5 s while not paused, so the picture plays (without that video's sound). Not verified on such a format; the `Audio: playback device` line shows the format. |
| 65 | Muffled "underwater" sound after a patch | | one; S/586184554739447687 | not reproducible | |
| 66 | English voices with Spanish text | | one; S/574932022439551108 | vanilla-design | Steam language / region package. |

### Graphics and performance (known bugs)

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 67 | Lighting flickers / areas switch between lit and dark | | S/1752358461526178054, reported in play | **fixed** (Stable lighting, `lightfade.cpp`, a setting, off by default) | Measured per light over a full camera turn at 5 places (Z1_LD_Rm02, Rm06, Rm08, Z1_OS_01, Z1_OS_06): in the game 4 to 11 lights jump between two frames, some from 0.01 to 1.00 of their brightness; with the setting on none. In the two places compared by picture (Z1_LD_Rm06, Z1_OS_01) the jumps did not change the picture visibly, so how much shows depends on the place. |
| 68 | Shadows shift with view angle, low-res self-shadowing, black-out on turning | | S/496881136927436269, reported in play | partly | Shadow resolution, FOV cascade fix (`shadows.cpp`); courtyard case still to confirm (TODO). |
| 69 | Narrow FOV, no option; Gorehammer caps FOV at 50° | | S/154642447926185078, S/837249796380047200, PCGW-DE | **fixed** (Field of view, `fov.cpp`) | The Gorehammer cap not checked separately. |
| 70 | Camera bobs / rises on lifts | | S/496881136917315780, reported in play | partly | Lift camera fix built, in-game check an in-game check pending. |
| 71 | Stutter and frame drops (Baneswood, Forge Lands, portals) | | wide; S/562533390397598462, S/586184264603665354, S/802344996812556584, PCGW-DE | partly | High-FPS streaming stutter fix and 1 ms timer (`gametiming.cpp`); empty controller slots answered from a cache instead of polled (`input.cpp`, `padcache.h`); DX9 shader / streaming hitches remain. |
| 72 | Low FPS on many-core CPUs | Better with `start /affinity 3` or `AA` | PCGW-DE, S/1458455461492338760 | **fixed** (v0.6.0, `src/fixes/workers.cpp`; needs a check on an affected CPU) | Cause found: the ThreadSystem (0x1400C3634) starts one worker per logical processor minus one (count from GetSystemInfo, 0x1409E2208), and all workers share one job queue behind a spin lock that falls back to Sleep(0) (0x1400C3204); on 16-32 threads they fight over it. DS2Fix reports at most 8 processors to it (7 workers), as on the CPUs the game was made for. |
| 73 | VSync behaves badly at 144 Hz | | GOG forum "issues with deathfinitive edition" | partly | DS2Fix frame limiter (`[FrameLimiter] MaxFps`) instead of the game's VSync. |
| 74 | Black screen at 1440p fullscreen | | one; S/585055827813129691 | partly | Borderless mode avoids the exclusive mode change. |
| 75 | Light shafts broken (Crowfather's first appearance) | Beam jumps | S/496880503073603518 | fixed | The ray pass (0x140768538) radiates the rays from the sun's projected screen point (pLightPosition) and uses it whatever the clip w: beside the camera it flies off to infinity, behind it comes back mirrored, so the shafts swing round or point the wrong way. Resolution / FOV only move where that happens. DS2Fix (`postfx.cpp`, always on) projects the point itself and fades the ray shader's final multiplier (pRayParams.w) from 2 to 4 screen half-widths out, 0 behind; on screen unchanged. `[PostFX] GodRays` still turns them off. **The fault itself was not reproduced**: the pass only spreads what is in its mask, and the mask holds just the sun's own small mesh (4 triangles) wherever it was looked at (Forge Lands, Foundry, Lostlight, Ruined Earth, Crowfather's scene). With the sun beside or behind the camera the mask is black and nothing is drawn, fix or not. Crowfather's scene with the fix off: rays in 51 of 122 frames, none with the sun more than 2 half-widths out. The fix is kept as a safety net. |
| 76 | Blurry inventory 3D model and UI | "Completely pixelated and blurry in the Equip menu" at 1080p | S/496880503073603518 | open | The 3D Death is a PaperDoll, a View (vtable 0x1415DB718, made by createPaperDoll 0x14019E938) added to the UI scene's view list (0x1408F1DD0); views are composited through a material with `RenderTarget` / `RenderTargetFiltered` samplers (View setup around 0x1407F3400), so the doll is drawn into an off-screen target and scaled onto the menu. No fixed size in the code (no 1024 / 512 constants near the view or texture creation; the texture wrapper 0x140778A00 is reached only through vtables). The render targets the game makes at startup include six 1024x1024 A8R8G8B8 ones that don't follow the resolution (DS2Fix.log, `game render target texture`), none when the inventory opens: likely the view targets. Needed before a fix: one in-game capture of the render target and viewport the doll view draws into (d3d9hook SetRenderTarget / SetViewport while the inventory is open), then the place that sizes it. Not fixed. |
| 77 | Flickering moss in Tri-Stone | | S/496881136927436269 | open | Z-fighting decal; not dll material without the asset. |
| 78 | Floating props (upside-down car in the rainy city) | | reported in play | open | Prop placement in level data (low priority). |
| 79 | Redemption plays its sound but doesn't shoot | | PCGW-orig | partly | DS2Fix's own case on the horse fixed (fixed); the vanilla report is from the original game. |
| 80 | DXVK breaks ambient occlusion | | PCGW-DE | not fixable from a dll | DXVK issue; DS2Fix's own AO works from the depth buffer. |
| 81 | Maximum shadows cost a lot of FPS | | S/837249693974016024 | vanilla-design | Graphics presets pick sane values. |
| 82 | Ultra-high frame rates make physics / logic misbehave in general | Moderator's catch-all | many | partly | Menus and loading screens capped; gameplay `MaxFps` available. |

### Second sweep

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 83 | Abyssal Gauntlets reward lost | Ostegoth's quest says the gauntlets were given, but with a full inventory they are nowhere (not in the Serpent Tome either) | one; S/572669660098722766 | partly | The reward should go to the Tome when the category is full; DS2Fix's 42-slot categories make a full one rarer. Needs a save at the turn-in to see why the Tome path failed. |
| 84 | Armor piece can't be picked up | Death says "I can't" at a hand-wrap drop although the inventory isn't full, also after selling all hand wraps | one; S/730281040164160845 | partly | Most likely the gauntlets category check (21 slots) or a hidden quest item counting in it; DS2Fix's 42 slots cover the plain full case. |
| 85 | Interdiction missing from the Tab wheel | Shown in the character screen (O) but not offered on the radial menu | one; S/682990732301133226 | open | Needs a save; DS2Fix's radial menu lists what the game's wheel holds. |
| 86 | "Other Campaigns" crash | Choosing Argul's Tomb / Abyssal Forge from the title's Other Campaigns crashes | one thread, 2016 and again 2026; S/360672383115606934 | open | Needs a `DS2Fix_crash.dmp`. |
| 87 | Redemption won't fire on the horse | Pistol does nothing while riding Despair (Guardian fight) | one; S/684118080246401770 | open | Fixed for that player by binding the pistol to another mouse button than the middle one: the mounted context reads that button differently. DS2Fix's own horse aim fix (#79) doesn't cover the binding. |
| 88 | Wrath potions do nothing | Late game, wrath potions are used up without effect | one; S/2944747978650843305 | open | The player found it tied to the "Black Death" scythes (their hit restores health and wrath); with other scythes the potions work. Item ability interaction, not checked in scripts.obsp yet. |
| 89 | Judicator's Tomb lantern won't go on the statue | Lantern can't be placed in the Realm of the Dead | several (2023-2025); S/3805031043418508646 | not a fault as far as found | Z2_MD3_Rm05. The statue (`pushstatue_point_top`, onQueryInteractive) takes a lantern when it has none and Death carries one; how far it is turned doesn't count. Placed in the game both with the statue as it was and after turning it a quarter first. The prompt comes only on the side the statue faces, so after turning it the old side has none: go round to its front. |
| 90 | Ivory Citadel portal mechanism missing | The blue portal device to unlock isn't there | one; S/679608596889269491 | open | Needs a save. |
| 91 | Russian voice lines cut off | Lines clipped at start and end; later sounds play late and dialogue lines skip themselves | one; S/563661122262024045 | open | Possibly the streamed VO bank's start / end handling (Wwise); see #62. |
| 92 | Controller not recognised (Steam Input) | A pad Windows sees as an Xbox 360 controller does nothing in game | one; S/569289747256853452 | not fixable from a dll | Fixed by changing the game's Steam Input setting (Properties > Controller). |
| 93 | Game doesn't start at all | Steam shows "running" for a second, nothing opens | several; S/833873623246838495, S/685242271887786364, S/364039785168161994 | not fixable from a dll | Missing Visual C++ 2013 runtime (the exe's MSVCR120); DS2Fix is loaded by the game, so it can't help. |
| 94 | Map icons tiny at 4K | World map icons nearly invisible at 3840x2160 | one; S/3960413699059481584 | partly | DS2Fix's world map zoom; the icon size itself isn't scaled. |
| 95 | Steam Controller trackpads ignored, d-pad ignored in some menus | | one; S/569289424252267282 | open | |
| 96 | Maxed possessed weapon levels up again after drop and pickup | Drop a fully levelled possessed weapon, pick it up, and it can be fed to 5 more levels (repeatable; stats stack) | one; forum report 2015 | fixed | EquippableItem::onPickup set the possessed level counter back to the item level (cap = item level + 5) and kept the gained stats. DS2Fix keeps the levels gained through the pickup (src/fixes/sacrifice.cpp, an in-game check). Weapons over-levelled before keep their stats; their counter allows only the levels it still shows. |
