# DS2Fix changelog

Every change a player would notice, newest first.

How this file is kept:
- Every merge of a `feat` or `fix` change adds a line under **Unreleased**, in the right group.
- At release time **Unreleased** is renamed to the new version, and that section becomes the GitHub release notes
  (plus the install steps). A new, empty **Unreleased** section starts on top.

Where settings live: **Mod Settings** in the pause / title menu (tabs: Graphics, Controls, Controller, Interface,
General, Accessibility, Cheats). Each setting is also a line in `DS2Fix.ini`, shown as `[Section] Key`.

## Unreleased

### New
- **New Game Plus again**: after finishing a New Game Plus run, the pop-up at the end ("start New Game Plus?") now
  comes again, so you can start another NG+ run with your level, gear and skills (before, the game offered it only
  after a first run). The new run is the game's own NG+ (same enemy scaling; you pick the difficulty again) and loads
  without DS2Fix too.
- **Name your possessed weapon**: once a possessed weapon has all its levels, its item popup in the inventory shows
  **Change Name** (the console version's option) in place of the greyed Upgrade. Type the name over the item header,
  Enter accepts, Esc cancels (shown, and clickable, in the menu's own button bar), an empty name brings back the
  weapon's own name; the editor also opens by itself after
  the level-up that maxes an unnamed weapon. Up to 32 characters (as many as fit the item header); kept in your save and shown on every screen. On a
  controller, Steam's on-screen keyboard (Big Picture / Steam Deck).
- **Turn Death in the inventory**: press the left mouse button on Death and drag left / right to turn him (a
  drag across the picture is one full turn), or push the right stick left / right. He faces front again each time the
  inventory opens. Clicks on items, the grid and the prompts work as before.
- **Key combos with mouse buttons**: on the Key Bindings screen, hold Shift, Ctrl or Alt and press the middle
  mouse button or Mouse 4 / 5 to bind a combo such as Shift + Mouse 4 (the left / right buttons stay plain, they
  click the menus). While the prompt waits for a key it now says that combos can be bound.
- **Skip in-game scenes can be switched off**: Controls → Scenes → **Skip in-game scenes** (`[CutsceneSkip]
  Enabled`, on). Off: no Skip prompt and no skipping in any scene, the game's own skippable cutscenes and
  pre-rendered videos included. Next to it, **Show skip prompt** (`[CutsceneSkip] ShowPrompt`, on): off hides the
  Skip prompt in every scene and video while Space, Enter or a left click still skip at once.
- **No blur at 0 % camera shake**: Controls → Camera → **Camera shake** (`[Camera] Shake`) now also scales the radial
  screen blur that comes with hits, landings and slams; at 0 % no shake blur plays at all, cutscenes included.
- **Colour-blind filter** (off): Accessibility → **Colour-blind filter** (`[Vision] ColorBlind`: Protanopia,
  Deuteranopia or Tritanopia) shifts colours that are hard to tell apart so they differ again, with a strength
  (`ColorBlindStrength`, 100 %) and optionally over the HUD and menus too (`ColorBlindHud`, off).
- **Flash reduction**: disabled for now until it has been checked in game (the row is greyed out,
  `[Vision] FlashReduction` is ignored). It holds back sudden bright flashes of the 3D picture (white flashes,
  lightning, explosions); lasting changes come through within a second, and the HUD is never dimmed.
- **Centre dot** (off): Accessibility → **Centre dot** (`[Vision] CenterDot`) shows a small dot in the middle of the
  screen during gameplay, against motion sickness, with a size (`CenterDotSize`, 3 px at 1080p) and opacity
  (`CenterDotOpacity`, 100 %). Hidden in menus, cutscenes, dialogue and photo mode.
- **Mono audio**: disabled for now until it has been checked in game (the row is greyed out, `[Audio] Mono` is
  ignored). It mixes left and right together so both ears (or every speaker) hear the whole game sound.
- **Sound captions**: disabled for now while they are redesigned (they captioned sounds by name, so any large
  creature's footsteps showed as "Large enemy moving", allies included); the row is greyed out. The redesign is
  built and waits for its check in game: enemy captions from the game's own AI for every enemy and boss, only for
  enemies (never allies, NPCs, summons or Despair): "Enemy attack", "Heavy attack coming", "Roar", "Summoning",
  "Enemies appearing", "Enemy alerted", the boss's name in front ("Absalom: attack"); puzzles, switches, pickups,
  quests and low health as before; one fixed place at the bottom centre above the subtitles and the boss bar, in the
  game's menu font, the direction as an arrow in the line, at most three lines, attacks first.
- **Menu narration**: disabled for now until it has been checked in game (the rows are greyed out, `[Narration]` is
  ignored). It reads out the focused row of Mod Settings, the pause menu, the game's other lists, the title menu and
  the item highlighted in the inventory with Windows text-to-speech, with a voice, speech rate and volume.
- **Accessibility tab** in Mod Settings (between General and Cheats, with its own icon).
- **Subtitle size and background** (optional): Accessibility → Subtitles → **Subtitle size** (100-200 %), **Subtitle
  background** and **Background opacity**: larger subtitles that stay on screen, a dark box behind them. `[Subtitles]`
- **Speaker names in subtitles** (optional): "Death: ..." in front of a line when the speaker is known from its voice
  recording (main characters). `[Subtitles] SpeakerNames`
- **Larger menu text** (optional): Accessibility → Text → **Menu text size** (100-150 %) for the item description, DS2Fix's
  item panel text, the Mod Settings tooltips and the pause menu. `[MenuText] Size`
- **Item rarity and "level too high" in item names**: disabled for now until they have been checked in game (the rows
  **Show item rarity** and **Mark too-high levels** are greyed out, `[ItemPanel]` is ignored).
- **Accessibility: controls**: disabled for now until they have been checked in game (the rows under Controls →
  Accessibility are greyed out, `[Controls]` is ignored): **Lock-on toggle (pad)** (press LT to lock on, again to let
  go), **Hold to mash** (holding the button counts as mashing in grabs, finishers and struggles), **Aim assist**
  (pulls the aim toward the enemy the reticle is on or next to), **Auto-run** key and controller button, **camera turn
  keys** for playing without the mouse.
- **Controller tab** in Mod Settings (right after Controls) for **Controller remapping**: disabled for now until it
  has been checked in game (every row of the tab is greyed out, `[Controller]` is ignored). A row per controller
  button with button icons (the button, and the button the game gets instead: another button or nothing; the game's
  own pad icons while it shows pad prompts, else drawn ones) and **Swap sticks**. All seven tab icons sit inside the
  tab strip. Gameplay only, menus keep the standard buttons.
### Changed
- **New defaults** (a fresh `DS2Fix.ini`; settings you already have stay as they are): field of view 1.7
  (`[FOV] Scale`); no black bars when locked on and in cutscenes (`[Camera] NoLockOnBars`, `NoCutsceneBars` = 1);
  graphics preset Original (`[Graphics] Preset`: stable lighting off, shadow resolution Game, the rest as before);
  HUD layout preset Compact, worked out for your screen the first time the HUD shows (`[HUDLayout] Preset`); Soul
  Splitter prompt and wrath quick menu hidden (`[HUD] SplitterPrompt`, `WrathMenu` = Hidden); boss name at the top
  (`[HUD] BossName` = Top); story recap skipped on load (`[IntroVideos] SkipRecap` = 1); subtitle background and
  speaker names on (`[Subtitles] Background`, `SpeakerNames` = 1); centre dot opacity 100 % (`[Vision]
  CenterDotOpacity`; the dot itself stays off).
- **One row per HUD part**: Interface → HUD now has a row for each part (health bars, potions, gilt counter, gear
  icon, minimap, button prompts, boss health, combo counter, target reticle, Soul Splitter prompt, wrath quick menu)
  with **Auto** (the game's behaviour), **Hidden** and, for the parts the game fades out, **Always shown**
  (`[HUD] HealthBars`, `Potions`, `Gilt`, `GearIcon`, `Minimap`, ... = `Auto` / `Always` / `Hidden`). They replace the
  separate Hide ... and Always show ... rows; older `Hide...` / `AlwaysShow...` lines still count until the row is
  changed. New: the health bars, the potion slots, the gear icon (with its ammo pips, overheat meter and Soul Splitter
  prompt) and the controller's wrath quick-select cross (useless on mouse and keyboard) can be hidden.
- **Esc pauses in every scene**: Esc now always opens the pause menu, in story cutscenes, videos and the short scenes
  DS2Fix makes skippable, and never skips one (it no longer skips the short scenes, and no longer shows or confirms
  the game's Skip prompt). Skip with Space, a left click or Enter; the Skip prompt shows the mouse's left button as its
  key on keyboard and mouse (menus keep Esc for Back). The pad keeps the game's own buttons.
- **Mod Settings tooltips** show right below the row the mouse rests on (above it near the bottom of the screen),
  so they no longer cover the setting's own name and value; their box is opaque, so the rows under it don't show
  through. Subtitles at large sizes stay fully on screen (the last line of a 200 % subtitle was below it at 1440p).

### Fixes
- **Pause menu rows**: Mod Settings, Restart from checkpoint and Photo mode could still go missing on reopening the
  pause menu in the case v0.6.1 fixed (when the game's calls into the menu don't reach DS2Fix).
- **Rare crash when closing the game or leaving an area** (a game bug): some lit objects (e.g. the glowing locks and
  keys on the way to Samael) freed their light and then wrote into the freed memory; usually unnoticed, now and then
  a crash on exit. The light is now released once.
- **Problem reports no longer blame DS2Fix for the Soul Splitter split's hitch**: the 40-60 ms frame of a split is
  the game creating Death's second body (the same work as picking Soul Splitter in the Tab radial); the report's
  frame line now counts it as the game's time and names it, instead of as a slow DS2Fix part.
- **Shorter Soul Splitter split frame** (a game inefficiency): each split copied Death's inventory, quests and gifts
  into the game's player record twice, once per soul, with the same content. It is now copied once: the split's
  frame is about 5 ms shorter (40 -> 35 ms of game work in a test). Rejoins were already instant.
- **No stutter every 10 seconds with ambient occlusion on**: DS2Fix's own ambient occlusion
  (`[PostFX] AmbientOcclusion` above 0) no longer makes the game wait for the graphics card every 10 s (a 40-75 ms
  frame each time, also when leaving menus).
- Space skips dialogue lines again after a talk that ended at its topic choice (a game bug).
- **After the end credits** and after loading a save from the title, DS2Fix no longer reads the player of the world
  that just closed (errors in the log, and a crash report written while the intro scene loaded; the game went on).
- **Skip prompt over the subtitles**: while a subtitle line is up, the button prompts (the cutscene "Skip" prompt
  among them) move straight up or down out of its way, with every HUD layout preset, HUD corner and subtitle size.
  Compact had moved them down onto the line.
- **Speaker names in subtitles** name every character who has dialogue (Thane, Karn, Nathaniel, the Chancellor, the
  Judicator, the Blademaster Draven, ...), not only a dozen, in the game's own spelling where it has one; the speaker
  of a line is no longer lost to the start / end markers the game plays around it.
- **Minimap = Hidden** hides the whole minimap, not only the markers on it.
- **Gilt, coins**: the Gilt row is renamed, and Hidden / Always shown now also covers the Boatman coin counter next
  to the gilt.
- **The HUD stays hidden**: with the whole HUD hidden (H), a gear change no longer brings back the gun's ammo pips, and
  the boss health bar no longer shows up when a boss fight starts; the overheat meter, Soul Splitter prompt, potion
  slots and wrath quick menu stay hidden too. Hiding only the boss health bar now also holds during the fight.
- **Key combos survive a reinstall**: DS2Fix also keeps the combos (Shift + E, ...) next to the game's own key
  bindings, so deleting and reinstalling the mod no longer leaves rows showing F14 / F15 instead of the combo. Combos
  recorded with an older version are copied there at the next start.

## v0.6.1 (2026-12-06)

### New
- **No black bars** (optional, both off): Controls → Camera → **No black bars when locked on** (`[Camera]
  NoLockOnBars`) and **No black bars in cutscenes** (`[Camera] NoCutsceneBars`, also finishers and other scripted
  moves) remove the letterbox bars the game slides in. Pre-rendered videos keep the bars that are in the video.
- **No "Random Item" popup for fixed items**: the popup only comes when a purchase's result is really random
  (Vulgrim's boxes); the Legacy Artifact just goes to the inventory. `[Shop] SkipFixedPopup` (on)
- **Sacrificing a legendary asks first**, with the game's own sacrifice question (the one it shows for possessed
  weapons): the item is destroyed, and what can happen to its special ability.
- **Dev toolkit** (for testers, F2 Dev tab): `boss=<name>` takes Death to a boss's arena and starts the fight, for 31
  fights from the Guardian to Absalom, the DLC bosses and the Crucible's boss floors (`boss=list` lists them).

### Fixes
- **Startup freeze**: the game no longer stops before the title screen until Windows closes it as not responding. A
  freeze is now written to a hang dump (`DS2Fix_hang_<date>.dmp`, included in Export problem report).
- **Crash at startup after turning VSync off** in the options is gone.
- **Alt-Tab during launch** no longer holds the game before the logo videos; it goes on to the title screen in the
  background.
- **Alt-Tab no longer fires DS2Fix keys** (camera editor, HUD toggle): Windows keys, Alt, Shift and Ctrl can't be
  picked as DS2Fix keys any more, and key rows show key names. The camera editor opens from **Camera editor...** in
  Controls → Camera (`[Camera] EditorKey` is gone).
- **Pause menu rows**: Mod Settings, Restart from checkpoint and Photo mode no longer go missing after visiting a
  merchant's sell list.
- **Shops and the tome** can no longer crash when they open; the special ability explanation stays in the item's More
  Info text there.
- **Mod Settings page**: headings sit above their own settings, nothing runs off the screen, columns line up on one
  grid, every tab has its own icon, long tabs scroll with the wheel and the scroll bar, and resting the mouse on a row
  shows a short tooltip instead of the old help texts (checked at 16:9, 16:10, 21:9 and 4:3).
- **Camera behind the pause menu**: pausing while aiming or with a camera offset no longer moves the view behind the
  menu and again on resume.
- **Aiming Redemption from Despair** keeps the riding view with the game's over-the-shoulder offset (no zoom, no FOV
  change), so shots no longer hit the horse's head.
- **Wobbling props are not lifts**: standing on a bench, barrel or chair that wobbles no longer carries the camera
  with it.
- **Pickup gun on a Soul Splitter body**: a gun picked up while split has its fire, secondary fire and aim on the
  usual keys (only one of its attacks worked).
- **Soul Splitter**: an aim that is already up can always be ended; picking a gear in the radial or with its hotkey
  really selects it; the selection comes back after riding Despair; carrying a ball, bomb, stone, lantern or gun,
  middle click uses it instead of splitting.
- **Gear icon**: it always shows the real gear again when the Soul Splitter selection ends, no longer shifts by a few
  pixels when gear is used, and no pistol ammo pips show next to Soul Splitter.
- **Gun ammo pips** next to a gear icon at the top left (HUD corner Top right or a bottom corner) sit at the game's
  distance and empty from the far end, as in the game.
- **World map collectibles**: icons stay on their spot when zooming and panning (only icons that really overlap are
  moved apart), the legend rows always show their text, and the legend and dungeon panel sit on a dark backing.
- **Photo mode**: G / pad Y hides everything Death carries (holstered pistols, things hanging on him, gear effects and
  glows, both souls with Soul Splitter); the pause menu after leaving photo mode offers Photo mode again.
- **Bloom above 1.0** no longer washes bright areas such as the Forge lava out to white or cream, at any value up to
  3.0: the extra glow keeps the light's colour and goes into the darker surroundings.
- **Skip in-game scenes**: scenes with timed script steps (many DLC rooms, boss intros) skip at once again, with
  everything the scene would have done run in order; a left click skips too; any other key shows the game's Skip
  prompt and Enter confirms it; no slow scripted walk is left after a skip (Samael's intro).
- **Possessed weapons with a carried-over ability** (Fate, Midas Touch, Execution, ...): the ability works right
  after loading a save and on every possessed weapon (also the DLC double scythe), Soul Splitter no longer starts a
  second copy, and Fate's critical chance buff no longer piles up in the save (extra copies are removed on load).
- **Possessed weapon panels**: no "INVALID ID -1 > -1" row in the level-up preview, the ability is listed after the
  weapon's stats, the Upgrade view no longer explains the highlighted legendary's ability on the possessed weapon,
  and the sacrifice panel's note stays inside the panel.
- **Item panels**: every special ability of an item is explained (Fists of Elhazar have two), and an explanation is
  no longer cut by the panel's frame on items with many rows.

### Changes
- **Pickup guns: hold to drop is gone**: the interact key works as in the game again (a tap drops the gun). No recoil,
  steady aim and the aim circle size stay.
- **Jump camera**: the game's own jump camera again. DS2Fix's still jump camera (view held through a jump, no landing
  shake) is switched off while it is being reworked.
- **Enemy level scaling and the enemy randomizer are disabled for now**: they haven't been tested in game yet, so
  their Mod Settings rows are greyed out and `[LevelScaling]` / `[Randomizer]` in `DS2Fix.ini` are ignored (the values
  are kept).
- **Boss name** sits at the plain top centre again (no longer lined up with the health bars or sized with the HUD
  layout).
- **Aiming steeply up**: the camera comes in toward Death as the view turns up, so he stays in the lower part of the
  view. Aim angle and where shots go are unchanged.
- **Possessed weapon sacrifice**: whether a special ability carried over is no longer announced (look at the weapon),
  and an ability carries over only to a possessed weapon with fewer than 4 attribute rows.
- **Items that scale with Death's level** say just "Scales with Death's level."
- **F2 is the developer menu** (test tools, diagnostics, Export problem report). Every player setting is on the Mod
  Settings page; debug and tuning settings left it or were fixed (ability carry-over 10%, sound voice limit 256, 20
  backups per save slot, aim circle 45%, photos always added to Steam). The F2 key and the per-slot look lists are set
  in `DS2Fix.ini`.
- **Collectibles on the world map**: one switch for all types (Interface → World map → **Collectibles on map**,
  `[Collectibles] Show`); ones you already found are hidden by default (`[Collectibles] Collected`: Hide, Dim or
  Show).
- **HUD part place and size rows** show only with the Custom HUD layout; the per-part **Hide** and **Always show** rows
  apply with every layout.
- **Waypoint colour** in Mod Settings shows the colour itself next to its name.

### Game bug fixes (always on)
- **Minimap icons on ultrawide screens** (21:9, 32:9): quest markers, Dust and the waypoint stay on the minimap, also
  after a resolution change.
- **Stuck enemies in arena fights**: a stuck last enemy is now brought back also after the fight's last wave, so the
  gates and exits open.
- **Merchant lists scroll after a Buy? / Sell? question** answered with No (the focus stayed on the clicked row).
- **Esc / Start that skip a scene**, cutscene or video no longer open the pause menu.
- **Scene stuck at its end** (the Guardian scene after the Heart of the Mountain boss) gets its normal finish after 5
  seconds, so the objective and the way on follow.
- **Frozen after opening two menus at once**: a menu that stays invisible while holding the controls is closed after
  a second, back to gameplay.
- **Enemy name and level while aiming** (Earth guns, Redemption, Deathgrip, Voidwalker) keep their lock-on size
  instead of being drawn much bigger.
- **Phasewalker after Lilith**: when the story swaps the Voidwalker for the Phasewalker, it is equipped and selected so
  it works at the next portal without reloading.
- **Abyssal Forge balls**: the Shadow Helm ball that wedges on the rotating bridge goes back onto its ledge after a
  minute, and the DLC's other balls go back to their start when they fall out of their room or won't move for a
  minute and a half.
- **The Foundry**: Karn is asked again when the third (corrupted) heartstone lies in its room for 30 s without him
  picking it up.

## v0.6.0 (2026-12-02)

### New features
- **Photo mode**: a Photo mode row in the pause menu freezes the game, hides the HUD and gives a free camera (mouse /
  WASD, Q / E up and down, wheel zoom, Z / C roll, or a controller), with filters, vignette, film grain and Death
  hidden on request. Enter saves a PNG to Pictures\DS2Fix photos and also adds it to Steam's screenshots
  (`[Photo] SteamScreenshots`, on). The button prompts follow the device you use.
- **Vulkan renderer** (optional): Graphics → Display → **Renderer** = Vulkan draws the game through DXVK, which ships in
  the new `DS2Fix\dxvk` folder. DirectX9 stays the default; if Vulkan can't start, the game runs on DirectX 9.
  `[Graphics] Renderer` (restart)
- **Start in your last save** (off by default): General → Startup → **Start in your last save (skip title)** goes from
  launch straight into your last save. Hold Shift or Esc while the game starts to get the title screen.
  `[IntroVideos] SkipTitle`
- **HUD always on screen**: the health bars, potion slots and gilt counter can stay up instead of fading out
  (`[HUD] AlwaysShowHealth`, `AlwaysShowPotions`, `AlwaysShowGilt`, all off).
- **HUD corner**: Interface → HUD layout → **HUD corner**: Top left (the game's), Top right, Bottom left or Bottom
  right, with every preset. `[HUDLayout] HealthSide`
- **Boss name** (off by default): Interface → HUD → **Boss name** Top shows the boss's name at the top centre while
  its health bar is up, in the lock-on reticle's name style, on the same line as the health bars and gear icon and
  sized with the HUD preset (the game shows a boss's name nowhere). `[HUD] BossName`
- **Pickup guns** (Salvation on Earth and the other two-handed guns): no recoil, a steady aim circle, and hold the
  interact key 0.3 s to drop the gun (a tap opens a chest or picks up an item next to it).
- **Aim circle size** for every aimed gear: Redemption, Deathgrip, Voidwalker and the pickup guns (`[Gun]
  AimCircleScale`, 45%).
- **Aim higher**: aiming looks up to 80 degrees instead of 35; the camera stays put and only the view turns, and shots
  go where the reticle points.
- **Right click leaves a conversation** in NPC dialogue, like the game's Back.
- **No gun overheat** cheat (`[Cheats] NoOverheat`, off). Unlimited ammo now only keeps the ammo full.

### Bug fixes (game bugs, always on)
- **Climbing at high frame rates**: Death no longer locks up on climbable walls above 60 FPS (the vine walls in
  the Land of the Dead); walking, ledges and falls get the same frame-rate independent "stuck" check. At 60 FPS and
  below nothing changes.
- **Uriel's barriers on Earth** go down even when the level script left one up.
- **GnoMAD**: the Gnomad scythe arrives when the Serpent Tome letter came empty (also on saves where it happened).
- **No soft-lock at the Archon**: a level-up during a cutscene or dialogue waits until gameplay resumes.
- **Possessed weapons** keep their levels when dropped and picked up again.
- **BFA achievement** unlocks once every other achievement is unlocked.
- **Smoother on many-core CPUs**: the job system uses at most 8 processors.
- **Key bindings are saved** right after each change, so Alt+F4 or a crash no longer loses them.
- **No hitches from empty controller slots** (no controller, or one unplugged).
- **Sound on headphones or two speakers behind a 5.1 / 7.1 device**: dialogue and surround sounds are heard (#63).
- **Green screen in cutscenes**: a video stuck on its sound plays without it after 2.5 s (#64).
- **Light shafts** no longer swing round when the sun is beside or behind the camera (#75).

### Changes
- **Faster loading screens**: the loader works during the loading screen's idle time and every loading screen runs at
  60 FPS; Restart from checkpoint is about twice as fast. Every load is timed in `DS2Fix.log`.
- **Jump camera**: jumps, jump attacks, air combos, launchers and slams keep the take-off height and angle until Death
  lands; walking or falling off a ledge still follows him down. The `[Camera] AerialFollow` setting is gone.
- **Aim view**: aiming no longer zooms in; the camera eases a little to the right so the aim circle sits beside Death.
  The `[Camera] AimChange` and `AimStrength` settings are gone.
- **Smooth keyboard movement** is always on, and **key combos** always wait for a modifier's own action (a tap or a
  50 ms hold fires it); their settings are gone.
- **Skipping in-game scenes** is always on (Space or Esc); its settings are gone. Uriel's barrier scenes on Earth can be
  skipped again.
- **Soul Splitter**: while it is selected, the aim and gear keys no longer aim the gear underneath, the wheel skips it
  while aiming, and a middle-click split no longer leaves the body walking.
- **Gear switching**: mouse wheel up steps forward in the inventory's Gear order; during lock-on with only one target
  the wheel switches gear.
- **Item panels**: special ability explanations are readable again, and the Sacrifice panel's carry-over line fits
  inside the panel.
- **Skill descriptions scroll** with the mouse wheel, the scroll bar, Page Up / Page Down and the right stick.
- **Mod Settings page** uses the whole screen in up to three columns with a help box; the Camera editor and
  Appearance buttons there work again.
- **Pause and title menus** open without a flicker, and the pause menu fits its eight rows.
- **Intro logo skip** shows no logo frame or flash.
- **HUD layout**: a part's size keeps it in its corner, and no size or position can push it off screen.
- **Collectibles on the world map** show each item's art, only for the floor shown and rooms already revealed; the
  legend shows how many Lost Relics and Stonebites were turned in.
- **Skip story recap on load** is off by default again.
- **Problem reports** say where Death is, and **Export problem report** no longer freezes the game.
- **Diagnostics**: long frames and load times in `DS2Fix.log` say where the time went.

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
