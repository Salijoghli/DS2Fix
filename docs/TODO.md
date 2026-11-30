# DS2Fix to-do

The one list of open work. Managed with the `todo` skill (`.claude/skills/todo/SKILL.md`): add, list, move and
finish items here, never in scattered notes. Dates are when the user asked for it.

## In progress
- [ ] Diagnostics for remote debugging (user 2026-11-30, the mod goes to a friend). Built on work/diagnostics: log
  rotation (5 runs), dated crash dumps (5 kept), header block (version / commit / build date, game build and store,
  Windows, CPU, RAM, GPUs, monitors, options.dopt, changed settings), patch summary, D3D9 adapter line, module list
  (overlays marked), hang watchdog (10 s without a frame, window active, not loading: stack + DS2Fix_hang_*.dmp once),
  60 s health line, warning / error counter (exit summary), Export problem report (zip on the Desktop: summary.txt,
  README.txt, logs anonymised, dumps, ini, options.dopt, Windows crash events; on-screen box with the path),
  [Debug] VerboseLog (PostFX render target lines). Open: in-game check with DS2Fix_diagtest (export, fake 12 s
  freeze, health line; zip left on the Desktop); the options.dopt VSync byte is not decoded yet (raw option bytes are
  logged); no area / level name in the health line yet (no cheap source known).
- [ ] Automatic save backups (user approved 2026-11-30). Built on work/save-backup: import hooks on the exe's
  fopen (the game's save write, "wb"), _wfopen(_s), CreateFileA/W, MoveFileA / CopyFileA targets and DeleteFileA/W
  read a dssave<N>.dsav before it is replaced; a worker writes "DS2Fix backups\dssave0 <date> <time> lvl<N>.dsav"
  next to the account folder, skips copies equal to the newest, keeps [SaveBackup] Keep (20) per slot. docs/features.md has
  the restore steps. Done: unit tests (naming / pruning), probe DS2Fix_backuptest (hook armed, folder writable, the
  routine on a temp slot file). Open: the user's real-save check (save in game, see the `SaveBackup:` line and the
  file; save again unchanged = skipped). Play time not in the name: no header field confirmed for it.
- [ ] Appearance: a visual catalog instead of text rows (user feedback 2026-11-29: item icons, Death shown while
  choosing, every slot reachable). On work/skins: "Use this look" / "Default look" rows in the inventory's item
  popup (the game's icon grid per slot category; the inventory's 3D Death shows the look at once; owned items only;
  no preview step, per the user: equipping already shows an item). Built on work/skin-catalog: the catalog in the
  inventory itself (Death stays visible): the six slot categories (Shoulders, Body Armor, Gauntlets, Boots, Primary,
  Secondary; the game has no head armor) show "Default look", one tile per look with the item's icon
  (src/appearanceicons_list.h from tools/appearanceicons.py: the templates' HudIcon, what the game's own entries show)
  and "Show my items"; Accept / double click applies at once and saves (no popup, no preview); looks of items not held
  have a grey name and are listed only with AnyLook ("Offer every look"); weapons only of the held class. Ways in:
  "Appearance..." button (Mod Settings / F2, Interface > Appearance: closes the menus, opens the character menu with
  its key; on another page than Inventory the player picks Inventory) and "All looks" in the item popup. In-game
  check: DS2Fix_appearancetest (rounds as before, then the catalog phase: every slot's grid, icons loaded, a
  not-held look applied and reverted per slot, owned-only list, Show my items; "CATALOG RESULT"). Open: whether the
  icons of items never picked up load (the probe checks it), and opening the Inventory page directly (needs the
  character menu's page switch).
- [ ] Possessed weapon sacrifice: feeding a weapon that has a special ability (e.g. Midas Touch, Lich Lightning) gives
  a small chance that the possessed weapon gains that ability. Kept small on purpose so weapons don't get
  overpowered. Cap: the game's own limit of 4 special abilities per weapon (confirmed by the user from play).
  Tell the player: when the weapon already has 4, say it can't gain more abilities; when a weapon with a special
  ability is picked as a sacrifice, show a note that there's a small chance the ability carries over (e.g. a
  line in the sacrifice panel or the confirm step). (2026-11-28)
  Built on work/sacrifice-ability: [Sacrifice] Enabled (default on) / Chance (default 10%). The feed function's hook
  rolls each sacrificed special ability and copies the modifier onto the possessed weapon with the game's own
  constructor / attach (saved like level-up stats). User 2026-11-29: every ability must carry over: script abilities
  (Midas Touch, Execution, Fate, Gnomad, ...) now run their source weapon's script class for the possessed weapon while
  it is equipped (stand-in instance attached to the owner, onEquip / onUnequip; src/fixes/sacrificescript.cpp), re-armed
  after load by an equip watcher. User 2026-11-29: ability weapons were missing from the sacrifice list: vanilla
  canFeed refuses rarity 4 (all legendaries); DS2Fix's canFeed hook offers non-possessed items with a carry-over
  ability (rarity override for the call, other checks kept). Hit effects need an in-game hit to confirm. Panel line in
  the sacrifice panel (chance / full / already has it / carried over). In-game check: DS2Fix_sacrificetest flag file
  (see src/sacrificetest.h); then a real sacrifice with Chance = 100 to see the panel line and the saved result.
