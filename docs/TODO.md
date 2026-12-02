# DS2Fix to-do

The one list of open work. Managed with the `todo` skill (`.claude/skills/todo/SKILL.md`): add, list, move and
finish items here, never in scattered notes. Dates are when the user asked for it.

## In progress
- [ ] Pause menu without Mod Settings / Restart / Photo mode (user, 2026-12-02, v0.6.0-31): a fault in ItemHelp's
  clip walk inside one of DS2Fix's own Invoke calls (merchant sell list, exe+0xC5A17E) left gfx's own-call flag
  set, so no Invoke filter saw the game's calls for the rest of the session. Fixed on work/pause-rows (flag restored
  in a __finally; pause rows added at the list's draw if ShowDialog is missed; probe openings 6 and 7). Open: build,
  DS2Fix_pausetest `delay=` run, then the user's check after a shop visit. Separately: ItemHelp's clip walk still
  faults in the merchant's sell list and the tome menu (guarded; panel text off there).
- [ ] Black bars (user, 2026-12-02): two settings, off by default, on work/black-bars (src/fixes/blackbars.cpp):
  `[Camera] NoLockOnBars` / `NoCutsceneBars` (Controls > Camera). The game has no option; the bars are the gameplay
  camera's own overlay (two black rectangles over a fully rendered picture, no viewport / FOV change), skipped per
  set. Cutscene set also covers finishers / scripted moves (AnimCameraState ShowCinematicBars); Bink videos untouched.
  Open: build (unbuilt: game was running) and one in-game run of `DS2Fix_barstest` (forced + lock-on parts; add
  `goto=` / `scene=` lines for a real scene), then the user's look at both settings.
- [ ] Shops (user, 2026-12-02): "Random Item" popup only for random results. Popup recognised by its window when the
  game sends it Callback_SetItem (its window has no name), answered at the next frame; test with DS2Fix_shoptest at
  Vulgrim (docs/development.md). Buying several at once dropped (user: game UI or nothing; the merchant movies are
  packed in media.upak, not dumped; the loop is in 64f5f43). Reopen only with a live dump of ui_merchant/MerchantMenu.
- [ ] Climbing at high frame rates (#32 vine walls, #33 above ~140 FPS). Built on work/climb-fps
  (src/fixes/climb.cpp, always on): the climb state's stuck check (move < 1.22 units per frame for 11 frames ->
  that direction refused) and the move states' one (0.32 units per frame) scaled with dt above 60 FPS. Open: one
  in-game run of DS2Fix_climbtest with a save where Death hangs on a climbable wall (vines ideally; default caps
  60, 240, uncapped, then uncapped without the fix): RESULT PASS and "the fix is what helps" confirm it; then drop
  the probe's vanilla phase / SetTestEnabled.
