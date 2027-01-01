# DS2Fix changelog

Every change a player would notice, newest first.

How this file is kept:
- Every merge of a `feat` or `fix` change adds a line under **Unreleased**, in the right group.
- At release time **Unreleased** is renamed to the new version, and that section becomes the GitHub release notes
  (plus the install steps). A new, empty **Unreleased** section starts on top.

Where settings live: **Mod Settings** in the pause / title menu (tabs: Graphics, Camera, Controller, Interface,
General, Accessibility, Cheats). Each setting is also a line in `DS2Fix.ini`, shown as `[Section] Key`.

## Unreleased

### New
- **The map says where missing collectibles are**: press **Toggle Hints** in the bar below the map (K, right stick click or a mouse click), and
  each row in the list ends with a short hint, for example `1 in The Drenchfort`, `2 in unexplored areas` or `1 on another floor`. Off at first; your
  choice is kept. Never the exact spot, and a dungeon you haven't found yet isn't named.
- **PlayStation buttons** (Controller > Button icons): the game's menus, prompts and tutorials show the PlayStation shapes and L1 / R1 / L2 /
  R2 / L3 / R3 while a PlayStation controller is plugged in, or always when set to PlayStation. The PC version has no such pictures of its own.
- **Controller tab** tidied up: bigger button icons, Gear buttons shows its buttons as icons, clearer names (Wrath menu, Wrath ability, Previous /
  Next gear), Swap sticks and Reset buttons beside the main switch, and the bottom bar says Change button instead of Toggle.
- **Mod Settings tab bar**: all icons equally bright and blue when chosen (three were bright and purple), both trigger buttons inside the bar,
  the question mark now stands for Accessibility and the skull for Cheats.
- **Mod Settings title** names the open tab, for example "Mod Settings: Cheats", with the name in the blue of the chosen icon.
- **Look sets**: save what Death wears, armor and weapons, as one of five sets. In the inventory's looks (Accept on an armor piece or weapon,
  **All looks**) the bar at the bottom has **Save look** and then your sets; a key, the D-pad or a click puts one on. While playing, a key
  (General > Appearance) or LB + D-pad (Controller) goes on to the next one; both are off until you choose them. Your items and their stats
  stay as they are.
- **Inventory looks**: the text under a look's name says what it does, without More Info. Back goes to your items first; the tile
  "Show my items", which had no picture for shoulders, is gone.
- **War hunts you** (General > Enemies and bosses, off by default): War comes after you while you roam the open world, every 10 to 20 minutes outdoors. He follows
  the way you came, loses the trail when you get far away or go indoors, and beating him gives gilt and XP.
- **Boss rematch: 31 bosses** instead of 12, the list scrolls. New: War, Karkinos, the Construct Hulk, the Corrupted Custodian, the Guardian, Gnashor, Phariseer,
  the Tormentor, the Bone Giant, the Wailing Host, the Noss, the Archon, Thane, Ghorn, Argul, the Frost Juggernaut, the Mad Smith, the Forge and Wicked K.
- **Boss rematch list** in the look of the game's pause menu, with its sounds; Back goes to the pause menu.
- **HUD only in fights** (Interface > HUD layout > Show HUD, default Always): the gear icon and the minimap are away while you explore and come back when an enemy
  notices you, you lock on or a fight starts. The gear icon also shows while you aim or change gear, the health bars while your health is low. A part set to Always
  shown stays.
- **Run summary**: when the story is finished, the game shows your run after the credits: time, deaths, kills, best combo, most kills with one attack
  and chests opened. Accept goes on to its question about New Game Plus.
- **New Game Plus gets harder from the third run on**: every run up to the seventh gives enemies and bosses 25 % more health and 15 % more damage than the
  second run had, and you get 10 % more XP and gilt. Levels and items stay as they are, and so do the first and second run. A save that is already in its
  third run or later gets this too.
- **Camera turn speed** (Camera > View, default 1): how fast the camera turns with the controller and the mouse while you walk, ride and climb, from half to three
  times the game's speed. The game's own Aim Sensitivity only changes aiming.
- **DS2Fix version** (Interface > HUD pop-ups): turns off the small version text at the top right of the screen while you play.
- **Rotate** under Death in the inventory: hold an arrow, drag him, or use the right stick. Turning him worked before, but nothing showed it.
- **Explanations in Mod Settings with a controller**: stay on a row for a second and its short explanation shows, as with the mouse. It goes away
  when you move on.
- **Infinite Reaper energy** (Cheats, off by default): Reaper Form is always ready and doesn't run out.