- [ ] World map: clicking a nav-bar prompt moved the map instead of (or as well as) acting (user, 2026-11-29). Fixed on
  work/navbar-click: worldmap asks navbar::PointerOnPrompt() on a press and leaves it to the prompt (center held, no
  glide / double-click fast travel / waypoint). Needs the in-game check: DS2Fix_navbartest, map case (open the map
  with the quest list closed; RESULT map PASS). (2026-11-29)
- [ ] Enemy randomizer: regular enemies only, never bosses, no loot randomizing. (2026-11-27)
  Built on work/randomizer (src/fixes/randomizer.cpp, src/randomizerlogic.h): hook on AISpawnPoint::spawn swaps
  ClassToSpawn for one call; same size group, same emerge state, types the loaded area uses and the class registry
  already holds; never NPCName spawns, bosses or unlisted types. [Randomizer] Enabled (off) / Stable / Seed. XP and
  loot are the new type's. Waiting for the in-game check: flag file DS2Fix_randomizertest next to an arena fight
  (see src/randomizertest.h). (2026-11-29)
- [ ] **Shadow black-out when the camera turns** (user screenshots build/shots/test_1-4, courtyard): big black areas
  with straight edges. Not the resolution override (game picks 4096 itself). Meadow case found and fixed on
  feat/gfx-test-motion: the cascade fit uses the scaled FOV, but its shadow camera sits a fixed 20000 units sunward,
  and at FOV x1.7 the last cascade's slice reaches past it (tools/gfxtest.ps1 -Cascades). Courtyard still to confirm
  in game. (2026-11-28)
- [ ] Smooth keyboard movement: WASD snaps Death to 90° turns; ease the direction, turn-speed setting. (2026-11-27)
  Built on work/smooth-move: [Movement] SmoothKeyboard (default off) + TurnSpeed (deg/s, default 540), hook on the
  keyboard input map's GetMoveStick (0x14016B66C) for the player controller's read only; easing in src/smoothmove.h
  (unit tested). Game options have no such switch. In-game check: DS2Fix_movetest flag file (see src/movetest.h;
  flat open ground, keyboard as active input).
- [ ] Skip unskippable in-game cutscenes: the short scripted scenes tied to gameplay (camera pans to a door
  opening, Karn walking, boss intros/phase scenes, ...) that the game gives no skip for. A key that ends the scene
  and returns to gameplay, keeping whatever the scene's script sets at its end (doors open, flags, positions), so
  nothing breaks. Research: how these run (scripted cinematic camera / sequence objects; FOV log shows "cinematic
  camera"), and whether jumping to the sequence end is safe. (2026-11-28)
  Built on work/skip-cutscene: [CutsceneSkip] Enabled / Key (Space). Main DSCinematic scenes without the game's
  Skippable flag (451 of 641 in worlds.bin) get the game's own skip prompt plus the key; a skip fast-forwards the
  sequence to its end (all VisScript events fire; sound / VO / rumble / shake muted), stops it on the game's skip path
  and then reports a normal finish, so the CinematicModule fires onCinematicComplete. In-game check:
  DS2Fix_cutscenetest flag file (see src/cutscenetest.h).

- [ ] The Bloodless: kills by Death's summons (ghouls, crows) never count, so the quest sticks at 2/3 (web sweep,
  wide report, 2026-11-30). Cause found: quest_z2sq6's QuestKillObjective listens to Death's onKilled, and the creature
  death code (0x14057C260) sends onKilled to the attacker (only the horse is redirected to Death). Fixed on
  work/known-bugs (src/fixes/bloodless.cpp, mid hook kKillCredit): a Bloodless killed by anything but Death or his horse
  is sent to Death too. Always on. In-game check: flag file DS2Fix_bloodlesstest (optional "delay=<s> wait=<s>", see
  src/bloodlesstest.h): let ghouls / crows kill a few enemies; expect "Bloodless: <class> killed by <summon class>
  (not Death): kill credited to Death (test: any creature)" and "BloodlessTest: RESULT PASS". The attacker classes in
  the log also tell the summon class names. Best also once on a save right before a Bloodless (summon kill -> quest
  counter +1, "... for the Bloodless quest").