- [ ] Photo mode (user, 2026-12-01). Built on work/photo-mode (src/menu/photomode.cpp): "Photo mode" pause row (after
  Restart; hands the game Resume), world frozen, HUD hidden, free camera (render copy of the camera matrix), FOV,
  roll, 11 filters + vignette + grain + brightness / contrast / saturation (DS2Fix shader at Present), Death, his
  weapons and a held pickup gun hidden (mesh parts out of the scene), PNG screenshots via WIC to Pictures\DS2Fix
  photos taken before the overlay draws; Esc restores and reopens the pause menu; focus loss only pauses input
  (work/photo-freeze, 2026-12-01: also the depth of field option removed, shader time gTime held while frozen).
  Open: in-game check DS2Fix_phototest (see src/phototest.h): still frames pixel-identical (particles may still run:
  only the shader time is held, the effect system's own update was not traced), the held gun's visual at +0xE8.
- [ ] Faster load times (user, 2026-11-30). Built on work/load-times (src/fixes/loadtimes.cpp): every load logged as
  "LoadTimes:" lines (startup to the title screen, save at the title, Continue, Restart from checkpoint, checkpoint
  reload, level load / fast travel, long blocking loads): wall time, frames, main thread streaming / blocking load /
  game Sleep / frame limiter wait, disk reads / MB / busy time / files, streaming queue empty time, CPU / I/O-bound or
  frame-paced; second line with the most read files and Sleep call sites. Found: loader threads hand work to the main
  thread and block until its once-per-frame streaming slice, so loading moves at the frame rate (60 on DS2Fix's
  loading cap); the archives are opened FILE_FLAG_NO_BUFFERING (no file cache on reloads); the blocking load polls
  with Sleep(10); no minimum loading screen time found in the LoadingScreen movie. Speed-ups (always on): streaming
  slices in the frame limiter's wait while loading (the 60 fps loading cap stays; run 17: Restart from checkpoint
  6.25 s -> 2.6 s), buffered archive reads. Dropped after run 17 (+0%): the full streaming slice while loading and
  the 1 ms blocking-load poll (restarts don't use the blocking load). Open: DS2Fix_loadtest once more with
  "unbuffered" in the flag file to compare the file cache.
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
  in game. (2026-11-28) Built on work/gfx-places (2026-12-02): `tools/gfxtest.ps1 -Places default -Renderers
  DirectX9,Vulkan` runs every graphics setting at the meadow, Tri-Stone (courtyard orbit), lava inside / outside and
  the Psychameron rune doors (Death's shadow with StableLights on / off), on both renderers; waiting for the run.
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
- [ ] Movable minimap (user, 2026-12-02): MinimapX / MinimapY / MinimapScale in [HUDLayout] (Custom), and presets /
  HUD corners free to place it (e.g. Bottom right could then swap it to the opposite corner). Needs the markers to
  follow: HudMinimap's draw (0x140289688) uses its own canvas offset (+0x1C8 / +0x1CC, ring radius +0x1C4 / +0x1A0),
  so move `_root.hudminimap` and shift those offsets by the same pixels every frame; check 16:9 / 16:10 / 21:9
  (#20: the offsets don't follow the stage scale) and quest markers, Dust and the waypoint in a screenshot test.
- [ ] HUD corner presets (user, 2026-12-01): built on work/hud-final (feat(hud)): [HUDLayout] HealthSide is now the
  "HUD corner" row (Top left / Top right / Bottom left / Bottom right; Left / Right still read), F2 Dev > Testing has
  session radio buttons. Decisions applied: (2) Top left = today's layout unchanged, Top right = today's mirror;
  (3) bottom corners: bars at the bottom edge (art upright), potions right above the bars, combo counter above them,
  gilt + gem row beside the bars toward the middle, button prompts and boss bar flipped to the top edge, gear + ammo +
  Splitter at the top-left; (1) minimap: not moved (see below), Bottom right puts the cluster at the bottom edge left of it. Unit tests:
  4 corners x presets x 16:9 / 16:10 / 21:9. Open: in-game check with `DS2Fix_hudtest` "showall=1" (SHOT
  Corner_<TopLeft|TopRight|BottomLeft|BottomRight>_<Preset>, look at the bottom corners: potions above the bars as
  the user wanted to see, the bars' top is the health part's top, not measured from HealthControl_mc.HealthBar_mc);
  then drop the F2 Testing radio buttons. Minimap research (code only, not tried in game): HudMinimap's draw
  (0x140289688) puts the marker pass at its own canvas offset (+0x1C8 / +0x1CC, MapOffset scaled; ring radius
  +0x1C4 / +0x1A0), not at the hudcanvas clip's place, so moving `_root.hudminimap` alone leaves quest markers, Dust
  and the waypoint behind. Moving it would need the clip moved and those two offsets shifted by the same pixels each
  frame (and checked at 16:9 and 21:9, where #20 already shows the offsets don't follow the stage scale).
- [ ] Tree of Life / Archon soft-lock (forum report, vanilla, 2015): the game gets stuck at the Archon in the angel
  level of the Tree of Life when Death's XP bar is almost full on arrival (a level-up during the scripted event
  breaks it). Fixed on work/archon (src/fixes/leveldefer.cpp, mid hook kLevelUpCheck in Player::addExperience): a
  level-up during a cutscene / NPC dialogue camera or within 1.5 s after it is held back (XP kept) and made by the
  game's own addExperience(0) once gameplay resumes. In-game check: flag file DS2Fix_leveltest ("delay=<s>"; with
  "scene=1" it waits for a real NPC dialogue: talk to any NPC) on a backup save (gains a level): expect
  "LevelUp: level-up held back ...", "LevelUp: held level-up made: level N -> N+1" and "LevelTest: RESULT PASS".
  The Archon scene itself (Z3_AO, CS14) is only checked if a save before it is at hand. (2026-12-01)
- [ ] Hitches of 75-190 ms every minute or two in gameplay with no streaming in them (other PC, RTX 4060 at 2560x1440,
  report 2026-12-01 17:47, build/tmp/report_1747). Log what a long frame spent its time on (GPU wait in Present vs CPU,
  which game system), then fix if it's ours. Also: the problem report export runs on the game thread and stalls up to
  ~4 s; move it to a worker thread.
- [ ] Skip the flying travel scene (user, 2026-12-01, build/shots/user_flying_scene.webp). Built (work/flight-skip):
  the griffon flight in Z3_AO_03 (the only ride in worlds.bin, tools/rides.py -> src/ridelist.h) jumps along its own
  path to ~69,700 of 86,235 (before the region name and dismount triggers) on Space / Esc. Off until confirmed in game:
  test with the flag file DS2Fix_ridetest (auto Space 3 s after boarding; "manual" = press yourself) from a save before
  Cutscene 15.1 / the griffon; check the RideTest RESULT line, that Death lands normally at Z3_LD_Rm01 (no fall, level
  loaded, minimap / Dust / fast travel back) and the autosave. Then switch it on always (drop EnableRideSkip).
- [ ] Pause menu text flickers for ~0.1 s when it opens with Esc (user, 2026-11-30): the rows flash once. Check
  whether DS2Fix's pause menu changes (Restart row insert, frame fit, row layout in native.cpp) re-layout the rows
  after the first frame; if so, apply them before the menu is first drawn. (2026-11-30)
- [ ] Bug: paths sometimes stay blocked, the area can't be continued without restarting (user, 2026-11-30).
  Screenshot build/shots/user_blocked_path.webp: a cave mouth in orange rock (Forge Lands look) with a dark pool
  inside, Death can't walk in. User: "these kind of doors" = room-transition openings (cave mouths / doorways
  into the next room) that stay blocked. Vanilla bug: the user had it before DS2Fix. Find what keeps the door closed (room streaming /
  load gate / script state) and add an always-on fix. Needs: which path / room, a screenshot, and the log or a problem report export right when it happens,
  ideally a save from just before. Then find which barrier / script state doesn't clear and add an always-on fix
  (like the arena and Drenchfort fixes). (2026-11-30)
- [ ] Earth weapon aiming (user, 2026-11-30): the gun Death holds in the Earth location (not Redemption); check
  each against vanilla first:
  - Cheat: no cooldown / no overheat for that weapon (Cheats tab, off by default).
  - Shooting while aiming (right mouse) kicks the aim upwards each shot (recoil): remove it (setting, default off?).
  - While aiming and walking the camera zoom grows: keep the aim zoom fixed while moving.
  - Dropping it: the interact key drops the weapon at once, so picking up potions on the ground also drops it.
    Make the drop need a hold of the key (e.g. 0.5 s); a tap only picks up / interacts.
  - Jump doesn't work while holding that weapon: allow jumping (check whether aim mode blocks the jump
    input, and whether our aim camera hook / key handling is involved). (2026-11-30)
