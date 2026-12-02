# DS2Fix

Fixes and quality-of-life improvements for **Darksiders II Deathinitive Edition** (Steam, 64-bit): crash and freeze
fixes, proper high-refresh and widescreen behaviour, graphics and camera options, a better world map and inventory,
and a settings menu inside the game. DS2Fix patches the game in memory while it runs; no game files are modified.

## Install

1. Download `DS2Fix.zip` from the [Releases](https://github.com/Salijoghli/DS2Fix/releases) page.
2. Extract `dinput8.dll`, `DS2Fix.ini` and the `DS2Fix` folder next to `Darksiders2.exe` (Steam: right-click the
   game, Manage, Browse local files).
3. Start the game.

To update, replace `dinput8.dll` and keep your `DS2Fix.ini`; new settings are added with their defaults. To uninstall,
delete `dinput8.dll`, `DS2Fix.ini` and the `DS2Fix` folder.

## Features

**Fixes for game bugs and crashes**
- No more freeze in loading screens and menus on high-refresh monitors, and less streaming stutter
- Faster loading screens, and every load timed in the log
- No hitches from empty controller slots (no controller, or one unplugged)
- Smoother on CPUs with many cores (the game no longer starts a job thread per core)
- Climbing no longer locks up at high frame rates
- Sound on headphones behind a 5.1 / 7.1 device, cutscenes stuck on a green screen, light shafts that jump
- Fixes the crash with very high damage numbers, and the game running out of interface memory
- Missing sound effects in busy moments
- Known quest bugs: The Foundry's second and third heartstone, The Bloodless kill credit, the Drenchfort
  push ball, the Abyssal Forge's stuck balls, enemies that get stuck in arena fights, the Archon level-up soft-lock,
  Uriel's barriers on Earth, the GnoMAD scythe
- Known quest bugs: The Foundry's second heartstone, The Bloodless kill credit, the Drenchfort
  push ball, enemies that get stuck in arena fights, the Archon level-up soft-lock, Uriel's barriers on Earth,
  the GnoMAD scythe, the Phasewalker after Lilith, the Guardian scene that never ends, the invisible menu after
  opening two at once
- Possessed weapons keep their levels when dropped, BFA unlocks, key bindings are saved at once
- Crash and freeze logs, with a one-click problem report

**Display and graphics**
- Borderless fullscreen, wider field of view, more draw distance, stable lighting, shadow resolution
- Graphics presets, ambient occlusion, film grain and other post effects
- Optional Vulkan renderer (DXVK, included)
- The game keeps running when you Alt-Tab away

**Camera and controls**
- Camera options with a live camera editor
- A steady jump camera, and aiming up to 80 degrees
- Optional: no black bars when locked on or in cutscenes
- Photo mode from the pause menu: free camera, filters, PNG screenshots
- Free-moving radial menu with the mouse, smooth keyboard movement, gear switching with the mouse wheel
- Mouse pointer and key binding fixes
- Pickup guns (Salvation on Earth): no recoil, a small steady aim circle, hold the key to drop

**Interface and menus**
- Hide parts of the HUD, choose a HUD layout and corner
- Keep the health bars, potions and gilt on screen instead of fading out
- Optional: the boss's name at the top of the screen
- Scrolling and clickable button prompts in menus, explanations for special abilities, scrolling skill descriptions
- Right click leaves NPC conversations
- A Mod Settings page in the pause and title menu
- Restart from checkpoint in the pause menu
- Skip intro videos and short in-game scenes
- Start straight in your last save, without the title screens

**Inventory and appearance**
- Gear categories hold 42 items instead of 21
- No "Random Item" popup for shop items that are always the same (Legacy Artifact)
- Wear the look of another armor set or weapon while keeping the stats of the equipped one
- Sacrificed weapons can pass their special abilities to a possessed weapon, and legendary weapons can now be
  sacrificed too (the game didn't allow it), after the game's own "are you sure" question

**World map**
- Zoom, pan, set waypoints, and see collectibles (pages, relics, stonebites and more)
- Minimap icons stay on the minimap on ultrawide screens (21:9, 32:9)

**Saves**
- Automatic backups before the game overwrites a save, with a way to restore one

**Optional extras (off by default)**
- Cheats, an enemy randomizer and enemy level scaling

Full feature list and details: [docs/features.md](docs/features.md)

## Settings

Press **F2** in the game for the DS2Fix menu, or choose **Mod Settings** in the pause or title menu. Changes are saved to
`DS2Fix.ini` at once and most apply right away; settings marked *(restart)* apply the next time the game starts. You can
also edit `DS2Fix.ini` with a text editor while the game is closed; each setting is explained there.

## Reporting a problem

Press **F2** → **General** → **Stability** → **Export problem report**, then send the zip it puts on your Desktop with
a few words about what happened and when. If the game crashed, start it once more and export then; the logs of the last
5 sessions are included. Save games are not, and your user and computer name are blanked out.

## Building it yourself

1. Install [Visual Studio 2022 Build Tools](https://visualstudio.microsoft.com/visual-cpp-build-tools/) with the
   **Desktop development with C++** workload (it includes CMake and Ninja), and [Git](https://git-scm.com/).
2. Get the source: `git clone https://github.com/Salijoghli/DS2Fix.git`
3. In the `DS2Fix` folder run `build.bat`. Libraries are downloaded automatically on the first build. The game is found
   in your Steam libraries; if it is somewhere else, give its path: `build.bat "E:\Games\Darksiders2.exe"`.
4. The result is `build\dinput8.dll`; copy it and `DS2Fix.ini` next to `Darksiders2.exe`.

The build also runs the unit tests and checks that every patch still finds its place in your game's exe. Details:
[docs/development.md](docs/development.md#build).

## More

- Full feature list and details: [docs/features.md](docs/features.md)
- What changed: [CHANGELOG.md](CHANGELOG.md)
- For developers (build, tests, how the fixes work): [docs/development.md](docs/development.md)
