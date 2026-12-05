# DS2Fix changelog

Every change a player would notice, newest first.

How this file is kept:
- Every merge of a `feat` or `fix` change adds a line under **Unreleased**, in the right group.
- At release time **Unreleased** is renamed to the new version, and that section becomes the GitHub release notes
  (plus the install steps). A new, empty **Unreleased** section starts on top.

Where settings live: **Mod Settings** in the pause / title menu (tabs: Graphics, Controls, Interface, General,
Cheats). Each setting is also a line in `DS2Fix.ini`, shown as `[Section] Key`.

## Unreleased

### New features
- **No black bars** (optional, both off by default): Controls → Camera → **No black bars when locked on**
  (`[Camera] NoLockOnBars`) and **No black bars in cutscenes** (`[Camera] NoCutsceneBars`, also finishers and other
  scripted moves) remove the letterbox bars the game slides in. The picture under them is always drawn, so the full
  frame shows; pre-rendered videos keep the bars that are in the video.
- **No "Random Item" popup for fixed items**: the popup only comes when a purchase's result is random
  (Vulgrim's boxes); the Legacy Artifact just goes to the inventory. `[Shop] SkipFixedPopup` (on)
- **Possessed weapon sacrifice**: sacrificing a legendary now asks first, in the game's own sacrifice question (the
  one it shows for possessed weapons): the item is destroyed, and what happens to its special ability (10% chance to
  carry over, or why it can't).
### Fixes
- **Alt-Tab during launch**: switching to another window in the first seconds after starting the game no longer
  holds it before the logo videos until you come back; it goes on to the title screen in the background.
- **Pickup gun on a Soul Splitter body**: a gun taken while split now has its fire, secondary fire and aim on the
  usual keys; the game kept the on-foot keys for the split body, so only one of the gun's attacks worked. F2 Dev >
  Testing "Gun on a split body: gun keys" (on) until confirmed.
- **No pistol ammo next to Soul Splitter**: while the gear icon shows Soul Splitter, Redemption's ammo pips and the
  gun overheat meter are hidden; they come back when a gear is shown again.
- **Gear icon after Soul Splitter**: when the Soul Splitter selection ends (a gear picked in the radial or with a
  hotkey, a switch to the body without Soul Splitter, a gear change by the game), the gear icon now always shows the
  real gear again; it could stay on Soul Splitter. Mounting Despair right after no longer loses the selection.
- **World map collectible icons stay on their spot when zooming**: icons near each other were moved onto a circle
  several icons wide, a fixed distance on screen that the map did not keep when zooming in or out, so they seemed to
  slide around. Only icons that really cover each other are now moved apart, by about one icon.
- **Photo mode, hiding Death**: G / pad Y now hides everything he carries, also Redemption's pistols in their
  holsters and objects hanging on him, and with Soul Splitter both souls, his stone body and the reaper figure (only
  the soul in control went before). The pause menu that opens on leaving photo mode offers Photo mode again (it was
  missing from exactly that menu).
- **Startup freeze**: the game could stop during startup, before the title screen, until Windows closed it as not
  responding. Two of DS2Fix's hooks going in at the same moment could leave game code unrunnable; they now go in one
  at a time. The freeze watchdog now also watches the startup and a game in the background, and logs every thread
  with a hang dump (`DS2Fix_hang_<date>.dmp`, packed by Export problem report).
- **Soul Splitter after riding Despair**: a Soul Splitter selection put aside while riding comes back after getting
  off the horse, instead of being lost; it also stays selected when the game sets the gear of the bodies right after
  a split or rejoin.
- **Demon gun hold to drop** (DLC): the demon gun in the DLC90 area (`demon_gun_dlc90`) no longer drops on an
  interact tap; as with the other pickup guns, hold the key 0.3 s to drop it, and a tap opens chests and picks up items.
- **Sacrifice panel**: with six properties shown, the carry-over note now sits beside the item's name inside the
  panel instead of below its frame.
- **Merchant lists scroll after a Buy? / Sell? question**: clicking an item and answering the game's question with No
  left the keyboard focus on the clicked row (a game bug), so the mouse wheel and the arrow keys jumped between rows
  and buttons instead of scrolling the list. The list gets the focus back when the question closes (and at the next
  wheel notch if a row still has it). The merchant dialogs and where the wheel goes are now in `DS2Fix.log`.
- **Skip in-game scenes at once again**: scenes whose level script runs timed steps alongside them (many DLC
  rooms, boss intros) can be skipped right away again instead of holding the skip for seconds or not skipping at
  all; the skip runs those steps in their order, so nothing is left behind (no stuck slow walk). A left click
  skips too.
- **Possessed weapon sacrifice**: a carried-over script ability (Fate, Midas Touch, Execution, ...) now works right
  after loading a save (until now it only started after the first Soul Splitter use), and Soul Splitter no longer
  starts a second copy of it with every switch. Fate's critical chance buff had piled up in saves (one more with every
  load and switch); the extra copies are taken out when the game loads, only the one Fate uses stays.