- [ ] Earth weapon aiming (user, 2026-11-30): the gun is Salvation (angel_gun/angel_gun, a ScriptedProjectileWeapon,
  native ProjectileWeapon; UseAmmo, ForceTargetCamera, attach point BFG, input context 6 while held). Built on
  work/earth-weapon (fixes/gun.cpp, probe DS2Fix_earthguntest; needs an in-game run on an Earth save with the gun):
  - Cheat **No gun overheat** (`[Cheats] NoOverheat`): heat is the gun's data (OverheatIncrement / Multiplier,
    OverheatDuration 1.5 s), vanilla. Before, only Unlimited ammo stopped it; now its own toggle. The shot cooldown
    (fire rate 0.1 s / 1 s charged) is left as is.
  - **No recoil** (`[Gun] NoRecoil`, on): vanilla (SecondaryFire RecoilHeight 10..17; startRecoil skipped).
  - **Steady aim when moving** (`[Gun] SteadyAim`, on): no camera change with movement was found (the aim camera
    eases to fixed desc values; DS2Fix's aim blend passes through at 100%); what grows is the reticle / spread from
    the gun's UseMovementScatter (vanilla). The probe logs camera distance / FOV standing vs walking to confirm.
  - **Hold to drop gun** (`[Gun] DropHoldMs`, 500): the interact press goes to the move state's handler; it lets the
    context manager act first (types 1..7, 9, 10, 12..15: pick up, NPC, levers, the gun itself) and only when that did
    nothing (type 0 = no context, 8, 11) the gun's move state drops the gun, vanilla (run 17: context 0 at the press
    -> dropped). Presses with a gun in those types are held back in the KB/M command query; the controller is not
    covered. Run 17 gated only type 8, so a tap with nothing around still dropped the gun: fixed, probe re-checks.
  - Jump: vanilla, not changed. The jump command arrives (context 6 falls back to the gameplay binding); the gun's
    move state (MoveState 101251) has no jump transition. Allowing it means forcing a jump move state while the gun
    is attached (the weapon resets on move state changes); needs in-game experiments first. (2026-11-30)
    Redemption is gear used from the normal move states (they have OnJump), the pickup guns force their own move
    state without one. Candidate: the player's forceJump (script native, character vtable 0x610), called on the jump
    press; DS2Fix_earthguntest runs it as a test step at 25 s (log: jump height, forceJump calls, gun in hand).
    Chests with a gun (user, 2026-12-01): taps with any context now go to the game; the log prints the context type
    of each press with a gun, so a chest's type and what the game does there can be read from a run. (2026-12-01)
