# DS2Fix

Quality-of-life fixes for **Darksiders II Deathinitive Edition** (Steam, 64-bit).

DS2Fix patches the game in memory while it runs. No game files are modified.

## Install

1. Download `DS2Fix.zip` from the [Releases](https://github.com/Salijoghli/DS2Fix/releases) page.
2. Extract `dinput8.dll` and `DS2Fix.ini` next to `Darksiders2.exe` (Steam: right-click the game → Manage →
   Browse local files).
3. Start the game.

To uninstall, delete `dinput8.dll` and `DS2Fix.ini`. DS2Fix writes `DS2Fix.log` next to the game on startup.

## Reporting a problem

1. Press **F2** in the game (or open **Mod Settings** in the pause / title menu) → **General** → **Stability** →
   **Export problem report**.
2. A box at the top of the screen says where the report went: `DS2Fix_report_<date>_<time>.zip` on your Desktop.
3. Send that zip, with a few words about what happened and when.

If the game crashed or froze and won't start any more, start it once more and export then: DS2Fix keeps the logs of
the last 5 sessions (`DS2Fix.log`, `DS2Fix.1.log`, ... next to the game) and the last 5 crash and freeze dumps
(`DS2Fix_crash_<date>.dmp`, `DS2Fix_hang_<date>.dmp`), so the session with the problem is still in the report.

The zip holds `summary.txt` (read this first: DS2Fix and game version, PC, warnings, crashes and freezes found), the
logs, the newest dumps, `DS2Fix.ini`, the game's `options.dopt`, Windows' own crash records for the game and a
`README.txt`. Your Windows user name, computer name and Steam id are replaced in the text files; save games are not
included.

## Settings

Choose **Mod Settings** in the pause menu (Esc) or in the title menu: the game's own Options screen opens with
DS2Fix's settings instead of the game's, in the same tabs as the F2 menu (Graphics, Controls, Interface, General,
Cheats; click a tab icon, or L2 / R2 on a controller). Checkboxes, sliders (Left / Right, or drag them) and buttons work
like the game's own options; a key setting asks for the next key you press (Esc cancels). Long tabs scroll as you move
down or turn the mouse wheel; a thin bar on the right shows where you are. Back (Esc, B) returns to the menu you came from (the pause menu or the title menu). Settings marked * apply
after restarting the game.

Or press **F2** anywhere in game for the DS2Fix menu (an overlay with the same settings and a help text for each).
**Esc**, F2 or B on a controller close it again. While it is open the game doesn't receive input.

Changes are saved to `DS2Fix.ini` immediately and most apply right away; settings marked *(restart)* apply the next
time the game starts. You can also edit `DS2Fix.ini` with a text editor while the game is closed; each setting is
explained there.

### The camera editor

Camera settings are hard to judge from a list of sliders, so they can be tuned while you watch the game. Choose
**Camera editor** at the top of **Controls > Camera** (Mod Settings page or F2 menu), or set a key for it
(`[Camera] EditorKey`, none by default). The menus close, the game is back on screen with Death in view and the HUD
hidden, and a small panel in a corner lists the field of view, camera distance, height, side offset, aim camera
strength and camera shake. Every change shows at once:

| Key | Pad | |
|---|---|---|
| Up / Down (W / S) | D-pad up / down | pick a value |
| Left / Right (A / D), mouse wheel | D-pad left / right | change it; with **Shift** (RB) in steps of 5 |
| R / Shift + R | X | reset the value / every value to the default |
| right mouse drag, C | right stick, LB | look at Death from other sides (a preview, not saved) / centre again |
| H | Y | show or hide the HUD (to see what it covers) |
| F | Back | freeze or run the world, for a still shot |
| Tab | | move the panel to the next corner |
| **Enter** | A | save: writes the values to `DS2Fix.ini` |
| **Esc** | B | cancel: puts back the values the editor opened with; `DS2Fix.ini` is not touched |

While the panel is up the game gets no input (Death stands still; enemies keep moving unless the world is frozen).
Aim camera strength shows only while aiming and shake only on a hit or landing, so those two are best set roughly
here and checked in play. If freezing the world also stops the camera's own distance update, the panel says so next to
the distance. A loading screen, a cutscene or dialogue closes the editor and puts the values back.

## Fixes

| Fix | Status | What it does |
|---|---|---|
| High-FPS menu/loading freeze | Working | Loading screens and pause menus are always held at 60 FPS, so the game no longer hangs there on high-refresh monitors. Gameplay stays uncapped, or set your own cap with `[FrameLimiter] MaxFps`. |
| High-FPS streaming stutter | Working (automated test) | Above about 100 FPS the game lets background loading stretch any frame to ~20 ms (50 FPS) while it streams in the world, which shows as stutter on high-refresh monitors. DS2Fix limits that work to the time of a normal frame instead (at 60 FPS and below nothing changes) and sets the Windows timer to 1 ms precision. Unusually long frames are noted in `DS2Fix.log` (`GameTiming: long frame ...`), which helps track down hitches. Always on. |
| World map zoom, pan and waypoint | Working | The full map has no zoom and shows too little at high resolutions. On the map, scroll the mouse wheel to zoom and use **W A S D** (or the arrow keys) to move around, click a spot to move the selection there (its name shows), and double-click a fast-travel point to travel there (same as Enter). **Right-click** a spot to place a waypoint: a red marker in the style of the quest markers, shown on the map and on the minimap (at the minimap's edge when it's farther away, pointing the way). Right-click elsewhere to move it, right-click the marker to remove it. The waypoint lasts until you remove it, go to another area, or quit the game. Always on. |
| Missing sounds | Untested (in-game check: `DS2Fix_soundtest`) | Sound effects that sometimes don't play (a roll, a hit) in busy moments. The game gives its sound engine (Wwise) half of Wwise's default memory; DS2Fix gives it more (always on), and can raise how many sounds may play at once (`[Audio] VoiceLimit`, default at least 256; `Game` keeps the game's limit). Sounds the engine refused or stopped, and its memory use, are noted in `DS2Fix.log` (`Audio:` lines). |
| Save backups | Untested (check: `DS2Fix_backuptest`) | Before the game overwrites a save slot, DS2Fix copies the current file to `Documents\My Games\Darksiders2\DS2Fix backups`, named like `dssave0 2026-11-30 21-15-07 lvl24.dsav` (slot, date, time, Death's level). The newest 20 per slot are kept; a copy identical to the newest is skipped. Not synced by Steam Cloud. See [Restoring a save backup](#restoring-a-save-backup). `[SaveBackup]` |
| Damage numbers crash | Working | Fixes the crash with very high damage while the game's damage display is on (reproduced and fixed in game), guards other unchecked steps in the damage numbers, and gives the HUD more memory for long fights. Always on. |
| Borderless fullscreen | Working | A borderless window covering the screen instead of exclusive fullscreen: instant Alt-Tab, overlays work. The game renders at the Video Resolution set in its options, and a change there applies right away (no restart); a resolution other than the monitor's is scaled to fill the screen with its aspect ratio kept (black bars when it differs), and the mouse follows the scaled picture. The game's **Fullscreen** option picks the window: on, the borderless window covering the screen; off, a normal framed window at the Video Resolution, centred. Fullscreen and **VSync** apply right away too (with Borderless off: the game's own exclusive fullscreen / window switch, live), and the saved Fullscreen / VSync options now take effect at startup (the game used to start with V-sync off whatever the option said). `[Borderless]` |
| Stable lighting | Working (automated test) | The game dims lights depending on where the camera points, with sudden jumps, so whole areas (cliffs, walls) switch between lit and dark when you turn the camera. This keeps every light at full brightness so the lighting stays put. `[Lighting]` |
| Shadow resolution | Working (automated test) | Sets the size of the game's real-time shadow maps instead of leaving it to the Shadow quality option: 4096 by default (the game's own best), 8192 for sharper shadow edges on cards with 8 GB or more video memory. Shadows baked into the levels don't change. Needs a game restart. `[Shadows]` |
| Field of view | Working | Widens the cramped gameplay camera. Cutscenes keep their framing. Sun shadows reach the whole wider view (the game fits them for its own narrower one). `[FOV]` |
| Camera options | Working | In the F2 menu under **Controls > Camera**, next to the field of view. **Distance**: how far behind Death the camera follows (on foot, combat, climbing, wall-running; 0.6 to 2.0, it still pulls in at walls). **Height** and **side offset** (over the shoulder). **Auto-centering**: the game's own Camera Autocenter option (Options > Game) now also covers the wall-climbing camera, which ignored it. **Aim camera**: turn off, or weaken (0-100%), the zoom and shift over the shoulder when aiming Redemption, Deathgrip and so on. **Camera shake** strength (0-100%) for hits, landings, explosions and bosses. **Camera follows aerial attacks**: turn off to keep the camera at the take-off height during air combos and jump attacks, however high they go, instead of riding up and down with Death; it still follows a fall below that height and eases back after landing. Defaults are the game's own behaviour; cutscenes and dialogue cameras are never changed. **Camera editor**: tune these while you watch the game instead of in a menu (see [The camera editor](#the-camera-editor)). `[Camera]` |
| HUD | Working (partly verified) | Hide the whole HUD (toggle key **H**) or parts of it: minimap, button prompts, boss health, combo counter, gilt and XP pop-ups, reticle, the Soul Splitter "Switch Forms" prompt. Menus and key pop-ups stay. Verified in game: toggle key and minimap. `[HUD]` |
| HUD layout | Working | Move and resize the health bars, potions, gear icon, boss health, button prompts, gilt and XP pop-ups. The Soul Splitter prompt sits right under the gear icon and follows it; so do the gun ammo pips and overheat meter next to it. Parts move as a whole and are no longer cut off at the edge of their box. Verified in game: health, potions, gear icon with its ammo pips. The minimap can't be moved. `[HUDLayout]` |
| Graphics presets | Untested (automated test written) | One setting at the top of the **Graphics** tab, **Graphics preset**: Original / Low / Medium / High / Ultra / Ultra+, which sets draw distance, stable lighting, shadow resolution, the game's SSAO switch, DS2Fix's ambient occlusion, sharpening, god rays and heat haze together (table below). **Original** is the game's own rendering with nothing changed; **Medium** is DS2Fix's defaults; **Ultra+** adds DS2Fix's ambient occlusion (in place of the game's SSAO) and 8192 shadow maps (8 GB of video memory or more). Change any of those settings yourself and the preset shows **Custom**. Film grain, colour grading, depth of field, bloom and FOV are taste, not quality, and stay as you set them. Everything applies right away except the shadow resolution (restart). The game's anti-aliasing, V-sync and resolution stay on its own Options screen. `[Graphics] Preset` |
| Draw distance | Working (automated test) | The game has no draw distance option. Pushes pop-in further away: scenery that fades out or disappears in the distance, and characters switching to low-detail models. 1.0 = game default, up to 3.0. Applies right away; higher values cost performance. `[Graphics] DrawDistance` |
| Radial menu (Tab) | Working | The skills and items wheel follows the mouse freely, like Witcher 3's wheel, instead of jumping between items. The scroll wheel steps to the next/previous item. Pressing **Tab** again closes it. Gamepad unchanged. |
| Menu scrolling | Working (controller untested) | In the game's menus (settings, key bindings, quests, ...), the mouse wheel, **W / S** and the right stick on a controller move up and down the lists, which otherwise need the arrow keys or dragging the scroll bar. Off in the inventory item grid. |
| Clickable button prompts | Untested | The prompts along the bottom of the menus (**Space** Accept, **Esc** Back, **Enter** Toggle Stats, **Tab** More Info, ...) can be clicked with the mouse: a click presses that prompt's key, in every menu that shows them (inventory, skills, options, key bindings, merchants, pause and title menus, world map). On the world map a click on a prompt never moves, selects or fast travels on the map. The prompt under the pointer turns gold. Prompts without a keyboard key are left alone, and nothing is clicked while a popup asks a question. Always on. |
| Special ability explanations | Working | Item info panels show "Special Ability: Execution" but never say what it does. DS2Fix adds a short explanation of the item's named special ability (Bheithir's Fire, Midas Touch, Might of Saron, ...: what it does, its chance and duration) under the item's property rows, in the inventory and in the shops and other item screens (merchants, Vulgrim, Blackroot, trainer, tome; found at run time there), and at the end of its description (More Info). Items that keep scaling with Death's level (Chaos Fang, Mortis, Demon Storm, the Abyssal armor and weapons, ...: their own scripts set them to Death's level) get the line "Scales with Death's level" the same way. The text is coloured like the game's UI: ability names in the legendary gold (also the game's own "Special Ability" value), element damage in its colour, numbers and chances highlighted. Other items are unchanged. In the inventory the mouse wheel scrolls the More Info text, and equipped items show a small "E" in the grid. When comparing with the equipped item, the red "0" rows for properties the highlighted item doesn't have are removed. Always on. |
| Gear switching (mouse wheel, controller) | Working (controller untested) | Scroll during gameplay, or press the configured controller buttons (default D-pad right/left), to step through your gear in a loop (the item middle click uses: Redemption, Deathgrip, Voidwalker, ...); the top-right HUD icon follows. Soul Splitter is included: when it is selected, middle click splits, and pressing it again rejoins (it stays selected). `[Gear]` |
| Smooth keyboard movement | Untested | With **W A S D** the game turns Death in 45 and 90 degree steps. Turn on **Smooth keyboard movement** (F2 menu, **Controls > Movement**) and the direction turns smoothly toward the keys instead, like a controller stick sweeping round, at a fixed 480 degrees per second (a 90 degree turn takes about 0.19 s). Releasing the keys still stops Death at once, the next press starts straight in its direction, and turning right around (W to S, or to the opposite diagonal) still happens at once. Diagonals keep the game's speed. The controller, menus and the world map are not affected. Off by default (game behaviour). `[Movement]` |
| Key bindings | Working | On the Key Bindings screen, choosing a key another action already uses shows the game's "already mapped" message with "press it again to swap"; pressing the same key again swaps the two keys (if the other action can't be remapped, the game's message stays). The skill, potion and gear rows show their icon next to the name. **Key combos**: hold Shift, Ctrl or Alt while pressing the key in the prompt to bind a combo such as Shift + 1 (a modifier pressed and released on its own still binds the modifier itself). Behind the scenes the game gets one of the unused keys F13-F24 for it, and DS2Fix remembers which combo that is in `[KeyCombos]` in DS2Fix.ini. If the modifier also has an action of its own (e.g. Alt = roll plus Alt + E), you choose per modifier under **Controls > Key combos** in the F2 menu (`ShiftAction`, `CtrlAction`, `AltAction`): **Wait** (default) fires that action when you release a short tap of the modifier, or once it has been held for the **Wait hold time** (`WaitHoldMs`, 0.2 s by default, so held actions such as sprint still work), and never together with a combo; **Instant** fires it the moment you press the modifier, also when you go on to press a combo (no delay, but Alt + E then rolls too). Use Wait when the modifier's action gets in the way of your combos. Reset Keys asks first (Space or clicking Reset Keys again resets, Esc cancels), and clears the combos. Always on. |
| Intro videos | Working | Skips the studio logo videos at startup (`Skip`), and, as a separate option, the narrated "story so far" recap shown when a save loads (`SkipRecap`; the normal loading screen shows instead). Story cutscenes untouched. `[IntroVideos]` |
| Skip in-game scenes | Untested (in-game check: `DS2Fix_cutscenetest`) | The short scripted scenes the game gives no skip for (a camera pan to a door that opens or a bridge, Karn walking, boss intros and phase scenes, ...) can be skipped like the game's own cutscenes: any key or pad button shows the game's **Skip** prompt, a second press skips. **Space** (`Key`) or **Esc** skips at once, from 1 s into the scene; that press never reaches the game, so Esc doesn't also open the pause menu (and Esc pressed right after a skip is ignored too). The scene still finishes its script: everything it would have done by its end happens (timed script events, doors, save flags, spawned enemies, control back), only its sound, voice, rumble and camera shake are left out, and the camera returns straight away. A scene whose level script runs timed steps alongside it (e.g. a boss summoning its helpers 8 s into an intro) can only be skipped once those steps have run; a press before that skips then, and the 31 scenes whose steps run to within a second of their end (e.g. the Lich intro in Z2_MD3) aren't skipped at all. Cutscenes and videos the game can already skip are unchanged. Each skip is logged in `DS2Fix.log` (`CutsceneSkip: skipped <scene> ...`). `[CutsceneSkip]` |
| Ambient occlusion | Untested (automated test written) | DS2Fix's own screen-space ambient occlusion: soft shading in creases, corners and where objects meet the ground, computed from the game's depth buffer and drawn before the HUD. Only creases and contact areas darken, never the whole frame, and bright pixels (flames, lamps, glow) are left alone. More detailed than the game's own SSAO; use one of the two. 0 = off (default), 30-60 % looks natural. If the depth buffer can't be found, `DS2Fix.log` says so and nothing changes. `[PostFX] AmbientOcclusion` |
| Game's SSAO switch | Untested (automated test written) | Overrides the SSAO switch on the game's Options screen (Game = leave it to that switch, On, Off), so the presets can turn it on or off. Applies right away. `[Graphics] GameSSAO` |
| Post effects | Working (automated test) | **Film grain** (DS2Fix's own, the game has none; `FilmGrain`, off by default), **sharpening** (DS2Fix's own contrast-adaptive sharpen of the 3D picture, before the HUD; `Sharpen`, off by default), **depth of field** strength (`DepthOfField`, 0 = always sharp), **bloom** strength (`Bloom`, 0 = off), and on/off for the game's **colour grading** (`ColorGrading`), **god rays** (`GodRays`) and **heat haze** (`HeatHaze`). Defaults keep the game's look; changes apply right away. In the F2 menu under Graphics. `[PostFX]` |
| The Foundry: Karn won't take the second heartstone | Working (tested on a stuck save) | A known bug in The Foundry: after Death pulls the second heartstone down, Karn sometimes never walks over and picks it up, and nothing in the game makes him try again (reloading doesn't help), so the quest can't go on. When the stone has been on the ground for 30 s of gameplay without Karn taking it, DS2Fix asks him again with the same event the stone sends when it falls, so the game's own script walks him to it and he picks it up, then follows you as usual. Once per level load; logged in `DS2Fix.log` (`Foundry: ...`). The first and third heartstones are not covered. Always on. |
| The Bloodless: kills by summons count | Untested (in-game check: `DS2Fix_bloodlesstest`) | A known bug in the Blademaster's quest The Bloodless: when one of Death's summons (Exhume's ghouls, Murder's crows) lands the last hit on a Bloodless, the kill doesn't count, and that Bloodless never comes back, so the quest stays at 2 of 3. The quest only listens for Death's own kills (the game already counts his horse's); DS2Fix tells the quest about a Bloodless killed by anything else too, before the game autosaves. No other enemy or quest is affected. A Bloodless that already died uncounted in a save can't be brought back. Logged in `DS2Fix.log` (`Bloodless: ...`). Always on. |
| The Drenchfort: missing push ball | Untested (in-game check: `DS2Fix_balltest`) | A known bug at the Drenchfort's first puzzle: the blue ball that should sit on the statue isn't there (it fell out of the room and its position was saved), so the way on can't be opened. The game itself puts two other fallen balls back (one in The Foundry, one in another dungeon), but not the Drenchfort's. DS2Fix does the same for the four Drenchfort balls (rooms 01, 07, 13): a ball below its room or far from its puzzle for 3 s goes back onto its statue. A solved puzzle is never undone. Logged in `DS2Fix.log` (`Rolleyball: ...`). Always on. |
| Mod Settings page | Untested | **Mod Settings** in the pause menu and the title menu opens the game's own Options screen filled with DS2Fix's settings (same tabs and sections as the F2 menu, the game's checkboxes, sliders, fonts and frame). Values are written to `DS2Fix.ini` and applied as in the F2 menu. Back returns to the pause menu / title menu. Always on. |
| Stuck enemies in arena fights | Untested | Locked fights (the gates stay shut until every enemy is dead) wait for every enemy their spawner created, and one stuck where Death can't reach it, like a construct behind the arena wall over the lava in the Forge Lands, keeps the gates shut for good. When an enemy the fight is waiting for has been outside the fight's area (or below its floor) for 20 s, or far from Death for 30 s without getting any closer while standing still or with the game's own path check saying it can't reach him, DS2Fix moves it with the game's own warp onto one of the fight's spawn points about 8 m from Death (never on top of him), and it carries on fighting. Only while Death is inside the fight's area, at most twice per enemy; nothing is killed. Logged in `DS2Fix.log` (`Arena: ...`). Fights whose enemies are placed in the level rather than spawned are not covered. Always on. |
| Enemy randomizer | Untested | Off by default (**General > Enemy randomizer**). Regular enemies spawn as another regular type of the same size group (small beasts, human-sized soldiers, elites, large creatures, flyers) that the area already uses and the game already has loaded: a skeleton may come out as a skeleton soldier or an archer, a construct as another construct. It works on every spawn point: arena waves, enemies placed in the level and respawns. Bosses, NPCs and enemies the level's scripts know by name (story and scripted fights) are never changed, and a spawn that rises out of the ground or drops from the air only gets a type the level uses that way. **Same swaps every time** (on by default) gives each spawn point the same type on every load, from the **Seed**; off, every spawn draws anew. XP and loot are the new enemy's, at the area's level (see below). Every swap is logged in `DS2Fix.log` (`Randomizer: ...`). `[Randomizer]` |
| Restart from checkpoint | Untested | A **Restart from checkpoint** row in the pause menu (Esc), right after Resume. It asks first (the game's own confirmation box) and then reloads your last checkpoint (the save the game's Continue would load) straight away, without going through the main menu. For when Death is stuck, e.g. fell out of the level. Nothing is saved. Not shown in cutscenes and dialogue (when the pause menu only offers Resume and Quit). Always on. |
| Possessed weapon sacrifice: special abilities carry over | Untested | When you sacrifice a weapon with a special ability (Lich Lightning, Bheithir's Fire, Arcing, Defile, ...) to a possessed weapon, there is a small chance (10% by default, `Chance`) that the possessed weapon gains that ability, up to 4 special abilities per weapon. Every special ability can carry over, also the ones that are part of their weapon's own script (Midas Touch, Execution, Fate, Might and Gaze of Saron, Gnomad, Mortis, Skeletal, Searing Venom, Dark Talons, Blackened Heart): that script then works for the possessed weapon while it is equipped, also after loading a save. The sacrifice panel shows a line under the highlighted weapon's properties: the chance, or why its ability can't carry over (the possessed weapon already has it or already has 4). When it carries over, the same line says so. The game never offers legendary weapons for sacrifice (its sacrifice check refuses their rarity); with this feature on, weapons with a special ability show up in the sacrifice list (not while equipped, never a possessed weapon). The gained ability is kept in your save. Each roll is written to `DS2Fix.log` (`Sacrifice: ...`). In the F2 menu under General > Possessed weapons. `[Sacrifice]` |
| Inventory size | Untested | Each gear category (primary and secondary weapons, shoulders, armor, gauntlets, boots, talismans) holds 42 items instead of the game's 21, so loot no longer stays on the ground because the bag is full. The inventory grid scrolls to the extra pages. Fixed at 42 per category. **Save note:** the save keeps the extra items and stays loadable without DS2Fix (the game's loader takes every saved item), but without DS2Fix a category above 21 takes nothing new until you sell or dismantle it below 21. `tools/saveinventory.py` lists the counts in a save. |
| Inventory size | Untested | Each gear category (primary and secondary weapons, shoulders, armor, gauntlets, boots, talismans) holds 42 items instead of the game's 21 (3 more rows of 7), so loot no longer stays on the ground because the bag is full. Every gear category shows all 42 slots (empty slots after your items, like the game's own empty slots), so the grid always scrolls: its scroll indicator sits right of the grid, the inventory panel is moved a little to the left so the indicator stays clear of Death, and the mouse wheel scrolls it (keys / controller scroll it when the selection moves past the last visible row). Empty slots can't be selected, clicked or used, as in the game. Always on. **Save note:** the save keeps the extra items and stays loadable without DS2Fix (the game's loader takes every saved item), but without DS2Fix a category above 21 takes nothing new until you sell or dismantle it below 21. `tools/saveinventory.py` lists the counts in a save. |
| Enemy level scaling | Untested | Off by default (**General** tab, *Enemy level scaling*). Enemies below your level are raised to it when they spawn, so going back to earlier areas isn't trivial: **Match** raises them to your level, **Below** to your level minus 1-10 levels (default 2). Enemies are never lowered. Health, damage, defense, resistance and the XP an enemy gives all come from the game's own tables for its new level, and it starts at full health. Loot is unchanged (the game already drops loot at your level, not the enemy's). Bosses (the ones with a boss health bar) keep their level unless **Scale bosses too** is on. Applies to enemies that spawn after a change; every scaled enemy is logged (`LevelScaling: ...`). `[LevelScaling]` |
| Armor and weapon appearance | Untested | Per armor slot (shoulders, chest, gloves, boots) and per weapon (primary scythes, secondary weapon) Death can wear or wield the look of another armor set or weapon while the equipped item stays: its stats, name, level and modifiers are the real item's, only the model on Death changes (held and stowed, and the weapon trail follows the shown model). **In the inventory**: press Accept on an armor piece or weapon you aren't wearing; the item popup has **Use this look**: the equipped item of that slot takes its look at once (Death in the inventory shows it) and it is saved. On the equipped item, **Default look** puts the slot back. Also in the F2 menu and Mod Settings under **Interface > Appearance**: one list per slot (**Primary**, **Secondary** for the weapons), **Default** = the equipped item's own look. Weapons only offer looks of their own kind (scythes for the primary; for the secondary the same class as the one you hold: hammer, axe, mace, glaive, bracers, claws, gauntlets or tonfas), so moves and stowing fit; a secondary look of another kind than the held weapon is not used until you hold that kind again. The lists offer looks of items you have (equipped or in the inventory); **Offer every look** (`AnyLook`, the older `AnyArmor` is still read) lists every armor set and weapon in the game (Slayer, Necromancer, Wanderer, the pre-order / DLC sets such as Abyssal, Angel of Death, Crow, ...; the legendary weapons by name). Applies right away (the item's model is loaded again, a moment without it is normal) and again after every equipment change and save load. The save always keeps the real items. Logged in `DS2Fix.log` (`Appearance: ...`). `[Appearance]` |
| Armor and weapon appearance | Untested | Per armor slot (shoulders, chest, gloves, boots) and per weapon (primary scythes, secondary weapon) Death can wear or wield the look of another armor set or weapon while the equipped item stays: its stats, name, level and modifiers are the real item's, only the model on Death changes (held and stowed, and the weapon trail follows the shown model). In the F2 menu and Mod Settings under **Interface > Appearance**: one list per slot (**Primary**, **Secondary** for the weapons), **Default** = the equipped item's own look. Weapons only offer looks of their own kind (scythes for the primary; for the secondary the same class as the one you hold: hammer, axe, mace, glaive, bracers, claws, gauntlets or tonfas), so moves and stowing fit; a secondary look of another kind than the held weapon is not used until you hold that kind again. The lists offer looks of items you have (equipped or in the inventory); **Offer every look** (`AnyLook`, the older `AnyArmor` is still read) lists every armor set and weapon in the game (Slayer, Necromancer, Wanderer, the pre-order / DLC sets such as Abyssal, Angel of Death, Crow, ...; the legendary weapons by name). Applies right away (the item's model is loaded again, a moment without it is normal) and again after every equipment change and save load. The save always keeps the real items. Logged in `DS2Fix.log` (`Appearance: ...`). `[Appearance]` |
| Mouse pointer | Untested (in-game check: `DS2Fix_cursortest`) | The pointer no longer goes missing in the game's menus after the F2 menu was open (that menu hid the Windows pointer and never brought it back), and it stays visible over the game while you are in another window. A `Cursor:` line in `DS2Fix.log` records the pointer's state whenever the menu in front or the focus changes. Always on. |
| Crash log | Working | If the game crashes, writes the location to `DS2Fix.log` and saves `DS2Fix_crash_<date>_<time>.dmp` (the newest 5 kept). `[CrashLog]` |
| Diagnostics | Working | Always on: `DS2Fix.log` keeps the last 5 sessions and starts with a header (DS2Fix version, game build, Windows, CPU, RAM, GPU and driver, monitors, the game's options, settings changed from the default); a patch summary; a health line every 60 s (frame rate, frame time spikes, memory); a freeze watchdog (no frame for 10 s with the game window active: the main thread's stack and `DS2Fix_hang_<date>.dmp`); the run's warnings and errors at exit. **Export problem report** packs it all into a zip, see [Reporting a problem](#reporting-a-problem). `[Debug] VerboseLog` adds chatty lines. |
| Cheats | Working (gilt / XP multipliers, boss phases, horse stamina and unlimited ammo untested) | Off by default, **Cheats** tab in the F2 menu. Nothing works until **Enable cheats** (the master switch at the top) is on; while it is off the other rows are greyed out and keep their values. Toggles: god mode, infinite wrath, infinite potions, one-hit kills (bosses as a separate option), unlimited horse stamina (Despair's dash meter never runs out), unlimited ammo (Redemption and the guns you pick up never run out of ammo or overheat), XP and gilt multipliers. Buttons: add 100,000 gilt, add 1 skill point, level up (+1), max level (the game's cap: 22, higher in New Game Plus), add 20 Boatman Coins (the coins Vulgrim trades for in the Serpent Holes). Collectibles (each button gives the pieces of that type you are missing; you turn them in as usual): Book of the Dead chapters (for Vulgrim), Lost Relics (for Ostegoth), Stonebite stones (for Blackroot), gnome statues (Gnomad's mailbox), Soul Arbiter's Maze scrolls. Book of the Dead reads the quest's progress and finishes each missing chapter like its 10th page would (quest step completed, loose pages taken, chapter given) and then opens the quest's last step, returning to Vulgrim, so chapters already turned in to Vulgrim are not given again and Vulgrim offers the turn-in that completes the quest (pressing it again repairs a save where that step was left closed); Lost Relics and Stonebite stones read their quest, which counts every piece you picked up, so pieces already turned in to Ostegoth / Blackroot (or still held) are not given again, only the ones you never found, and the menu shows next to each button how many were turned in and what it would give; for gnome statues and maze scrolls, pieces you already turned in can't be seen and are given again. **Cheats change your save**: gilt, XP, levels, skill points, Boatman Coins and collectibles gained are kept after you turn them off. The game has no cheat detection, so Steam achievements still unlock as normal, including ones the cheats make easy (levels, gilt, kills, and the collection achievements such as The Book of the Dead, Antiquing, Gnomad and All You Can Eat Buffet once you turn the collectibles in). `[Cheats]` |

## Graphics presets

| Setting | Original | Low | Medium | High | Ultra | Ultra+ |
|---|---|---|---|---|---|---|
| Draw distance | 1.0 | 0.75 | 1.0 | 1.5 | 2.0 | 3.0 |
| Stable lighting | Off | On | On | On | On | On |
| Shadow resolution (restart) | Game | 2048 | 4096 | 4096 | 4096 | 8192 |
| Game's SSAO | Game | Off | Game | On | On | Off |
| Ambient occlusion (DS2Fix) | 0 | 0 | 0 | 0 | 0 | 40 % |
| Sharpen | 0 | 0 | 0 | 25 % | 35 % | 35 % |
| God rays | On | Off | On | On | On | On |
| Heat haze | On | Off | On | On | On | On |

The preset shown is always the one the current values match, so editing `DS2Fix.ini` by hand works as expected; the
`Preset` line itself is only written by the menus. Ambient occlusion: the game renders scene depth into a texture
(it is a light pre-pass renderer); DS2Fix picks that texture out of the render targets the game creates, works out how
depth is stored in it from a small read-back, and computes the occlusion from it after the game's post effects, before
the HUD (`src/fixes/postfx.cpp`, shaders in `src/fixes/shaders/ao*.hlsl`). Other renderers (DXVK / Vulkan, the exe's
unused Direct3D 11 renderer, RTX Remix): research notes in [docs/renderers.md](docs/renderers.md).

## How the cheats work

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
of taking the shot's ammo and adds no overheat (the guns' own scripts then show full ammo pips), and the XP/gilt multipliers scale what `addExperience` / `addCurrency` receive (selling to a
merchant is left alone). `DS2Fix.log` lists which cheats were found (`Cheats: installed: ...`) and logs each button.

### Undoing a level change in a save

`tools/savelevel.py IN.dsav LEVEL OUT.dsav` writes a copy of a save with Death at another level (it never writes the
input). Close the game first and keep the original. It sets the level and the load screen's XP fields (XP 0 at the
start of the level, the requirement from the game's level table in `media/scripts.obsp`), removes the unspent skill
points the dropped levels gave, sets Death's kick weapon (which follows the player's level) to the new level, and
caps the stored health and wrath at the new level's base values. Base stats aren't stored; the game recomputes them
from the level. The save has no checksum. If more skill points are spent than the new level grants, it refuses
and prints how many ranks the in-game respec must give back first. Items found at a higher level keep their level.
The format notes are at the top of the script.

## Restoring a save backup

The game keeps its saves in two places: `Documents\My Games\Darksiders2\<number>\dssave0.dsav` (slot 1 is
`dssave0`, slot 2 `dssave1`, ...) and Steam Cloud's copy in `<Steam>\userdata\<number>\388410\remote\`. DS2Fix's
backups are in `Documents\My Games\Darksiders2\DS2Fix backups`; `DS2Fix.log` lists each one (`SaveBackup:` lines).

1. Close the game.
2. Either turn off Steam Cloud for the game (Steam: Darksiders II Deathinitive Edition > Properties > General), or
   replace both copies in the next step; otherwise Steam may put the cloud copy back.
3. Copy the backup you want over `dssave0.dsav` (or that slot's file) in the Documents folder and, with Steam Cloud
   on, in the `remote` folder too. The copy must be named exactly `dssave0.dsav`.
4. Start the game and load the slot.

The file you replace is only backed up the next time the game saves, so copy it somewhere first if you may want it
back.

## How the save backups work

Import hooks on the game's file functions. The game writes a save with `fopen(path, "wb")` and `fwrite` (MSVCR120),
so before that open empties the slot file, DS2Fix reads the old file into memory (one ~170 KB read on the saving
thread). A worker thread then writes the backup (to a `.tmp` name first, then renamed), skips it when it equals the
slot's newest backup, and deletes the oldest beyond `[SaveBackup] Keep` of that slot. The same check runs for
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
(default: the Steam install path). Any failure stops the script with a non-zero exit code.

## Testing

| Check | Where | What it catches |
|---|---|---|
| Unit tests (`ds2fix_tests`) | `build.bat` and GitHub Actions | Pattern parsing/scanning, ini parsing, a malformed or overlapping patch table, graphics preset table (valid values, each preset recognised, one change = Custom) |
| Patch check (`patchcheck`) | `build.bat` (needs the game exe, so not on CI) | A pattern that no longer matches or matches twice, a hook at the wrong address, a skip target that isn't an instruction boundary or leaves the function |
| Game driver (`tools/play.ps1`) | Local, launches the game | Scripted launch, key presses (DirectInput-visible scan codes), mouse clicks and screenshots, e.g. to load the save and compare a setting visually |
| Smoke test (`tools/smoketest.ps1`) | Local, launches the game | Launches via Steam, waits for the main menu, closes the game, and checks `DS2Fix.log` for every expected hook/startup line and for crash or failure lines |
| Mod Settings test (`tools/modmenutest.ps1`) | Local, launches the game (or `-Attach` / `-Attach -Title` to a running test session) | Pause menu → Mod Settings: the page is built, a screenshot of every tab, the Crash log checkbox toggled with Space and back (DS2Fix.ini changed, then byte-for-byte restored), Esc closes it (back to the pause menu, then Esc resumes, and Esc in gameplay must open the pause menu again; `-Vanilla` does the same round trip through the game's own Options); with the title section the same from the title menu |
| Restart test (`tools/restarttest.ps1`) | Local, launches the game (or `-Attach` to a running test session) | Pause menu → Restart from checkpoint → Yes: checks in `DS2Fix.log` that the game's load was queued, the loading screen came and gameplay came back (player position before and after), and that the save file was not written |
| Appearance test (`tools/appearancetest.ps1`, flag file `DS2Fix_appearancetest`) | Local, launches the game (or `-Attach` to a running test session started with the flag file) | For one armor slot and one weapon slot: sets another look in memory (the ini is not written), screenshots Death before / with it / after, and checks in `DS2Fix.log` that the same item stayed equipped (object, description, modifiers), a new visual was made from the other look's Visual name and put on Death, Death's attributes didn't change, the old look came back, and that the save file was not written |
| Resolution check (flag file `DS2Fix_restest`, optional `delay=<s>`) | Local, in a running game session (see `src/restest.h`) | Logs the resolution the game asked for, window, client and back buffer sizes, the Present rectangle and the HUD's Scaleform viewport; in a menu (opens the pause menu from gameplay) puts the pointer on known points and checks what the game's `GetCursorPos` gets and what the Scaleform movies report (`_xmouse`), and the game's `SetCursorPos`; runs again after a resolution change in the options; `live=1920x1200,2560x1440` changes the resolution through the options screen's own call after each run, then back; `vsync=0,1` / `fullscreen=0,1` toggle VSync (present interval, frame rate against the refresh rate) and Fullscreen (window style, size, place, then the cursor run) live, then back (never saved to options.dopt) (`ResTest: RESULT PASS/FAIL`) |
| Cursor check (flag file `DS2Fix_cursortest`, optional `delay=<s>`) | Local, in a running game session (see `src/cursortest.h`) | Opens and closes the inventory, Alt+Tabs away and back (in gameplay and in a menu), the Chronicle menu, the pause menu, the F2 menu over the inventory and the radial menu with real input, and logs the pointer's state after each step (`CursorTest:` lines, `RESULT PASS/FAIL/SKIP`); fails when the pointer is hidden while a menu needs it, or shows next to the F2 menu's own |
| Camera editor check (flag file `DS2Fix_camedtest`) | Local, in a game session started with the flag file | Opens the editor from the pause menu through the row's action, moves every value to both ends and checks the live camera (rendered FOV, camera distance to Death, rendered position for height / side, aim and shake factors), orbit and freeze, then Cancel: values restored exactly and `DS2Fix.ini` unchanged byte for byte; screenshots with the panel |
| Sound check (flag file `DS2Fix_soundtest`, optional `delay=<s>`, `rolls=<n>`, `fps=60,0,30`) | Local, in a running game session (see `src/soundtest.h`) | Rolls a number of times at each frame rate cap and logs per roll Death's move states, the animation sound triggers and the sound events posted to Wwise; per cap, every roll sound missing from a performed roll, voices stopped by the voice limit and refused events (`SoundTest: RESULT PASS|FAIL|SKIP`) |
| Bloodless check (flag file `DS2Fix_bloodlesstest`, optional `delay=<s>`, `wait=<s>`) | Local, in a running game session (see `src/bloodlesstest.h`) | For the session, every enemy killed by something other than Death (summoned ghouls or crows) is credited to him like a Bloodless; logs each death with victim and attacker class and `BloodlessTest: RESULT PASS` once such a credit went through the game's own call |
| Save backup check (flag file `DS2Fix_backuptest`, optional `delay=<s>`) | Local, any game session, no gameplay needed (see `src/backuptest.h`) | Never saves the game: checks the exe's fopen import is hooked and the backup folder is writable, then runs the backup on a fake slot file in `%TEMP%` through the game's own fopen / fwrite (a write backs up, a read doesn't, unchanged is skipped, keep 2 prunes, off backs up nothing); `BackupTest: RESULT PASS/FAIL` |
| Ball check (flag file `DS2Fix_balltest`, optional `delay=<s>`, `wait=<s>`) | Local, in a running game session in the Drenchfort (see `src/balltest.h`) | Drops a Drenchfort push ball 3000 units under its statue and checks that the put-back brings it back within 300 units (`BallTest: RESULT PASS`) |
| Climb check (flag file `DS2Fix_climbtest`, optional `delay=<s>`, `wait=<s>`, `step=<s>`, `fps=60,240,0`) | Local, in a running game session with Death on a climbable wall (see `src/climbtest.h`) | Holds Forward / Back on the wall at each frame cap and compares the climbing speed; logs the dt the climb code gets and its per-frame snaps (`ClimbTest: RESULT PASS` = same speed at every cap). A measurement for the frame-rate climbing reports, not a fix |
| Diagnostics check (flag file `DS2Fix_diagtest`, optional `delay=<s>`, `stall=<s>`) | Local, any game session, no gameplay or focus needed (see `src/diagtest.h`) | Header lines, patch summary and adapter line in `DS2Fix.log`; Export problem report (zip on the Desktop, left there: summary.txt first, README, the current log up to the export, DS2Fix.ini, CRCs, no Windows user name in text files); a fake 12 s freeze of the game thread must give a `HANG` line with the stack, a hang dump and `Hang over`; a `Health:` line (`DiagTest: RESULT PASS/FAIL`) |
| Graphics test (`tools/gfxtest.ps1`) | Local, launches the game | Switches every graphics setting in game (DS2Fix.ini untouched) and checks that the picture changes and comes back and that each module reports the value: post effects, ambient occlusion (and the depth buffer it found), the game's SSAO override, stable lighting, draw distance, FPS cap; applies each graphics preset and checks every value it sets, Custom after one change, and Original against Ultra+ on screen. `-ShadowSweep` adds the restart-only shadow resolutions |

### Code layout

All hook locations live in `src/patches.h`. Fix code resolves them from there, and `patchcheck` verifies the
same table, so the two can't drift apart. Add new hooks to that table.

GitHub Actions builds and tests every push. Pushing a tag like `v0.1.0` also publishes a release with
`DS2Fix.zip`.

## How the menu works

The menu is a Dear ImGui overlay drawn at `IDirect3DDevice9::Present`. Mouse input comes from the game's Raw
Input stream (`GetRawInputData` is hooked and blanked for the game while the menu is open). The menu is generated
from the settings registry in `src/settings.cpp`; unit tests fail if the shipped `DS2Fix.ini` and the registry
differ (keys or defaults).

## How the Mod Settings page works

The game's Options screen (movie `CharacterMenu_Options`) is laid out and run by its own ActionScript: four panes of
rows (checkbox rows and slider rows from the game's shared UI library), four tab icons, and calls to the game only to
read options and to report changes (`setOption`). When **Mod Settings** is chosen, DS2Fix gives the game its own
Options choice and takes the screen over as it opens: it copies the Game pane once per DS2Fix tab, fills each copy with
copies of the pane's checkbox / slider rows and of its heading (one row per setting, a heading per section), points
the tab icons at the copies and lets the movie's own code wire up focus, tabs and listeners. Changes reaching the game
as `setOption` for DS2Fix's rows are kept from the game and written through the settings registry, as the F2 menu
writes them. Long tabs scroll with the focus (and the mouse wheel, which moves the focus) and show a scroll indicator. Details in `src/menu/modpage.cpp` and `docs/native-mod-menu.md`.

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
reports the sacrifice as done, rolls for each one. On a win it builds a copy with the game's own allocator and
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
is equipped; on unequip it raises `onUnequip` and detaches it. A watcher checks the equipped items four times a
second, so this also comes back after loading a save. The panel line is a text field DS2Fix adds to the sacrifice panel of the
inventory movie, under the candidate's property rows, in the rows' own font.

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
   press confirms), and adds the skip key.
2. A skip fast-forwards the scene to its end within the frame: the sequence's own update runs in ~100 time steps
   until the director says it is over, so every track ends in its final state and every timed event fires in order.
   Sound, VO, rumble and camera shake triggers are muted on the way.
3. The stop takes the game's skip path (camera back at once, cinematic sounds stopped), then the skipped flag is
   cleared, so the CinematicModule is told a normal finish and the script carries on as if the scene had played.
4. Scenes whose script runs timed steps alongside them (world-time delay chains started with the scene: spawns,
   move states, method calls) are only skipped after the last of those steps (`src/cutscenetimed.h`, generated from
   worlds.bin for the 128 scenes whose last step comes after 1 s). Skipping earlier gave the script its "finished"
   first: in the Z2_MD3 Lich intro the helpers were summoned after the finish had set everyone to combat, and later
   the throne gave no Action prompt.
5. The skipping press is kept from the game (a raw keyboard filter): while such a scene plays, Esc and the skip key's
   press and release never reach it, and after any skip Esc stays blocked until the keys held at the skip are released
   plus 200 ms. Without this the game opened its pause menu about 0.1 s after an Esc skip.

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

## How the world map fix works

The map object (shared by minimap and full map) computes its view each frame at `0x140918B38`.
It reads the active `MapParams` (`MinimapParams` or `FullmapParams` from the level's `MapInfo`) and shows
`ViewWidth (+0x50) * Zoom (+0x14) * ZoomMultiplier (+0x18)` world units across. Byte `+0x10` of the map
object is 0 when rendering the full map. DS2Fix mid-hooks right after the zoom product is computed and
scales it for the full map only.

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
containers.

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
once Init.bnk has set the project's voice limit, raises it to `[Audio] VoiceLimit` with
`AK::SoundEngine::SetMaxNumVoicesLimit` (never lowers it). It logs the project's limit, every event Wwise refused
(once per name), the first voice the limiter stopped, Wwise pool use (a warning above 95%), every pause / resume of
the sound manager's four categories (flags at `+0xE4C`, whatever changed them) and a summary every 5 minutes.

Ruled out as causes: the in-game scene skip only leaves out the cinematic's own sound triggers during its fast-forward
(no category, bus or volume state is touched, and the scene's sounds are stopped by the game's skip path); the
background fix skips the game's focus-loss suspend as a whole, and its resume only acts when that suspend ran, so
nothing is left paused; the UI memory extension is Scaleform's arena, separate from Wwise's pools; the streaming slice
limit only applies above ~100 fps and Wwise streams its sounds on its own I/O thread.

