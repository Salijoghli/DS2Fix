# Known bugs of Darksiders II Deathinitive Edition (PC) and what DS2Fix does about them

Web sweep of 2026-11-30: Steam community discussions for app 388410 (about 120 of 272 topics read, the rest by
search), PCGamingWiki (Darksiders II: Deathinitive Edition and the original Darksiders II page), GOG forums and
release notes (gogdb.org), THQ Nordic's patch posts. Reddit could not be searched (blocked for the search tool); the
THQ Nordic bug tracker (bugreporting.thqnordic.com, project 145) needs an account. Searching for "Explorer" or "Lore
Seeker" achievement problems found nothing (no such reports, and no achievements of those names were confirmed).

Status:
- **fixed**: DS2Fix fixes it (see the docs/features.md row / source file).
- **partly**: DS2Fix fixes one cause, makes it rarer, or gives a way out.
- **open**: not fixed yet; a cause hypothesis is given.
- **vanilla-design**: the game works as designed.
- **not reproducible**: fixed by an official patch, only on the DX12 beta branch / another store build, or a single
  report too vague to act on.
- **not fixable from a dll**: outside the game process (Steam client, Steam Cloud, driver, config files).

Steam thread links: `S/<id>` = `https://steamcommunity.com/app/388410/discussions/0/<id>/`.
PCGW-DE = https://www.pcgamingwiki.com/wiki/Darksiders_II:_Deathinitive_Edition,
PCGW-orig = https://www.pcgamingwiki.com/wiki/Darksiders_II. Reports: wide = 5+ threads / reporters or a wiki entry,
several = 2-5, one = a single thread.

The moderator on the Steam forum blames many freezes and logic bugs on uncapped frame rates. DS2Fix holds loading
screens and menus at 60 FPS but leaves gameplay uncapped by default; for the frame-rate rows below, `[FrameLimiter]
MaxFps = 120` (or 60) is the workaround.

## Summary