- [ ] Faster load times (user, 2026-11-30): measure where loading time goes (save load, fast travel, area streaming,
  startup) from the log, then look for safe speed-ups (e.g. the frame cap / sleeps during loading screens, streaming
  slice limits in gametiming.cpp, file I/O buffering, loading-screen minimum display time). (2026-11-30)
- [ ] HUD parts always on screen (user, 2026-11-30): some HUD items fade out on their own (e.g. health / wrath,
  potions, gear icon, gilt / XP counters when idle). Add an option per part (or one switch) to keep them always
  visible instead of auto-hiding; check the game's own options first. (2026-11-30)
  Built (work/hud-always): `[HUD] AlwaysShowHealth` / `AlwaysShowPotions` / `AlwaysShowGilt`; the game has no such
  option. Fading parts: health / wrath / XP bars (4.5 s timer), potion slots (follow the bars), gilt counter (5 s).
  The gear icon and minimap don't fade on their own. Needs the in-game probe `DS2Fix_hudalwaystest`.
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
  name for dungeon groups, legend rows bottom left. [Collectibles] Show (one switch for all types),
  Collected = Hide|Dim|Show (default Hide). In-game check: DS2Fix_collecttest flag file (see src/collecttest.h). Unverified in
  game: icon textures loading, floor guesses, panel / legend placement.
  Look pass (user, 2026-11-30, work/collect-icons): round badges like the game's markers (gold quest circle tinted
  per type as rim, dark disc, item art from the 256 px pickup icons in ui_icons_tips where they exist), size = quest
  marker x (1/zoom)^0.3 clamped 0.8..1.4, same badges in legend and panel; only the shown floor and revealed rooms
  are drawn (room per item from the chest's MapTileComponent or the nearest room sample; 95 items have their nearest
  sample farther than 1500 units, so their room is a guess). Unverified in game: ui_icons_tips textures loading in
  the map's MapTileIcon and via img://, the region tile array (DSMapManager +0x110, +0x20/+0x28; MapTile +0xA0 Room,
  +0xF4 Revealed), the probe's zoom shots.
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
- [x] HUD corner layouts (user, 2026-12-01): built as "HUD corner presets" above (work/hud-final); the open
  questions (minimap, Top left, potions over the bars) were decided there. (2026-12-01)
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
  controller gear-button settings. (2026-11-28) Include the empty-slot cache (2026-12-01, the friend's stutter
  with no / disconnected controller): start without a pad, plug one in and unplug it mid-session; expect
  "Input: controller slots at start: ..." and "Input: controller slot 0 connected / disconnected" in DS2Fix.log,
  the pad working within 2 s of plugging in, and no hitch after unplugging.
