# DS2Fix changelog

Every change a player would notice, newest first.

How this file is kept:
- Every merge of a `feat` or `fix` change adds a line under **Unreleased**, in the right group.
- At release time **Unreleased** is renamed to the new version, and that section becomes the GitHub release notes
  (plus the install steps). A new, empty **Unreleased** section starts on top.

Where settings live: the **F2** menu in game, or **Mod Settings** in the pause / title menu (same tabs: Graphics,
Controls, Interface, General, Cheats). Each setting is also a line in `DS2Fix.ini`, shown as `[Section] Key`.

## Unreleased

### New features
- **Start in your last save**: General → Startup → **Start in your last save (skip title)** (off by default) goes
  from launch straight into your last save, without the press-any-key screen, the save list and the main menu.
  Hold Shift or Esc while the game starts to get the title screen; with no save to continue the save list stays
  up. `[IntroVideos] SkipTitle`
- **Enemy name and level**: Interface → HUD → **Enemy name** Top shows the name of the enemy you're fighting
  (locked on, or the one you last hit or that hit you) at the top centre of the screen while you play; **Enemy
  level** adds its level while locked on (Game), also while the camera looks at it (Looking), or never (Never, also
  off the lock-on reticle). Bosses keep their health bar. Both Game by default (as the game: name and level only on
  the lock-on reticle). `[HUD] EnemyName`, `EnemyLevel`
- **Vulkan renderer**: F2 → Graphics → Display → **Renderer** (`[Graphics] Renderer`, DirectX9 by default,
  restart): Vulkan draws the game through DXVK 3.2 (Direct3D 9 on Vulkan), which ships in the new `DS2Fix\dxvk`
  folder (extract it with `dinput8.dll`; no game file is replaced). DS2Fix's menus, effects and fixes work the
  same on it. If Vulkan can't start, the game runs on DirectX 9 and `DS2Fix.log` says why. DXVK's own settings:
  `DS2Fix\dxvk\dxvk.conf`.
- **Photo mode**: a "Photo mode" row in the pause menu freezes the game, hides the HUD and gives a free camera
  (mouse / WASD, Q / E up and down, wheel zoom, Z / C roll, pad sticks too), with black and white / sepia filters,
  vignette, depth of field and Death hidden on request; Enter saves a PNG to Pictures\DS2Fix photos, Esc returns to
  the pause menu.
- **Photo mode screenshots in Steam**: every photo mode screenshot is also added to the game's Steam screenshot
  library (F2 → General → Photo mode → **Add photos to Steam**, `[Photo] SteamScreenshots`, on by default).
- **HUD always on screen**: the health, wrath and XP bars, the potion slots and the gilt counter can stay on
  screen instead of fading out when nothing happens (F2 → Interface → HUD, `[HUD] AlwaysShowHealth`,
  `AlwaysShowPotions`, `AlwaysShowGilt`, all off by default). Cutscenes, dialogue and menus still hide them.
- **Pickup guns** (Salvation on Earth and the other guns Death carries in both hands), F2 → Controls → Guns:
  no recoil and a steady aim (always on: the aim circle no longer grows while walking or shooting), **Aim circle
  size** for every aimed gear: Redemption, Deathgrip, Voidwalker and the guns you pick up (`[Gun] AimCircleScale`,
  45%) and hold to drop (always on: a tap of
  the interact key no longer drops the gun, hold it 0.3 s; next to a chest, an item or a lever a tap uses it, as it
  would without the gun; the drop press can't pick the gun right back up; only in gameplay with a gun in hand,
  never in dialogue or menus).
- **Right click leaves a conversation**: in NPC dialogue (the topic choice), the right mouse button goes back
  like the game's Back (E). Right click elsewhere is unchanged.
