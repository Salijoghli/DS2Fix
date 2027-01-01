# DS2Fix

Fixes and quality-of-life improvements for **Darksiders II Deathinitive Edition** (Steam, 64-bit): crash and freeze
fixes, proper high-refresh and widescreen behaviour, graphics and camera options, a better world map and inventory,
and a settings menu inside the game. DS2Fix patches the game in memory while it runs; no game files are modified.

![Ultrawide gameplay at 21:9 with the wider field of view](images/ultrawide.jpg)

*21:9 with the wider field of view. 16:9 works the same way.*

## Screenshots

![The same spot with the game's field of view and with DS2Fix's](images/fov.jpg)

| | |
|---|---|
| ![Mod Settings page](images/mod-settings.jpg) | ![Photo mode](images/photo-mode.jpg) |
| ![World map](images/world-map.jpg) | ![Item panel](images/item-panel.jpg) |
| ![Random enemies: an ice skeleton in the Forge Lands](images/random-enemies.jpg) | ![More enemies: a crowd of random ones](images/more-enemies.jpg) |
| ![War hunting Death in the open world](images/war-hunts.jpg) | ![Boss rematch list](images/boss-rematch.jpg) |
| ![Possessed armor in the inventory](images/possessed-armor.jpg) | ![Look sets in the bar of the inventory](images/look-sets.jpg) |
| ![The map's list says where missing collectibles are](images/map-hints.jpg) | ![Blackroot's stones with the list of combinations](images/blackroot-stones.jpg)<br>The letters on the stones are a setting: **Letters on stones** |
| ![Directions in the Soul Arbiter's Maze book](images/maze-directions.jpg) | ![The gear icon and the four gears the mouse wheel steps through](images/gear-wheel.jpg) |
| ![The world map with the mouse: right-click sets a waypoint, double-click travels](images/map-mouse.jpg) | ![The inventory with the mouse: click the bar, scroll with the wheel, drag Death to turn him](images/menu-mouse.jpg) |
| ![Scrolling with the mouse wheel in the inventory, a description, the skills and the stats](images/scrolling.jpg) | ![A Lost Relic in Ostegoth's shop](images/ostegoth-relic.jpg) |
| ![Camera editor](images/camera-editor.jpg) | ![Salvation on Earth](images/salvation.jpg) |

<details>
<summary>More screenshots</summary>

| | |
|---|---|
| ![Aiming Redemption](images/aiming.jpg) | ![Pause menu](images/pause-menu.jpg) |
| ![Key combos on the Key Bindings screen](images/key-combos.jpg) | ![An item marked as junk](images/junk.jpg) |
| ![PlayStation buttons in the inventory](images/playstation-buttons.jpg) | |

</details>

<details>
<summary>The other Mod Settings tabs</summary>

| | |
|---|---|
| ![Camera tab](images/settings-camera.jpg) | ![Controller tab](images/settings-controller.jpg) |
| ![Interface tab](images/settings-interface.jpg) | ![General tab](images/settings-general.jpg) |
| ![Accessibility tab](images/accessibility.jpg) | ![Accessibility tab, lower part](images/settings-accessibility-2.jpg) |
| ![Cheats tab](images/settings-cheats.jpg) | |

</details>

## Install

1. Download `DS2Fix.zip` from [Nexus Mods](https://www.nexusmods.com/darksiders2deathinitiveedition/mods/74) or from
   the [Releases](https://github.com/Salijoghli/DS2Fix/releases) page here.
2. Extract `dinput8.dll`, `DS2Fix.ini` and the `DS2Fix` folder next to `Darksiders2.exe` (Steam: right-click the
   game, Manage, Browse local files).
3. Start the game.

DS2Fix supports the default Steam version; beta branches such as publicbeta are not supported.

**Linux / Steam Deck** (reported by a player on Arch Linux with the default Proton and GE-Proton 11.16; not tested by me):
set the Steam launch option `WINEDLLOVERRIDES="dinput8=n,b" %command%`

To update, replace `dinput8.dll` and the `DS2Fix` folder and keep your `DS2Fix.ini`; new settings use their defaults.
To uninstall, delete `dinput8.dll`, `DS2Fix.ini` and the `DS2Fix` folder.

## Features

**Fixes for game bugs and crashes**
- No more freeze in loading screens and menus on high-refresh monitors, and less streaming stutter
- No freeze at startup, also when the game starts in the background; faster loading screens
- Fixes the crash with very high damage numbers, and the game running out of interface memory
- Missing sound effects in busy moments, and a freeze when the sound device changes
- Known quest bugs: The Foundry's second heartstone, the crash after meeting the Archon, enemies
  that get stuck in arena fights, scenes that never end, a menu left invisible while holding the controls
- Ultrawide screens: the pause menu, pop-ups, menu backgrounds, minimap markers and ammo are where they belong
- No dark strip at the right edge of the picture, and lights stay on after a resolution change
- A rare crash when closing the game or leaving an area, errors after the end credits
- Crash and freeze logs, with a one-click problem report

**Display and graphics**
- Borderless fullscreen, wider field of view, more draw distance, stable lighting, shadow resolution
- Graphics presets, ambient occlusion, film grain and other post effects; bloom above 1 keeps lava coloured
- No black bars when locked on or in cutscenes
- Vulkan renderer (DXVK, included) by default; DirectX 9 is still a choice
- The game keeps running when you Alt-Tab away
- Less heat: the frame cap waits without spinning the CPU, and the paused game runs at 30 FPS behind a still picture

**Camera and controls**
- Camera options with a live camera editor; the camera stands still behind the pause menu
- Camera turn speed for controller and mouse, from half to three times the game's
- Aiming up to 80 degrees, beside Death instead of zoomed in, with a small fixed aim circle; also from Despair
- Photo mode from the pause menu: free camera, filters, PNG screenshots, hide all of Death
- Free-moving radial menu with the mouse, smooth keyboard movement, gear switching with the mouse wheel
- Soul Splitter with the wheel: middle click splits, carried objects still get the middle click, a Tab-wheel pick
  ends it, it comes back after riding Despair; the gear icon and ammo pips stay steady
- Key combos: bind Shift, Ctrl or Alt + a key or mouse button (e.g. Shift + 1, Shift + Mouse 4) on the Key Bindings
  screen; picking a key that is already taken swaps the two actions. Alt-Tab and the Windows key never trigger DS2Fix
  keys
- Controller tab in Mod Settings: each action's controller button shown as an icon
- PlayStation buttons everywhere in the game
- Pickup guns (Salvation on Earth): no recoil, steady aim, every attack works on a Soul Splitter body

**Interface and menus**
- One row per HUD part (Auto, Always shown, Hidden), a HUD layout and corner; H keeps the whole HUD hidden
- Optional: gear icon and minimap only in fights
- Optional: the boss's name at the top of the screen
- Item panels explain every special ability of an item and say when it scales with Death's level
- Menu scrolling (skill tree and descriptions too) and clickable button prompts
- Right click leaves NPC conversations
- A Mod Settings page in the pause and title menu, with a tooltip under every row
- Restart from checkpoint in the pause menu
- Skip intro videos (no logo flicker) and short in-game scenes: Space or a left click (Esc pauses); skipping and
  the Skip prompt can be switched off, and the prompt moves off the subtitles
- Start straight in your last save, without the title screens

**Inventory and shops**
- Gear categories hold 42 items instead of 21
- **Possessed armor**: shoulders, chest pieces, gloves and boots can drop possessed and level up, like weapons
- **Look sets**: save what Death wears as one of five sets and switch between them; items and stats stay as they are
- Name a fully upgraded possessed item (Change Name, as on console)
- **Junk**: mark items as junk and sell them all at once, in the inventory or at a merchant's
- Five finished weapons the game never hands out can come out of chests
- Sacrificed weapons can pass a special ability to a possessed weapon; legendaries can be sacrificed too
- Shops: the "Random Item" popup only for boxes that roll their item; merchant lists scroll after a Buy / Sell question
- Blackroot shows what your stones give, and Ostegoth what a Lost Relic brings, before you trade
- Shops: the key boxes beside the Buy / Sell tabs and the item categories show their keys (Q / E, A / D)

**Accessibility**
- Colour-blind filter, letters on Blackroot's stones, a centre dot, flash reduction
- Larger subtitles with a background box and speaker names; larger menu text
- Sound captions, mono audio, menu narration
- Hold or skip button mashing, lock-on toggle, auto-run

**World map, saves and extras**
- Zoom, pan, set waypoints, and see collectibles (pages, relics, stonebites and more) that stay put when zooming;
  optional hints say in which area the missing ones are
- Automatic backups before the game overwrites a save, with a way to restore one
- New Game Plus again after finishing a New Game Plus run, harder from the third run on
- A summary of your run after the credits: time, deaths, kills, best combo
- The Soul Arbiter's Maze: its book shows the way to every scroll you found
- **Boss rematch**: fight any of 31 bosses again from the menu, against your own best time
- **War hunts you** in the open world (off by default)
- **Random enemies**, now and then a boss among them; up to three times as many enemies; enemies that keep up with your
  level (all off by default)
- [Cheats](#cheats), off by default

## Cheats

All of them are off until you switch on **Mod Settings** → **Cheats** → **Enable cheats**:
- God mode, infinite wrath, Reaper energy and potions, unlimited ammo, no gun overheat, unlimited horse stamina
- One-hit kills, with a switch of its own for bosses
- XP and gilt multipliers; buttons for gilt, skill points, levels and Boatman Coins
- Buttons for missing collectibles: Book of the Dead pages, Lost Relics, Stonebites, gnomes, maze scrolls

Gilt, levels, items and collectibles you get this way **stay in your save** when you switch cheats off. DS2Fix backs up a
save before the game overwrites it. All details: [docs/features.md](docs/features.md#cheats).

## Performance

### Higher, steadier frame rate

By default DS2Fix runs the game on **Vulkan** (through DXVK) instead of its own DirectX 9. In my tests that was 6 to
20 % faster on average, and the slowest moments (1 % lows) ran at about twice the frame rate or more, which is what you
feel as less stutter:

| Place | DirectX 9: average / 1 % low | Vulkan: average / 1 % low |
|---|---|---|
| Cave, Kingdom of the Dead | 167 / 58 FPS | **191 / 122 FPS** |
| Lava cave, Forge Lands | 115 / 39 FPS | **138 / 93 FPS** |
| Tri-Stone | 84 / 30 FPS | **93 / 65 FPS** |
| Forest, Forge Lands | 81 / 33 FPS | **89 / 61 FPS** |
| Crag, Forge Lands | 106 / 38 FPS | **113 / 78 FPS** |
| Tree of Death | 89 / 25 FPS | **99 / 73 FPS** |

*DS2Fix running in both, no frame cap, 2560x1440, GeForce RTX 4050 Laptop. Other PCs will differ.*

What else helps:
- **High-refresh monitors:** above about 100 FPS the game lets background loading stretch a frame to 20 ms. DS2Fix keeps
  that work within a normal frame.
- **CPUs with 16 or more threads:** the game's worker threads fight over one queue. DS2Fix limits them to 8 processors.
- **Weaker graphics cards:** **Render scale** (off by default) draws the 3D picture smaller and scales it up with AMD FSR 1;
  the HUD and text stay sharp.

Gameplay has no frame limit unless you set an **FPS cap**. Loading screens and menus run at 60 FPS, because the game can
freeze there when it runs faster, and the pause menu at 30 to save heat.

### Faster loading

The same fast travel went from 5.3 to 2.3 seconds (loading screens at 60 FPS in both). Three changes do that:
- **Faster unpacking:** the game's old zlib is replaced by zlib-ng, which unpacks its files about 1.5 times as fast.
- **No idle start:** after a travel the game waits about 110 frames before it starts loading, almost 2 seconds at 60 FPS.
  DS2Fix runs through those frames in about half a second or less.
- **No waiting between steps:** the loader hands work to the game once per frame and then waits. DS2Fix takes that work
  every 0.25 ms instead.

## Settings

Choose **Mod Settings** in the pause or title menu: every setting is there. Changes are saved to `DS2Fix.ini` at
once and most apply right away; settings marked * apply the next time the game starts. You can also edit
`DS2Fix.ini` with a text editor while the game is closed; each setting is explained there.

## Reporting a problem

Choose **Mod Settings** (pause menu) → **General** → **Export problem report**, then send the zip it
puts on your Desktop with a few words about what happened and when. If the game crashed, start it once more and export
then; the logs of the last 5 sessions are included. Save games are not, and your user and computer name are blanked
out.

## More

- Full feature list, known game bugs and workarounds: [docs/features.md](docs/features.md)
- What changed: [CHANGELOG.md](CHANGELOG.md)
- For developers (build, tests, how the fixes work): [docs/development.md](docs/development.md)

## License

DS2Fix is under the [MIT License](LICENSE); code from other projects is listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Please link to this page instead of re-uploading the files, so
people get the updates and fixes.
