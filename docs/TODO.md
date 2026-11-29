# DS2Fix to-do

The one list of open work. Managed with the `todo` skill (`.claude/skills/todo/SKILL.md`): add, list, move and
finish items here, never in scattered notes. Dates are when the user asked for it.

## In progress
- [ ] Possessed weapon sacrifice: feeding a weapon that has a special ability (e.g. Midas Touch, Lich Lightning) gives
  a small chance that the possessed weapon gains that ability. Kept small on purpose so weapons don't get
  overpowered. Cap: the game's own limit of 4 special abilities per weapon (confirmed by the user from play).
  Tell the player: when the weapon already has 4, say it can't gain more abilities; when a weapon with a special
  ability is picked as a sacrifice, show a note that there's a small chance the ability carries over (e.g. a
  line in the sacrifice panel or the confirm step). (2026-11-28)
  Built on work/sacrifice-ability: [Sacrifice] Enabled (default on) / Chance (default 10%). The feed function's hook
  rolls each sacrificed special ability and copies the modifier onto the possessed weapon with the game's own
  constructor / attach (saved like level-up stats). Script abilities (Midas Touch, Execution, Fate, Gnomad, ...) can't
  carry over: their modifier is only a label, the effect is in the weapon's script; the panel says so. Panel line in
  the sacrifice panel (chance / full / already has it / carried over). In-game check: DS2Fix_sacrificetest flag file
  (see src/sacrificetest.h); then a real sacrifice with Chance = 100 to see the panel line and the saved result.
- [ ] Enemy randomizer: regular enemies only, never bosses, no loot randomizing. (2026-11-27)
  Built on work/randomizer (src/fixes/randomizer.cpp, src/randomizerlogic.h): hook on AISpawnPoint::spawn swaps
  ClassToSpawn for one call; same size group, same emerge state, types the loaded area uses and the class registry
  already holds; never NPCName spawns, bosses or unlisted types. [Randomizer] Enabled (off) / Stable / Seed. XP and
  loot are the new type's. Waiting for the in-game check: flag file DS2Fix_randomizertest next to an arena fight
  (see src/randomizertest.h). (2026-11-29)
- [ ] "Restart from checkpoint" row in the pause menu (reload the last checkpoint without going through the main
  menu). Reason: Death fell out of the level geometry and the only way out was fast travel or Quit + Continue.
  Built on work/pause-restart (game's Quit popup retitled as the confirmation; Save.loadContinueGame + loading screen,
  as the game's "Load Last Save" script module). Waiting for the in-game check: tools/restarttest.ps1 (-Attach in a
  shared session). (2026-11-28)
- [ ] **Shadow black-out when the camera turns** (user screenshots build/shots/test_1-4, courtyard): big black areas
  with straight edges. Not the resolution override (game picks 4096 itself). Meadow case found and fixed on
  feat/gfx-test-motion: the cascade fit uses the scaled FOV, but its shadow camera sits a fixed 20000 units sunward,
  and at FOV x1.7 the last cascade's slice reaches past it (tools/gfxtest.ps1 -Cascades). Courtyard still to confirm
  in game. (2026-11-28)
- [ ] Camera option: the camera follows Death up and down during jump attacks (aerial combos). Setting to keep it
  steady instead; default on = game behaviour (camera follows). Camera tab, next to the other camera options. Check
  the game's own options first (none known for this). (2026-11-28)
  Built on work/camera-jump: [Camera] AerialFollow (game options have no such switch). Aerial attack move states
  (CharMoveStateDesc AirAttack) keep the platform camera's height spring on; with the setting off their height step
  goes to the game's own air rule (as in a plain jump) until Death lands. In-game check: DS2Fix_jumptest flag file
  (see src/jumptest.h).
- [ ] Mod Settings opens a native page styled like the game's Options screen (tab icons, checkbox rows, sliders),
  built from settings::Groups() / SectionOf. Built on work/modmenu-native (src/menu/modpage.cpp: the game's Options
  movie taken over, docs/native-mod-menu.md section 10), plus a "Mod Settings" row in the title menu (DLC_MainMenu).
  Waiting for the in-game check: tools/modmenutest.ps1 (-Attach in a shared session; -Attach -Title at the title
  menu). (2026-11-28)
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