- [ ] Drenchfort missing push ball (web sweep, 2026-11-30): the exe puts two other fallen balls back by hand
  (Z1_LD_Rm11, Z1_MD3_Rm15) but not the Drenchfort's. Fixed on work/known-bugs (src/fixes/rolleyball.cpp, inline hook
  kRolleyballUpdate): the four Drenchfort balls go back onto their statues when below their room or > 6000 from it for
  3 s. In-game check: flag file DS2Fix_balltest (optional "delay=<s> wait=<s>", see src/balltest.h) on a save in the
  Drenchfort entrance room: expect "Rolleyball: Z1_MD2_Rm01_PushStatue was below its room ... put back" and
  "BallTest: RESULT PASS".

## Before 1.0
- [ ] Borderless ignores the game's Video Resolution option (test run 6, 2026-11-30): with [Borderless] Enabled=1 and
  the option set to 1920x1200, the window and D3D9 device were still 2560x1440, although DS2Fix.ini says other
  resolutions are scaled to fit. Check the borderless code path and either honour the game's resolution (render size
  scaled to the desktop) or fix the ini comment; needed to test UI layouts at other aspect ratios. (2026-11-30)
  Cause found (work/borderless-res): the game creates its window at the option's size, then takes the back buffer
  size from GetClientRect of that window (0x1409E25BC from 0x14074AF77); our window covers the monitor, so the
  device got the monitor size. Fixed: the exe's GetClientRect answers with the game's size for its window (the asked
  client size before the device, then the back buffer), Present fits the back buffer into the window with its aspect
  kept (COPY swap effect + dest rect, GDI black bars, D3DPRESENTFLAG_VIDEO), GetCursorPos / SetCursorPos imports map
  window <-> back buffer pixels, ImGui DisplaySize = back buffer.
  Run 9 (2026-11-30): native all ok, but the game still started at 2560x1440 with 1920x1200 in options.dopt. Second
  cause (work/borderless-res2), the game's own: it copies the options object's size into its startup window size
  (0x1400A324F) before the options file is read (0x14077E7AC, Steam Remote Storage), so the object holds its default,
  the desktop size (0x14077E568), and the options screen then shows that too. Vanilla bug, also in exclusive
  fullscreen. The options screen can't change the resolution live: setDisplayResolution (0x1401AB66C) only stores it
  and shows the restart text; its applyDisplayChanges call has no handler in the exe. Fixed: src/fixes/resolution.cpp
  reads options.dopt in DllMain (Steam userdata/<ActiveUser>/388410/remote, else Documents) and puts its size into
  the options object at 0x1400A324F (mid hook installed from the game's SteamAPI_Init import call, same startup
  function, earlier). Probe: DS2Fix_restest (src/restest.h), "res=1920x1200" in the flag file forces that size for
  the session. To confirm in game: picture, bars, menu clicks, F2 menu, HUD presets; then choose a resolution in
  Options > Video, Esc, restart: the game must start at it.
  Run 10 (2026-11-30): res= got saved into options.dopt; the bar point's movie check failed (pointer outside the
  picture). Live change (work/live-res): the app's size setter (0x1409E8164) + dirty bit make the app's frame update
  reset the device at the new size (0x1409E81AC -> 0x14074B3C4 -> 0x14074E7F8); setDisplayResolution is hooked and
  hands the size over 0.75 s after the slider rests; the options movie's g_CurrentResolution is updated so the
  restart note goes. The options writer (0x14077F380) saves the file's size while res= or a probe size is in
  effect. Bar point informational. To confirm: DS2Fix_restest "live=1920x1200,2560x1440" (borderless and Borderless
  off), the slider by hand (note, picture, HUD, F2, post effects), options.dopt unchanged after the probe.
  Run 11: the first live change crashed at 0x140A05A44 (a Scaleform control's re-init after the size change takes
  its movie through a lazy-loading getter and dereferences it unchecked; the control had no SWF). Fixed
  (work/live-res2): controls without a loaded movie only get their screen rectangle; both re-inits run under an AV
  guard that turns live changes off for the session on a fault ("restart required" again). To confirm: same probe,
  look for "UI re-init: N movie controls laid out, M ... skipped, 0 faults" and no "fault in the game's UI re-init".