- **Soul Splitter and the radial**: picking a gear in the Tab radial (or with its hotkey) while Soul Splitter was
  selected with the wheel now really selects it. Picking the gear that was under Soul Splitter (usually Redemption)
  kept Soul Splitter selected behind it: the aim key did nothing and middle click split.
- **Gun ammo pips with the gear icon at the top-left** (HUD corner Top right or a bottom corner): the pips and the
  overheat meter sit next to the icon at the game's distance instead of far to its right, and the pip farthest from
  the icon empties first, as in the game.
- **Gear icon steady**: using gear (a shot, a Soul Splitter split or rejoin, a gear change) no longer moves the
  moved gear icon by a few pixels, and the ammo pips, overheat meter and Soul Splitter prompt next to it stay put too.
- The game no longer crashes at startup after VSync was turned off in the options (DS2Fix forced VSync back on with a display reset while the title loaded).
- **Camera behind the pause menu**: pausing while aiming (or in a jump, or with a camera offset) no longer moves the
  view behind the menu and again on resume; DS2Fix's camera changes stand still while the game is paused and go on
  where they were.
- **Aim view eases right again**: aiming eases the camera to the right again while Death and the view stand still (the
  pause-menu fix above froze the camera then, so aiming stayed centred behind Death).
- **Jump camera after the pause-menu fix**: jumps keep the camera still again after riding a lift, and the camera
  catches up after a landing on higher ground as before (the pause-menu fix above stopped DS2Fix's camera timing
  during play, so every jump after a lift went to the game's camera and a landing's catch-up waited for a turn).
- **Stuck enemies in arena fights**: the fix now also works after a fight's last wave has come out. Until now it
  lost track of the fight's area as soon as the game had spawned every enemy, so a stuck last enemy (the usual case)
  kept the gates and the room's exits shut.
- **Redemption on Despair**: aiming from the horse keeps the camera over Death's shoulder. DS2Fix's on-foot aim view
  (camera centred behind Death) could put the aim point on Despair's head, so the pistol sometimes seemed not to
  shoot.
- **Lifts**: a jump on a moving lift keeps the game's camera instead of the jump camera's fixed height, which left the
  camera far above Death on a lift going down.
- **Props are not lifts**: standing on a bench, barrel or chair that wobbles under Death no longer counts as riding a
  lift, so the camera isn't carried with the wobble and jumps off it keep the jump camera.
- **Carried-over script abilities** (Fate, Midas Touch, Execution, ...) now also work on a possessed weapon the game
  keeps without a container (seen on the DLC double scythe), and the possessed weapon's panel in the Upgrade view no
  longer explains the highlighted legendary's ability as if the weapon would get it.
### Changes
- **Jump camera**: the game's own jump camera again by default; DS2Fix's still jump camera (view held through a jump, no landing shake) is an F2 Dev > Testing switch until it is finished.
- **Aiming from Despair** keeps the riding view like aiming on foot: no zoom-in and no FOV change, only the
  over-the-shoulder offset the shots need to clear Death and the horse.
- **Aiming steeply up**: the camera comes in toward Death as the view turns up, so he stays in the lower part of the
  view instead of sliding off the bottom edge (only at the very top of the range does he leave it). The reachable
  aim angle and where shots go are unchanged.
- **Items with two special abilities** (Fists of Elhazar: Elhazar's Glare and Elhazar's Might; possessed weapons
  with carried-over abilities): every ability is explained, one paragraph each, in the panel, More Info and shops.