## Before 1.0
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
- [ ] Controller test (gear buttons, menu scrolling, XInput, Steam Input in background); afterwards remove the
  controller gear-button settings. (2026-11-28)
- [ ] Turned-in awareness for Lost Relics (Ostegoth) and Stonebites (Blackroot) collect buttons. Nice to have.
- [ ] No "untested" rows in the README; clean run from the release zip, ideally on the friend's PC.

## After 1.0
- [ ] Cheat: unlimited horse stamina (Despair's sprint / dash meter never runs out). Cheats tab, under Enable cheats.
  (2026-11-28)
- [ ] Cheat: unlimited ammo for Redemption (the pistol): no ammo use / no overheat. Cheats tab, under Enable cheats.
  HUD pips: _root.gunPipsContainer / GunPips_SetAmmo in hudcanvas; find the game-side ammo counter. (2026-11-28)
- [ ] Enemy randomizer: regular enemies only, never bosses, no loot randomizing. (2026-11-27)
- [ ] Skip unskippable in-game cutscenes: the short scripted scenes tied to gameplay (camera pans to a door
  opening, Karn walking, boss intros/phase scenes, ...) that the game gives no skip for. A key that ends the scene
  and returns to gameplay, keeping whatever the scene's script sets at its end (doors open, flags, positions), so
  nothing breaks. Research: how these run (scripted cinematic camera / sequence objects; FOV log shows "cinematic
  camera"), and whether jumping to the sequence end is safe. (2026-11-28)
- [ ] Skin changing (armor appearance / transmog). (2026-11-27)
- [ ] Inventory expansion (more slots). (2026-11-27) User noted the grid already pages / scrolls to more items
  (scroll indicator in CharacterMenu_Inventory), so the UI likely needs no change; the work is finding the item cap
  in the game code and raising it, and checking saves still load with the extra items. (2026-11-28)
  Built on work/skins: armor only (shoulders, chest, gloves, boots), [Appearance] in DS2Fix.ini, Interface >
  Appearance in the F2 menu (owned looks, or every armor with AnyArmor). Swaps the description's Visual name at the
  piece's stream request and createVisual (src/fixes/appearance.cpp). Waiting for the in-game check:
  tools/appearancetest.ps1 (flag file DS2Fix_appearancetest; -Attach in a shared session). Weapons not covered (they
  attach and keep their own visual object for stowing / trails).
- [ ] Possessed weapon sacrifice: feeding a weapon that has a special ability (e.g. Midas Touch, Lich Lightning) gives
  a small chance that the possessed weapon gains that ability. Kept small on purpose so weapons don't get
  overpowered. Cap: the game's own limit of 4 special abilities per weapon (confirmed by the user from play).
  Tell the player: when the weapon already has 4, say it can't gain more abilities; when a weapon with a special
  ability is picked as a sacrifice, show a note that there's a small chance the ability carries over (e.g. a
  line in the sacrifice panel or the confirm step). (2026-11-28)
- [ ] Inventory expansion (more slots). (2026-11-27) Built on work/inventory-cap (2026-11-29): `[Inventory]
  SlotsPerCategory` (default 42, 21 = game) answers the game's slot check (Item::canAddTo, NumSlots 21 set by
  Death's script on the 7 gear containers). Saves keep NumSlots 21 and load with any item count, also without
  DS2Fix (then a category over 21 takes nothing new). UI: TileList with 7 columns scrolls row by row. To verify in
  game: `DS2Fix_invtest` (adds copies past 21, removes them, logs RESULT), then pick up loot with a full category
  and scroll the grid past row 3.
- [ ] Smooth keyboard movement: WASD snaps Death to 90° turns; ease the direction, turn-speed setting. (2026-11-27)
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

## Done (recent)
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