- [ ] Collectibles on the world map (user, 2026-11-29): Lost Relics, Stonebites, gnome statues, Book of the Dead pages,
  chests, Boatman coins as map icons (game icon art, tinted), toggle per type, collected ones hidden or dimmed, legend
  rows, optional minimap within range. Positions from worlds.bin level data (table), collected state from the pickup
  scripts' flags / quest counters; dungeon local maps too.
  Design update (user, 2026-11-30): a dungeon's collectibles are grouped on the overworld map (hover the dungeon:
  found / total per type); inside the dungeon its map shows them individually; open-world ones individually on the
  world map; icons = the items' own inventory icons; minimap dropped.
  Built on work/collectibles (2026-11-30): tools/collectibles.py reads worlds.bin (BOD format notes in the script)
  into src/fixes/collectibles_list.h: 40 pages, 30 relics, 69 Stonebites (34 blue placed; the quest wants 35),
  4 gnomes, 343 chests, 100 coins, each with map region + floor (from map triggers / traversal waypoints) and its
  save key. src/fixes/collectibles.cpp draws them with the game's MapTileIcon code (waypoint icon pass listener) on
  the map region shown, reads found state live from the save values the pickups' scripts set (PageGrabbed,
  RelicGrabbed, HitFlag, Grabbed, gotGrabbed, chests Triggered) in the player data, hover panel under the location
  name for dungeon groups, legend rows bottom left. [Collectibles] Pages/Relics/Stonebites/Gnomes/Chests/Coins,
  Collected = Dim|Hide|Show. In-game check: DS2Fix_collecttest flag file (see src/collecttest.h). Unverified in
  game: icon textures loading, floor guesses, panel / legend placement.
- [ ] HUD layout presets (user, 2026-11-29): a Preset row for the HUD layout like the graphics presets: Original
  (game layout) plus a few ready layouts (e.g. Compact: smaller and closer to the edges; Centered for ultrawide;
  Large for TV / readability), and Custom as soon as the player moves or scales a part. Presets set
  [HUDLayout] X / Y / Scale per part; the Gear part moves the ammo pips and Splitter prompt with it.
  Built on work/hud-presets (2026-11-30), not tested in game yet: [HUDLayout] Preset = Original / Compact / Centered /
  Large / Custom (first row of Interface > HUD layout, F2 and Mod Settings "HUD preset"). The game has no HUD layout
  option (its Options movie: subtitles, hints, minimap rotation, damage numbers, ... only). The presets are rules,
  not fixed numbers (hudpresetlogic.h, unit tested at 11 resolutions from 4:3 to 32:9): fixes/hud.cpp measures each
  part's visible content (getBounds) where the game draws it about once a second, and the preset is worked out from
  that on the current screen, applied live, and again when the screen size changes. Compact 80% at half the edge
  distance, Centered pulls parts outside the middle 16:9 area in (nothing on 16:9), Large 125% (sized down to fit).
  Moving or resizing a part shows Custom. Probe: flag file DS2Fix_hudtest ("delay=<s> hold=<s>"), cycles the four
  presets with setting overrides (ini untouched) and logs every part's rect, inside-the-screen and expected-place
  checks, "HudTest: RESULT ...". To test: one session in gameplay with the HUD up, then look at each preset in F2.
- [ ] Bug: aiming Redemption from the horse, the pistol sometimes doesn't shoot (user, 2026-11-28). Check whether
  it is ours (aim camera hook / AimStrength, mouse button handling in input.cpp, gear switching, key combos) or vanilla;
  try with the aim camera change off and with a controller. (2026-11-28)
  Found (2026-11-29, branch work/horse-aim): on Despair the game allows only Redemption (setActiveGear refuses gear
  without MountEquippable while mounted), but the DS2Fix wheel loop could still select Soul Splitter itself, and then
  middle click was swallowed and sent to the (refused) setter: no shot. Fixed: wheel / pad gear switching paused and
  Soul Splitter selection dropped while riding. Vanilla limits: 0.333 s cooldown, 10 ammo with timed regen. In-game
  check: DS2Fix_horsetest flag file (see src/horsetest.h).