- **F2 is the developer menu**: only the Dev tab with test tools and diagnostics (now also with **Export problem
  report**). Every setting is on the Mod Settings page; the F2 key itself and the per-slot armor and weapon look lists
  are set in `DS2Fix.ini` (looks are picked in the inventory's catalog).
- **Possessed weapon sacrifice**: `DS2Fix.log` records when a carried-over special ability fires in combat (the
  first 5 times in detail, then a count per minute) and warns when one should have fired and never did.
- **Possessed weapon sacrifice**: whether a special ability carried over is no longer announced (the sacrifice
  panel's gold line is gone); look at the weapon. An ability now carries over only to a possessed weapon with fewer
  than 4 attribute rows (stats such as Damage or Critical Chance count, not only special abilities); the panel note
  and the legendary question say so.
- **Item panels**: an explanation that doesn't fit beside the rows (items with five or more rows) is no longer cut
  by the panel's bottom frame: it uses the free part of the right column first, then goes under the rows smaller,
  and the panel is extended under it when needed; the sacrifice panel's note too.
- **Shops and the tome**: DS2Fix no longer searches their screens for the item panel; that search could crash the
  game (seen when switching Vulgrim's shop to Sell and when opening the tome). The explanation stays in the item's
  More Info text there.
- **Item panels**: the special ability explanation beside the inventory's property rows keeps a margin from the
  panel's right edge (it ran onto the frame, e.g. "rises with" on Guillotine); the sacrifice panel's note too.
- **Dev toolkit: start a boss fight** (for testers): `boss=<name>` in the F2 Dev tab or a `DS2Fix_devtest` file
  takes Death to a boss's arena and starts the fight the way the level does (trigger, door or the room's load, with
  the save flags reset so a beaten boss comes back), for 31 fights from the Guardian to Absalom, the DLC bosses and
  the Crucible's boss floors; `boss=list` lists them. Saves stay off while it is used.
- **Mod Settings: only player choices**; debug and tuning settings moved to the F2 Dev tab or fixed (possessed
  ability carry-over always on at 10%, sound voice limit 256, 20 backups per save slot, the aim circle at 45%, photos
  always added to Steam). The F2 menu key and the per-slot appearance lists are only in `DS2Fix.ini` (looks are
  picked in the inventory's catalog: General → Appearance...).
- **Mod Settings waypoint colour** shows the colour itself next to its name.
- **HUD part place and size rows only with the Custom layout**; the per-part **Hide ...** and **Always show ...**
  rows are always there and apply with every HUD layout preset.
- **Mod Settings page layout**: checkbox rows line up with the slider rows (same left and right edge); a section that
  goes on in the next column has no "(cont.)" title, and Cheats' toggles and the graphics preset have no title of
  their own; tooltips show right on the row; every tab has its own icon (Cheats no longer shares the controller),
  with the tab's name as a tooltip instead of a title above the icons; long tabs scroll with the mouse wheel and by
  dragging the scroll bar. Every column's rows start on the same line (a column that goes on with a section leaves its
  title line empty), no section leaves a single row alone at a column's top, and sections stay whole where they fit;
  the tab icons moved up into the empty band above them, so each column has room for one more row. Interface now has
  HUD, HUD parts and HUD layout; Appearance moved to General; Cheats has Give, Collect and Multipliers.
- **Collectibles on the world map**: one switch for all types (Interface → World map → **Collectibles on map**,
  `[Collectibles] Show`), and the ones you already found are hidden by default (`[Collectibles] Collected`: Hide,
  Dim or Show).
- **Jump camera landings stay still**: after a jump the camera no longer slides or dips when Death lands. It stays
  where it was until the game's own camera has caught up with it, and the small camera shake of a normal jump
  landing is skipped (falls and heavy landings keep theirs).
### Bug fixes (game bugs, always on)
- **Minimap icons on ultrawide screens** (21:9, 32:9): quest markers, Dust, the waypoint and the other minimap icons
  stay on the minimap instead of being drawn off to its right; 16:9 and narrower screens are unchanged. They also
  follow a resolution change made in the options (they stayed where they were for the old size).
- **Abyssal Forge: stuck balls**: in the Shadow Helm, the ball that wedges on the rotating bridge goes back onto its
  ledge after resting there for a minute (stand on the plate to drop it again), so the chest can still be reached;
  the DLC's other balls go back to their start when they fall out of their room or won't move for a minute and a half
  while you try at them. A ball you hold or one resting on a pressure plate is never moved.
- **The Foundry: Karn won't take the third heartstone**: when the corrupted heartstone lies in its room for 30 s
  without Karn picking it up, he is asked again, as for the second one.
- **Skipping with Esc / Start** no longer opens the pause menu, also for cutscenes, videos and scenes the game skips
  itself (the key let go after the scene ended reached the game).
- **Phasewalker after Lilith**: when the story swaps the Voidwalker for the Phasewalker, the Phasewalker is equipped
  and selected the way loading a save does, so it works at the next portal without quitting and continuing.
- **Scene stuck at its end** (the Guardian scene after the Heart of the Mountain boss): a scene that sits at its end
  for 5 seconds with no popup open gets its normal finish, so the objective and the way on follow.
- **Frozen after opening two menus at once**: a menu that stays invisible while it holds the controls is closed after
  a second, back to gameplay.
### Bug fixes
- **Soul Splitter and carried objects**: carrying a ball (the Abyssal Forge's push balls too), a bomb, a stone, a
  lantern or a gun with Soul Splitter selected, middle click throws or uses it again instead of splitting.
- **Carried-over special abilities**: the possessed weapon's level-up preview no longer shows an "INVALID ID -1 > -1"
  row for them, and the item panel lists the ability after the weapon's stats (it came first after a level-up), also
  for weapons in older saves.
- **Alt-tab no longer opens the camera editor** (or the DS2Fix menu, or toggles the HUD): the Windows keys, Alt,
  Shift and Ctrl can't be picked as DS2Fix keys any more (a key row ignores them, and Alt+Tab while it waits), a
  stored one counts as the key's default (logged), and key actions wait while Alt or a Windows key is held and for a
  moment after the game comes back to the front. Key rows show key names ("Page Down", "None") instead of codes. The
  camera editor has no key of its own any more: it opens from **Camera editor...** in Controls → Camera
  (`[Camera] EditorKey` is ignored).
- **Hold to drop for every pickup gun**: the DLC demon gun was dropped on a tap of the interact key; now only holding
  the key 0.3 s drops it. With Salvation (Earth) a tap at a chest opens it again.
- **Enemy name and level while aiming** (Earth guns, Redemption, Deathgrip, Voidwalker) keep the size they have when
  locked on; they were drawn much bigger while aiming.
- **Pause menu rows**: Mod Settings, Restart from checkpoint and Photo mode no longer go missing from the pause menu
  for the rest of a session (it happened after visiting a merchant's sell list).
- **Mod Settings page layout**: section headings sit right above their own settings again, no setting runs off the
  right edge of the screen, and the help box stays on screen; long tabs fit more before they scroll. Checked for 16:9,
  16:10, 21:9 and 4:3 screens. The page is a grid: every column the same width with the slider ends inside it, every
  row and heading one slot on the same lines in every column, a section that goes on in the next column shows its
  heading there again ("Give (cont.)"), and short tabs use all three columns. The help texts are gone from the page:
  resting the mouse on a row for half a second shows a short tooltip next to it instead (also saying when a setting
  applies after a restart).
- **Soul Splitter and aiming**: an aim that is already up (started before Soul Splitter was selected, or on the
  other split body) can always be ended with the aim key or used with the gear key; it no longer gets stuck.
- **Scene skip**: skipping a scene no longer leaves Death stuck in a slow scripted walk (seen at the Samael boss
  intro). The skip waits for the scene's walk steps, and after any skip Death is given back free movement and control
  if the scene's script still held him.
- **World map collectibles legend**: every row shows its text again after reopening the map or switching between a
  dungeon and the overworld map (rows were left with only an icon); types with nothing on the shown map stay hidden.
  The legend and the dungeon panel now sit on a dark backing, so they stay readable over the map's rooms.
- **Bloom above 1.0** no longer washes bright areas such as lava out to a flat colour: the glow around lights still
  grows, wide bright areas level off.
- **Photo mode**: hiding Death (G / pad Y) now also hides the effects on him, such as the Deathgrip and Voidwalker glow
  on his hands and weapon trails and glows; they come back with him.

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
