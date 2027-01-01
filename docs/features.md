# DS2Fix features and settings

Everything DS2Fix does, with its settings. The [README](../README.md) is the short version, and
[development.md](development.md) explains how the code works. The release zip carries this file as `FEATURES.md`.

## Contents

- [Settings in detail](#settings-in-detail)
- [Fixes and features](#fixes-and-features)
  - [Fixes for game bugs and crashes](#fixes-for-game-bugs-and-crashes)
  - [Performance and loading](#performance-and-loading)
  - [Display and graphics](#display-and-graphics)
  - [Camera and controls](#camera-and-controls)
  - [Interface and menus](#interface-and-menus)
  - [Inventory and shops](#inventory-and-shops)
  - [Accessibility](#accessibility)
  - [World map, saves and extras](#world-map-saves-and-extras)
  - [Logs and problem reports](#logs-and-problem-reports)
- More about single features
  - [The camera editor](#the-camera-editor), [camera and aiming](#camera-and-aiming), [photo mode](#photo-mode)
  - [Gear switching and Soul Splitter](#gear-switching-and-soul-splitter), [controller
    remapping](#controller-remapping), [key combos](#key-combos), [one-handed play](#one-handed-play)
  - [HUD parts](#hud-parts), [HUD layout](#hud-layout), [skipping scenes](#skipping-scenes)
  - [Armor and weapon appearance](#armor-and-weapon-appearance), [naming a possessed
    weapon](#naming-a-possessed-weapon), [sacrificing weapons with special
    abilities](#sacrificing-weapons-with-special-abilities), [items that scale with Death's
    level](#items-that-scale-with-deaths-level)
  - [Blackroot's stone combinations](#blackroots-stone-combinations), [directions for the Soul Arbiter's
    Maze](#directions-for-the-soul-arbiters-maze)
  - [Sound captions](#sound-captions), [menu narration](#menu-narration)
  - [Cheats](#cheats)
- [Graphics presets](#graphics-presets) and [renderers](#renderers)
- [Restoring a save backup](#restoring-a-save-backup) and [undoing a level change](#undoing-a-level-change-in-a-save)
- [Reporting a problem](#reporting-a-problem)
- [Known game bugs and workarounds](#known-game-bugs-and-workarounds)

## Settings in detail

Choose **Mod Settings** in the pause menu (Esc) or in the title menu. The settings are in seven tabs: Graphics, Camera,
Controller, Interface, General, Accessibility and Cheats. Click a tab icon to change the tab, or use L2 / R2 on a
controller. The title names the open tab.

- Checkboxes, sliders and buttons work like the game's own options. A key setting asks for the next key you press (Esc
  cancels).
- Rest the mouse on a row to see a short explanation. With a controller, stay on a row for a second.
- A * after a name means that the change applies after you restart the game. Most other changes apply right away.
- Back (Esc, or B on a controller) returns to the menu you came from.
- Your DS2Fix version is in the top right corner of the page and, small, of the screen while
  playing (part of the HUD: the HUD key hides it).

Changes are saved to `DS2Fix.ini` at once. You can also edit that file with a text editor while the game is closed;
each setting is explained there. A few settings are only in that file. The lists below say so.

**F2** opens a developer menu with test tools. It has no settings, and you don't need it to play. Esc, F2 or B on a
controller closes it. Its key can only be changed in `DS2Fix.ini`: `[Menu] Key`, default F2.

## Fixes and features

In the lists below, the place of a setting is written like this: Tab > Section > **Setting**, then its values, then its
line in `DS2Fix.ini`. A feature without a setting is always on.

### Fixes for game bugs and crashes

These are always on and have no settings.

**Crashes and freezes**

| Fix | What it does |
|---|---|
| Freeze in loading screens and menus | On high-refresh monitors the game can hang there. DS2Fix runs loading screens and menus at 60 FPS and the pause menu at 30. Gameplay has no limit unless you set an [FPS cap](#performance-and-loading). |
| Damage numbers crash | Fixes the crash with very high damage while the game shows damage numbers, and gives the HUD more memory for long fights. |
| Sound device changes | The game no longer freezes for good when Windows' playback device goes away or changes, for example when you turn on a controller. |
| Startup freeze | The game could stop before the title screen because two of DS2Fix's changes went in at the same moment. They now go in one at a time. |
| Hang when closing | Closing the game right after skipping the opening story video could hang it. It now closes after 2 seconds at the latest. |
| Rare crash when closing the game or leaving an area | Some glowing objects released their light twice, which crashed the game now and then. |
| Green screen in cutscenes | A cutscene video whose sound never starts showed only a green screen with subtitles. After 2.5 seconds it now plays without its sound. |
| White screen after a menu | Players reported that the white wipe that closes the inventory or the map can stay on the screen, with no button working. It happens when the game loads faster than the wipe gets ready. DS2Fix waits for it. |
| Invisible menu | Opening two menus at once could leave one invisible while it held the controls. Such a menu is closed after a second, and you are back in the game. |

**Quests and progress**

| Fix | What it does |
|---|---|
| The Foundry: heartstones | Karn sometimes never picks up one of the three heartstones. When the stone has been on the ground for 30 seconds, DS2Fix asks him again, and he follows you as usual. |
| The Bloodless | Some players had the quest stay at 2 of 3. DS2Fix now also counts a Bloodless that something other than Death killed. One that already died uncounted in a save can't be brought back. |
| Push balls in the Drenchfort and the Abyssal Forge | A ball that fell out of its room, or that is stuck, goes back to its place. A solved puzzle is never undone, and a ball you hold is never moved. In the Shadow Helm the ball that wedges on the rotating bridge goes back after 60 seconds. |
| Stuck enemies in arena fights | The gates of an arena stay shut until every enemy is dead. An enemy stuck where Death can't reach it is moved back into the arena after 20 to 30 seconds and fights on. Only fights whose enemies are spawned are covered. |
| Level-ups wait for the end of a scene | A level-up during a scene could get the game stuck, for example when you meet the Archon in Lostlight. The level-up now comes as soon as you play again. You lose nothing. |
| Scenes that never end | A scene that is over but still running after 5 seconds, such as the Guardian scene after the Heart of the Mountain boss, now ends properly and the game goes on. |
| Uriel's barriers on Earth | A barrier that is still up 10 seconds after her scene is taken down while Death is in the room. |
| GnoMAD | If all four gnome statues were found but the Serpent Tome letter came empty, you get the Gnomad scythe and the quest is completed. This also works on saves where it already happened. |
| Phasewalker after Lilith | Players of the original game reported that it did not work at the first portal until they reloaded. DS2Fix equips it again after her scene, as a reload does. |
| Possessed weapon levels | Dropping a fully levelled possessed weapon and picking it up again no longer gives it 5 more levels. Weapons levelled this way before keep their stats. |
| Chests from level 21 on | From level 21 the game's chests rolled early-game rarities again: a medium chest gave mostly Common gear. They now keep the odds of levels 17 to 20. Item level, stats, gilt and enemy drops stay as they are. |
| BFA achievement | It unlocks once every other achievement is unlocked on Steam. The game's own count could stay one short. |

**Movement and combat**

| Fix | What it does |
|---|---|
| Climbing at high frame rates | Players reported that Death gets stuck on climbable walls, such as the vines in the Land of the Dead, at very high frame rates. DS2Fix measures his movement by time instead of by frame there, and also when he moves slowly along a wall. |
| Death Grip swings at low frame rates | A single slow frame could make Death miss the moment to swing, so he hung on the hook and fell. He now swings a frame later instead. |
| Quick presses at low frame rates | A key or button pressed and let go between two frames was lost. It now counts. |
| Teleport Slash on the locked enemy | With an enemy locked on, Death's Teleport Slash goes to that enemy, also when they stand higher or lower than he does. The game often picked another one. |
| Easier jump off poles | Jump alone now jumps backwards off a pole or climbable pillar. Holding the stick away from the pole and pressing Jump works anywhere on it. |
| Skeleton bones | The loose bones of a killed skeleton could stop Death like a wall. He walks through them now. Living enemies block him as always. |

**Picture and sound**

| Fix | What it does |
|---|---|
| Missing sounds | Sound effects such as a roll or a hit no longer go missing in busy moments. The sound engine has more memory and can play at least 256 sounds at once. |
| Stereo on headphones | Headphones or two speakers on a device that Windows treats as 5.1 / 7.1 lost most dialogue and the surround sounds. They now get a proper stereo mix. |
| Shadows at a wide field of view | Distant shadows no longer flicker, and no black patches cross the ground when the camera turns. |
| Sudden darkening | In some places, such as the road through the Weeping Crag, the whole picture went dark for a moment at some camera positions. It stays even now. |
| Dark strip at the right edge | At some camera angles everything right of a straight line went nearly black. The light now reaches the whole picture. |
| Lights after a resolution change | Changing the resolution or Fullscreen while playing no longer puts out some of the lights. |
| Dust frozen in the air | Dust no longer hangs motionless in the air when there is no perch for him nearby. |

**Wide screens (21:9, 32:9)**

| Fix | What it does |
|---|---|
| Pause menu and pop-ups | The pause menu, the game's other lists and the pop-ups for new abilities and items are in the middle, and the whole screen behind them is dark. |
| Menus fill the screen | The backgrounds of the character menu, Mod Settings, the world map, the title screens, the credits and the death screen cover the whole screen. The black bars behind titles and buttons go on to the edges, also in Blackroot's window. |
| Minimap | Quest markers, Dust, the waypoint and the other icons are on the minimap instead of beside it. The minimap sits in the corner of the screen (see [HUD layout](#hud-layout)). |
| Ammo and gear icon | The ammo, the overheat meter and the Soul Splitter prompt stay beside the gear icon. |
| Potion icons | With a HUD layout preset, the potion icons keep their place under the health bars. |
| Character Stats panel | The medallion with the XP, health and wrath bars sits on its panel at any screen shape. |

### Performance and loading

| Feature | What it does | Setting |
|---|---|---|
| Vulkan renderer | Draws the game through Vulkan instead of DirectX 9, with a higher and steadier frame rate in my tests. See [Renderers](#renderers). | Graphics > Display > **Renderer** (DirectX9 or Vulkan; default Vulkan; needs a restart) `[Graphics] Renderer` |
| FPS cap | Limits the frame rate during gameplay. 0 means no cap. Waiting for the next frame doesn't keep the CPU busy. | Graphics > Display > **FPS cap (gameplay)** (0 to 360, default 0) `[FrameLimiter] MaxFps` |
| Render scale (FSR 1) | Draws the 3D picture smaller and scales it up, for more frame rate on weaker graphics cards. The HUD, menus and text stay sharp. FSR also sharpens, at the strength of **Sharpen**. The screen goes black for a moment when you change it. | Graphics > Display > **Render scale** (50 to 100 %, default 100 %) `[Graphics] RenderScale`<br>only in `DS2Fix.ini`: **Upscaler** (FSR or Bilinear; default FSR) `[Graphics] Upscaler` |
| Faster loading | The same fast travel went from 5.3 to 2.3 seconds in my tests. Area changes and Restart from checkpoint load faster too. An FPS cap under 60 switches off a part of this. | Always on |
| Less stutter on high-refresh monitors | Above about 100 FPS the game lets background loading stretch a frame to 20 ms. DS2Fix keeps that work within a normal frame. | Always on |
| Many-core CPUs | On CPUs with 16 or more threads, the game's worker threads got in each other's way. The game now uses at most 8 of them for its job system. | Always on |
| Empty controller slots | Looking for a controller that isn't there could cost milliseconds. DS2Fix checks less often. A controller you plug in is found within about 2 seconds. | Always on |
| Cooler pause menu | The pause menu runs at 30 FPS in front of a still picture, for less heat. | Always on |

### Display and graphics

| Feature | What it does | Setting |
|---|---|---|
| Borderless fullscreen | A borderless window instead of exclusive fullscreen: instant Alt-Tab, and overlays work. Any Video Resolution fills the screen with its shape kept (black bars if it differs). With the game's **Fullscreen** option off, you get a normal window. | Graphics > Display > **Borderless fullscreen** (on by default; needs a restart) `[Borderless] Enabled` |
| Video options apply right away | Video Resolution, Fullscreen and VSync apply without a restart and are kept for the next start. Clicks land in the right place in a window. | Always on |
| Graphics presets | Sets the detail and effect settings at once. See [Graphics presets](#graphics-presets). | Graphics > **Graphics preset** (Original, Low, Medium, High, Ultra or Ultra+; default Original) `[Graphics] Preset` |
| Draw distance | Scenery and detailed characters stay visible further away. Higher values cost performance. | Graphics > Detail > **Draw distance** (0.5 to 3, default 1) `[Graphics] DrawDistance` |
| Stable lighting | The game dims lights depending on where the camera points, so cliffs and walls switch between lit and dark. This keeps every light at full brightness. | Graphics > Detail > **Stop light popping** (on by default) `[Lighting] StableLights` |
| Shadow resolution | The size of the real-time shadow maps. **Game** leaves it to the game's Shadow quality option. 8192 is the sharpest, for cards with 8 GB of video memory or more. Shadows baked into the levels don't change. | Graphics > Detail > **Shadow resolution** (Game, 2048, 4096 or 8192; default Game; needs a restart) `[Shadows] Resolution` |
| Ambient occlusion | DS2Fix's own soft shading in corners and where objects meet the ground. More detailed than the game's SSAO, so use only one of the two. 30 to 60 % looks natural. | Graphics > Effects > **Ambient occlusion** (0 to 100 %, default 0 %) `[PostFX] AmbientOcclusion` |
| Game's SSAO | Overrides the SSAO switch on the game's Options screen. **Game** leaves it to that switch. | Graphics > Detail > **Game's SSAO** (Game, On or Off; default Game) `[Graphics] GameSSAO` |
| Anisotropic filtering | Keeps floors, roads and walls sharp at a shallow angle. | Graphics > Detail > **Anisotropic filter** (Game, 2, 4, 8 or 16; default Game) `[Graphics] Anisotropy` |
| SMAA | Smooths jagged edges of the 3D picture. Text and icons stay crisp. It works together with the game's own anti-aliasing, which you can then turn down. | Graphics > Detail > **SMAA** (Off or SMAA; default Off) `[PostFX] Antialiasing` |
| Brightness, contrast, saturation | For the 3D picture, not for the HUD or menus. 1 is the game's picture. | Graphics > Picture > **Brightness** (0.5 to 1.5, default 1) `[PostFX] Brightness`<br>**Contrast** (0.5 to 1.5, default 1) `[PostFX] Contrast`<br>**Saturation** (0.5 to 1.5, default 1) `[PostFX] Saturation` |
| Film grain and sharpening | Two effects the game doesn't have. | Graphics > Effects > **Film grain** (0 to 100 %, default 0 %) `[PostFX] FilmGrain`<br>**Sharpen** (0 to 100 %, default 0 %) `[PostFX] Sharpen` |
| The game's own effects | Makes them weaker or stronger, or turns them off. Bright areas such as lava keep their colour with bloom above 1. The god rays also fade out smoothly as the sun leaves the view. | Graphics > Effects > **Depth of field** (0 to 2, default 1) `[PostFX] DepthOfField`<br>**Bloom strength** (0 to 3, default 1) `[PostFX] Bloom`<br>**Colour grading** (on by default) `[PostFX] ColorGrading`<br>**God rays** (on by default) `[PostFX] GodRays`<br>**Heat haze / distortion** (on by default) `[PostFX] HeatHaze` |

### Camera and controls

| Feature | What it does | Setting |
|---|---|---|
| Field of view | Widens the cramped gameplay camera. 1 is the game's view. Cutscenes keep their framing. | Camera > View > **Field of view** (0.5 to 2.5, default 1.7) `[FOV] Scale` |
| Camera editor | Tune the camera while you watch the game. See [The camera editor](#the-camera-editor). | Camera > View > **Camera editor** (button) |
| Camera position | How far behind Death the camera is, how high, and how far to the side. See [Camera and aiming](#camera-and-aiming). | Camera > View > **Camera distance** (0.6 to 2, default 1) `[Camera] Distance`<br>**Camera height** (-40 to 80, default 0) `[Camera] Height`<br>**Camera side offset** (-60 to 60, default 0) `[Camera] Side` |
| Camera turn speed | How fast the camera turns with the controller and the mouse while you walk, ride and climb. The camera keys follow it too. Aiming and riding a construct keep the game's own Aim Sensitivity (Options > Game). | Camera > View > **Camera turn speed** (0.5 to 3, default 1) `[Camera] TurnSpeed` |
| Camera shake | How strong the camera shakes from hits, landings and explosions, and the blur that comes with it. At 0 % there is no blur in cutscenes either. | Camera > Shake and black bars > **Camera shake** (0 to 100 %, default 100 %) `[Camera] Shake` |
| No black bars | Removes the bars at the top and bottom while you are locked on, and in cutscenes and finishers. You see the whole picture, and nothing is stretched. Pre-rendered videos keep the bars that are part of the video. | Camera > Shake and black bars > **No lock-on black bars** (on by default) `[Camera] NoLockOnBars`<br>**No cutscene black bars** (on by default) `[Camera] NoCutsceneBars` |
| Better aiming | You can aim up to 80 degrees upwards. The camera no longer zooms in, and the aim circle is small and has a fixed size. See [Camera and aiming](#camera-and-aiming). | Always on |
| Pickup guns | The big guns you carry, such as Salvation on Earth, have no recoil and a steady aim. Every attack also works on a Soul Splitter body. The game still doesn't let Death jump with them. | Always on |
| Photo mode | Free camera, filters and PNG screenshots, from the pause menu. See [Photo mode](#photo-mode). | Always on |
| Gear switching | The mouse wheel or the controller steps through your gear while you play. See [Gear switching and Soul Splitter](#gear-switching-and-soul-splitter). | Mouse wheel: always on<br>Controller > **Gear buttons** (Off, LB + D-pad or D-pad; default LB + D-pad) |
| Radial menu | The skills and items wheel follows the mouse freely. The mouse wheel steps to the next or previous item, and Tab closes it again. | Always on |
| Smooth keyboard movement | With W A S D Death turns smoothly instead of in steps of 45 degrees. Stopping and turning right around still happen at once. | Always on |
| Key combos | Bind Shift, Ctrl or Alt plus a key or mouse button in the game's Key Bindings. Choosing a key that is already taken offers to swap the two. See [Key combos](#key-combos). | Always on |
| PlayStation buttons | The button pictures in the game's menus, HUD, prompts and tutorials as PlayStation ones: the four shapes, L1 / R1 / L2 / R2, L3 / R3. DS2Fix's own menu uses the PlayStation names too. Auto shows them while a PlayStation controller is plugged in. Sticks, D-pad and the Start / Back arrows look as before. A texture mod's own button pictures are left alone. | Controller > **Button icons** (Auto by default) `[Controller] ButtonPrompts` |
| Controller remapping | Your own button for every action. See [Controller remapping](#controller-remapping). | Controller > **Controller remapping** (off by default) `[Controller] Remap`<br>Controller > **Swap sticks** (off by default) `[Controller] SwapSticks` |
| Skip scenes | Skips the short in-game scenes the game gives no skip for. See [Skipping scenes](#skipping-scenes). | General > Intros and scenes > **Skip in-game scenes** (on by default) `[CutsceneSkip] Enabled`<br>**Show skip prompt** (on by default) `[CutsceneSkip] ShowPrompt` |
| Alt-Tab | The game keeps running when you switch to another window, also right after launch. Minimized, it still nearly pauses. No key, click or controller input reaches it meanwhile. Alt-Tab and the Windows key never trigger a DS2Fix key. | Always on |

### Interface and menus

| Feature | What it does | Setting |
|---|---|---|
| Hide the HUD | One key hides the whole HUD and shows it again. Menus and key pop-ups stay. | Interface > HUD > **HUD key** (default H) `[HUD] ToggleKey`<br>**Hide the whole HUD** (off by default) `[HUD] HideAll` |
| DS2Fix version | The small version text at the top right while you play can be turned off. | Interface > HUD pop-ups > **DS2Fix version** (on by default) `[HUD] ShowVersion` |
| HUD only in fights | The gear icon and the minimap are away while you explore and come back when an enemy notices you, you lock on or a fight starts, until 5 seconds after it. The game already fades the health bars, potions and gilt out by itself. The gear icon also shows while you aim or change gear, the health bars and potions while your health is under 30 %. Button prompts always show. | Interface > HUD layout > **Show HUD** (Always or Only in fights; default Always) `[HUD] ShowWhen` |
| HUD parts | Keep single parts on screen, or hide them. See [HUD parts](#hud-parts). | Interface > HUD, one row for each part |
| HUD layout | Presets for the place and size of the HUD, or your own layout. See [HUD layout](#hud-layout). | Interface > HUD layout > **HUD preset** (Original, Compact, Centered or Large; default Compact) `[HUDLayout] Preset`<br>**HUD corner** (Top left, Top right, Bottom left or Bottom right; default Top left) `[HUDLayout] HealthSide` |
| Boss name | Shows the name of the boss you are fighting at the top of the screen, which the game never does. **Game** means no name. | Interface > HUD pop-ups > **Boss name** (Game or Top; default Top) `[HUD] BossName` |
| Special ability explanations | Item panels explain what a special ability does, with its chance and duration. They also say when an item [scales with Death's level](#items-that-scale-with-deaths-level). | Always on |
| Easier item comparison | The red "0" rows for properties an item doesn't have are gone, equipped items have a small "E", and the mouse wheel scrolls the More Info text. | Always on |
| Possessed weapons in red | Their names and tile frames are red, so you can tell them from golden legendaries. | Always on |
| Menu scrolling | The mouse wheel, W / S and the right stick scroll the game's lists. Long descriptions scroll with the wheel, their scroll bar or Page Up / Page Down. The inventory grid has its own scrolling with the wheel. | Always on |
| Clickable button prompts | Click the prompts at the bottom of a menu (Accept, Back, More Info, ...) with the mouse. | Always on |
| Conversations | Right click leaves a conversation. Space skips dialogue lines again after a talk that ended at its topic choice. | Always on |
| Mouse pointer | It no longer goes missing in the game's menus after the F2 menu was open, and it stays visible over the game while you are in another window. | Always on |
| Restart from checkpoint | A row in the pause menu that loads your last checkpoint without going through the main menu, for example when Death is stuck. It asks first, and nothing is saved. | Always on |
| Skip intro videos | Skips the studio logos at the start, and the "story so far" recap when a save loads. | General > Intros and scenes > **Skip intro videos** (on by default; needs a restart) `[IntroVideos] Skip`<br>**Skip story recap** (on by default) `[IntroVideos] SkipRecap` |
| Start in your last save | Goes straight into your last save, without the title screens. Hold Shift or Esc while the game starts to get the title screen instead. | General > Intros and scenes > **Skip title screen** (off by default; needs a restart) `[IntroVideos] SkipTitle` |

### Inventory and shops

| Feature | What it does | Setting |
|---|---|---|
| Bigger inventory | Each gear category holds 42 items instead of 21. The save also loads without DS2Fix, but then a category with more than 21 items takes nothing new until you sell some. | Always on |
| Turn Death | **Rotate** under Death in the inventory shows it: hold one of its arrows, drag Death with the left mouse button, or use the right stick. The picture also has room for tall shoulder armor. | Always on |
| Death after a resolution change | Changing to a small resolution while playing no longer leaves the inventory without Death. | Always on |
| Appearance | Death can wear the look of another armor set or weapon, and your equipped item keeps its stats. See [Armor and weapon appearance](#armor-and-weapon-appearance). | General > Appearance > **Appearance...** (button)<br>**Offer every look** (off by default) `[Appearance] AnyLook` |
| Look sets | Five saved looks for armor and weapons, in the bar below the inventory's looks; a key or LB + D-pad goes on to the next one while playing. Your equipped items keep their stats. See [Look sets](#look-sets). | Inventory > **All looks**<br>General > Appearance > **Look sets** (key)<br>Controller > Switching gear > **Look sets** `[LookSets]` |
| Hide head piece | Hides the horns that the Abyssal shoulders put on Death's head. The rest of the shoulder piece stays. No other shoulder armor has such a part. | General > Appearance > **Hide head piece** (off by default) `[Appearance] HideHeadPiece` |
| Name a possessed weapon | Name a fully levelled possessed weapon, as on console. See [Naming a possessed weapon](#naming-a-possessed-weapon). | Always on |
| Special abilities carry over | A sacrificed weapon can pass its special ability to a possessed weapon, and legendaries can be sacrificed too. See [Sacrificing weapons with special abilities](#sacrificing-weapons-with-special-abilities). | Always on |
| Cut weapons in chests | Chests can give five finished weapons the game never hands out: an axe and claws at levels 17 to 23, and a Noss hammer, polearm and tonfa at levels 24 to 30. Weapons you got stay when you turn it off. | General > Shops and loot > **Cut weapons** (on by default) `[Loot] CutWeapons` |
| Possessed armor | Shoulders, chest pieces, gloves and boots can drop possessed, as rarely as weapons do (5 %), and level up five times by sacrificing items to them. With the Demonheart talisman every Common piece that drops is possessed, as with weapons. Not for legendary armor. Pieces you got stay possessed when you turn it off, and also without DS2Fix: they keep their stats and can be worn and levelled up, but have no name and no red frame there. | General > Shops and loot > **Possessed armor** (on by default) `[Loot] PossessedArmor` |
| No popup for fixed items | The "Random Item" popup only comes when the result is random, as with Vulgrim's boxes. Items that are always the same, like the Legacy Artifact, go straight to the inventory. | General > Shops and loot > **No popup, fixed items** (on by default) `[Shop] SkipFixedPopup` |
| Shops on the keyboard | Q / E switch between Buy and Sell, and A / D change the item category. The boxes beside the tabs show these keys. Lists also scroll again after a Buy or Sell question. | Always on |
| Blackroot's stones | His window shows which bonus three Stonebites give before you trade them, with a list of all combinations. See [Blackroot's stone combinations](#blackroots-stone-combinations). | Always on |
| Lost Relic rewards | Ostegoth's shop shows what a relic gives before you sell it: 3000 gilt for a Relic of Etu-Goth, Health +35 and Wrath +10 for a Relic of Renagoth, 1 skill point for a Relic of Khagoth. **More Info** also has the extra reward for the last of its kind. | Always on |
| Junk | The inventory's item menu has **Mark as junk** (or **Not junk**). While something is marked, in any category, the bar at the bottom has **Sell junk** (K, right stick click or a mouse click), which sells it all after a Yes / No question for 40 % of a merchant's price. A merchant's window has the same button, for his full price. The marks are kept between sessions (`DS2Fix_junk.txt`). One mark is one item, also when you have several alike. Equipped items and those the game doesn't let you drop can't be marked. | always on |

### Accessibility

| Feature | What it does | Setting |
|---|---|---|
| Colour-blind filter | Shifts colours that are hard to tell apart so they differ again. Protanopia is red-blind, Deuteranopia green-blind, Tritanopia blue-blind. It can cover the HUD and menus too. | Accessibility > Vision > **Colourblind** (Off, Protanopia, Deuteranopia or Tritanopia; default Off) `[Vision] ColorBlind`<br>**Filter strength** (10 to 100 %, default 100 %) `[Vision] ColorBlindStrength`<br>**Colour filter on HUD** (off by default) `[Vision] ColorBlindHud` |
| Centre dot | A small dot in the middle of the screen while you play. A fixed point helps many players against motion sickness. The size is its radius in pixels at 1080p. | Accessibility > Vision > **Centre dot** (off by default) `[Vision] CenterDot`<br>**Centre dot size** (1 to 10 px, default 3 px) `[Vision] CenterDotSize`<br>**Centre dot opacity** (10 to 100 %, default 100 %) `[Vision] CenterDotOpacity` |
| Flash reduction | Holds back sudden bright flashes such as lightning, explosions and white flashes. The HUD is never dimmed. While the camera turns quickly the picture is a little darker. | Accessibility > Vision > **Flash reduction** (0 to 100 %, default 0 %) `[Vision] FlashReduction` |
| Letters on stones | Puts P (Power), M (Mystics) or R (Resistance) on Blackroot's Stonebites, which otherwise differ only in colour. Also on while the colour-blind filter is on. | Accessibility > Vision > **Letters on stones** (off by default) `[Vision] StoneLetters` |
| Subtitle size and background | Larger subtitles, with a dark box behind them. The text always stays on screen, and button prompts move out of its way. | Accessibility > Subtitles > **Subtitle size** (100 to 200 %, default 100 %) `[Subtitles] Size`<br>**Subtitle background** (on by default) `[Subtitles] Background`<br>**Background opacity** (10 to 100 %, default 60 %) `[Subtitles] BackgroundOpacity` |
| Speaker names | Puts the name of the speaker in front of a subtitle, for every character with dialogue and the bosses who talk. Taunts of ordinary enemies and the video cutscenes have no names. | Accessibility > Subtitles > **Speaker names** (on by default) `[Subtitles] SpeakerNames` |
| No dialogue shade | Removes the dark gradient the game puts over the bottom of the screen with every spoken line. | Accessibility > Subtitles > **Hide dialogue shade** (on by default) `[Subtitles] HideShade` |
| Menu text size | Enlarges item descriptions, ability explanations, the Mod Settings tooltips and the pause menu. The game's other menus keep their size. | Accessibility > Text > **Menu text size** (100 to 150 %, default 100 %) `[MenuText] Size` |
| Rarity and level in item names | Writes the rarity after an item's name, as in "Double Scythes (Possessed)", and "level too high" when Death can't use the item yet. The words are in English in every language. | Accessibility > Text > **Show item rarity** (on by default) `[ItemPanel] RarityName`<br>**Mark too-high levels** (on by default) `[ItemPanel] LevelMarker` |
| Mono audio | Both ears hear the whole sound, left and right mixed together, for hearing on one side or a single earbud. | Accessibility > Sound > **Mono audio** (off by default) `[Audio] Mono` |
| Sound captions | Short captions for enemy attacks and other important sounds. See [Sound captions](#sound-captions). | Accessibility > Sound > **Sound captions** (off by default) `[Captions] Enabled` |
| Menu narration | Windows text-to-speech reads out the menus. See [Menu narration](#menu-narration). | Accessibility > Narration > **Menu narration** (off by default) `[Narration] Enabled`<br>**Voice** (the voice set in Windows by default) `[Narration] Voice`<br>**Speech rate** (-10 to 10, default 0) `[Narration] Rate`<br>**Speech volume** (0 to 100 %, default 100 %) `[Narration] Volume` |
| Lock-on toggle | On a controller, one press of LT locks on and the next lets go, so you don't have to hold it. Not while riding Despair. The keyboard has the game's own Focus Toggle key for this. | Accessibility > Controls > **Lock-on toggle (pad)** (off by default) `[Controls] LockOnToggle` |
| Button mashing | For grabs, struggles and weapon clashes. **Press** is the game's way, **Hold** counts holding the button as 10 presses a second, and **Automatic** needs no button at all. | Accessibility > Controls > **Button mashing** (Press, Hold or Automatic; default Press) `[Controls] ButtonMashing` |
| Aim assist | Pulls the view toward the enemy the reticle is on or next to, while you aim gear or a gun you picked up. Your own aiming still counts. | Accessibility > Controls > **Aim assist** (0 to 100 %, default 0 %) `[Controls] AimAssist` |
| Auto-run and camera keys | A key that keeps Death running, and keys that turn the camera. See [One-handed play](#one-handed-play). | Accessibility > Controls > **Auto-run** (no key by default) `[Controls] AutoRunKey`<br>**Cam left** (no key by default) `[Controls] CameraLeftKey`<br>**Cam right** (no key by default) `[Controls] CameraRightKey`<br>**Camera key speed** (0.2 to 3, default 1) `[Controls] CameraKeySpeed` |

### World map, saves and extras

| Feature | What it does | Setting |
|---|---|---|
| Map zoom and movement | The mouse wheel zooms, and W A S D or the arrow keys move the map. Double-click a fast travel point to travel there. Icons keep their size at high resolutions. | Always on |
| Waypoint | Right-click the map to place a waypoint, and right-click the marker to remove it. It also shows on the minimap. It lasts until you go to another area or quit. | Interface > World map > **Waypoint colour** (Red, Orange, Yellow, Green, Cyan, Blue, Purple, Pink or White; default Red) `[Waypoint] Color` |
| Collectibles on the map | Shows Book of the Dead pages, Lost Relics, Stonebites, gnome statues, chests and Boatman coins. Point at a dungeon to see how many you found there. **Toggle Hints** in the bar below the map (K, right stick click or a mouse click; off at first, your choice is kept) makes the list also say where the missing ones without an icon are: a dungeon's name, an unexplored area, another floor of the dungeon you are in, or a side area (a small place without a name on the map). It never gives the exact spot, and a dungeon that isn't on your map yet counts as an unexplored area. Ones you already have can be hidden, dimmed or shown. | Interface > World map > **Collectibles on map** (on by default) `[Collectibles] Show`<br>**Found collectibles** (Hide, Dim or Show; default Hide) `[Collectibles] Collected`<br>Hints: on the map itself `[Collectibles] Hints` |
| Directions for the Soul Arbiter's Maze | The book at the entrance lists the way through each level once you have its scroll. See [Directions for the Soul Arbiter's Maze](#directions-for-the-soul-arbiters-maze). | Always on |
| Save backups | Copies a save before the game overwrites it and keeps the newest 20 of each slot. See [Restoring a save backup](#restoring-a-save-backup). | General > Saves and reports > **Back up saves** (on by default) `[SaveBackup] Enabled` |
| New Game Plus again | After finishing a New Game Plus run, the game asks again whether to start New Game Plus. You keep level, gear, skills and gilt. | Always on |
| Harder New Game Plus | The second run is the game's own. From the third to the seventh run, each one adds 25 % health and 15 % damage to enemies and bosses (seventh run: 2.25x and 1.75x) and 10 % to the XP and gilt you get, except gilt from selling. Levels and items don't change. | Always on |
| Run summary | When the story is finished, a box after the credits shows this run's time, deaths, kills, best combo, most kills with one attack and chests opened. They are the game's own counts, so a run you started without DS2Fix is complete too. Accept goes on to the game's question about New Game Plus. | Always on |
| Random enemies | Every regular enemy spawns as any other one of its size from the whole game, at the level of the one it replaces, drawn anew every time. Now and then it is one of 13 bosses (outdoors about 1 in 40, where a big enemy would stand 1 in 8). The story's own bosses and characters never change. XP and loot are the new enemy's. Needs about 1.5 GB more memory until the game closes. | General > Enemies and bosses > **Random enemies** (off by default) `[Randomizer] Enabled` |
| Enemy amount | More regular enemies at every spot: 1.5x, 2x or 3x as many; of the big ones at most twice as many, never bosses. The extra ones give half the XP. A fight counts only its own enemies, so it can be over while extra ones are still alive. Works with and without Random enemies. Costs frame rate. | General > Enemies and bosses > **Enemy amount** (Off by default) `[Randomizer] Amount` |
| Enemy level scaling | Enemies below your level are raised to it when they spawn, with the health, damage and XP of that level. Never lowers an enemy. | General > Enemy level scaling > **Enemy level scaling** (off by default) `[LevelScaling] Enabled`<br>**Levels below yours** (0 to 10, 0 = your level) `[LevelScaling] BelowYou`<br>**Scale bosses too** (off by default) `[LevelScaling] Bosses` |
| Boss rematch | A list of 31 bosses to fight again, with your best times (`DS2Fix_rematch.txt`): the story's, from the Ice Giant and War to the Avatar of Chaos, the side fights such as Thane, Gorewood and Argul, and those of the DLCs and the Crucible. The clock stops in scenes and menus. Nothing of a rematch is saved: no loot, XP or achievements. After it your last save is loaded, so what you did since that save is lost. The list works with keys, mouse and controller. During a fight the pause menu has **Give up the rematch**. | General > Enemies and bosses > **Fight a boss again...** |
| War hunts you | War from the story comes after you while you roam the open world, every 10 to 20 minutes outdoors. He follows the way you came, on foot, with his own name and health bar, as strong as a late boss of your level; left behind, he turns up behind you again. He loses the trail when you get far away or enter a dungeon, a town or a Tree of Life, and comes back another time. Beaten, he dies as he does in the story, and Death gets gilt and XP. | General > Enemies and bosses > **War hunts you** (off by default) `[WarHunt] Enabled` |
| Cheats | God mode, multipliers, gilt, levels, missing collectibles and more. See [Cheats](#cheats). | Cheats > **Enable cheats** (off by default) `[Cheats] Enabled` |

### Logs and problem reports

| Feature | What it does | Setting |
|---|---|---|
| Problem report | Packs the logs and everything needed to look into a problem into one zip. See [Reporting a problem](#reporting-a-problem). | General > Saves and reports > **Export problem report** (button) |
| Log | `DS2Fix.log`, next to the game. The logs of the last 5 sessions are kept. It notes your system and settings, load times, long frames and what caused them, and what the fixes did. | Always on |
| Crash and freeze files | After a crash or a long freeze, a dump file (`DS2Fix_crash_...dmp` or `DS2Fix_hang_...dmp`) is saved next to the game. The newest 5 crash dumps are kept. | Always on |
| Game version notice | DS2Fix is made for the default Steam version. On another version some features stay off. A **Game version** row in the General tab then lists them and says how to get the right version back. | Shows only when needed |

## More about single features

### The camera editor

Choose **Camera editor** at the top of the **Camera** tab in Mod Settings. It needs a loaded game. The menus close, the
HUD is hidden, and a small panel shows the field of view, camera distance, height, side offset and camera shake. Every
change shows at once:

| Key | Controller | |
|---|---|---|
| Up / Down (W / S) | D-pad up / down | pick a value |
| Left / Right (A / D), mouse wheel | D-pad left / right | change it; with **Shift** (RB) in steps of 5 |
| R / Shift + R | X | reset the value / every value to the default |
| right mouse drag, C | right stick, LB | look at Death from other sides (a preview, not saved) / centre again |
| H | Y | show or hide the HUD, to see what it covers |
| F | Back | freeze or run the world |
| Tab | | move the panel to the next corner |
| **Enter** | A | save |
| **Esc** | B | cancel and put the old values back |

Death stands still while the panel is open, but enemies keep moving unless you freeze the world. Camera shake only
shows on a hit or a landing, so check it in play. A loading screen, a cutscene or a dialogue closes the editor and puts
the old values back.

### Camera and aiming

- **Distance, height and side offset** work on foot, in combat and while climbing. The camera still pulls in at walls.
  Cutscenes and dialogue cameras never change. On lift rides with a camera of their own, height and side offset are
  left out.
- **Auto-centering** is the game's own Camera Autocenter option (Options > Game). With DS2Fix it also covers climbing.
- **Aiming** Redemption, Deathgrip or a pickup gun doesn't zoom in. The camera moves a little to the right, so the aim
  circle is beside Death and not on his head. The aim circle is 45 % of the game's size.
- **Aiming up** goes to 80 degrees instead of 35, and shots go where the aim circle points. Aiming down is unchanged.
- **On Despair** aiming keeps the riding view.
- The camera stands still behind the pause menu, and it rides along with Death on lifts and moving platforms.

### Photo mode

Choose **Photo mode** in the pause menu, right after Restart from checkpoint. It isn't there in cutscenes, dialogue and
loading screens. The world freezes, the HUD is hidden and the camera comes loose from Death. Characters don't fade out
when the camera comes close.

The controls show around the edges of the screen for the device you used last: keyboard, Xbox or PlayStation buttons.
Screenshots never include them.

| Key | Controller | |
|---|---|---|
| mouse | right stick | look around |
| W / A / S / D | left stick | move along the view (Shift / left stick click faster, Ctrl slower) |
| Q / E | RT / LT (R2 / L2) | up / down |
| mouse wheel | D-pad up / down | zoom (field of view) |
| Z / C | LB / RB (L1 / R1) | roll the camera |
| R | right stick click | back to the view photo mode started with |
| F | X (Square) | filter: none, black and white, sepia, warm, cold, noir, vivid, faded film, teal and orange, cel, clarity |
| V | D-pad left | vignette: off, light, strong |
| T | D-pad right | film grain: as in your settings, off, light, medium, strong |
| B / N / M + wheel | | brightness / contrast / saturation (hold the key and turn the wheel) |
| X | | brightness, contrast and saturation back to normal |
| G | Y (Triangle) | hide or show Death, with everything he carries and the effects on him |
| H | Back (View / Share) | hide or show the controls |
| **Enter** | A (Cross) | screenshot |
| **Esc** | B (Circle) | back to the pause menu |

Screenshots are PNG files in **Pictures\DS2Fix photos**, at the game's resolution and with the filters. Each one is
also added to the game's Steam screenshot library. F12 is still Steam's own screenshot key. The camera stays near
Death, because the world further away isn't loaded. Photo mode waits when you Alt-Tab, and leaving it puts everything
back.

### Gear switching and Soul Splitter

**Mouse wheel**: scroll while you play to step through your gear (Redemption, Deathgrip, Voidwalker, ...). The gear
icon follows. While you are locked on, the wheel switches the target; with only one target in reach it switches gear.
If you bound another action to the wheel in Key Bindings, the wheel does that instead.

**Controller**: Controller > **Gear buttons** (Off, LB + D-pad or D-pad; default LB + D-pad). It works with Controller
remapping on or off.

- **LB + D-pad**: hold LB and press D-pad left / right for the previous / next gear. D-pad left / right alone are still
  the potions. If you move Wrath or a potion to another button, the pair moves along. It does nothing on Despair, where
  you can't switch gear.
- **D-pad**: D-pad left / right switch gear. The potions are then only in the radial menu. The rows **Next gear**
  and **Previous gear** move them to other buttons, but not to a trigger.
- **Off**: the potions only, as in the game.

In `DS2Fix.ini` this choice is saved as `[Gear] ControllerHold`, `ControllerNext` and `ControllerPrev`.

**Soul Splitter** is one of the steps. While it is selected, the Use Gear key splits, and pressing it again rejoins.
That is middle click by default, or RT on a controller. The aim key does nothing meanwhile. When Death carries
something, or something is in reach of Deathgrip, the key throws, uses or grabs it instead. Picking another gear in the
radial menu ends the selection. It comes back after riding Despair.

### Controller remapping

Turn on Controller > **Controller remapping** (off by default) `[Controller] Remap`. Then choose an action, and press
the button you want.

- Every button belongs to some action. If the button is taken, a message says by which action. Press it again to swap
  the two. Back or Esc cancels.
- The actions are Jump, Attack, Power attack, Interact, Evade, Lock on, Wrath menu, Use gear, Wrath ability, Health potion,
  Wrath potion, Secondary weapon, Aim and Dust. Each is saved as a line under `[Controller]`, for example `Jump = A`
  (`GearUp` is the Wrath ability, `GearLeft` the health potion, `GearRight` the wrath potion).
- Start and Back stay the menu buttons, and the menus always use the standard buttons.
- **Swap sticks** moves Death with the right stick and turns the camera with the left.
- **Reset buttons** puts every action back on the game's button, and gear on LB + D-pad.
- The Move List and the game's button prompts show your buttons.

### Key combos

On the game's Key Bindings screen, hold Shift, Ctrl or Alt while you press the new key, for example Shift + 1. It also
works with the middle mouse button and Mouse 4 / 5.

- A modifier pressed and released alone still binds the modifier itself.
- If the modifier also has an action of its own (Alt = roll, for example), a short tap or a hold of 50 ms does that
  action. It never fires together with a combo.
- If a key is already used, press it again to swap the two actions.
- **Reset Keys** asks first. It clears the combos too.
- DS2Fix keeps the combos under `[KeyCombos]` in `DS2Fix.ini`. You don't need to edit them.

### One-handed play

DS2Fix doesn't move the game's controls by itself. With the settings in **Accessibility > Controls**, the game's own
Key Bindings screen and Controller remapping, you can put the main actions on one side:

- **Keyboard, left hand**: set **Cam left** and **Cam right** to two free keys near the movement keys. They turn the
  camera like the mouse does, at the speed of **Camera key speed**. Bind attacks, gear, evade and jump to keys around W
  A S D. [Key combos](#key-combos) give you more actions under the same fingers.
- **Mouse and right hand**: move the movement keys to the arrow keys or the numpad, and the other actions next to them.
  The camera and attacks stay on the mouse.
- **Auto-run**: its key keeps Death running forward. Left / right steer, and Back stops him. Menus and cutscenes end
  it.
- **Controller**: with [Controller remapping](#controller-remapping) you can put the actions you need on one side.
  **Swap sticks** puts movement on the right stick. The game still needs one stick to move and one for the camera.

Aiming is already a toggle in the game: press to aim, press again to stop.

### HUD parts

Each part has its own row in Interface > HUD or Interface > HUD pop-ups. They work with every HUD layout.

| Part | Choices | Line under `[HUD]` |
|---|---|---|
| Health bars | **Auto** (default), Always shown, Hidden | `HealthBars` |
| Potions | **Auto** (default), Always shown, Hidden | `Potions` |
| Gilt, coins (gilt and Boatman coins, with their pop-ups) | **Auto** (default), Always shown, Hidden | `Gilt` |
| Gear icon (with the ammo, overheat meter and Soul Splitter prompt) | **Auto** (default), Always shown, Hidden | `GearIcon` |
| Minimap (with its markers) | **Auto** (default), Always shown, Hidden | `Minimap` |
| Button prompts | **Auto** (default), Hidden | `ButtonPrompts` |
| Boss health (with the boss name) | **Auto** (default), Hidden | `BossHealth` |
| Combo counter | **Auto** (default), Hidden | `ComboCounter` |
| Target reticle | **Auto** (default), Hidden | `Reticle` |
| Splitter prompt ("Switch Forms" while split) | **Auto** (default), Hidden | `SplitterPrompt` |
| Wrath quick menu (the controller's quick-select cross) | Auto, **Hidden** (default) | `WrathMenu` |

- **Auto** is the game's own behaviour. It fades some parts out when nothing happens.
- **Always shown** (`Always` in `DS2Fix.ini`) keeps a part up while you play. Cutscenes, dialogue and menus still hide
  it.
- For the gear icon and the minimap, **Always shown** matters only with **Show HUD** set to **Only in fights**: they then
  stay while you explore too.
- **Hidden** never shows it. The HUD key (H) hides every part, also the ones set to Always shown.

### HUD layout

**HUD preset** sets the place and size of every part for your resolution and screen shape:

- **Original**: the game's layout
- **Compact** (default): smaller and closer to the screen edges
- **Centered**: on ultrawide screens the parts move to the middle 16:9 area
- **Large**: bigger, for a TV
- **Custom**: your own layout

With **Custom**, rows to move and resize each part appear: health bars, potion slots, gear, boss health, prompts,
gilt/XP and minimap. The place is -1280 to 1280 across and -720 to 720 down (default 0), the size 10 to 400 % (default
100 %). Moving a part yourself also switches to Custom. In `DS2Fix.ini` each part has three lines under `[HUDLayout]`,
for example `HealthX`, `HealthY` and `HealthScale`. The other names are `Potions`, `ActiveGear`, `BossHealth`,
`ButtonPrompts`, `Souls` and `Minimap`.

**HUD corner** chooses where the health bars go, with every preset:

- **Top left**: as in the game
- **Top right**: a mirror image, with the gear icon at the top left
- **Bottom left** and **Bottom right**: the health bars are at the bottom with the potions above them. The button
  prompts and the boss health move to the top, and the gear icon to the top left.

On wide screens the minimap sits in the bottom right corner of the screen. With **Centered** it stays in the middle
area. HUD corner doesn't move it.

### Skipping scenes

The game gives no skip for many short scenes, such as a camera pan to a door or a boss intro. With General > Intros and
scenes > **Skip in-game scenes** (on by default) `[CutsceneSkip] Enabled` you can skip them from 1 second into the
scene:

- **Space** or a **left click** skips at once. Any other key or button shows the Skip prompt, and **Enter** or the
  controller's confirm button then skips.
- **Esc** always pauses, in every scene, cutscene and video.
- Everything the scene would have done still happens: doors open, enemies appear and you get control back.
- Story cutscenes and videos that the game can already skip keep the game's own skip.
- When it is off, nothing can be skipped, the story cutscenes and videos included. That helps if you skip by accident.
- With **Show skip prompt** off, no prompt appears, but Space, Enter or a left click still skips.

In the opening story video of a new game, Space or a left click also works with a controller connected.

### Armor and weapon appearance

Death can show another look for his shoulders, chest, gloves, boots, primary weapon and secondary weapon. Only the look
changes: stats, name and level are still those of the equipped item, and the save keeps your real items.

- **Appearance...** (General > Appearance) opens the inventory with every look as an icon. Accept or double-click a
  look, and Death wears it at once.
- **Default look** (first tile) goes back to the item's own look. **Back** goes back to your items.
- In the normal inventory, press Accept on an armor piece or weapon. The popup has **All looks**, and **Use this look**
  on items you aren't wearing.
- You can pick the looks of items you have. **Offer every look** adds every armor set and weapon in the game.
- Weapons only take looks of their own kind, for example a hammer that of another hammer.

The chosen looks are saved under `[Appearance]` in `DS2Fix.ini`, as `Shoulders`, `Chest`, `Gloves`, `Boots`, `Primary`
and `Secondary` (`Default` is the item's own look).

### Look sets

A look set keeps the looks of all six slots together, as Death shows them when you save it. It remembers looks, not items, so you can sell or
replace anything you wear. In the inventory, press Accept on an armor piece or weapon and choose **All looks**. The bar at the bottom has:

- **Save look** (K, right stick click): keeps everything Death wears now, armor and weapons, as the next free set, up to five.
- **Default**, **Set 1**, **Set 2**, ...: there once you have saved something. Keys 0 to 5, D-pad left and right, or a click put a whole set on.
  **Default** is the items' own looks. The one Death wears is bright.
- **Delete Set 1** stands in the place of Save look while Death wears a set. It asks first, and he keeps wearing it until you change.

Only what you save is kept: looks you picked piece by piece are gone when you put on a set.

To change while you play, choose a key (General > Appearance > **Look sets**) or a button (Controller > Switching gear > **Look sets**: hold LB,
the Wrath button, and press D-pad up or down; the game doesn't get that press). A weapon look is only used on a weapon of its kind; with another
one in hand, that weapon shows its own look. The sets are lines under `[LookSets]` in `DS2Fix.ini`.

### Naming a possessed weapon

When a possessed weapon or armor piece has all its levels, press Accept on it in the inventory and choose **Change
Name**. After the last level-up the name window opens by itself.

- Type the name. **Enter** accepts, **Esc** cancels (A / B on a controller), or click **Accept** / **Cancel**.
- You can name an item only once. If you leave the name empty, it keeps its name and you can still name it later.
- A name has up to 32 characters, as many as fit on the item screens, and only letters that the game's font has.
- With a controller, typing only works in Steam Big Picture or on a Steam Deck, with Steam's on-screen keyboard.

The name is kept in your save and also shows without DS2Fix.

### Sacrificing weapons with special abilities

When you sacrifice a weapon with a special ability to a possessed weapon, there is a 10 % chance that the possessed
weapon gains that ability. The chance is low so that possessed weapons don't get too strong.

- The possessed weapon must have fewer than 4 attributes, special abilities included.
- Every special ability can carry over, also Midas Touch, Execution and others that belong to one weapon.
- The sacrifice panel shows the chance, or why the ability can't carry over.
- The game never offers legendary weapons for sacrifice. DS2Fix offers the ones with a special ability, unless they are
  equipped, and asks first.
- You aren't told whether it worked. Look at the weapon to find out. The ability is kept in your save.

### Items that scale with Death's level

A few items keep up with Death's level, and their panel says "Scales with Death's level":

- **Each time a save loads**: Chaos Fang, Demon Storm, Skeletal Axe, Abyssal Axe, Abyssal Hammer, Hell Maul, Belial,
  Mortis, Dark Talons, Ice Reaver and Ice Dragon
- **Also at every level-up**: the Abyssal armor (body, boots, gloves, shoulders)

Other items keep the level they dropped at, and legendaries have their own fixed level. Possessed weapons level up when
you feed them. No talisman scales.

### Blackroot's stone combinations

Blackroot takes three Stonebites for a permanent bonus, but the game only names the bonus after the trade. With three
stones placed, his window now shows it above **Trade Stones**. **Combinations** (Y, Tab or a click) opens this list:

| Stones | Bonus |
|---|---|
| 3 Power | Strength +5 |
| 3 Mystic | Arcane +5 |
| 3 Resistance | Resistance +20 |
| 2 Power + 1 Mystic | Critical Chance +2 % |
| 2 Power + 1 Resistance | Critical Damage +10 % |
| 2 Mystic + 1 Power | Arcane Critical Chance +2 % |
| 2 Mystic + 1 Resistance | Arcane Critical Damage +10 % |
| 2 Resistance + 1 Power | Defense +20 |
| 2 Resistance + 1 Mystic | Wrath +20 |
| One of each | Health +30 |

The order of the stones doesn't matter, and you can make a combination again. You can keep the list open while you pick
stones: combinations that are no longer possible are dimmed. The list grows with **Menu text size**.

### Directions for the Soul Arbiter's Maze

The way through each level of the maze is only told by scrolls hidden across the world, and only once. **Directions**
(Y, Tab or a click) in the book at the maze's entrance now lists all ten levels:

- the portals that lead to the stairs and to the secret room, once you have the scroll for them (a **?** until then)
- the reward in each secret room, and what the Soul Arbiter gives
- how many of the 20 scrolls you have

On level 5 the game's own scroll for the secret room is wrong. The list has the right way: W N S. The book also marked
every level as Complete and its Secret as found. Now it only marks what you have done. The minimap, an empty circle in
the maze's levels, is hidden there.

### Sound captions

Captions show where the subtitles are, in square brackets: `[Enemy attack]`. While someone speaks they sit right above the
subtitle. They have the subtitles' size and background box (Accessibility > Subtitles). At most
three lines show at a time, and each fades after 2 seconds.

- **Enemies**: attacks, heavy attacks, roars, summoning, enemies that appear or notice Death. A boss's name comes in
  front.
- **The world**: puzzles right or wrong, switches, barriers, relics and pages, low health, level up, wrath full and
  quest updates.

An arrow shows the side a sound comes from, and "[Roar, behind]" a sound from behind. Allies never cause captions.

### Menu narration

Narration reads the row you are on, with its value, in Mod Settings, the pause menu, the title menu and the game's
other lists, and the name of the item you are on in the inventory. A new row cuts off what is being said.

- **Voice** lists the voices installed in Windows. You can add more in Windows Settings > Time & language > Speech;
  restart the game to see them.
- Changing the voice, the rate or the volume speaks a sample.
- Not read: the game's own Options screen, button prompts, the menu on an item (Equip, Drop, ...) and item details
  other than the name.

### Cheats

Nothing works until **Enable cheats** is on. While it is off, the other rows are greyed out and keep their values.

| Cheat | What it does | Setting |
|---|---|---|
| God mode | Death takes no damage. | Cheats > **God mode** (off by default) `[Cheats] GodMode` |
| Infinite wrath | Wrath stays full. | Cheats > **Infinite wrath** (off by default) `[Cheats] InfiniteWrath` |
| Infinite Reaper energy | The Reaper energy stays full: Reaper Form is always ready and doesn't run out. Press its buttons again to leave it. | Cheats > **Infinite Reaper energy** (off by default) `[Cheats] InfiniteReaper` |
| Infinite potions | Potions and other consumables aren't used up. | Cheats > **Infinite potions** (off by default) `[Cheats] InfinitePotions` |
| One-hit kills | Your hits kill regular enemies at once. For bosses there is a switch of its own: each hit ends the boss's current phase. | Cheats > **One-hit kills: enemies** (off by default) `[Cheats] OneHitKills`<br>**One-hit kills: bosses** (off by default) `[Cheats] OneHitKillsBosses` |
| Unlimited horse stamina | Despair's dash meter never runs out. | Cheats > **Unlimited horse stamina** (off by default) `[Cheats] UnlimitedHorseStamina` |
| Unlimited ammo | Redemption and the guns you pick up never run out of ammo. | Cheats > **Unlimited ammo** (off by default) `[Cheats] UnlimitedAmmo` |
| No gun overheat | The guns you pick up never overheat. | Cheats > **No gun overheat** (off by default) `[Cheats] NoOverheat` |
| Multipliers | More or less XP and gilt. Gilt from selling is not changed. | Cheats > Multipliers > **XP multiplier** (0.1 to 10, default 1) `[Cheats] XpMultiplier`<br>**Gilt multiplier** (0.1 to 10, default 1) `[Cheats] GiltMultiplier` |

**Buttons that give you something**: **Add 100,000 gilt**, **Add 1 skill point**, **Level up (+1)**, **Max level**,
**Add 20 Boatman Coins**. The max level is the game's own: 22, higher in New Game Plus.

**Buttons for missing collectibles**: **Book of the Dead (all)**, **Collect all Lost Relics**, **Collect all
Stonebites**, **Collect all gnomes**, **Collect maze scrolls**. You turn them in as usual. Pieces of the Book of the
Dead, Lost Relics and Stonebites that you already turned in are not given again. For gnome statues and maze scrolls
DS2Fix can't see that, so they are given again.

**Cheats change your save.** Gilt, XP, levels, skill points, coins and collectibles stay when you turn cheats off.
Steam achievements still unlock, also those the cheats make easy.

Too tempting? Set `[Cheats] ShowTab = 0` in `DS2Fix.ini` and restart the game. The Cheats tab is then gone, and every
cheat stays off.

## Graphics presets

| Setting | Original | Low | Medium | High | Ultra | Ultra+ |
|---|---|---|---|---|---|---|
| Draw distance | 1.0 | 0.75 | 1.0 | 1.5 | 2.0 | 3.0 |
| Shadow resolution | Game | 2048 | 4096 | 4096 | 4096 | 8192 |
| Game's SSAO | Game | Off | Game | On | On | Off |
| Ambient occlusion (DS2Fix) | Off | Off | Off | Off | Off | 40 % |
| Sharpen | Off | Off | Off | 25 % | 35 % | 35 % |
| God rays | On | Off | On | On | On | On |
| Heat haze / distortion | On | Off | On | On | On | On |

**Original** is the default and changes nothing. **Ultra+** needs a card with 8 GB of video memory or more. Everything
applies right away except the shadow resolution, which needs a restart. If you change one of these settings yourself,
the preset shows **Custom**.

Film grain, colour grading, depth of field, bloom and field of view are not part of any preset. Neither are the game's
own anti-aliasing, VSync and resolution, which stay on its Options screen.

## Renderers

DS2Fix uses **Vulkan** by default, through [DXVK](https://github.com/doitsujin/dxvk), which comes in the `DS2Fix\dxvk`
folder. Linux and the Steam Deck run the game this way too. **DirectX9** is the game's own renderer. All of DS2Fix
works on both.

- If your graphics card or driver can't run Vulkan, the game runs on DirectX 9, and a message says so. That choice is
  saved.
- If a start on Vulkan fails for another reason, the next start uses DirectX 9. **Try Vulkan again** then shows up in
  **Graphics > Display**.
- `DS2Fix.log` says which renderer runs and why.
- DXVK's own options, such as its FPS display, go in `DS2Fix\dxvk\dxvk.conf`.
- With Vulkan the game's own SSAO may not show (reported on PCGamingWiki). DS2Fix's **Ambient occlusion** works on
  both.

Not supported:

- The DirectX 12 "closed" beta branch on Steam. DS2Fix needs the default branch.
- The `-dx11` launch option. The files it needs don't come with the PC game.
- RTX Remix. It can't work with this game's graphics.

## Restoring a save backup

DS2Fix's backups are in `Documents\My Games\Darksiders2\DS2Fix backups`. A name like
`dssave0 YYYY-MM-DD HH-MM-SS lvl24.dsav` tells you the slot, the date and time, and Death's level.

The game keeps its saves in two places: `Documents\My Games\Darksiders2\<number>\dssave0.dsav` (slot 1 is `dssave0`,
slot 2 `dssave1`, ...) and Steam Cloud's copy in `<Steam>\userdata\<number>\388410\remote\`.

1. Close the game.
2. Turn off Steam Cloud for the game (Steam: Darksiders II Deathinitive Edition > Properties > General). If you leave
   it on, replace both copies in the next step; otherwise Steam may put the cloud copy back.
3. Copy the backup you want over `dssave0.dsav` (or that slot's file) in the Documents folder and, with Steam Cloud on,
   in the `remote` folder too. The copy must be named exactly like the file it replaces.
4. Start the game and load the slot.

The file you replace has no backup yet, so copy it somewhere first if you may want it back.

## Undoing a level change in a save

The **Level up** and **Max level** cheats are kept in your save, and DS2Fix has no button to lower Death's level again.
To go back, [restore a backup](#restoring-a-save-backup) from before the change. The level is in the name of each
backup.

## Reporting a problem

1. In the pause menu choose **Mod Settings > General > Saves and reports > Export problem report**. If the game
   crashed, start it once more and export then.
2. You can type one line about what happened. Enter exports, Esc cancels.
3. Send the `DS2Fix_report_...zip` from your Desktop, for example with a [GitHub
   issue](https://github.com/Salijoghli/DS2Fix/issues). Say what happened and where in the game you were.

For a missed jump or a bad Death Grip swing, export right after it happens: the report has Death's movement of the last
two minutes.

What is in the zip:

- the logs of the last 5 sessions, and crash and freeze dumps
- `DS2Fix.ini` and the game's options file
- `summary.txt`: your game version and system, where Death is and what he has equipped, other software in the game
  (ReShade, overlays, ...), and the last 30 seconds of keys, menus and moves. Nothing you type into a text field is
  recorded.
- a small file that lets me go to the same spot in the game

Your user name, computer name and Steam ID are removed from the text files. Save games are not included.

## Known game bugs and workarounds

DS2Fix has no fix for these yet, but there is a way around them:

| Problem | Way around it |
|---|---|
| Crashes or freezes at very high frame rates (physics, puzzles, a statue stopping at the Ivory Citadel grate) | Set **FPS cap (gameplay)** under Graphics > Display to 120 or 60. |
| Frostwyrm (Argul's Tomb) crash | The damage number fix may cover it: the whole fight ran without a crash with DS2Fix, also while hitting it in its slow-motion stagger. If it still crashes for you, please send a problem report. |
| Lantern won't go on the statue (Judicator's Tomb) | The prompt only comes in front of the statue. If you turned it first, walk round to the side it faces now. |
| The final boss: the picture freezes, the sound goes on | DS2Fix has a fix for the freeze after the scene at half health. If it still happens, unequip Redemption for the fight and send a problem report. |
| Crash after changing the shadow option | Delete `options.dopt` in both save folders (see [Restoring a save backup](#restoring-a-save-backup)). DS2Fix's **Shadow resolution** sets the shadow size without that option. |
| "Could not initialize the graphics subsystem" at start (often after the DirectX 12 beta) | Delete `Darksiders2.cfg` and `Darksiders2_defaults.cfg`. |
| The game doesn't start at all | Install the Visual C++ 2013 (x64) runtime. |
| Keyboard and mouse ignored while a controller is plugged in | The game uses one device at a time: unplug the controller. |
| Controller not recognised | Change the game's Steam Input setting (Steam: Properties > Controller). |
| Redemption won't fire on the horse | Bind the pistol to another mouse button than the middle one. |
| Wrath potions do nothing | Seen with the Black Death scythes equipped. Other scythes don't have it. |
| A lantern won't go on its statue (Judicator's / Phariseer's Tomb) | The order matters: reload the checkpoint and do the statues in another order. |
| Death stuck in the level geometry | **Restart from checkpoint** in the pause menu. |
| Achievements don't unlock at all | Restart Steam (a Steam client problem). |
| Lost save after a Steam Cloud sync or a beta switch | Use DS2Fix's save backups (see [Restoring a save backup](#restoring-a-save-backup)). |
| An item or quest reward doesn't arrive (a full category) | DS2Fix's 42 slots make this rare. The **Cheats** tab can give missing collectibles. |