- [ ] Elevator camera: riding an elevator the camera goes up (user, 2026-11-28). User has [Camera] Height=28, Side=16,
  FOV x1.7; the log shows cinematic/gameplay camera switches around elevator rides. Check whether our height/side
  offset or distance hook applies to the elevator camera state (should it be excluded like dialogue/cinematic?),
  or whether it is vanilla. (2026-11-28)
  Cause found (work/camera-elevator): elevator rides use the level scripts' CameraTrackModule = TrackCameraState
  (a designer camera path + look-at path); our height/side offset moved that placed camera up without re-aiming.
  Fixed: offset eased out on TrackCameraState (and back after). Needs the in-game check: ride the chain elevator in
  Z2_MD2 room 3 (or Z1_LD rooms 2/10, Z0_CF room 6, Z2_LD Tn06) and look for "Camera: camera state TrackCameraState
  (rail camera ...)" then "(free camera again)" in DS2Fix.log.
  Second elevator (Z2_MD3 room 10 shaft, PlatformCameraState only, 2026-11-29): not DS2Fix. In that session the log
  shows height +0, side +0, distance x1.00 and AerialFollow on during the ride; only FOV x1.7 was active. The
  camera's height drift comes from the game's Camera Autocenter option being off (sideways follow only, no tilt
  recentering; vertical moves only through the distance clamp, pinned to 300/300 by the room's influence region).
  Now logged: "Camera: the game's Camera Autocenter option is on/off" and "Camera: on-foot camera distance (game)
  min..max (area override ...)". User wants it fixed anyway (2026-11-29): work/camera-elevator now carries the
  on-foot camera with Death's moving ground object (lift), always on. Needs the in-game check: flag file
  DS2Fix_lifttest (optional "delay=<s>", "rides=<n>", "log"), ride the Z2_MD3 room 10 lift standing still; expect
  "Camera: moving platform ride: Death stands on a ... moving up/down" then "... ride ended ..." and
  "LiftTest: RESULT PASS" (camera-to-Death height within 6 units).
- [ ] Controller test (gear buttons, menu scrolling, XInput, Steam Input in background); afterwards remove the
  controller gear-button settings. (2026-11-28)
- [ ] Turned-in awareness for Lost Relics (Ostegoth) and Stonebites (Blackroot) collect buttons. Nice to have.
- [ ] No "untested" rows in docs/features.md; clean run from the release zip, ideally on the friend's PC.
- [ ] Release notes from CHANGELOG.md Unreleased. (2026-11-30)

## After 1.0
- [ ] Enemy level scaling: earlier areas scale to the player's level; design open (loot, bosses, XP, setting).
  (2026-11-27)
  Built on work/level-scaling: [LevelScaling] Enabled (off) / Mode Match|Below / LevelsBelow / Bosses (off), General >
  Enemy level scaling. Hook after the game's NG+ level step in the object init, before the attribute recompute, so
  stats and XP come from the game's tables; never lowers; bosses put back at registerBoss; loot already follows the
  player's level. In-game check: DS2Fix_scalingtest flag file (see src/scalingtest.h).

- [ ] **Renderers, ray tracing and graphics presets** (research first; plan in chat 2026-11-28):
  - Vulkan: ship/support DXVK (D3D9 -> Vulkan) next to dinput8, with a renderer option; check DS2Fix hooks still
    work through it (D3D9 hooks sit above DXVK, so they should). Also look at the exe's unused D3D11 renderer.
  - OpenGL: no real benefit for this game (wined3d is slower); likely dropped unless the user wants it anyway.
  - Ray tracing: true RT needs scene geometry (RTX Remix targets fixed-function D3D9; this game uses shaders, so
    compatibility is doubtful, to be tested). Realistic path: screen-space ray-traced effects in our post-FX chain
    using the depth buffer: RT-style global illumination, reflections (SSR), ambient occlusion, contact shadows.
  - Presets Original / Low / Medium / High / Ultra / Ultra RT setting shadows, draw distance, stable lights, post-FX,
    game graphics options, and the RT effects. Avoid the NVIDIA "RTX" trademark in the name. (2026-11-28)
  - Built on work/renderers (2026-11-29): `[Graphics] Preset` (Original .. Ultra+, Custom), `[Graphics] GameSSAO`
    (override of the game's SSAO switch), DS2Fix's own SSAO `[PostFX] AmbientOcclusion` from the engine's depth
    buffer (found among the game's render targets). Needs the gfxtest run (presets, AO, GameSSAO cases): check in
    DS2Fix.log which depth texture and encoding were picked. Research notes: docs/renderers.md (DXVK works with
    DS2Fix's hooks by design, option design there; the D3D11 renderer needs a missing Darksiders2.wsl; RTX Remix not
    compatible as shipped). Next: contact shadows (sun direction in view space), then a `[Graphics] Renderer` DXVK
    option after one measured DXVK run.

## Low priority
- [ ] Stuck enemies block arena fights (vanilla): a construct got stuck outside the arena wall over the lava
  (Forge Lands), so the gate never opened. Fix: always-on, the mod brings back (teleports onto the walkable area near the arena) an enemy that has
  been out of reach for a while during a locked fight; never kills it (user, 2026-11-29) (no "kill enemies near you" cheat: user doesn't want it, 2026-11-29). Cheats were off; not caused by DS2Fix. (2026-11-28)
  Implemented (src/fixes/arena.cpp, branch work/arena-stuck): watches the SpawnMonsterEventModule alive lists;
  needs the in-game check (flag file DS2Fix_arenatest next to an arena fight, see src/arenatest.h). (2026-11-29)
- [ ] Floating props (vanilla bug): upside-down car hovering above the street in the rainy city area. Needs the prop
  found in level data and lowered; collect more cases first. (2026-11-28)

## Known bugs (web sweep)
Open bugs from the web sweep of 2026-11-30; details, sources and cause hypotheses in docs/known-bugs.md (row numbers).
- [ ] Can't move after opening two menus at once (#18): find the hidden front window, pop it. Needs a repro.
- [ ] Guardian scene never ends after the weapon popup (#19).
- [ ] Ultrawide minimap icons outside the minimap (#20); minimap door icons stay locked (#21).
- [ ] Key bindings lost unless the game is left through its menu (#23): save options after a binding change.
- [ ] Space jump from beams on a French layout (#29).
- [ ] Frame-rate dependent climbing: vine walls (#32), climbing above ~140 FPS (#33), Ivory Citadel statue (#34).
  Workaround `[FrameLimiter] MaxFps`. Static pass 2026-11-30 found no culprit (PlayerClimb update 0x140609F84: only a
  0.5-unit per-frame snap threshold with a dt-scaled 150 u/s follow). Next: run the probe DS2Fix_climbtest on a save
  with Death on a climbable wall (optional "fps=60,144,240,0 step=<s> delay=<s>", see src/climbtest.h): it holds
  Forward / Back per frame cap and logs climb speed, the climb update's dt and the snaps per cap, "ClimbTest: RESULT
  PASS" if the speed is the same at every cap, FAIL with the speeds if not. Then fix the system the numbers point at
  (dt clamp / accumulation for that state only, no forced cap).
- [ ] Karn: stuck in chains in the Foundry (#37), soul stone not picked up in Heart of the Mountain (#38), won't
  talk about the carved stone (#39). Foundry construct wedged in a corner (#40).
- [ ] Balls stuck where the player can reach them: Shadow Helm bridge (#42), Abyssal Forge (#43). (Fallen
  Drenchfort balls: fixed, see In progress.)
- [ ] Belial DLC Ash Town doors stay locked (#44): checked 2026-11-30: Ash Town = DLC3_Rm07, every enemy the barriers
  wait for is spawned by SpawnMonsterEventModules, so the arena fix covers stuck ones (its DS2Fix_arenatest check also
  covers this). Open edge cases needing a repro save: wave 2's trigger enabled while Death stands in it; in DLC3_Rm05a
  the opening legion staying on its ledge if its scripted leap fails (outside the arena fix's reach).
- [ ] Phasewalker unusable at the first portal after Lilith (#48).
- [ ] Crashes without a dump: Frostwyrm stagger and other Argul's Tomb crashes (#3, #4). A DS2Fix_crash.dmp from
  there would show the place.
- [ ] GnoMAD letter empty (#53): add the scythe to the gift when the objective is complete and none is owned. Needs
  the GiftComponent layout and a broken save.
- [ ] BFA doesn't unlock (#54): re-run the achievement check after load.
- [ ] Speakers switched to 7.1 / crackling (#63); green screen in cutscenes at some audio formats (#64, BinkOpen
  retry without sound).
- [ ] Low FPS on many-core CPUs (#72, affinity), broken light shafts (#75), blurry inventory model (#76), Tri-Stone
  moss flicker (#77).

## Done (recent)
- [x] Evening feedback round (2026-11-29), verified in session 9: title menu moved up (6 rows), Restart = 2nd pause row,
  Mod Settings scroll indicator (102/102 settings), inventory fixed 42 (no setting), smooth move fixed 480 deg/s (no
  setting), aerial camera hold through the whole combo, cutscene Esc no longer pauses, nav-bar prompts on the world map,
  mouse pointer after F2 / Alt+Tab, appearance preview in the inventory popup (armor + weapons), live camera editor.
  Still unverified by automation: inventory grid scroll past 21 (probe could not switch category), jump hold above
  95 units (probe never got that high), camera editor outdoors (meadow spot against a wall).
- [x] Unlimited horse stamina confirmed by the user in game. (2026-11-29)
- [x] Jump-attack camera setting, armor and weapon looks, unlimited pistol ammo: verified by automated in-game checks
  (session 8, 2026-11-29).
- [x] Restart from checkpoint (reload in 4.5 s), native Mod Settings page + title menu entry, inventory 42 slots per
  category, graphics presets: verified by automated in-game checks (session 6, 2026-11-29). Open bits: Mod Settings
  tab titles overlap, ambient occlusion darkens light sources, appearance doesn't install yet.
- [x] World map quest list keeps clicks/wheel, key combo Instant/Wait per modifier, clickable nav-bar prompts:
  verified by automated in-game checks (session 3, 2026-11-29).
- [x] Keep running in the background (Alt+Tab; minimized keeps the game's own near-pause), 3-row pause menu frame,
  wheel offers exactly the Tab radial gear (Redemption + Deathgrip, no key items), Foundry heartstone auto-fix,
  shadow cascade fix without near darkening: all verified in the combined test run. (2026-11-29)
- [x] Character page wheel scrolls the Dust text; ammo pips follow the gear icon (HUD part renamed to Gear); no crash
  in a long session with the UI arena extension (arena 1 at 86% of the game's 10 MB within a minute). (2026-11-28)
- [x] Graphics test covers DoF, heat haze, StableLights and god rays from the picture (17 pass, 4 state-only, 1 warn). (2026-11-28)
- [x] Cheats: Max level button confirmed. (2026-11-28)
- [x] Pause menu frame fits the rows (no gap when the game drops Save in a locked fight), smaller bottom gap, both confirmed. (2026-11-28)
- [x] Auto-centering through the game's Camera Autocenter option, wall-climb camera included, confirmed. Reset Keys popup in the game's ink frame, centred on the screen, confirmed. (2026-11-28)
- [x] Map legend Waypoint row (after Secondary Quest, with its icon) and the same waypoint colour on world map and minimap confirmed. (2026-11-28)
- [x] Graphics settings verified by the automated test (tools/gfxtest.ps1 -Install -ShadowSweep): 12 pass, 8 state-only (DoF, god rays, heat haze, StableLights still open, see In progress). Sharpen fixed to run before the HUD. (2026-11-28)
- [x] Inventory panel (ability text in panel and More Info, Damage rows back) and gear switching only in gameplay (shop crash fixed) confirmed. (2026-11-28)
- [x] Camera package (distance, height / side, auto-center via the game's option, aim camera + strength, shake) confirmed. (2026-11-28)
- [x] Book of the Dead cheat completes the quest steps and opens "return to Vulgrim"; user's quest finished. (2026-11-28)
- [x] One-hit kills confirmed in game (bosses toggle still to try). (2026-11-28)
- [x] Equipped "E" marker and More Info wheel scrolling confirmed. (2026-11-28)
- [x] Reset Keys confirmation popup (Space confirms, Esc cancels). (2026-11-28)
- [x] Mouse wheel gear switching always on (setting removed). (2026-11-28)
- [x] Cheats: Enable cheats switch, collect-all buttons (Lost Relics, Stonebites, maze scrolls, gnome statues,
  Book of the Dead), Boatman Coins, Max level, gilt naming. (2026-11-28)
- [x] F2 menu: 5 tabs with sections; colour swatches. (2026-11-28)