### Fixes
- **No giant gilt coin on the screen** (#9): when a menu or the Skill Point Awarded window closed, most often after a level-up, a large blurry coin could
  show at the left for a moment. It was the gilt or Boatman coin counter before it had its place.
- **Freeze in the final fight**: a safeguard against the game's own freeze that players report after a scene of that fight. Death turned to a point on
  the boss that had no place yet, and the lock-on camera then searched forever for a view with both of them.
- **Collectibles in the Forge Lands**: many had no icon on the map, although you had explored the place they are in.
- **Collectibles at the dock below the Gilded Arena**: they had no icon on the Kingdom's map while you were somewhere else, although you had explored the dock.
- **Chest that can't be opened in the Psychameron**: the map showed a chest in the middle of the last boss's arena and counted 7 / 8. The game's makers left
  it below the floor and switched it off. It has no icon any more and doesn't count, so all chests there are 7 / 7.
- **Clicking the prompts below a menu**: after a click on a prompt, a quick click somewhere else (for example on another page's icon) could press the
  same prompt again.
- **Junk marks one item, not all that look alike**: marking an item also marked every other one with the same type, name, level and value, exact
  copies too, and Sell junk sold them all. Now a mark is for the one item you chose, with all its stats. Marks made with v1.1.0 have to be set again.
- **Small window at the start with Windows display scaling** (150 %, 200 %, ...): the game opened in a window that covered only part of the screen until
  you changed the resolution. It now fills the screen from the start.
- **Red spot on ultrawide screens** while you sacrifice items: it was a level label that the game keeps just outside a 16:9 picture.
- **Level Up box on ultrawide screens** (possessed items): its pale veil covered only the middle 16:9 part, with darker strips at both sides. Now it
  reaches the screen's edges.

## v1.1.0

### New
- **Possessed armor** (General > Shops and loot, on by default): shoulders, chest pieces, gloves and boots can drop possessed, as rarely as weapons
  do. Sacrifice items to them like to a possessed weapon: they level up and gain attributes that suit armor. The Demonheart talisman counts for armor
  too. Legendary armor stays as it is, and special abilities can't carry over to armor.
- **Boss rematch** (General > **Fight a boss again...**): pick one of twelve bosses and fight it again, against your own best time. Nothing
  of a rematch is saved: win, lose or give up (in the pause menu), and your last save is loaded.
- **Junk** in the inventory: Accept on an item, then **Mark as junk**. While something is marked, **Sell junk** in the bar at the bottom
  (K, right stick click) sells it all on the spot, for 40 % of what a merchant pays; a Yes / No question comes first. At a merchant's the
  same **Sell junk** brings his full price. You decide what is junk; equipped items and those the game doesn't let you drop can't be marked.
- **Random enemies** (General, off by default): one switch. Every regular enemy spawns as any other one of its size from the whole
  game, drawn anew every time, so a legion soldier can wait in the Forge Lands and an ice skeleton in a tomb. Now and then a boss
  stands there instead: Gorewood's kind, a bone giant, a Construct Hulk and ten others. They have the level of the enemy they
  replace. Needs about 1.5 GB more memory. The story's own bosses stay as they are.
- **Enemy amount** (General, off by default): 1.5x, 2x or 3x as many regular enemies everywhere, of the big ones at most twice as
  many, never bosses. The extra ones give half the XP, and fights still end when their own enemies are dead. Costs frame rate.
- **Enemy level scaling** (General, off by default): enemies below your level are raised to it, so earlier areas stay a fight.
- **Blackroot shows what the stones give**: with three stones in, his window names the bonus above **Trade Stones**, before
  you trade them. **Combinations** (Y, Tab or a click) lists all ten combinations beside it; those the placed stones rule
  out are dimmed. The list follows **Menu text size**.
- **Letters on stones** (Accessibility > Vision, off by default): P, M or R on Blackroot's three kinds of stones, which
  otherwise differ only in colour, and the name of the stone you are on. Also on while the colour-blind filter is on.
- **The Soul Arbiter's Maze tells you the way**: **Directions** (Y, Tab or a click) in the book at its entrance lists all ten
  levels and what waits in their secret rooms. The way to the stairs or to the secret room shows once you have found its
  scroll (the game itself tells it only once, when you pick the scroll up).
- **Ostegoth shows what a Lost Relic gives** before you sell it: gilt, health and wrath, or skill points, for the relics you
  have and for a single one. More Info has the extra for the last of its kind.
- **Button mashing** (Accessibility > Controls, **Press** by default): when an enemy grabs Death and the game wants a button
  mashed, **Hold** lets you hold it instead and **Automatic** breaks free without any button.
- **Mono audio** (Accessibility > Sound, off by default): both ears hear the whole sound, left and right mixed together.
- **Menu narration** (Accessibility > Narration, off by default): Windows text-to-speech reads the pause menu, the title menu,
  Mod Settings and the names of the items in your inventory.
- **Sound captions** (Accessibility > Sound, off by default): short lines for enemy attacks, roars, enemies noticing Death or
  appearing, puzzle sounds, pickups and low health, with an arrow to the side they come from. They show where the subtitles are,
  as `[Enemy attack]`, in the subtitles' size, colour and box.
- **Flash reduction** (Accessibility > Vision, off by default): lightning, explosions and white flashes brighten the picture
  only a little at a time.
- **DS2Fix version while playing**: small, in the top right corner of the screen. It is part of the HUD: hidden in menus, scenes and with the HUD key.

### Changes
- **On by default now**: **Cut weapons in chests** (General > Shops and loot) and **Mark too-high levels** (Accessibility > Text). A `DS2Fix.ini` from before
  keeps its own values.
- **Naming a fully upgraded possessed item** has a window of its own in the game's style, instead of typing over the item's name in the panel. An item can
  be named once.
- **Stop light popping** (Graphics) is on by default and no longer part of the graphics presets: lights stay steady while the camera
  turns, at no measurable cost. A `DS2Fix.ini` from before keeps its own value: switch it on once if you had it off.
- **Render scale**: moving the slider no longer stops the game at every step; the value it is left on applies once.
- **Mod Settings, sorted by topic**: everything for accessibility is on the **Accessibility** tab now, the control options too
  (lock-on toggle, aim assist, auto-run and camera turn keys); that tab scrolls. The **Controls** tab is called **Camera**, for what is left on it. The skip options for scenes are with the
  intro ones under **General**, **Try Vulkan again** is by the renderer. `DS2Fix.ini` stays as it was.

### Fixes
- **Naming after the sacrifice screen**: with more than eight possessed items, the one that reached its last level could get no name window.
- **Looks from Appearance stay**: after a trip to another area, Death wore his armor's own look again until the setting was changed.
- **Collectibles on the map**: eight were listed on the wrong map and got no icon where they are, among them the Lost Relic at the dock
  below the Gilded Arena, two in the Kingdom of the Dead and five in the past of The Black Stone.
- A black area with straight edges behind the title menu, with some saves: the area's ambient light was cut off where it reached past
  the camera's view distance.
- **Skeleton bones no longer stop Death**: a killed skeleton's bones lie around for a few seconds, and a few of them together
  could hold him like a wall. He walks through them now; they look as before.
- **Push balls that fell out or got stuck really come back now** (the Drenchfort, the Shadow Helm's rotating bridge, the Abyssal
  Forge): DS2Fix had this since v0.5.0, but it moved only the ball's picture and not its weight, so the ball was gone again at
  once. A ball that falls out of its room is back after 3 seconds, one wedged on the bridge after a minute.
- **The Soul Arbiter's Maze**: its book called every level Complete and its Secret found, also the ones you had never finished.
  Now only what you have done is marked. The minimap, an empty circle inside the maze's levels, is hidden there.
- **Mod Settings**: clicking the lowest row of a page that scrolls changes it, instead of only moving the page. The strip with
  the tab icons no longer has an empty end when you play with the keyboard.
- **Controller remapping**: the prompts in the game (the button over Talk, "Switch Forms" and the others) show the button you
  gave the action, not the game's own one.
- **White screen after leaving a menu**: players reported that the white wipe that closes the inventory or the map can stay on
  the screen for good, with no button working. It happens when the game loads faster than the wipe gets ready; DS2Fix now waits for it.
- **Teleport Slash goes to the enemy you locked on to**, also when that enemy stands higher or lower than Death and another one
  is closer to his height. The game often picked the other one.
- **Render scale below 100 %**: lamps and candles lit the wrong places, so dark rooms were partly black, and the glow of bright
  things came from the wrong part of the picture. Both look as at full size now.
- **The Foundry, all three heartstones**: Karn is asked again when he leaves one lying for 30 seconds. New for the first one (the room
  doesn't collapse a second time), and it really works for the third now: that fix was in since v0.6.1, but it waited for the
  fight in that room to be over, and the fight only starts once he has the stone.
- **Blackroot on wide screens**: the black bar behind his name goes on to the screen's edge, as in the other menus.

## v1.0.0

The first full release: everything from the 0.x versions, plus:

### Fixes
- **Pause menu after a resolution change**: changing the resolution while the pause menu is open no longer leaves out its
  last rows (Mod Settings and Quit Game); every row is drawn again at the new size.
- **No needless crash dumps**: a memory read that DS2Fix already handles safely could still write a crash dump in the
  background, with a short stutter. It no longer does. Real crashes are logged as before.

### Changes
- **License**: DS2Fix is now under the MIT License. `LICENSE` and the notices for the code it uses
  (`THIRD_PARTY_NOTICES.md`) are in the zip.

## v0.7.9

### Fixes
- **Soul Splitter: both souls keep the chosen look**: with an armor look set in Appearance, the soul you weren't
  controlling after a split had no hands (gloves look); now the other soul's pieces get the look too.
- **Soul Splitter selected: nothing of the other gear**: with Soul Splitter selected, Death no longer shows Deathgrip on his
  arm, and no Deathgrip marks appear (Death's stone body after a split, enemies), so the gear button always splits or
  rejoins, as with any other gear selected. If you have Redemption, it is what the game keeps active under Soul
  Splitter, since it shows nothing on Death.
- **No footsteps after a split while walking**: splitting with Soul Splitter (middle click) while Death was moving left the
  other soul walking on unseen, so footsteps kept playing while you stood still. Death now stops for a moment before the
  split.
- **No dark strip at the right edge** (#8): at some camera angles in a few places (for example a courtyard in the Forge
  Lands) everything right of a straight line at the right of the picture went nearly black: a few pixels on a 16:9
  screen, a large part of the picture on a wide screen. A bug of the game: the ambient light of an area around the camera
  was drawn short of the right edge. It now reaches the whole picture.
- **Lights stay on after a resolution change**: changing the resolution or Fullscreen while playing put out some of the lights
  around you (such as the teal light on the roots of the Tree of Death's portal) until the area was loaded again. A bug of the game.
- **Construct aiming** (#7): riding a construct, the arm aims with the game's own aim camera again (to the side, wider view).
  DS2Fix's on-foot aim camera (centred behind, narrower) had replaced it.
- **Construct riding**: aiming a construct's arm no longer makes DS2Fix read the construct as Death (the game raised an error
  that DS2Fix caught, with a short stutter), and God mode no longer tops up the construct's health.
- **No crash from a resolution change during or right after a load**: a resolution change made just before a fast travel or another
  level load could take effect during the loading screen, or in the first seconds after it, and crash the game. It now
  waits until the load is over and the area has settled (15 s).
- **Ammo next to the gear icon on wide screens**: on screens wider than 16:9 the pistol's ammo sat far to the left of the gear icon.
  It, the overheat meter and the Soul Splitter prompt now keep the distance they have at 16:9.
- **Menu bars reach the screen's edges on wide screens**: the black bar with the buttons and the one behind a page's title run off
  the screen at 16:9, but ended inside the picture on wider screens. They now go on to the edges in every menu.

## v0.7.8

### New
- **Hide the Cheats tab**: for anyone who finds the cheats too tempting, set `ShowTab = 0` under `[Cheats]` in DS2Fix.ini
  and restart the game. The Cheats tab is gone and every cheat stays off; your cheat settings are kept for when you set it back
  to 1. The "collect all" buttons go with the tab. `[Cheats] ShowTab`

### Changes
- **DS2Fix version easier to read**: on the Mod Settings page it is now in the top right corner of the screen, bigger,
  white and bold, instead of small and grey over the title's brush stroke.
- **DirectX 9 is saved when Vulkan isn't supported** (#2): if your graphics card or its driver can't run Vulkan, DS2Fix now
  saves DirectX 9 as your renderer once the game is up, and tells you once. You can change it back in Mod Settings > Graphics > Renderer. `[Graphics] Renderer`

### Fixes
- **Item popup centered on wide screens** (#6): the big popup for a new ability or key item sat left of the middle on
  screens wider than 16:9, the same bug of the game as the pause menu. It and the game's other full-screen popups of
  that kind are now centered.
- **Menus fill wide screens**: the background of the character menu and Mod Settings covers the whole screen instead of ending
  beside the page with black next to it, the world map no longer has a grey block beside it that stops above the bottom, and the
  fade as a menu closes covers the whole screen (it left the right side out).
- **Title, credits and death screen fill wide screens**: the Start Game screen, the save list, the autosave notice, the credits
  and the death screen no longer end at a 16:9 block in the middle (the credits and the death screen sat at the left edge).
- **Shop popups on wide screens**: the dark background behind the "Random Item" and quest reward popups covers the whole
  screen (it stopped at 16:9 and left bright strips on both sides).
- **Potion icons under the health bars on wide screens**: with a HUD layout preset they were too far to the right of their place.
- **Death missing in the inventory after a resolution change**: switching to a resolution under 1024 pixels high while playing
  (such as 1600x900) left the inventory without Death until the next start. The portals' pictures are sized again too.

## v0.7.7

### New
- **Gear switching and potions together on the controller**: Mod Settings > Controller > **Gear buttons** has a new choice,
  **LB + D-pad**, and it is the default: hold LB (the Wrath button) and press D-pad left / right for the previous / next gear; D-pad left / right
  alone stay the health and wrath potion, at once as in the game. A press made with LB held never uses a potion, also
  when you let go of LB first. If you moved the Wrath button or the potions to other buttons, the pair follows them.
  **Off** turns it off, and gear on the D-pad instead of the potions is still there (**D-pad**). If your DS2Fix.ini already
  names gear buttons it keeps them: pick LB + D-pad once to get both. `[Gear] ControllerHold`

### Fixes
- **Pause menu centered on wide screens** (#5): on screens wider than 16:9 the pause menu and the game's other lists sat
  left of the middle, and their dark background stopped partway across the screen (a bug of the game). They are now in
  the middle and the whole screen is darkened, also behind the Yes / No questions.
- **Minimap in the corner on wide screens**: on screens wider than 16:9 the game leaves the minimap well inside the picture
  (551 pixels from the right edge at 3440x1440) while the rest of the HUD moves outward. It now sits in the bottom right
  corner, as far from the edges as on a 16:9 screen, with the HUD layout presets Original, Compact and Large; its markers,
  Dust and the waypoint go with it. Centered keeps it in the middle area, and your own Custom values stay as they are.
  16:9, 16:10 and 4:3 screens are unchanged.
- **Possible crash right after a menu closes**: DS2Fix could look at a menu picture the game had just thrown away. It now
  forgets it the moment the game removes it.
- **Gilt counter in its place after a resolution change**: with a HUD layout preset, changing the resolution while the
  gilt counter was not showing could put it in a wrong place, and keep it there in later sessions. It is now placed when it
  next shows; a wrong place already saved with a preset corrects itself the same way. Custom values are left alone.
- **Yes / No questions without the big gap**: the boxes that ask before Quit Game, Restart from checkpoint and other choices
  are now really sized to their text, as intended since v0.5.0; until now they kept the game's empty space above Yes.

## v0.7.6

### Fixes
- **The game starts again on graphics cards Vulkan doesn't work with** (#2): since v0.7.4 the game crashed right at the
  start when the bundled Vulkan renderer (DXVK) found no graphics card it can use, for example with older AMD drivers.
  It now runs on DirectX 9 in that case. If a start on Vulkan crashes or stops for any other reason before the game gets
  going, the next start uses DirectX 9 too. A message in the menu says so, and Mod Settings > General > Try Vulkan again
  switches back. Your Renderer setting stays as it is.
- **The controller's D-pad left / right are the potions again** (#4): DS2Fix's next / previous gear buttons sat on them by
  default, so the health and wrath potion buttons did nothing. The gear buttons are now off by default, and Mod
  Settings > Controller has a switch for them, **DS2Fix gear buttons** (it works with Controller remapping off too): on
  puts them on D-pad right / left, and the two rows below move them to other buttons. While they are on, the potions
  are only in the radial menu. If your DS2Fix.ini already names buttons it keeps them: switch the row off to get the
  potions back. The rows of those two buttons are now called
  Health potion and Wrath potion. `[Gear] ControllerNext`, `ControllerPrev`
- **Character Stats panel on wide screens** (#3): in the character menu, the medallion with the XP, health and wrath bars
  stuck out of the panel's right edge on 21:9 screens and stood beside the menu on 32:9 (a bug of the game). It now sits
  on the panel at any screen shape.

## v0.7.5

### New
- **Even faster loading screens**: fast travel, area changes and Restart from checkpoint take about a quarter less
  time (a travel 3.1-3.4 s -> 2.1-2.6 s, Restart from checkpoint 2.4 s -> 1.8 s at 60 FPS, DirectX 9 and Vulkan). The
  game's loader now gets its work back from the main thread within a fraction of a millisecond instead of once per
  frame.
- **Render scale with FSR 1**: the 3D picture can be drawn at 50 to 100 % of the screen size and scaled up with AMD
  FidelityFX Super Resolution 1 (or plain bilinear) before the HUD, for more frame rate on weaker PCs; the HUD and menus
  stay sharp, and the inventory's 3D Death is drawn at full size. 100 % (off) by default. Mod Settings > Graphics >
  Display; the upscaler in DS2Fix.ini.
  `[Graphics] RenderScale`, `Upscaler`
- **No dark shade behind subtitles**: the dark gradient the game fades in over the bottom of the screen with every
  spoken line is gone; the subtitle text stays. On by default; turn it off for the game's look. Mod Settings >
  Accessibility > Vision > Hide dialogue shade. `[Subtitles] HideShade`
- **Anisotropic filtering**: floors, roads and walls stay sharp at a shallow angle (Game, 2, 4, 8 or 16; Game by default).
  Shadows, the HUD and the post effects are left alone. Mod Settings > Graphics > Detail. `[Graphics] Anisotropy`
- **SMAA anti-aliasing**: DS2Fix's own SMAA smooths jagged edges of the 3D picture before the HUD (Off by default).
  Mod Settings > Graphics > Detail. `[PostFX] Antialiasing`
- **Brightness, contrast and saturation** for the 3D picture (not the HUD), 0.5 to 1.5, 1.0 = unchanged (default). Photo
  mode's sliders work on top of them. Mod Settings > Graphics > Picture. `[PostFX] Brightness`, `Contrast`, `Saturation`
- **Movable minimap**: with the HUD layout preset at Custom, the minimap can be moved and resized like the other HUD
  parts; its quest markers, Dust and the waypoint stay on it at any place, size and screen shape. Mod Settings >
  Interface > HUD layout > Minimap (`[HUDLayout] MinimapX / MinimapY / MinimapScale`).
- **DS2Fix version in game**: the Mod Settings page shows the DS2Fix version next to its title, so you can tell
  which version you run without opening the log.

### Fixes
- **Freeze when the sound device changes** (#1): the game could freeze for good when Windows' playback device went away
  or changed while the game ran (reported right after turning a controller back on). A lock-up inside the game's old
  XAudio2 sound library is avoided.
- **No false crash dumps**: a check on the ground under Death no longer touches an object the game has already freed
  (after a long fall), which wrote a crash dump without a crash and could take the place of a real crash's dump.
- **Skip prompt in story cutscenes**: in the game's own skippable cutscenes (the story scenes, the portal
  video scenes) a key press now always brings up the Skip prompt; before, W or Enter often showed nothing and only a
  click did. Enter, Space or a left click then skips; movement keys never do.
- **Gear icon after the pause menu**: the gear icon no longer moves by a pixel or two for a moment after a menu
  closes.
- **Resolution changes in Options**: changing Video Resolution while playing to a size smaller than the screen no
  longer leaves a band of garbage at the bottom of the picture; the new size shows with black bars, as when the game
  starts at that size.
- **Rarity in item names, shops and the tome**: in the merchant and Vulgrim screens and in the Serpent Tome's item
  picker a name made too long by **Show item rarity** / **Mark too-high levels** is now shown a little smaller (down
  to 60 %) instead of being cut, as in the inventory: in the list rows and in the highlighted item's name.

## v0.7.4

### New
- **Vulkan is the default renderer**: with the frame rate fix below it runs faster than DirectX 9 everywhere I measured, with
  steadier frames (1 % lows about twice as high). Picks DirectX 9 by itself if Vulkan can't start. A DS2Fix.ini that
  already says `Renderer = DirectX9` keeps it. Mod Settings > Graphics > Display > Renderer.

### Fixes
- **Much higher frame rate** (DirectX 9 and Vulkan, #1): a DS2Fix check on the player (behind gear switching and the gun
  keys) asked Windows about memory in a way that got slower the longer you played. It ran many times a frame and took
  most of the game's CPU time. It now checks at most every half second. In my tests: about 190 fps instead of 46-72
  in a busy cave, and 30-80 % more elsewhere.
- **Soul Splitter keeps the camera**: a split no longer pulls the camera in closer (it kept jumping from ~160 to 120),
  and a rejoin no longer swings the view behind Death and through him: the camera keeps its distance and view.

## v0.7.3

### New
- **Lock-on toggle (pad), aim assist, auto-run key and camera turn keys** (all off by default; Mod Settings > Controls >
  Accessibility): the rows are no longer greyed out. **Lock-on toggle (pad)**: a press of LT locks on, the next press
  lets go (menus end it). **Aim assist** (0-100%) pulls the view onto the enemy under or next to the reticle
  while aiming; **Auto-run** starts and stops running forward on a key (left / right steer, Back stops it, menus end
  it); **Cam left / Cam right** turn the camera with keys, like the mouse.
- **Possessed weapons' frames in red**: in the inventory grid (and its overview of equipped items), the possessed
  weapon's sacrifice list and the merchant lists, a possessed weapon's tile frame (and its equipped border) is now
  the same red as its name (no pink), instead of the game's pale frame.
- **Game version notice**: on a game version DS2Fix isn't made for (such as Steam's publicbeta branch), Mod Settings >
  General starts with a **Game version** row that says which features are off and how to get the right version back
  (Steam: Properties > Betas > None, or Verify integrity of game files); the title / pause menu shows it once per
  session, and the rows of those features are greyed out with "Not available in this game version". The notice
  names the Steam beta branch when one is selected. The problem report's `summary.txt` says it on its first lines
  (game build with file version, size and time stamp; the Steam branch).
- **Problem reports say more**: when you export a report from Mod Settings you can type one line about what happened
  (optional; Enter on an empty line is fine, Esc cancels); it goes to the top of `summary.txt`. The summary now also
  names other software in the game: mods in the game folder (ReShade, DXVK, CreamAPI, ... by their version info),
  overlays (Steam, Discord, OBS, RivaTuner, NVIDIA, Overwolf, Wallpaper Engine, ...) and overlay programs running,
  with a warning when something sits between the game and Direct3D 9; and the last 30 s before the export: keys and
  buttons pressed with the game action they're bound to (nothing you type is recorded), Death's moves, menus opened
  and closed, loading screens, travels and gear changes. Always on, costs next to nothing.
- **Problem reports explain stutters**: a frame that runs long now says what the game was waiting in, e.g. `waiting
  in: nvgpucomp64.dll (shader compile) 80%, d3d9.dll (Direct3D) 20%` (the graphics driver, a shader compile, an
  overlay such as Steam / OBS / Overwolf / RivaTuner, a d3d9 / dxgi proxy, the game's own code, disk reads, a sleep
  or a wait), and the per-minute performance line sums up the stalls ("stalls: 6, mostly in ..."). Always on, costs
  next to nothing.
- **Problem reports catch sudden screen darkening**: when the whole picture turns much darker (or brighter) from one
  frame to the next while the camera stands still or turns slowly (most of the picture changing at once), or stays
  far darker than the area was for a few seconds, or when only the shaded parts of the picture turn darker (or
  brighter) while the sunlit parts stay, DS2Fix.log notes where (camera, Death's place, the area's ambient
  light boxes around the camera, the frame rate), and the report's `summary.txt` lists the last few under "Screen
  darkening events". Always on, costs next to nothing.
- **Cut weapons in chests** (off by default; Mod Settings > General > Loot, `[Loot] CutWeapons`): five finished
  weapons the game never hands out, an axe and claws (from level 17) and a Noss hammer, polearm and tonfa (from level
  24; the polearm and tonfa are the models of the legendaries Belial and the Ice Dragon weapon), can come out of chests, with
  the same chance as the other models of their kind and level and random stats like them.

### Fixes
- **No hang when closing right after a story video skip**: the game waited forever at exit for Steam leaderboard
  lookups whose answers could no longer arrive; the close now goes on after 2 s.
- **No false crash entry from Death Grip**: the movement log no longer trips a caught access violation (logged with a
  crash dump) when Death Grip aims at a target other than a grab point.
- **Keyboard and mouse skip the opening story video**: in the new game / New Game Plus opening video, Space or a
  left click skips it, Esc or any other key shows the Skip prompt and Enter confirms it. With a controller connected
  the game ignored the keyboard and mouse there; the controller works as before.
- **Climbing a pole no longer stalls on Jump**: holding the stick away from the pole (climbing) and then pressing
  Jump stopped the climb for a moment and did nothing else; now the climb goes on as in the original game. Stick away
  and Jump pressed together still jump off.
- **Wall run off a pole works again** (0.7.2 could get stuck in the intro): on a pole or pillar beside a wall, holding
  the stick toward the side and pressing Jump runs along the wall again as in the original game. 0.7.2's easier jump off
  poles hid that sideways stick when it also pointed away from the pole, so Death only leaned and the wall run never came.
- **Hard-edged light patches inside areas**: 0.7.2's fix for the darkening inside an area's ambient light left
  straight-edged lighter or darker patches on the ground and rocks where two areas' light overlap (e.g. the icy caves
  at the start of the story). The darkening fix now cleans up after itself like the game does, so the patches are gone.
- **Shade switching in the outer part of an area's light**: with the camera in the outer half of an area's ambient
  light box (measured near Vulgrim, by the Weeping Crag's dungeon entrance), the shaded ground and rocks could turn
  darker or lighter as the camera turned. The darkening fix counted the camera as inside a box only in its inner half;
  it now uses the whole box.
- **Cave wall going black at one camera angle**: in a cave (area Z2_OS_08_06) the wall over
  the archway turned black when the camera turned past one angle and came back when it turned back. One of the area's
  light boxes is missing its light data and drew black over its neighbour's light whenever the game happened to draw it
  second. DS2Fix now leaves that broken box out, so the wall keeps its light at every angle.
- **Dust frozen in the air after a fast travel**: right after loading a save, a fast travel or a level change Dust
  could hang in the air near Death for half a minute, because DS2Fix only noticed him once he had perched on Death.
  He is now found at once and sent back to Death within about a second.
- **Camera on lifts**: on a moving lift the camera now keeps its height and angle to Death, going up and going down,
  instead of ending far above him looking down or below him looking up (the Kingdom of the Dead dungeon lift).
- **No error report after a travel while split**: travelling right after Soul Splitter could make DS2Fix's gun
  key check read the body the game was taking apart, which wrote a crash dump (the game went on). That body is no
  longer read.
- **Faster start of every load**: after a travel or Restart from checkpoint the game waits about 110 frames before it
  starts loading, which at the 60 FPS loading cap was 1.7-1.9 s of a loading screen with nothing happening. DS2Fix now
  runs those frames at 240 FPS (about 0.5 s), then the loading screen goes back to 60. Together with the faster
  unpacking a travel went from 5.3-5.6 s to 3.3-3.4 s. With `[FrameLimiter] MaxFps` under 60 it stays off.
- **Faster name lookups (Soul Splitter split ~2 ms shorter)**: the game keeps every name in one table with a fixed
  3,001 slots for about 46,600 names, so each lookup searched a chain of about 9 entries. DS2Fix gives the table more
  slots once it outgrows them (about 1 entry per lookup). Everything that copies names gets quicker; the Soul Splitter
  split, which copies Death's whole inventory for each soul, went from about 22 to 20 ms in a test.
- **Camera editor without the pause menu**: choosing Camera editor on the Mod Settings page no longer shows the pause
  menu for a moment on the way back to the game. The menus now close by their own Back instead of Esc presses, and the
  pause menu is never drawn in between.
- **Appearance... without the pause menu**: choosing Appearance... on the Mod Settings page no longer shows the pause
  menu for a moment on the way to the inventory; the menus close the same way as for the camera editor.
- **Shop key letters over controller buttons**: with a controller connected, the shop showed Q / E / A / D over the
  game's LB / RB / LT / RT after a keyboard key was pressed. The letters (and the category bar's left box) now
  follow the prompts the game itself shows; the name editor's button bar does the same.

## v0.7.2

### New
- **Shop key icons**: with keyboard prompts, the empty key boxes beside the Buy / Sell tabs and the item category bar
  in the merchant screens now show the keys that switch them: **Q** / **E** for Buy / Sell, **A** / **D** for the
  categories (the box left of the category bar, which the game hides on PC, is shown for A). A key you bound to a menu action yourself (which then keeps that action) is not shown. With a controller
  the game's LB / RB / LT / RT stay.
- **Problem reports show Death Grip swings and wall runs**: DS2Fix.log now notes every Death Grip hook, zip, catch
  and miss, wall run, pole, fall and fall out of the level in one short line (where Death was, which way he moved,
  the hook he aimed at, the camera, the frame rate and whether the button press arrived), and marks Death moving
  backwards in a swing or wall-running right after a hook. Export a problem report right after a bad swing: its
  `summary.txt` lists the last two minutes. Always on, costs next to nothing.
- **Easier jump off poles**: on a pole or climbable pillar, Jump with the stick at rest now jumps off backwards, away from
  the pole (before: nothing happened), and pushing the stick away from the pole with Jump jumps off anywhere on it
  (before: with the camera along the pole's chain that climbed instead). Stick + Jump toward the sides and climbing
  with the stick alone work as before. Keyboard and controller.
- **Faster loading**: the game's archives are unpacked by the faster zlib-ng (the same data, byte for byte), so loads
  take less time (the unpacking part about a third less). A further speed-up of the first stretch of each loading
  screen (up to about 2 s per travel) comes in a later update, once it has been checked on slower PCs.
- **Controller Bindings**: your own controller buttons, one per action (jump, attack, interact, evade, lock on, wrath,
  gear, aim, Dust and the rest), in Mod Settings > **Controller**: turn on **Controller remapping** (off by default),
  choose an action and press the button you want; if another action has it, press it again to swap the two. The
  Move List's button pictures follow. Menus always use the standard buttons; Start and Back never move.
  **Reset controller buttons** in the Controller tab puts them back. Soul Splitter's gear button follows the gear
  action to its new button.
- **Gear buttons set in the Controller tab**: the controller buttons that step through gear (D-pad right / left) are
  now set in Mod Settings > Controller, rows **DS2Fix: next gear** / **DS2Fix: prev gear** (choose, press a button),
  also with Controller remapping off; the Gear section's "Pad next / prev gear" rows are gone. Picking a button a game
  action uses swaps them (next gear on D-pad down puts Secondary weapon on D-pad right). Your `[Gear]` settings are
  kept.

### Fixes
- **Death Grip swings hanging at low frame rates**:
  after grabbing a ceiling hook, Death lets go into the swing only in a short moment of the grab (about 0.43-0.5 s
  in). One slow frame across that moment (a frame spike of 100 ms or more, or a steady 12 FPS) skipped it: Death hung
  on the hook for two seconds, turned round and fell backwards. Such a moment stepped over in one frame now still
  counts, for every move the game times this way.
- **Quick presses at low frame rates**: the game reads keys, mouse
  buttons and the controller once per frame, so a press let go before the next frame was lost: at 20 FPS about half
  of the quick taps, and in a frame spike even an ordinary press. In a Death Grip swing that meant no grab and a fall.
  Such a press now counts for one frame; held buttons and releases are unchanged.
- **Whole picture darkening for a moment**: riding through the Weeping Crag (Z1_OS_06) the whole picture went about four times darker in one frame
  and came back about a second later, every ride. Each area has an ambient light box; with the camera inside one, the
  game's stencil marking of the box missed most of the screen at some camera positions, so the area's ambient light
  dropped out. With the camera inside an ambient box, DS2Fix now draws that box's light without the stencil test (it
  covers everything the camera sees from inside), for every area.
- **Soul Splitter on the controller**: with Soul Splitter selected (D-pad), **RT** now splits, and pressed again
  rejoins, as middle click does with the mouse. Before, RT did nothing there, so a controller could never split from
  the gear selection. As with middle click, a carried object, a Deathgrip target in reach or an aim already up still
  get RT; with any other gear selected RT works as before.
- **Soul Splitter rejoin with Deathgrip under it**: while
  split, RT or middle click rejoins again. With Deathgrip as the gear under Soul Splitter, the other body in view
  counted as a Deathgrip target, so the press went to Deathgrip and the souls didn't rejoin until the camera turned
  away. Unsplit, an enemy in Deathgrip's reach still gets the press.
- **Soul Splitter with Use Gear on another key**: with Soul Splitter selected (mouse wheel), the key or mouse button
  bound to **Use Gear** in Key Bindings now splits and rejoins. Before, only middle click did, so a player who had
  moved Use Gear to a key pressed it and nothing happened, while middle click split anyway. With Use Gear moved,
  middle click no longer splits and does what you bound it to. The mouse wheel likewise switches gear only while no
  other game action is bound to it.
- **Dust taking off and landing again in a loop**: 0.7.1 sent
  Dust back to Death when he hung frozen in the air with none of his perches nearby, but while Death rode on there he
  took off again, froze and was sent back, over and over. He now stays on Death where no perch is in range and takes
  off as usual once one is.
- The **Soul Splitter prompt** ("Switch Forms (Hold)" while split) is shown by default again (`[HUD] SplitterPrompt
  = Auto`), so new players see how to switch souls. An existing `DS2Fix.ini` keeps its value.
- Settings that are not ready yet (greyed out in Mod Settings: enemy randomizer, enemy level scaling, sound captions,
  menu narration, mono audio, flash reduction, the Controls tab's accessibility rows) now say **Coming in a later
  update**.

## v0.7.1

### New
- **Shop tabs on the keyboard**: in the merchant screens (merchants, Vulgrim, trainers) **Q / E** switch between Buy
  and Sell and **A / D** step through the item categories, as the controller's bumpers and triggers do. Keys you bound
  to a menu action yourself keep that action.
- **Hide head piece** (**General > Appearance**, `[Appearance] HideHeadPiece`, off by default): hides the part some
  shoulder armor puts on Death's head, such as the horns of the Abyssal shoulders, while the rest of the shoulder piece
  stays. Works with the armor's own look and with a look picked in Appearance..., in the game, in the inventory and in
  the catalog of looks, also on both souls after a Soul Split; applies at once.
- **New Game Plus again**: after finishing a New Game Plus run, the pop-up at the end ("start New Game Plus?") now
  comes again, so you can start another NG+ run with your level, gear and skills (before, the game offered it only
  after a first run). The new run is the game's own NG+ (same enemy scaling; you pick the difficulty again) and loads
  without DS2Fix too.
- **Rarity and level in item names** (now available): Accessibility → Text → **Show item rarity** (`[ItemPanel]
  RarityName`, on) writes the rarity after the name of weapons, armor and talismans: Common, Uncommon, Rare, Epic,
  Legendary, Possessed ("Possessed Double Scythes" shows as "Double Scythes (Possessed)"; a weapon you renamed keeps
  its name). **Mark too-high levels** (`LevelMarker`, off) adds "level too high" after the name of an item above
  Death's level. In the inventory, shops and the sacrifice screen; a name too long for its field is shown a little
  smaller instead of being cut.
- **Possessed weapons' names in red**: in the inventory, shops and the sacrifice screen a possessed weapon's name is
  now shown in the red of its outline on the ground, no longer in nearly the same gold as legendaries. The weapon's name at the top of the sacrifice
  screen too.
- **A possessed weapon is named once**: after it has a name, its popup no longer offers **Change Name**, and the greyed
  Upgrade row (which only played an error sound) is gone too, so the popup is one row shorter. The editor still opens
  by itself after the last level-up; leaving the name empty keeps the offer.
- **Problem reports say where the camera looked**: next to Death's place, summary.txt now has the camera's position
  and direction (yaw / pitch), for problems that show only from one direction, such as shadows that vanish at some
  view angles.

### Fixes
- **Dust frozen in the air**: when Dust took off
  from Death in a spot with none of his perches nearby (the Weeping Crag road, Z1_OS_06), he hung motionless in
  mid-air in his take-off pose until Death rode close to one, or for as long as Death stood there. After 1 s of that
  he is now sent back to land on Death (the game's own "idle on the player"); he flies off as usual once Death moves on.
- **Chests from level 21 on**: in the game's loot
  tables the small, medium and large chests' bands for levels 21-25, 26-28 and 29-30 were copies of the 1-9, 10-16 and
  17-20 ones, so a chest opened at level 21 or later fell back to early-game rarities (a medium chest at 21-25 was
  mostly Common, at 17-20 mostly Rare). From level 21 on every chest now rolls the rarities of its own 17-20 band.
  Item level, stats, gilt and enemy drops stay as they are; no game file or save is changed.

- **World map icons at high resolutions**: the map's icons (quests, Death, fast travel points, DS2Fix's collectibles
  and waypoint) were drawn the same number of pixels at every resolution, so at 1440p they were 3/4 and at 4K half
  their size at 1080p ("the icons on the map are very tiny"). They now keep the share of the screen they have at
  1080p at any resolution, also right after a resolution change; collectibles that sit close together are spread
  apart by the same share. Nothing changes at 1080p and below.
- **Reset Keys popup: no faint line round it**: a 1 px lighter line ran round a large rectangle behind the Reset Key
  Bindings question (where two darkening layers met). The popup now has one darkening layer and draws the game's ink
  frame itself.
- **Name editor after the last level-up**: maxing an unnamed possessed weapon on the sacrifice screen now opens the
  name editor once you are back in the inventory with the weapon selected (before, only Change Name in its popup
  offered it; the editor only came after the inventory's own upgrade popup, which this edition's sacrifice screen
  doesn't use).
- **Less background work in gameplay**: the load timing no longer times the game's waits outside loads (tens of
  thousands of calls a second); the load lines in DS2Fix.log are unchanged.
- **Deathgrip on large enemies with Soul Splitter selected**: with Deathgrip as the gear under Soul Splitter, middle click (or the gear key) next to an enemy
  Deathgrip can reach now Deathgrips it instead of splitting; with no enemy in reach it splits as before.
- **Speaker names for Absalom's fight lines** (`[Subtitles] SpeakerNames`): his taunts in the fight had no name
  because the DLC's Hunter has the same recordings; they are now named by where you are: Absalom in his fight and the
  Crucible, the Hunter in the Demon Lord Belial DLC. The same for Thane's shop lines, which the Mad Smith shares. Also
  named now: Wicked K, Ghorn, the Guardian, the Wailing Host, Belial and the Ice Dragon in their fights, Kargon's and
  Wicked K's Crucible lines, and a few of Vulgrim's lines (one about Samael showed "Samael").
- **Less heat with a frame cap**: the frame limiter (`[FrameLimiter] MaxFps`, and the 60 FPS cap on loading screens
  and in menus) now waits for the next frame on a high-resolution Windows timer instead of busy-waiting the last 2 ms
  of every frame: the main thread uses about 2 ms less CPU per frame at the same, exact frame rate. On Windows older
  than 10 (1803) it waits as before.
- **Pause menu at 30 FPS** (less heat while the game sits paused): behind the pause menu the game kept drawing the whole
  frozen world 60 times a second, as much CPU and GPU work as playing. The pause menu now runs at 30 FPS (CPU use of the
  game about 130 % -> 80 % of a core, GPU load about 80 % -> 40 % in a test); its sub-screens (Options, Mod Settings,
  ...), the inventory, map, radial menu and photo mode keep their frame rate.
- **Still picture behind the pause menu** (less heat while paused): once the pause menu has been open for a moment,
  the frozen world behind it is drawn once and shown as a picture instead of being drawn again every frame. In a test
  at 30 FPS: GPU load about 38 % -> 10 %, the game's render thread 26 % -> 0-2 % and the graphics driver's thread
  27 % -> 4 % of a core (process 85 % -> 58 %). The menu, its darkening and DS2Fix's picture effects look the same;
  Options, Mod Settings, photo mode, the camera editor and a resolution change draw the world live again.
- **Horns cut off in the inventory picture** (the game's own camera): the tips of the horns the Abyssal shoulders put on
  Death's head ended in a flat line at the top of the 3D Death. The inventory camera now leaves room above his head;
  his feet stay where they were.
- **HUD layout from the first frame**: after Continue, a load or a travel the HUD no longer shows in the game's own
  layout for about a second and then jumps to your HUD layout preset (or your Custom layout): it appears in your layout
  right away (also after a resolution change).
- **Errors during a level change right after a Soul Splitter rejoin**: the gear wheel no longer reads Death's body
  while the game is taking it apart (it caused a few caught errors and a crash dump in the log, no crash).
- **Shorter Soul Splitter split frame** (a game inefficiency): each split copied Death's inventory, quests and gifts
  into the game's player record three times with the same content (once per soul, and again right after the split).
  The two copies inside the split are gone; the game's own copy right after it stays (DS2Fix makes one a frame later
  if it ever doesn't come). Gilt from pickups still flying to Death is credited exactly as before. The split's game
  work went from 40 to about 25 ms in a test, and the split no longer shows as a long frame. Rejoins were already
  instant.

## v0.7.0

### New
- **Accessibility tab** in Mod Settings (between General and Cheats, with its own icon).
- **Colour-blind filter** (off): Accessibility → **Colour-blind filter** (`[Vision] ColorBlind`: Protanopia,
  Deuteranopia or Tritanopia) shifts colours that are hard to tell apart so they differ again, with a strength
  (`ColorBlindStrength`, 100 %) and optionally over the HUD and menus too (`ColorBlindHud`, off).
- **Centre dot** (off): Accessibility → **Centre dot** (`[Vision] CenterDot`) shows a small dot in the middle of the
  screen during gameplay, against motion sickness, with a size (`CenterDotSize`, 3 px at 1080p) and opacity
  (`CenterDotOpacity`, 100 %). Hidden in menus, cutscenes, dialogue and photo mode.
- **Subtitle size and background**: Accessibility → Subtitles → **Subtitle size** (100-200 %), **Subtitle
  background** and **Background opacity**: larger subtitles that stay on screen, with a dark box behind them.
  `[Subtitles]`
- **Speaker names in subtitles**: "Thane: ..." in front of a line, for every character who has dialogue (Death,
  Thane, Karn, Nathaniel, the Chancellor, the Judicator, ...), in the game's own spelling where it has one.
  `[Subtitles] SpeakerNames`
- **Larger menu text**: Accessibility → Text → **Menu text size** (100-150 %) for item descriptions, DS2Fix's item
  panel text, the Mod Settings tooltips and the pause menu. `[MenuText] Size`
- **No blur at 0 % camera shake**: Controls → Camera → **Camera shake** (`[Camera] Shake`) now also scales the screen
  blur that comes with hits, landings and slams; at 0 % there is no shake blur at all, cutscenes included.
- **Controller tab** in Mod Settings (right after Controls) for **Controller remapping**: give any controller button
  another button's action or none, and **Swap sticks**; each row shows the button's icon and the icon of what it does
  now. Gameplay only, menus keep the standard buttons. Disabled for now: its rows are greyed out until it has been
  checked in game (see below). `[Controller]`
- **Name your possessed weapon**: once a possessed weapon has all its levels, its item popup in the inventory shows
  **Change Name** (the console version's option) in place of the greyed Upgrade. Type the name over the item header:
  Enter accepts, Esc cancels (both also in the menu's button bar, clickable), an empty name brings back the weapon's
  own name. The editor also opens by itself after the level-up that maxes an unnamed weapon. Up to 32 characters,
  kept in your save and shown on every screen. On a controller in Big Picture / Steam Deck, Steam's on-screen
  keyboard opens.
- **Turn Death in the inventory**: press the left mouse button on Death and drag left / right to turn him (a drag
  across the picture is one full turn), or push the right stick left / right. He faces front again each time the
  inventory opens. Clicks on items, the grid and the prompts work as before.
- **Key combos with mouse buttons**: on the Key Bindings screen, hold Shift, Ctrl or Alt and press the middle mouse
  button or Mouse 4 / 5 to bind a combo such as Shift + Mouse 4 (the left / right buttons stay plain, they click the
  menus). While the prompt waits for a key it now says that combos can be bound.
- **Skipping scenes can be switched off**: Controls → Scenes → **Skip in-game scenes** (`[CutsceneSkip] Enabled`,
  on). Off: no Skip prompt and no skipping in any scene or video. Next to it, **Show skip prompt** (`[CutsceneSkip]
  ShowPrompt`, on): off hides the Skip prompt while Space, Enter or a left click still skip at once.
- **Disabled for now** (built, greyed out until they have been checked in game; their ini lines are ignored):
  sound captions (being redesigned), menu narration, mono audio, flash reduction, item rarity and "level too high"
  in item names, the accessibility controls (lock-on toggle on a controller, hold to mash, aim assist, auto-run,
  camera turn keys) and controller remapping (the Controller tab).

### Changed
- **New defaults** (a fresh `DS2Fix.ini`; settings you already have stay as they are): field of view 1.7
  (`[FOV] Scale`); no black bars when locked on and in cutscenes (`[Camera] NoLockOnBars`, `NoCutsceneBars` = 1);
  graphics preset Original (`[Graphics] Preset`: stable lighting off, shadow resolution Game, the rest as before);
  HUD layout preset Compact, worked out for your screen the first time the HUD shows (`[HUDLayout] Preset`); Soul
  Splitter prompt and wrath quick menu hidden (`[HUD] SplitterPrompt`, `WrathMenu` = Hidden); boss name at the top
  (`[HUD] BossName` = Top); story recap skipped on load (`[IntroVideos] SkipRecap` = 1); subtitle background and
  speaker names on (`[Subtitles] Background`, `SpeakerNames` = 1); centre dot opacity 100 % (`[Vision]
  CenterDotOpacity`; the dot itself stays off).
- **One row per HUD part**: Interface → HUD has a row for each part (health bars, potions, gilt and coins, gear icon,
  minimap, button prompts, boss health, combo counter, target reticle, Soul Splitter prompt, wrath quick menu) with
  **Auto** (the game's behaviour), **Hidden** and, for the parts the game fades out, **Always shown** (`[HUD]
  HealthBars`, `Potions`, `Gilt`, `GearIcon`, `Minimap`, ... = `Auto` / `Always` / `Hidden`). They replace the
  separate Hide ... and Always show ... rows; your older settings still count until you change the row. New: the
  health bars, the potion slots, the gear icon (with its ammo pips, overheat meter and Soul Splitter prompt) and the
  controller's wrath quick-select cross can be hidden; Minimap = Hidden hides the whole minimap, and Gilt also covers
  the Boatman coin counter.
- **Esc pauses in every scene**: Esc always opens the pause menu, in story cutscenes, videos and the short scenes
  DS2Fix makes skippable, and never skips one. Skip with Space, a left click or Enter; on keyboard and mouse the Skip
  prompt shows the left mouse button as its key (menus keep Esc for Back). A controller keeps the game's buttons.
- **Mod Settings tooltips** show right below the row the mouse rests on (above it near the bottom of the screen), so
  they no longer cover the setting's name and value, and the rows under them no longer show through.

### Fixes
- **Rare crash when closing the game or leaving an area** (a game bug): some lit objects (e.g. the glowing locks and
  keys on the way to Samael) released their light twice; now and then that crashed the game on exit.
- **After the end credits** and after loading a save from the title, DS2Fix no longer reads the player of the world
  that just closed (errors in the log, and a needless crash report).
- **Pause menu rows**: Mod Settings, Restart from checkpoint and Photo mode could still go missing on reopening the
  pause menu in a rare case.
- **The HUD stays hidden**: with the whole HUD hidden (H), a gear change no longer brings back the gun's ammo pips,
  and the boss health bar no longer shows up when a boss fight starts; the overheat meter, Soul Splitter prompt,
  potion slots and wrath quick menu stay hidden too. Hiding only the boss health bar now holds during the fight.
- **Skip prompt over the subtitles**: while a subtitle line is up, the button prompts (the Skip prompt among them)
  move out of its way, with every HUD layout, corner and subtitle size.
- **No stutter every 10 seconds with ambient occlusion on**: DS2Fix's ambient occlusion no longer makes the game
  wait for the graphics card every 10 s (a short freeze each time, also when leaving menus).
- **Space skips dialogue lines again** after a talk that ended at its topic choice (a game bug).
- **Key combos survive a reinstall**: DS2Fix also keeps the combos next to the game's own key bindings, so deleting
  and reinstalling the mod no longer leaves rows showing F14 / F15 instead of the combo.
- **Problem reports** no longer count the Soul Splitter split's short hitch (the game creating Death's second body)
  as DS2Fix's time.

## v0.6.1

### New
- **No black bars** (optional, both off): Controls → Camera → **No black bars when locked on** (`[Camera]
  NoLockOnBars`) and **No black bars in cutscenes** (`[Camera] NoCutsceneBars`, also finishers and other scripted
  moves) remove the letterbox bars the game slides in. Pre-rendered videos keep the bars that are in the video.
- **No "Random Item" popup for fixed items**: the popup only comes when a purchase's result is really random
  (Vulgrim's boxes); the Legacy Artifact just goes to the inventory. `[Shop] SkipFixedPopup` (on)
- **Sacrificing a legendary asks first**, with the game's own sacrifice question (the one it shows for possessed
  weapons): the item is destroyed, and what can happen to its special ability.
- **Dev toolkit** (for testers, in the developer menu): `boss=<name>` takes Death to a boss's arena and starts the fight, for 31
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
- **The overlay menu is the developer menu** (test tools, diagnostics, Export problem report). Every player setting is on the Mod
  Settings page; debug and tuning settings left it or were fixed (ability carry-over 10%, sound voice limit 256, 20
  backups per save slot, aim circle 45%, photos always added to Steam). The overlay's key and the per-slot look lists are set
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

## v0.6.0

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

## v0.5.0

### New features

**Mod Settings in the game's own menus**
- A **Mod Settings** row in the pause menu and the title menu opens the game's Options screen with DS2Fix's
  settings (same tabs and sections as the overlay menu, the game's own checkboxes and sliders). L2 / R2 switch tabs on a
  controller. Long tabs scroll with the focus or the mouse wheel and show a scroll bar.

**Restart from checkpoint**
- A **Restart from checkpoint** row in the pause menu, right after Resume. It asks first, then reloads your last
  checkpoint without going through the main menu (for when Death is stuck or fell out of the level). Not shown in
  cutscenes and dialogue.
- The confirmation boxes (this one and the game's own Quit question) are now sized to their text instead of
  leaving a big empty gap.

**Camera options**
- Overlay menu / Mod Settings → Controls → Camera, next to the field of view. Defaults are the game's own behaviour;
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
- Overlay menu / Mod Settings → General → Stability → **Export problem report** puts `DS2Fix_report_<date>_<time>.zip` on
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
- The pointer no longer vanishes from the game's menus after the overlay menu was open, and stays visible over the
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

- **Overlay menu** has five tabs (Graphics, Controls, Interface, General, Cheats) with section headings, and colour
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
- Colour is selectable: overlay menu → World Map → Waypoint colour (or `[Waypoint] Color` in the ini). Red by default.

**Menu scrolling**
- In the game's menus (options, key bindings, quests, ...), the mouse wheel and **W / S** move up and down the
  lists, instead of dragging the scroll bar. The right stick does the same on a controller.

**Skip the story recap**
- The narrated "story so far" screen shown every time a save loads is skipped; you get the normal loading screen
  instead. Own option: overlay menu → "Skip story recap on load" (`[IntroVideos] SkipRecap`), on by default.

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
  in the overlay menu under Controls). Default D-pad right / left.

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
  longer a setting (`[DamageNumbers]` is gone from the ini and the overlay menu).
- **Cleaner `DS2Fix.ini`**: developer test switches removed, the header explains the overlay menu, and key names are
  listed once at the top. Old keys in your existing ini are simply ignored, but replacing it with the new one is
  recommended (re-apply your values, or set them in the overlay menu).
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
- **In-game settings menu** (an overlay): every setting, with most changes applied live and saved to `DS2Fix.ini`.
- **Damage-numbers crash guard + crash log**: guards a likely crash with the damage display turned on, and writes
  a log and dump if the game does crash.