- [x] Turned-in awareness for Lost Relics (Ostegoth) and Stonebites (Blackroot) collect buttons. Nice to have.
  Map legend / dungeon panel show "(N of M turned in)" from the quest; turned-in pieces stay found (save values).
- [ ] No "untested" rows in docs/features.md; clean run from the release zip, ideally on the friend's PC.
- [ ] Release notes from CHANGELOG.md Unreleased. (2026-11-30)

## After 1.0
- [ ] Accessibility (user, 2026-12-01: wants all of these, later; analysis in docs/accessibility.md; no damage
  sliders — the game's difficulty covers that). In the analysis's order:
  1. Subtitles: size and background box (speaker names if a source is found).
  2. Item rarity as a word + "level too high" marker in the item panel (no colour-only cues).
  3. Small bundle: no screen blur when camera shake is 0 %, a centre dot against motion sickness, mono audio.
  4. Aim as a toggle (careful with guns and on the horse); other hold-vs-toggle actions (sprint, block, Reaper, lock-on).
  5. Hold instead of mashing (grabs: Moss Warden, mud golem, lurchers; Dead Lord finisher; Mad Smith, Belial fights).
  6. On-screen captions for important sounds (DS2Fix sees every sound event by name).
  7. Flash reduction (brightness limiter before the HUD).
  8. Later / maybe: colour-blind filter and colour cues, larger menu text / high contrast, controller remapping,
     menu narration, aim assist, one-handed play helpers.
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
  - Built on work/dxvk (2026-12-01): `[Graphics] Renderer = DirectX9 | Vulkan` with DXVK 3.2 in `DS2Fix\dxvk\`
    (CMake fetch, CI zip), fallback to DirectX 9. Needs an in-game run: `DS2Fix_dxvktest` with `renderer=Vulkan`,
    then overlay, gfxtest, borderless scaling (COPY + Present dest rect), FPS cap / loading 60 FPS hold on DXVK.

## Low priority
- [ ] Possessed weapon level reset (forum report, vanilla): after a possessed weapon is maxed, dropping it and picking
  it up lets it level up again (4+ extra times reported). User: fix it. (2026-12-01)
  Built on work/possessed-level (2026-12-01): EquippableItem::onPickup (0x14066E54C) set the component's level back
  to the item level and the cap to item level + 5; an inline hook keeps the gained levels (always on, logged
  "Possessed: ... picked up"). Saves unchanged; ability carry-over untouched; weapons already over-levelled keep
  their stats (their counter can't be told apart from a fresh one). Needs the in-game check: flag file
  DS2Fix_possessedtest (possessed weapon in the inventory; simulates the pickup, see src/possessedtest.h), plus one
  real drop and pickup of a maxed possessed weapon (log line, then the sacrifice panel refuses levels).
- [ ] Stuck enemies block arena fights (vanilla): a construct got stuck outside the arena wall over the lava
  (Forge Lands), so the gate never opened. Fix: always-on, the mod brings back (teleports onto the walkable area near the arena) an enemy that has
  been out of reach for a while during a locked fight; never kills it (user, 2026-11-29) (no "kill enemies near you" cheat: user doesn't want it, 2026-11-29). Cheats were off; not caused by DS2Fix. (2026-11-28)
  Implemented (src/fixes/arena.cpp, branch work/arena-stuck): watches the SpawnMonsterEventModule alive lists;
  needs the in-game check (flag file DS2Fix_arenatest next to an arena fight, see src/arenatest.h). (2026-11-29)
- [ ] Floating props (vanilla bug): upside-down car hovering above the street in the rainy city area. Needs the prop
  found in level data and lowered; collect more cases first. (2026-11-28)

## Known bugs (web sweep)
Open bugs from the web sweep of 2026-11-30; details, sources and cause hypotheses in docs/known-bugs.md (row numbers).
- [ ] Can't move after opening two menus at once (#18): find the hidden front window, pop it. Needs a repro (which two
  menus) and its DS2Fix.log (`GameState: menu window:` lines name the stuck window).
- [ ] Guardian scene never ends after the weapon popup (#19): needs the scene name (DS2Fix.log `CutsceneSkip: scene
  ... started`) from an affected player or a save before it.
- [ ] Ultrawide minimap icons outside the minimap (#20); minimap door icons stay locked (#21).
- [x] Key bindings lost unless the game is left through its menu (#23): saved after every remap / reset (work/known-bugs2).
- [ ] Space jump from beams on a French layout (#29).
- [x] Earth angel barrier stays up (user 2026-12-01, also vanilla): z3_Earth_Rm03/Rm05_AngelBarrier_Cine; the scene's
  finish cancelled Uriel's walk. Fixed in cutsceneskip.cpp (walk completed before the finish); test in game.
- [ ] Key bindings lost unless the game is left through its menu (#23): save options after a binding change.
- [ ] Space jump from beams on a French layout (#29): checked statically, no layout-specific key path (see the row);
  needs the reporter's key bindings.
- [ ] Earth angel barrier stays up, last-resort rescue (user 2026-12-01, also vanilla): built on work/barrier-rescue
  (src/fixes/barrier.cpp, always on): Z3_Earth_03_Barrier2 / Z3_Earth_05_Barrier1 still up 10 s of gameplay after
  their flag (Z3_Earth_Barrier2_Down / Barrier03_Down) is True or their scene finished, Death within 3,000 units ->
  the barrier's script function deactivate through 0x140105480, the call InvokeMethodModule makes (checked
  statically; executeEvent makes it too, plus listeners). Up/down is tracked by a mid hook on that call (the
  script's activate / deactivate since the load), not read from the script state. Test in game: the probe flag
  DS2Fix_barriertest acts without the flag after 3 s near a barrier that is up (Earth before Uriel opens it) and
  logs "BarrierTest: RESULT"; check the barrier is gone (no collision, End animation) and reload restores it.
- [ ] Frame-rate dependent climbing: vine walls (#32), climbing above ~140 FPS (#33), Ivory Citadel statue (#34).
  Workaround `[FrameLimiter] MaxFps`. Static pass 2026-11-30 found no culprit (PlayerClimb update 0x140609F84: only a
  0.5-unit per-frame snap threshold with a dt-scaled 150 u/s follow). Next: run the probe DS2Fix_climbtest on a save
  with Death on a climbable wall (optional "fps=60,144,240,0 step=<s> delay=<s>", see src/climbtest.h): it holds
  Forward / Back per frame cap and logs climb speed, the climb update's dt and the snaps per cap, "ClimbTest: RESULT
  PASS" if the speed is the same at every cap, FAIL with the speeds if not. Then fix the system the numbers point at
  (dt clamp / accumulation for that state only, no forced cap).
- [ ] Ivory Citadel statue stops at the grate (#34), possibly frame-rate dependent: identify the statue's mover
  (grab-push states? path mover?) and look for a per-frame threshold like the climb one. Climbing (#32, #33): see
  In progress.
  (dt clamp / accumulation for that state only, no forced cap). Second sweep (2026-12-01): players get Death climbing
  by holding Caps Lock (keyboard) or RB / LB (pad) with the move input, or by limiting the game to CPU cores 0-1;
  Caps Lock on at launch makes him hang. Run the probe once more with Caps Lock held to compare.
- [ ] Karn: stuck in chains in the Foundry (#37), soul stone not picked up in Heart of the Mountain (#38), won't
  talk about the carved stone (#39). Foundry construct wedged in a corner (#40).
- [ ] Balls stuck where the player can reach them: Shadow Helm bridge (#42), Abyssal Forge (#43). (Fallen
  Drenchfort balls: fixed, see In progress.)
- [ ] Belial DLC Ash Town doors stay locked (#44): checked 2026-11-30: Ash Town = DLC3_Rm07, every enemy the barriers
  wait for is spawned by SpawnMonsterEventModules, so the arena fix covers stuck ones (its DS2Fix_arenatest check also
  covers this). Open edge cases needing a repro save: wave 2's trigger enabled while Death stands in it; in DLC3_Rm05a
  the opening legion staying on its ledge if its scripted leap fails (outside the arena fix's reach).
- [ ] Phasewalker unusable at the first portal after Lilith (#48): script decoded (Voidwalker removed, Phasewalker
  added in the scene); needs a save before Lilith's scene to see which equip state is stale (see the row).
- [ ] Crashes without a dump: Frostwyrm stagger and other Argul's Tomb crashes (#3, #4). A DS2Fix_crash.dmp from
  there would show the place.
- [ ] GnoMAD letter empty (#53): add the scythe to the gift when the objective is complete and none is owned. Needs
  the GiftComponent layout and a broken save.
- [x] BFA doesn't unlock (#54): checked against Steam's list at stats load, after each unlock and once a minute (work/known-bugs2).
- [ ] GnoMAD letter empty (#53): fixed on work/known-bugs3 (`src/fixes/gnomad.cpp`): gives the scythe when all four
  statues are found, the mailbox objective is open and no scythe is held or waiting in a gift. Needs the in-game check
  `DS2Fix_gnomadtest` (any save reads the gift layout; a save with the empty letter is the real test).
- [ ] BFA doesn't unlock (#54): re-run the achievement check after load.
- [ ] Speakers switched to 7.1 / crackling (#63); green screen in cutscenes at some audio formats (#64, BinkOpen
  retry without sound).
- [x] Low FPS on many-core CPUs (#72): job workers capped at 7 (work/known-bugs2; check on a 16+ thread CPU).
- [ ] Broken light shafts (#75), blurry inventory model (#76), Tri-Stone
- [ ] Check in game (#63): `Audio: playback device` line, stereo chosen with headphones behind a 7.1 setting.
- [ ] Check in game (#64): a cutscene at 384 kHz / 32-bit output (if the device offers it) plays, `IntroVideos: ...
  stuck` line; at 48 kHz no such line.
- [ ] Check in game (#75): turn the camera from the sun to away from it with god rays in view (Crowfather scene if
  possible); shafts fade instead of swinging, `PostFX: god rays faded` once.
- [ ] Blurry inventory model (#76): capture the doll view's render target / viewport in game (known-bugs.md has the
  static findings), then scale that target with the resolution.
- [ ] Low FPS on many-core CPUs (#72, affinity), Tri-Stone moss flicker (#77).
- [ ] Second sweep 2026-12-01 (#83-#95), all single reports needing a save or dump: Abyssal Gauntlets reward lost
  with a full inventory (#83), Interdiction missing from the wheel (#85), "Other Campaigns" crash (#86), Redemption
  dead on the horse with a middle-mouse binding (#87), wrath potions vs Black Death scythes (#88), Judicator's Tomb
  lantern (#89), Ivory Citadel portal device missing (#90), Russian VO clipped (#91), Steam Controller trackpads (#95).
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