| Status | Count |
|---|---|
| fixed | 11 (The Bloodless and the Drenchfort ball new on work/known-bugs, key bindings (#23) many-core FPS (#72) and BFA (#54) on work/known-bugs2) |
| partly | 19 |
| open | 23 |
| fixed | 9 (The Bloodless, the Drenchfort ball and GnoMAD new on this branch) |
| partly | 19 |
| open | 25 |
| vanilla-design | 8 |
| not reproducible | 16 |
| not fixable from a dll | 5 |
| **total** | **82** |

## Crashes and freezes

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 1 | Damage numbers / mass-crit crash | Crash to desktop when crits land on many enemies at once (Harvest, Crucible waves, Soul Arbiter's Maze, NG+ crit builds, shooter sections) | wide; S/492378265877213923, S/562533727113348281, S/1291817837628066969, S/1736588252380580890, PCGW-DE | **fixed** (Damage numbers crash: reproduced and fixed, `src/fixes/damagenumbers.cpp`, `uimemory.cpp`) | |
| 2 | Archon crash (Lostlight / Crystal Spire) | Crash at the end of the Archon cutscene; tied to the level-up from the XP he gives | wide; S/496880503073164404, S/496880503078728521, S/458604254460610080, patch post S/496881136927436269, PCGW-DE | not reproducible (Patch 1, Nov 2015) | Still reported after the patch by a few. If it comes back: a level-up popup during the cutscene; DS2Fix's UI memory extension (`uimemory.cpp`) may already cover an arena exhaustion there. Needs a crash dump. |
| 3 | Frostwyrm crash (Argul's Tomb) | Crash / freeze when hitting the boss during its slow-motion invincible stagger | several; S/358415206088190233 | open | Workaround "don't attack until its health bar returns" points at hit processing on an invulnerable boss (damage display of 0-damage hits, or the stagger script's hit reaction). DS2Fix's damage-number guards may cover it; unconfirmed without a dump (`DS2Fix_crash.dmp` would show it). |
| 4 | Other Argul's Tomb crashes | Crash when a Deathstalker dies late in the cave; after the 5th frozen titan in the round arena | several; S/154645214958899846 | open | No dump; same area as #3. |
| 5 | Absalom fight freeze | Picture freezes, audio goes on | several; S/1738841319809639405 | partly | Workarounds: damage numbers off, unequip Redemption, cap at 30 FPS. The damage-number path is guarded by DS2Fix (#1); a frame-rate cause would need `MaxFps`. |
| 6 | Final boss freeze | Freeze after the mid-fight cutscene (50% / 75% health); audio keeps playing | several; S/412449431008873361, S/583935635494347500, PCGW-DE | partly | Same workarounds as #5 (damage numbers, Redemption). PCGW's "disconnect from the internet" fits a blocking Steam call (achievement / stats store at the phase change): the exe's only network code besides Steam is Havok's debugger socket, so no game-side server call can hang there. |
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

## Menus, UI and input

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 17 | Freeze / white overlay after leaving a menu | Leaving inventory, map or pause menu freezes the game or leaves a white panel over 80% of the screen | wide (10+ threads); S/563661399292682471, S/492378806378859971, S/617710833111355939, S/654855914502976358, S/2995422855905115410, S/3034851135424730465 | **fixed** (High-FPS menu/loading freeze: menus and loading screens held at 60 FPS, `framelimiter.cpp`) | |
| 18 | Can't move after opening two menus at once | Opening a second menu as the first opens leaves the first invisible and Death frozen until restart | PCGW-DE | open | The first window stays on the WindowManager stack (in front for input) but hidden. DS2Fix's `gamestate` sees the window stack every frame and could pop an invisible front window; needs a repro to see which window it is. |
| 19 | Stuck at the end of the Guardian scene | After the "weapon received" screen the scene sometimes never ends | PCGW-DE, S/1471967615855310870 (objective stays) | open | The scene probably waits for the popup's close event, which fired before the scene subscribed. Way out today: Restart from checkpoint (DS2Fix) or quit and continue. |
| 20 | Ultrawide minimap | Minimap icons drawn outside the minimap above 16:9 | several; S/598514698788281455, S/572669961863164758, S/4702412621944779370 | open | The minimap movie places icons with a 16:9 stage scale. Fixable in the HUD movie transform like `[HUDLayout]`, but needs an ultrawide test setup; not a blocker. The icons are drawn by HudMinimap's draw (0x140289688): canvas translated by +0x1C8/+0x1CC, ring radius from +0x1C4 / +0x1A0, then the map's HUD icon pass (0x140919730); compare those with the movie's minimap clip at 21:9. |
| 18 | Can't move after opening two menus at once | Opening a second menu as the first opens leaves the first invisible and Death frozen until restart | PCGW-DE | open | The first window stays on the WindowManager stack (in front for input) but hidden. DS2Fix's `gamestate` reads the WindowManager every frame (+0x38/+0x40 window stack, +0x48 overlay, +0x50 active window) and logs `GameState: menu window: <name>` on every change, so a DS2Fix.log from a repro names the stuck window. Not fixed blind (2026-12-01): popping a window by rule needs to know it is hidden (its movie's visibility) and which menu pair causes it, else it could close menus that are meant to stay (shops keep a window up without pausing). Needs a repro (which two keys / menus) and that log; then the fix pops that window (the game's popWindow) when it is active, hidden and the game isn't paused. |
| 19 | Stuck at the end of the Guardian scene | After the "weapon received" screen the scene sometimes never ends | PCGW-DE, S/1471967615855310870 (objective stays) | open | The scene probably waits for the popup's close event, which fired before the scene subscribed (item scripts wait the same way, e.g. the gnome statue's onInfoDialogClosed). Way out today: Restart from checkpoint (DS2Fix) or quit and continue. Not fixable blind (2026-12-01): the reports don't say which scene; 'Guardian' matches several (Sleeping Guardian Z1MQ6, Shattered Guardian Z1SQ6/Z1SQ12, the Guardian boss). Needs the scene name: DS2Fix.log logs `CutsceneSkip: scene <name> started` for every scene, so a log from an affected player (or a save before the scene) shows it; then the fix would send the missed close event when the popup is gone and the scene is still waiting on it. |
| 20 | Ultrawide minimap | Minimap icons drawn outside the minimap above 16:9 | several; S/598514698788281455, S/572669961863164758, S/4702412621944779370 | open | The minimap movie places icons with a 16:9 stage scale. Fixable in the HUD movie transform like `[HUDLayout]`, but needs an ultrawide test setup; not a blocker. |
| 21 | Minimap shows unlocked doors as locked | Door icon stays red | one; S/598514698788281455 | open | Map tile state not refreshed when the door's save flag changes. |
| 22 | Skill tree won't scroll | Upgrade descriptions can't be read to the end | several; S/1291817837628066969 | partly | DS2Fix's menu scrolling (wheel / W S / right stick) and description wheel scrolling cover most text panels; the skill tree panel itself unverified. |
| 23 | Key bindings reset on launch | Changed keys are lost unless the game is left through its own menu | one; S/1631916343904320053 | **fixed** (work/known-bugs2, `src/fixes/keybinds.cpp`; untested in game) | Cause found: `controls.dcon` is written only by the input owner's shutdown (0x140268554 calls the map's save, vtable +0x150 = 0x14016C99C), which runs only when the game is left through its menu. DS2Fix calls the same save on the tick after each remap and Reset Keys (log: "key bindings saved"). |
| 24 | Key bindings only in the pause menu | Not reachable from Options | PCGW-DE | vanilla-design | |
| 25 | Horse / construct remapping, shooter-mode mouse sensitivity | Keys can't be bound to the horse; aim far too fast | several; S/496881136917315780, GOG hotfix thread | not reproducible (Patch 1) | |
| 26 | Aim acceleration (controller reticle, mouse acceleration) | Reticle speeds up the longer it moves; no option to turn mouse acceleration off | several; S/496881136927436269, PCGW-orig | vanilla-design | Could become a DS2Fix setting later (aim curve), not a bug. |
| 27 | Keyboard and mouse ignored while a controller is connected; no hotplug | Keyboard dead in gameplay (works while paused) | several; S/807973829440724753, S/3487502671137387410, S/496880503072675167 | vanilla-design | The game picks one active device; unplug the pad. |
| 28 | Keyboard locks out entirely | | one; S/583936729654870137 | not reproducible | |
| 29 | Jump on Space doesn't fire while hanging from beams (French layout) | | one; S/598527550147286789 | open | Checked 2026-12-01, no layout path found: the game reads keys as RAWKEYBOARD.VKey (0x140751DA9), and Space is VK_SPACE on every layout. The layout check (0x1400BA1F8: language 0x07 German, 0x0C French) only picks the default bindings (`base/keyboardcontrols`, `base/AZERTYkeyboardcontrols`, `base/QWERTZkeyboardcontrols`, 0x14016CD94), and the three sets in scripts.obsp are identical. GAMEPLAY_JUMP = Space in input contexts 0 (on foot, beams included), 1 (no player) and 2 (mounted); context 3 (one mount class) has no jump, 4 is swimming, 6 a gun (context query 0x14016D30C). Likely the player's own bindings (ZQSD remap, a second action on Space or Z/Q in context 0) or keyboard rollover with Z/Q + Space. Needs the reporter's bindings; no DLL fix planned. |
| 30 | Xbox One controller double inputs | | one; S/583936001036093766 | not reproducible | |
| 31 | Controller button prompts blank | | GOG release notes 18 Nov 2016, GOG forum "blank xbox controls" | not reproducible (fixed Nov 2016) | |
| 32 | Vine walls lock movement | Death can only jump or shuffle on vine walls (Land of the Dead) | several (about 9); S/458606877312563827, S/574931289648535800 | **fixed** (work/climb-fps, `src/fixes/climb.cpp`; in-game check `DS2Fix_climbtest` pending) | Cause found (static): the climbing state PlayerClimb (update 0x140609F84) has a "stuck" check: while the stick is pushed, a frame in which Death moved less than 1.22 units (squared 1.5) counts up +0xF4, a longer move counts down; above 10 the move direction is stored and every move within ~25 degrees of it is refused (+0x54) until the stick is released or turned. 1.22 units per frame is 73 units/s at 60 FPS but 177 at 144 FPS and 294 at 240 FPS, so a slow climb (vines) or any climb at high FPS reads as stuck after 11 frames: one step, then locked. DS2Fix scales that distance with the frame time (vanilla at 60 FPS and below). The same check in the generic move states (0x14061A0A0: walking, falling, ledge grab; 0.32 units per frame) gets the same scaling. The earlier suspect, the 0.5-unit snap (+0x263), only feeds a moving-wall smoothing and is harmless. |
| 33 | Climbing fails and menus freeze above ~140 FPS | | PCGW-DE notes, S/1458455461492338760 | **fixed** (climbing as #32; in-game check `DS2Fix_climbtest` pending) | Menus fixed (#17); climbing is #32's stuck check (1.22 units per frame is 170 units/s at 140 FPS, about the normal climbing speed). |
| 34 | Ivory Citadel statue stops at the grate | The soul-split statue stops short in the two-portal room | several; S/687491795858239789 | open | Same frame-rate family (reported fixes: VSync, 120 FPS cap, reload). Not the climb check of #32 (a different object; the statue mover isn't identified yet; the grab-push states PlayerGrabPushState / PlayerGrabPullState, class global 0x141EEDEA0, vtable 0x1414F3AF8, are a lead if Death pushes it). `DS2Fix_climbtest` doesn't cover it. |
| 35 | Port complaints | JPEG artefacts on option icons; on Windows 7 the cursor shadow stays off after exit | one; S/496881136917315780 | vanilla-design | Asset quality; the cursor shadow is a system setting the game changes. |

## Progression blockers and quests

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 36 | The Foundry: Karn won't take the second heartstone | Karn never walks to the pulled-down stone; quest stuck | DS2Fix TODO (user), S/3374780959384613509 (similar) | **fixed** (`foundry.cpp`, tested on a stuck save) | |
| 37 | Karn stuck in chains / missing in the Foundry | Near the first rolling construct he is caught or vanishes | several; S/3307213006838054003, S/837249543665899602 | open | His follow path is blocked; the room scripts never re-path him. Fix idea like the arena fix: warp him to the next path node after a while without progress. Needs a repro save. |
| 38 | Heart of the Mountain: Karn doesn't pick up the soul stone | Stone disappears, Karn stuck behind the double gate | several; S/3374780959384613509 | open | Probably the same pattern as #36 (his walk interrupted before the pickup sets the flag); the level's scripts need decoding like the Foundry's. |
| 39 | Karn won't talk about the carved stone (Russian thread "Шаманское ремесло") | Step "return to Karn" gives no dialogue | several; S/2915472677711604180, S/1631917609749577442 | open | Quest item `item_quest_z1_sq13_carvenstone`; the talk option's filter waits for a flag/objective state that wasn't set. Needs the dialogue filter decoded. |
| 40 | Foundry construct wedged in a corner | The construct pulled out of the water sticks in a corner | several (2024); S/7222135213514309989 | open | Not an enemy, so the arena fix doesn't cover it. Warp-back of the construct object to its path would work like #37. |
| 41 | Drenchfort entrance ball missing | The blue ball on the Atlas statue at the first puzzle isn't there; the door can't be opened | several (about 5); S/496881136920492710, S/496880503079758418, S/833873371400839357 | **fixed** (work/known-bugs, `src/fixes/rolleyball.cpp`; in-game check `DS2Fix_balltest`) | The ball is `Z1_MD2_Rm01_PushStatue` (class rolleyball) placed at (-6866, -23684, 15846) on `Z1_Statue_Atlas`. The exe already puts two other balls back by hand (rolleyball update: `Z1_LD_Rm11_RolleyBall` below z 13500 -> setPosition to its placed spot; rolleyball init: `Z1_MD3_Rm15_Rolleyball`'s saved position reset when more than 100 units off), i.e. balls falling out and saving that state was a known problem; the Drenchfort balls got no such fix. DS2Fix applies the same put-back to the four Drenchfort balls (rooms 01, 07, 13). A ball missing from the world entirely would not be covered. |
| 42 | Shadow Helm DLC: ball stuck on the rotating bridge | Key-chest gate can't be opened | several (6-7, to 2021); S/154644045354433690 | open | Havok ball wedged on the rotating bridge; same put-back idea as #41. |
| 43 | Abyssal Forge: ball stuck | | one; S/1500126447385703162 | open | As #42. |
| 44 | Demon Lord Belial DLC: Ash Town doors stay locked | After the human sniper (the Hunter cutscene) all street doors stay red | wide; S/492379439687672953, S/1480982971177137952, S/3315110799607400383 | partly (arena fix covers it; its in-game check is pending) | Level data checked (worlds.bin, dlc3_world): "Ash Town" is DLC3_Rm07 (quest quest_dlc_90mq1_towntoash; the sniper is the Hunter NPC's cutscene CS_Hunter). DLC90_Rm07_Combat_VSM turns the three red barriers (DLC90_Rm07_DemonBarrier_01-03, on the doors to Rm04, Rm06, Rm08) off and sets DLC90_Rm07_Combat_Complete only when its AccumulatorModule has counted 5 "All Dead" outputs: Wave_01a, Wave_01, Wave_01b, Wave_02a, Wave_02, all SpawnMonsterEventModules (one spawn point each). So every enemy the doors wait for is spawned, and a stuck one is what `arena.cpp` brings back (onto its spawn point in the street). No placed enemies take part, so no extension was needed. Remaining risk without a repro: wave 2 starts from trigger DLC90_Rm07_Wave_02_TRG, which is only enabled after two wave-1 kills; if Death already stands in it when it is enabled the wave may wait until he steps out and back in. The alley DLC3_Rm05a (barriers DLC90_Rm05a_DemonBarrier_01-03) works the same way (waves Enc_01, 01c, 01d all spawned); its opening legion (Ranged_Legion_Reveal) spawns on a ledge outside the alley and only comes down along a scripted path, so if that path fails it stays out of reach: the arena fix cannot help there (its fight area and only spawn point are that ledge). |
| 45 | Soul Arbiter's Maze level 5 gate | With a full inventory, picking up the scythes doesn't unlock the gate | one; S/1291816880494828847 | partly | The pickup fails when the category is full; DS2Fix's 42-slot inventory makes that rarer. |
| 46 | The Bloodless: kills don't count | Quest stuck at 2/3 when a ghoul or crow lands the last hit; that Bloodless never respawns | wide (7+, 2012-2022); S/496881136917259332, S/135513421442137889, S/496881136924809355 | **fixed** (this branch, `src/fixes/bloodless.cpp`; in-game check `DS2Fix_bloodlesstest`) | Cause found: the quest's kill objective listens to *Death's* onKilled; the creature death code sends onKilled to the attacker (only the horse is redirected to Death). DS2Fix sends Bloodless kills by anything else to Death too. Saves where a Bloodless already died uncounted are not repaired. |
| 47 | Pieces / items not arriving or lost after a crash | Book of the Dead stuck at 39/40, a relic or Stone of Power missing, armour pieces gone | several; S/1744480967030427548, S/144512875333723739, S/135513421442137889, S/1291816880494828847, S/569289424252275671 | partly | DS2Fix's collect buttons (Cheats) give only the pieces never picked up (Book of the Dead, Lost Relics, Stonebites read the quest). A cheat, so only a way out. |
| 48 | Phasewalker unusable at the first portal after Lilith | | PCGW-orig | open | Gear state not refreshed after the cutscene; quit and continue fixes it. Decoded 2026-12-01: Lilith's `onLilithAddPhasewalker` (lilith/lilith_quest) does `getInventory().removeItem(items/death_voidwalker)` then `addItem(items/gear_phasewalker)`. gear_phasewalker is a subclass of gear_voidwalker/death_voidwalker: onEquip subscribes onEquipDelay, which creates the portal Proxy; onUnequip / onDrop / onUnload call removeProxy; onPickup copies the owner's SavedVoidWalkerHotKey. The move tree gates the portal on `--(HasItem)-(PhaseWalker)-(Equipped)`. Likely the Voidwalker leaves while equipped and its Proxy / gear slot stays on the old item until a load re-equips the gear. Needs a save before Lilith's scene and a probe logging both items' equipped flags (+0x330) and the Proxy right after it; the fix would then re-run the Phasewalker's equip (onUnequip + onEquip, as sacrificescript.cpp raises them) once when it is held but not active. |
| 49 | Falling through the ground / stuck in geometry | At level boundaries | several; S/458607699625598484, S/833873371400839357 | partly | Restart from checkpoint (DS2Fix pause-menu row) gets Death out. |
| 50 | Small single-report blockers | Psychameron gate (S/586184898468164649), Uriel's barriers stay up on Earth (S/1291816880494828847), stuck in the Tree of Life level (S/574933780658195373), Deathgrip missing in the Foundry on NG+ (S/574931717228387090) | one each | not reproducible | Reload fixed most; too little detail. |
| 51 | Missing XP from some enemies | | S/496881136927436269 | not reproducible | |
| 52 | Stuck enemies keep an arena locked | Construct stuck behind the arena wall over lava (Forge Lands) | DS2Fix TODO (user) | **fixed** (arena fix, `arena.cpp`, in-game check pending) | |

## Achievements

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 53 | GnoMAD | After all four gnome statues the Serpent Tome letter is empty; achievement never unlocks | several; S/4768836821361378388, S/494631967650993359 | open | Decoded (scripts.obsp `gbl_statue_gn/item_gbl_statue_gn`): each statue's onConsumableAdded updates `quest_sq15_gnomads_statues` / `Z1SQ15_obj1_find_gnomes`, then subscribes `onAddToTome` to the world timer; when the quantity is complete it adds a GiftComponent gift (letter + `weapons/weapon_scythe_gnomad`). An empty letter means the gift was added without its item (or lost it on save / load). Fix idea: on load, if the objective is complete and no Gnomad scythe is owned or pending, add the scythe to that gift. Needs the GiftComponent layout and a broken save. |
| 54 | BFA (unlock-all) | Doesn't unlock after the last achievement | wide; S/364039785163978820, S/492378265878316701, Destructoid (Xbox patch May 2019) | **fixed** (work/known-bugs2, `src/fixes/achievements.cpp`; untested in game) | The game counts its own table of 50 names (0x141C36540, BFA = 48) at stats load (0x140D42D68) and on unlock (0x140D4299C) and unlocks BFA at 49; a name Steam doesn't match keeps that count short for good. DS2Fix checks Steam's own list after both and once a minute: all others unlocked and BFA not -> unlocks BFA (log: "BFA unlocked"). Which name is off is unknown (needs the Steam list of an affected account). |
| 53 | GnoMAD | After all four gnome statues the Serpent Tome letter is empty; achievement never unlocks | several; S/4768836821361378388, S/494631967650993359 | **fixed** (this branch, `src/fixes/gnomad.cpp`; in-game check `DS2Fix_gnomadtest`) | Decoded (scripts.obsp `gbl_statue_gn/item_gbl_statue_gn`): each statue's onConsumableAdded updates `Z1SQ15_obj1_find_gnomes`, then subscribes `onAddToTome` to the world timer, which adds a GiftComponent gift (letter + `weapons/weapon_scythe_gnomad`); the scythe's own onAttach completes `Z1SQ15_obj2_visit_a_mailbox`. Gift layout from addGift (0x140369970): GiftComponent +0x20/+0x28 gifts, Gift +0x48/+0x50 items. DS2Fix: when obj1 is complete, obj2 isn't, no Gnomad scythe is in the inventory and none waits in any gift (10 s in a row), it gives the scythe through Inventory::addItem, so its onAttach completes the quest as the mailbox would. Works on already broken saves. Not checked in game yet. |
| 54 | BFA (unlock-all) | Doesn't unlock after the last achievement | wide; S/364039785163978820, S/492378265878316701, Destructoid (Xbox patch May 2019) | open | Probably only checked when another achievement unlocks; if the last one unlocked in an earlier session the check never runs again. Fix idea: run the game's achievement check once after load. |
| 55 | Achievements not unlocking at all (e.g. Crow Carrion) | | several; S/368542844484406321 | not fixable from a dll | Steam client state (restart Steam, admin account). |
| 56 | It's Definitive after NG+ | | one (PS4); S/1319962683445570981 | vanilla-design | Needs a full run on Deathinitive difficulty. |
| 57 | Voidwalker, Epic (level 30), Legendary | Isolated reports | TrueAchievements thread 1465902, S/496881136921092475 | not reproducible | |

## Saves

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 58 | Save loss (Steam Cloud, beta switching, shared folder with the original game) | Slots disappear; the original and the Deathinitive Edition share `Documents\My Games\Darksiders2` | several; S/494632768624526722, S/1291816369119769387, S/583935357196745501 | not fixable from a dll | Steam Cloud sync. A DS2Fix save backup is being built separately (branch work/save-backup). |
| 59 | Saves not created (GOG) | | GOG forum "save files not created" | not reproducible | |
| 60 | Late-game save corruption (original game, "ds2fix.exe" patch) | | PCGW-orig, S (app 50650) 846940248652120544 | not reproducible | Original game only; no Deathinitive reports. |
| 61 | Auto-save corruption, no manual slots | | one; S/833873371400839357 | vanilla-design (no manual slots) | |

## Audio

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 62 | Missing voices, sounds cutting out | No voices in scenes, sparse combat sound, all sound gone after long sessions (Psychameron, Earth, Tri-Stone) | several (about 6); S/496880503071305426, S/154642447922259842, S/2949168687329292211, S/496880503067247199 | partly | DS2Fix gives Wwise more memory and a higher voice limit (`audio.cpp`, in-game check `DS2Fix_soundtest`). The 7.1-speaker cases are #63. |
| 63 | Speakers switched to 7.1, crackling | The game switches stereo output to 7.1 | several; S/496880503071305426, PCGW-DE | open | Wwise initialised with the device's channel mask; setting Windows to Stereo works. Could be fixed by forcing Wwise's speaker config to stereo when the device has 2 channels. |
| 64 | Green screen with subtitles in cutscenes | At some audio formats | several; S/3274691833024882802 | open | Bink fails to open the audio track at that sample rate / bit depth and the video isn't shown. DS2Fix hooks BinkOpen already (`introvideos.cpp`); retrying without sound would be possible. |
| 65 | Muffled "underwater" sound after a patch | | one; S/586184554739447687 | not reproducible | |
| 66 | English voices with Spanish text | | one; S/574932022439551108 | vanilla-design | Steam language / region package. |

## Graphics and performance

| # | Bug | Symptom | Sources | DS2Fix status | Cause hypothesis / notes |
|---|---|---|---|---|---|
| 67 | Lighting flickers / areas switch between lit and dark | | S/1752358461526178054, DS2Fix user | **fixed** (Stable lighting, `lightfade.cpp`) | |
| 68 | Shadows shift with view angle, low-res self-shadowing, black-out on turning | | S/496881136927436269, DS2Fix user | partly | Shadow resolution, FOV cascade fix (`shadows.cpp`); courtyard case still to confirm (TODO). |
| 69 | Narrow FOV, no option; Gorehammer caps FOV at 50° | | S/154642447926185078, S/837249796380047200, PCGW-DE | **fixed** (Field of view, `fov.cpp`) | The Gorehammer cap not checked separately. |
| 70 | Camera bobs / rises on lifts | | S/496881136917315780, DS2Fix user | partly | Lift camera fix built, in-game check `DS2Fix_lifttest` pending. |
| 71 | Stutter and frame drops (Baneswood, Forge Lands, portals) | | wide; S/562533390397598462, S/586184264603665354, S/802344996812556584, PCGW-DE | partly | High-FPS streaming stutter fix and 1 ms timer (`gametiming.cpp`); empty controller slots answered from a cache instead of polled (`input.cpp`, `padcache.h`); DX9 shader / streaming hitches remain. |
| 72 | Low FPS on many-core CPUs | Better with `start /affinity 3` or `AA` | PCGW-DE, S/1458455461492338760 | **fixed** (work/known-bugs2, `src/fixes/workers.cpp`; needs a check on an affected CPU) | Cause found: the ThreadSystem (0x1400C3634) starts one worker per logical processor minus one (count from GetSystemInfo, 0x1409E2208), and all workers share one job queue behind a spin lock that falls back to Sleep(0) (0x1400C3204); on 16-32 threads they fight over it. DS2Fix reports at most 8 processors to it (7 workers), as on the CPUs the game was made for. |
| 73 | VSync behaves badly at 144 Hz | | GOG forum "issues with deathfinitive edition" | partly | DS2Fix frame limiter (`[FrameLimiter] MaxFps`) instead of the game's VSync. |
| 74 | Black screen at 1440p fullscreen | | one; S/585055827813129691 | partly | Borderless mode avoids the exclusive mode change. |
| 75 | Light shafts broken (Crowfather's first appearance) | Beam jumps | S/496880503073603518 | open | God-rays pass uses a screen-space sun position that jumps when the sun leaves the view; DS2Fix can only turn god rays off (`[PostFX] GodRays`). |
| 76 | Blurry inventory 3D model and UI | | S/496880503073603518 | open | The inventory model renders to a fixed-size target. |
| 77 | Flickering moss in Tri-Stone | | S/496881136927436269 | open | Z-fighting decal; not dll material without the asset. |
| 78 | Floating props (upside-down car in the rainy city) | | DS2Fix user | open | Prop placement in level data (TODO, low priority). |
| 79 | Redemption plays its sound but doesn't shoot | | PCGW-orig | partly | DS2Fix's own case on the horse fixed (work/horse-aim); the vanilla report is from the original game. |
| 80 | DXVK breaks ambient occlusion | | PCGW-DE | not fixable from a dll | DXVK issue; DS2Fix's own AO works from the depth buffer. |
| 81 | Maximum shadows cost a lot of FPS | | S/837249693974016024 | vanilla-design | Graphics presets pick sane values. |
| 82 | Ultra-high frame rates make physics / logic misbehave in general | Moderator's catch-all | many | partly | Menus and loading screens capped; gameplay `MaxFps` available. |