- **HUD corner**: Interface → HUD layout → **HUD corner** (`[HUDLayout] HealthSide`): Top left (the game's layout),
  Top right (its mirror image, the former Health bars side Right), and new Bottom left / Bottom right: the health
  bars at the bottom with the potion slots above them and the gilt counter beside them, the button prompts and the
  boss health bar at the top, the gear icon at the top left. The minimap stays where it is (with Bottom right the
  health bars sit at the bottom edge left of it). Works with every preset and Custom. Old values Left / Right still work.
- **No gun overheat** cheat: the guns you pick up never overheat (`[Cheats] NoOverheat`, off).
- **Skip the griffon flight** to the Lostlight (test build only until confirmed in game, flag file
  `DS2Fix_ridetest`): Space or Esc jumps the ride ahead along its path to shortly before its end; the landing and
  everything the level does there still happen as usual.

### Bug fixes (game bugs, always on)
- **Possessed weapon level reset**: dropping a fully levelled possessed weapon and picking it up again no longer
  lets it level up 5 more times; it keeps the levels it has (the game reset its level count on pickup). Weapons
  already levelled past the maximum this way keep their stats.
- **Climbing at high frame rates**: Death no longer locks up on climbable walls above 60 FPS (vine walls in the
  Land of the Dead: only a step, then stuck; any wall above ~140 FPS). The game's check for "stuck against
  something" measured the move per frame, so a normal climb looked stuck at high frame rates; it now measures
  per time. The same check for walking and ledges too.
- **Uriel's angel barriers on Earth go down**: if a barrier is still up 10 s after Uriel's barrier scene (or with
  its "barrier down" flag set) while Death is in that room, DS2Fix removes it the way the level script does
  (logged). Before, only reloading the save took it down.
- **BFA achievement unlocks**: once every other achievement is unlocked on Steam, BFA is unlocked too (at start,
  after any unlock, and once a minute). The game counted its own list and could stay one short for good.
- **Smoother on many-core CPUs**: the game started a job thread for every logical processor, and on 16 or more
  they spent their time fighting over one job queue (players worked around it with `start /affinity`). The job
  system now uses at most 8 processors (7 worker threads). The log notes it when it caps.
- **Key bindings kept**: changed keys are saved to `controls.dcon` right after each change or Reset Keys; the
  game saved them only when it was left through its own menu, so Alt+F4 or a crash lost them.
- **GnoMAD: the Gnomad scythe arrives**: when all four gnome statues were found but the Serpent Tome letter came
  empty, DS2Fix gives the scythe to the inventory, which also completes the quest (also on saves where it already
  happened).
- **No soft-lock at the Archon**: a level-up during a cutscene or NPC dialogue (or right at its end) now waits until
  gameplay resumes, then happens as usual (XP kept). Meeting the Archon in Lostlight with an almost full XP bar no
  longer gets the game stuck or crashes it.
- **No hitches from empty controller slots**: with no controller, or after one is unplugged, the game's controller
  checks for the empty slots are answered by DS2Fix and only really re-checked every 2 s (Windows can take
  milliseconds per check of an empty slot). A controller plugged in is noticed right away or within 2 s; connected
  controllers are read as before. `DS2Fix.log` notes which slots have a controller at start and when one connects
  or disconnects.
- **Sound on headphones or two speakers behind a 5.1 / 7.1 device** (#63): when Windows mixes the playback device
  for 5.1 / 7.1 but says only two speakers or ears are there (headphones, headset, speaker setup), the game's sound
  engine now mixes stereo, so dialogue on the centre channel and surround sounds are heard. A device not at 48 kHz
  gets a little more output buffering against crackling. The device and its format are noted in `DS2Fix.log`.
- **Green screen in cutscenes** (#64): at some Windows output formats (e.g. 384 kHz) a cutscene video's own sound
  never starts and the video stays on a green screen with only the subtitles. A video that hasn't moved for 2.5 s
  now plays without its sound instead (logged). 48 kHz in Windows keeps the sound.
- **Light shafts jumping** (#75): the god rays were aimed at the sun's point on screen even with the sun beside or
  behind the camera, where that point flies off and comes back mirrored, so the shafts swung round or pointed the
  wrong way. They now fade out as the sun leaves the view (unchanged while it is on or near the screen).

### Changes
- **Aim higher**: aiming (Redemption, pickup guns, Deathgrip, Voidwalker) looks up to 80 degrees instead of the
  game's 35; past the game's own limit the camera stays put and only the view turns, so it never dips into the ground
  or into Death, and shots go where the reticle points (testing: F2 → Dev → Testing → **Aim higher**).
- **Closing the game after dev mode**: the game no longer crashes on the way out (with a crash report) after the
  dev toolkit's save guard was on.
- **Intro logo skip without a flicker**: no frame of the studio logo videos reaches the screen any more (the first
  one could play for a moment, and each logo drew its first frame), and the screen stays black until the loading
  screen instead of flashing between the skipped logos.
- **Problem reports say where Death is**: `summary.txt` starts with the world, level region, position, nearest
  waypoint / fast travel point, level, traversal gear and equipped items, and the zip has a `DS2Fix_devtest` file that
  takes the dev toolkit to that spot; `DS2Fix.log` gets a `Where:` line on each area change and under a crash or freeze.
- **No aim with Soul Splitter**: while Soul Splitter is selected with the wheel, the aim key does nothing (it aimed
  the gear underneath while the HUD showed Soul Splitter).
- **Soul Splitter by middle click**: Death's movement is held at rest for a moment before the split, so the body
  you leave doesn't keep walking.
- **Gear wheel during lock-on**: with only one target in reach the wheel switches gear (with more targets it still
  switches the target).
- **Item panels**: the special ability explanation under the property rows is readable again (it showed as a few
  rows of small boxes with the rest of the text missing, e.g. on GnoMAD Scythes), in the inventory, shops and the
  other item screens, in the rows' font with its colours.
- **Sacrifice panel**: the carry-over chance line ("10% chance that Bheithir's Fire carries over") sits in the free
  column beside the item's rows, wrapped inside the panel, instead of running onto its bottom edge.
- **Skill descriptions scroll**: a long skill description (e.g. Frenzy) scrolls with the mouse wheel over it, by
  dragging its scroll bar, with Page Up / Page Down and with the right stick; so do the Character page's.
- **Key combos**: a modifier with its own action always waits (tap or 50 ms hold fires it); the Wait / Instant and hold-time settings are gone.
- **Mod Settings page uses the whole screen**: the rows fill the height down to the button bar and flow into up to
  three columns side by side (as many as the screen shows), so most tabs fit without scrolling; a box right of the
  tab icons shows the selected setting's help. Arrow keys / D-pad / mouse wheel move between rows and columns
  (Left / Right on a slider still change its value). The **Camera editor** and **Appearance...** buttons there close
  the menus reliably again (they hold Esc long enough for the game to see it).
- **Pause menu with Photo mode** (eight rows): the frame behind the rows no longer shows a band of its title art
  across Restart and Photo mode; every row sits inside the frame, and each row runs its own action.
- **Export problem report** no longer freezes the game for a few seconds: the zip is written in the background.
- **Frame cost diagnostics** in `DS2Fix.log`: long frames say where the time went (game update, Present / GPU wait,
  frame limiter, DS2Fix's own work, page faults), and a `Perf:` line every minute gives the GPU cost of shadow maps
  and of DS2Fix's own passes.
- **Skipping in-game scenes is always on**, with Space or Esc; its two settings are gone.
- **Cutscene skip**: Uriel's angel barrier scenes on Earth can be skipped again: the skip first puts her at the
  barrier and lets her break it. Also fixes the game's own race where she was too slow and the barrier stayed up.
- **Smooth keyboard movement is always on**; its setting is gone. Aim camera change is off by default.
- **Aim view**: aiming (Redemption, Deathgrip, pickup guns) no longer zooms in; the camera eases a little to the
  right instead, so the aim circle sits beside Death rather than on his head. The `[Camera] AimChange` and
  `AimStrength` settings are gone (also from the camera editor).
- **Jump camera**: jumps, jump attacks, air combos and launchers no longer move the camera up and down: it keeps
  its take-off height and angle until Death lands, following him only sideways. Walking or falling off a ledge
  still follows him down. Always on; the `[Camera] AerialFollow` setting is gone.
- **Jump camera, combos and rolls**: combos that end in a jump attack (attack, attack, jump: flip kick, launchers,
  secondary weapon air specials, uppercuts) are held still from take-off to landing like a slam; rolls and running
  up or down stairs no longer start a hold, a jump up stairs lets go as soon as Death lands on a step, so the camera no longer ends up below the steps or looking steeply up
  at Death; a held camera never strays more than 120 units from the game's own and turns toward Death whenever
  he would leave the picture (a flip kick onto a ledge, a fall far below).
- **New default**: Smooth keyboard movement is on (switch it back in F2, `[Movement] SmoothKeyboard`).
- **Faster loading screens**: the game's loader gets its work done during the 60 FPS loading screen's idle time,
  reloads (after a death, Restart from checkpoint, fast travel back) can come from the Windows file cache, and
  every load is timed in `DS2Fix.log` (`LoadTimes:` lines). In testing a Restart from checkpoint took 2.7 s
  instead of 6.3 s.
  Every loading screen now runs at that 60 FPS cap, so Restart from checkpoint gets the speed-up also with
  the gameplay FPS cap off.
- **Load times in the log** now also show the loader threads' CPU time and where the game's threads waited, and
  no longer count an idle background thread's sleeps as loader time.
- **Unlimited ammo** cheat: only keeps the ammo full now; not overheating is the new **No gun overheat** cheat.
- **Gear switching with the mouse wheel**: scrolling up now steps forward in the inventory's Gear order
  (Redemption, Deathgrip, Soul Splitter, Voidwalker), scrolling down steps back.
- **Skip story recap on load** is now off by default: the narrated "story so far" screen shows again when a
  save loads, as in the game. Turn it on in F2 → General → Startup (`[IntroVideos] SkipRecap`).
- **Collectibles on the world map** show each item's art (the large pickup art where there is one) without a
  badge around it, with a soft dark outline so they read on light and dark parts of the map; art with a square
  background (Lost Relics, Stonebites) sits on a small dark disc instead. Sized like the quest markers and a
  little bigger when zoomed in; items on the same spot are spread apart. Found ones are darker. The legend and the
  dungeon panel show round icons, and for Lost Relics and Stonebites how many were turned in to Ostegoth /
  Blackroot (from their quest). On a map only the items of the floor shown and of rooms already revealed are
  drawn, nothing in the empty area around it.
- **Pause menu and title menu open cleanly**: the pause menu's rows no longer flash for a moment when it opens,
  and the title menu's logo no longer jumps up after sliding in.
- **HUD layout**: a part's size (`[HUDLayout] <Part>Scale`) now keeps it in its corner: it grows or shrinks from the
  point nearest the screen edge (health bars from their top-left, the gear icon from its top-right), and no size or
  X / Y can push a part off screen. The presets keep the potion slots docked under the health bars.

## v0.5.0 (2026-11-30)

### New features

**Mod Settings in the game's own menus**
- A **Mod Settings** row in the pause menu and the title menu opens the game's Options screen with DS2Fix's
  settings (same tabs and sections as the F2 menu, the game's own checkboxes and sliders). L2 / R2 switch tabs on a
  controller. Long tabs scroll with the focus or the mouse wheel and show a scroll bar.

**Restart from checkpoint**
- A **Restart from checkpoint** row in the pause menu, right after Resume. It asks first, then reloads your last
  checkpoint without going through the main menu (for when Death is stuck or fell out of the level). Not shown in
  cutscenes and dialogue.
- The confirmation boxes (this one and the game's own Quit question) are now sized to their text instead of
  leaving a big empty gap.

**Camera options**
- F2 / Mod Settings → Controls → Camera, next to the field of view. Defaults are the game's own behaviour;
  cutscene and dialogue cameras are never changed.
- Distance behind Death (`[Camera] Distance`, 1.0), height (`Height`, 0) and over-the-shoulder side offset
  (`Side`, 0).
- Aim camera: turn off or weaken the zoom when aiming Redemption, Deathgrip, ... (`AimChange`, 1;
  `AimStrength`, 100 %).
- Camera shake strength (`Shake`, 100 %).
- Camera follows aerial attacks (`AerialFollow`, 1): turn off to keep the camera at take-off height during air
  combos and jump attacks; it still follows a fall.
- Auto-centering uses the game's own Camera Autocenter option (Options → Game), which now also covers the
  wall-climbing camera (it ignored the option before).

**Camera editor**
- Tune FOV, distance, height, side offset, aim camera and shake while watching the game: **Camera editor** at the
  top of Controls → Camera, or a key of your own (`[Camera] EditorKey`, none by default). The menus close, a small
  panel shows the values; right-drag orbits the view round Death, F freezes the world, H shows the HUD. Enter
  saves, Esc puts the old values back.

**Graphics presets**
- One setting at the top of the Graphics tab: Original / Low / Medium / High / Ultra / Ultra+
  (`[Graphics] Preset`, Medium). It sets draw distance, stable lighting, shadow resolution, the game's SSAO,
  DS2Fix's ambient occlusion, sharpening, god rays and heat haze together. Original is the game's own rendering;
  change one of those yourself and it shows Custom.

**Draw distance**
- Pushes pop-in, fading scenery and low-detail models further away (`[Graphics] DrawDistance`, 1.0, up to 3.0).
  The game has no such option.

**Stable lighting**
- The game dims lights depending on where the camera points, so cliffs and walls flick between lit and dark as
  you turn. This keeps every light steady (`[Lighting] StableLights`, **on** by default).

**Shadow resolution**
- Size of the real-time shadow maps (`[Shadows] Resolution`, 4096; Game / 2048 / 4096 / 8192). 8192 is sharper
  and needs a card with 8 GB or more. Applies after a restart.

**Post effects**
- Graphics tab, `[PostFX]`: film grain (`FilmGrain`, 0 = off), DS2Fix's own sharpening (`Sharpen`, 0 = off),
  depth of field strength (`DepthOfField`, 1.0), bloom strength (`Bloom`, 1.0), and on / off for colour grading
  (`ColorGrading`), god rays (`GodRays`) and heat haze (`HeatHaze`), all on by default. Defaults keep the
  game's look.

**Ambient occlusion**
- DS2Fix's own soft shading in creases, corners and where objects meet the ground (`[PostFX] AmbientOcclusion`,
  0 = off; 30-60 looks natural). Bright pixels such as flames and lamps are left alone.
- An override for the game's own SSAO switch (`[Graphics] GameSSAO`, Game / On / Off; default Game), so the
  presets can use one or the other.

**Video resolution in borderless mode, changed live**
- The game now renders at the Video Resolution you pick in its options while borderless; a resolution other than
  the monitor's is scaled to fill the screen with its shape kept (black bars if needed), and the mouse follows.
- Changing the resolution in Options → Video applies right away, no restart.

**Fullscreen and VSync changed live**
- Fullscreen and VSync in Options → Video apply right away, no restart (no "restart required" note). With
  `[Borderless] Enabled` (default) Fullscreen picks the window: on, the borderless window covering the screen; off, a
  normal framed window at the Video Resolution, centred. With Borderless off it switches between the game's
  exclusive fullscreen and a window.

**Keep running in the background**
- The game keeps running when you Alt-Tab to another window (minimized it still nearly pauses, as before).
  While another window is active no key, click or controller input reaches the game, and the Windows key works.

**Key bindings**
- Choosing a key another action already uses warns you; pressing the same key again swaps the two actions' keys.
- The skill, potion and gear rows show their icons.
- **Key combos**: hold Shift, Ctrl or Alt while binding to get a combo such as Shift + 1. If the modifier has an
  action of its own, choose per modifier when it fires (Controls → Key combos; `[KeyCombos] ShiftAction`,
  `CtrlAction`, `AltAction`, Wait by default; `WaitHoldMs`, 200).
- Reset Keys asks first (Space confirms, Esc cancels).

**Clickable button prompts**
- The prompts along the bottom of the menus (Space Accept, Esc Back, Tab More Info, ...) can be clicked with the
  mouse, in every menu that shows them, the world map included. Always on.

**Smooth keyboard movement**
- With W A S D, Death's direction turns smoothly towards the keys instead of snapping in 45 / 90 degree steps.
  Controls → Movement (`[Movement] SmoothKeyboard`, off by default). The controller is not affected.

**Skip in-game scenes**
- The short scripted scenes the game gives no skip for (camera pans to doors, Karn walking, boss intros, ...)
  can be skipped like real cutscenes: any key shows the game's Skip prompt, a second press skips. Space or Esc
  skips at once; that press never reaches the game, so Esc doesn't also open the pause menu. The scene's script
  still finishes (doors open, enemies spawn, flags are saved). `[CutsceneSkip] Enabled` (1), `Key` (Space).
- Scenes whose level script runs timed steps alongside them (e.g. a boss summoning helpers a few seconds in) are
  only skipped once those steps have run, so the fight isn't broken.

**Bigger inventory**
- Each gear category holds 42 items instead of 21. The grid shows all 42 slots and scrolls (mouse wheel, keys,
  scroll bar right of the grid). Always on. The save stays loadable without DS2Fix.

**Armor and weapon looks**
- Wear the look of another armor set or weapon while keeping the equipped item's stats. Per slot: shoulders,
  chest, gloves, boots, primary and secondary weapon.
- **Appearance...** (Interface → Appearance) or **All looks** in the inventory's item popup opens a look catalog
  right in the inventory grid, with item icons and Death shown next to it; pick a look and it's applied and
  saved. **Offer every look** lists every set and weapon in the game, not only the ones you own.
- In the item popup, **Use this look** on an item you aren't wearing, **Default look** on the equipped one.
- `[Appearance] Shoulders`, `Chest`, `Gloves`, `Boots`, `Primary`, `Secondary` (Default), `AnyLook` (0).

**Collectibles on the world map**
- Book of the Dead pages, Lost Relics, Stonebites, gnome statues, chests and Boatman coins shown on the world map
  with their own icons; a dungeon's are listed (found / total) when you point at it. Ones you already have are
  dimmed. Legend bottom left. `[Collectibles] Pages`, `Relics`, `Stonebites`, `Gnomes`, `Chests`, `Coins` (all 1),
  `Collected` (Dim / Hide / Show; Dim).

**HUD layout presets**
- Interface → HUD layout: Original / Compact / Centered (ultrawide) / Large / Custom (`[HUDLayout] Preset`,
  Original). Worked out for your resolution and screen shape; moving a part yourself switches to Custom.

**HUD: Soul Splitter prompt**
- The "Switch Forms" prompt shown while split can be hidden (`[HUD] HideSplitterPrompt`, 0); it sits under the
  gear icon and moves with it.

**Save backups**
- Before the game overwrites a save slot, the old file is copied to `Documents\My Games\Darksiders2\DS2Fix backups`
  (named with slot, date, time and Death's level; not synced by Steam Cloud). General → Saves:
  `[SaveBackup] Enabled` (1), `Keep` (20 per slot). docs/features.md explains how to restore one.

**Special abilities explained**
- Item panels and More Info now explain what an item's special ability does (Bheithir's Fire, Midas Touch, ...).
  Equipped items show a small "E" in the grid, the wheel scrolls More Info, and the useless red "0" comparison rows
  are gone.
- Also in shops and the other item screens, coloured like the game's UI, and "Scales with Death's level" on items
  that keep levelling with you (Chaos Fang, Mortis, Abyssal set, ...).

**Possessed weapons: special abilities carry over**
- Sacrificing a weapon with a special ability to a possessed weapon has a small chance to pass the ability on,
  up to 4 per weapon. The sacrifice panel shows the chance or why it can't. Weapons with special abilities
  (legendaries) now appear in the sacrifice list. General → Possessed weapons: `[Sacrifice] Enabled` (1),
  `Chance` (10 %).

**Enemy randomizer**
- Off by default. Regular enemies spawn as another regular type of the same size that the area already uses;
  bosses, NPCs and story enemies never change. General → Enemy randomizer: `[Randomizer] Enabled` (0),
  `Stable` (1, same swaps every load), `Seed` (1).

**Enemy level scaling**
- Off by default. Enemies below your level are raised to it (or a few levels below) when they spawn; never
  lowered. General → Enemy level scaling: `[LevelScaling] Enabled` (0), `Mode` (Match / Below; Match),
  `LevelsBelow` (2), `Bosses` (0).

**Sound voice limit**
- Let more sounds play at once in busy fights (`[Audio] VoiceLimit`, 256; Game / 256 / 512). See also the sound
  fix below.

**Cheats**
- Off by default, Cheats tab. Nothing works until **Enable cheats** (`[Cheats] Enabled`, 0) is on.
- Toggles: god mode (`GodMode`), infinite wrath (`InfiniteWrath`), infinite potions (`InfinitePotions`), one-hit
  kills (`OneHitKills`), unlimited horse stamina (`UnlimitedHorseStamina`), unlimited ammo and no overheat for
  Redemption (`UnlimitedAmmo`); all 0.
- One-hit kills on bosses (`OneHitKillsBosses`, 0), XP and gilt multipliers
  (`XpMultiplier`, `GiltMultiplier`, 1.0).
- Buttons: add gilt, add a skill point, level up, max level, add 20 Boatman Coins, and "collect all" per
  collectible (Book of the Dead, Lost Relics, Stonebites, gnome statues, maze scrolls). Book of the Dead finishes
  the quest steps properly. Lost Relics and Stonebites skip pieces already turned in.
- Cheats change your save (gilt, XP, levels and items stay).

**Problem reports**
- F2 / Mod Settings → General → Stability → **Export problem report** puts `DS2Fix_report_<date>_<time>.zip` on
  your Desktop (a box at the top of the screen says where): a `summary.txt` to read first, DS2Fix's logs, the newest
  crash and freeze dumps, `DS2Fix.ini` and the game's options file. Your user name, computer name and Steam id are
  removed from the text files; save games are never included. Send that zip when something goes wrong.
- The text files in the zip open correctly in Notepad (UTF-8 with a byte order mark; Windows' own crash records no
  longer show as Chinese characters), and `summary.txt` lists each dump with its date and the session that wrote it
  (or says its log is no longer kept). The status next to the button wraps inside the menu, and long setting
  tooltips wrap instead of running off the screen.
- `DS2Fix.log` now keeps the last 5 game sessions (`DS2Fix.1.log` is the one before), so a crash is still there
  after a restart; crash dumps are named with date and time (`DS2Fix_crash_<date>_<time>.dmp`, newest 5 kept).
- The log starts with a header (DS2Fix version, game build, Windows, CPU, RAM, GPU and driver, monitors, the game's
  resolution, settings you changed), and adds a health line every minute (frame rate, stutters, memory), a list of
  overlays loaded into the game, and the session's warnings and errors when the game closes.
- Freezes: when the game stops drawing frames for 10 seconds while its window is active, DS2Fix logs where it is
  stuck and saves a `DS2Fix_hang_<date>_<time>.dmp`.
- `[Debug] VerboseLog` (0): extra detail in the log, only when asked for.

### Bug fixes (game bugs, always on)

**Stutter at high frame rates**
- Above about 100 FPS the game let background loading stretch frames to ~20 ms while streaming the world. Now
  limited to a normal frame's time. With an FPS cap, a slow frame no longer causes a burst of instant frames.

**HUD crash in long fights**
- The HUD ran out of its fixed memory in long fights with many damage numbers (also with short numbers, e.g.
  Necromancer summons). DS2Fix gives it more memory and limits how fast new damage numbers appear.

**The Foundry: Karn won't take the second heartstone**
- When the stone has lain on the ground for 30 s, Karn is asked again and picks it up.

**Stuck enemies keep an arena locked**
- An enemy a locked fight waits for that is stuck out of reach (e.g. behind a wall over lava) is brought back
  onto the arena after a while. Nothing is killed.

**The Bloodless: kills by summons don't count**
- A Bloodless killed by Death's ghouls or crows now counts for the quest.

**The Drenchfort: missing push ball**
- A Drenchfort ball that fell out of its room is put back on its statue, so the first puzzle can be solved.

**Game starts at the wrong resolution**
- The game read its saved Video Resolution only after creating its window, so it always started at the desktop
  size. It now starts at the resolution you chose.

**V-sync and Fullscreen options ignored at startup**
- Like the resolution, the game read its saved Fullscreen and VSync options only after creating its device: it
  always started with V-sync off (and fullscreen), whatever the options said. It now starts with your options.

**Menu clicks off in a window**
- After switching Fullscreen off (Options → Video), every menu read the mouse a bit to the right and too low (by the
  window's frame and title bar), so clicks landed on the wrong row. The game kept treating the pointer as
  fullscreen until a restart. Menus now follow the pointer in a window, fullscreen and on any monitor.

**Shadows popping at wide FOV**
- With a wider field of view, distant shadows appeared and disappeared as the camera turned (black patches).
  The sun shadows now cover the whole wider view. (One reported courtyard spot not re-checked yet.)

**Missing sounds**
- The game gives its sound engine half the memory it normally uses, so rolls and other effects could go silent.
  DS2Fix gives it more. Refused or cut sounds are noted in `DS2Fix.log`.

**Mouse pointer disappearing**
- The pointer no longer vanishes from the game's menus after the F2 menu was open, and stays visible over the
  game while another window is active.

**Camera on lifts and elevators**
- The camera now rides along with lifts instead of drifting far above or below Death.
- Height and side offset are no longer applied to rail cameras (elevator rides).

**Gear switching** (from v0.3.0)
- No more crash when scrolling in Vulgrim's shop: gear switches only in real gameplay.
- The wheel offers exactly the gear the Tab radial shows.
- No gear switching while riding Despair (Redemption sometimes didn't shoot).
- A Deathgrip target in reach wins over a selected Soul Splitter.
- With Soul Splitter selected, middle click still throws a held bomb or uses whatever Death is holding.
- In lock-on, the wheel switches the target again instead of the gear.

**World map** (from v0.3.0 / v0.4.0)
- Clicks and the wheel on the open quest list stay on the list.
- Smooth panning and click glide at high frame rates.

### Improvements / changes

- **F2 menu** has five tabs (Graphics, Controls, Interface, General, Cheats) with section headings, and colour
  swatches for colour choices.
- **Pause menu frame** fits however many rows the game shows.
- **Title menu** moves up a little to fit the Mod Settings row.
- **Mouse wheel gear switching is always on** (its setting is gone, see Removed).
- **Menu scrolling** now also covers the Character page description, the inventory's More Info text
  and the possessed weapon sacrifice list. Off in the inventory item grid itself, where the wheel scrolls the grid.
- **Waypoint**: a Waypoint row in the map legend with its icon, same colour on the world map and minimap.
- **HUD**: health, souls and the top-right icon move as whole boxes without being cut off; the gun ammo pips and
  overheat meter follow the gear icon. The top-right part is now called **Gear**, the "souls" part **gilt and XP
  pop-ups**.
- **New defaults that change the picture**: stable lighting is on and the shadow maps are 4096 (the game's best);
  the graphics preset starts at Medium. Pick **Original** for the game's own rendering.

### Removed

- `[Gear] ScrollWheel`: the mouse wheel always switches gear now.

### For testers

Settings that existed only in test builds after v0.4.0 and are gone again: `[Movement] TurnSpeed` (fixed turn
speed now), `[Inventory] SlotsPerCategory` (fixed 42), DS2Fix's own camera auto-centering switch (the game's
option is used), the "no potion cooldown" cheat, the +5 skill points and 10,000 gilt buttons, and the Preview look
/ Keep look rows in the inventory popup. Delete those lines from an old test `DS2Fix.ini` or leave them; they are
ignored. The `DS2Fix_*test` flag files are developer probes, not features.

## v0.4.0

**Map waypoints**
- Right click on the world map places a waypoint; right click it again to remove it, or elsewhere to move it.
- It shows on the full map and on the minimap. When it's out of range it sits on the minimap's ring, pointing the
  way, like the quest markers.
- Colour is selectable: F2 menu → World Map → Waypoint colour (or `[Waypoint] Color` in the ini). Red by default.

**Menu scrolling**
- In the game's menus (options, key bindings, quests, ...), the mouse wheel and **W / S** move up and down the
  lists, instead of dragging the scroll bar. The right stick does the same on a controller.

**Skip the story recap**
- The narrated "story so far" screen shown every time a save loads is skipped; you get the normal loading screen
  instead. Own option: F2 menu → "Skip story recap on load" (`[IntroVideos] SkipRecap`), on by default.

**Changes**
- Cutscenes always keep their original framing; the "Keep cutscene framing" FOV setting is gone.

## v0.3.0

**World map**
- Zoom with the mouse wheel (scroll down = zoom out, up = zoom in).
- Move around with **W A S D** or the arrow keys. The selection follows, so location names show as you pan.
- Click a spot to move the selection there.
- **Double-click** a fast-travel point to travel there (same as Enter).
- Always on. The old Page Up / Page Down / Home zoom keys and the `[WorldMap]` settings are gone.

**Gear switching**
- Scroll the mouse wheel during gameplay to step through your gear (the item middle click uses), in a loop. The
  top-right HUD icon follows.
- Soul Splitter is included: when it's selected, middle click splits, and pressing it again rejoins. It stays
  selected while you're split.
- Controller: the next / previous gear buttons are configurable (`[Gear] ControllerNext` / `ControllerPrev`, also
  in the F2 menu under Controls). Default D-pad right / left.

**Fixes**
- The controller hook never installed (the game imports XInput by number), so controller features did nothing.
  Fixed.

## v0.2.0

- **Radial menu (Tab) works properly with the mouse.** The skills and items wheel now follows your mouse freely,
  like Witcher 3's wheel, instead of jumping from item to item. Small wobbles don't change the selection. Gamepad
  works as before.
- **Scroll wheel in the radial menu** steps to the next (scroll down, clockwise) or previous usable item.
- **Tab closes the radial menu** again (before, only Esc did).

## v0.1.2

- **The damage numbers crash fix is always on.** It only steps in when the game is about to crash, so it is no
  longer a setting (`[DamageNumbers]` is gone from the ini and the F2 menu).
- **Cleaner `DS2Fix.ini`**: developer test switches removed, the header explains the F2 menu, and key names are
  listed once at the top. Old keys in your existing ini are simply ignored, but replacing it with the new one is
  recommended (re-apply your values, or set them in the F2 menu).
- **README** reorganized: install and settings first, plain descriptions of every fix.

## v0.1.1

**Fixed**
- **Crash with very high damage while the damage display is on.** Every digit of a damage number is its own
  little animation, and the HUD only has a fixed amount of memory for them. With huge damage (10+ digit numbers),
  a few hits filled it and the game crashed. DS2Fix now shows fewer numbers at once while they're that long (up to
  5-digit damage nothing changes). Damage too large for the game to count now shows as 2147483647 instead of a
  garbled number. Reproduced and confirmed fixed in game.
- **Crash log**: the crash dump (`DS2Fix_crash.dmp`) is now written for real game crashes; before, the game's own
  crash handling prevented it.

**Changed**
- **Intro logo videos** is now a simple on/off switch: `[IntroVideos] Skip = 1` (on by default). The old `Mode`
  and `SkipKey` settings are gone.

## v0.1.0

First release of DS2Fix, quality-of-life fixes for **Darksiders II Deathinitive Edition** (Steam). Nothing in the
game folder is modified; everything is patched in memory.

- **Loading / menu freeze at high FPS**: loading screens and pause menus are held at 60 FPS, so the game no longer
  hangs there. Gameplay stays uncapped, or set your own cap (e.g. 90) with `MaxFps`.
- **World map zoom**: the full map can now be zoomed out, which matters at 1440p and above. Hold **Page Down /
  Page Up** on the map, **Home** resets. The zoom is remembered.
- **Borderless fullscreen**: instant Alt-Tab, overlays work, no exclusive fullscreen.
- **Field of view**: widen the cramped gameplay camera. Cutscenes keep their original framing.
- **HUD**: hide the whole HUD (toggle key **H**) or individual parts (minimap, prompts, boss health, combo, souls,
  reticle). Move and resize the health bars, potions, top-right icon, boss health, prompts and souls counter.
- **Skip intro logos**: straight to the title screen.
- **In-game settings menu (F2)**: every setting, with most changes applied live and saved to `DS2Fix.ini`.
- **Damage-numbers crash guard + crash log**: guards a likely crash with the damage display turned on, and writes
  a log and dump if the game does crash.
