# DS2Fix to-do

The one list of open work. Managed with the `todo` skill (`.claude/skills/todo/SKILL.md`): add, list, move and
finish items here, never in scattered notes. Dates are when the user asked for it. Test recipes (flag files, places,
log lines) are in docs/test-recipes.md; bug numbers (#) are rows of docs/known-bugs.md.

## In progress (built on test/v05, waiting for the user's confirmation)
Each item: what to check in game. "F2:" names the F2 Dev > Testing switch that goes once it is confirmed.

Built after v0.6.0 (CHANGELOG.md Unreleased):
- [ ] **No black bars** (user, 2026-12-02): `[Camera] NoLockOnBars` / `NoCutsceneBars` on: no bars at lock-on, in a
  cutscene and a finisher; videos keep theirs (recipe "Black bars").
- [ ] **Shops** (user, 2026-12-02): no "Random Item" popup for a fixed item (Legacy Artifact), still one for Vulgrim's
  boxes (recipe "Vulgrim's shop"). Buying several at once was dropped by the user.
- [ ] **Merchant list scroll after a question** (user, 2026-12-03; still stuck after Sell -> No at Vulgrim with
  e871bf5, 2026-12-05): click an item in Buy and in Sell, answer No, then Yes; the wheel and the arrows still scroll the
  list each time. `DS2Fix.log`: `Shop: dialog ... closed, answer No ...` followed by `Shop: list focus OFF the list
  after the dialog (... m_RendererN ...); given back to _level0.m_PageMC.m_MerchantList`. F2: "Shop: list focus back
  after a dialog".
- [ ] **Pause menu rows** (user, 2026-12-02): Mod Settings / Restart / Photo mode still there after Vulgrim's Sell list;
  the Sell list and the tome open without a crash (item panel search is off there).
- [ ] **Possessed weapon sacrifice**: the question before a legendary, carry-over only below 4 attribute rows, result
  not announced, no "INVALID ID" row, ability listed after the stats, carry-over firing in `DS2Fix.log` (recipes
  "Sacrifice carry-over ..." and "Carried-over abilities in combat"). F2: "Sacrifice: ask before a legendary".
- [ ] **Item panels**: an explanation on items with 5+ rows isn't cut by the bottom frame and keeps a margin from the
  right frame (e.g. Guillotine); level-scaling items say "Scales with Death's level." (recipe "Item text").
- [ ] **Mod Settings**: page layout at 16:9 / 16:10 / 21:9 / 4:3 (rows, headings, help box), only player choices left,
  waypoint colour swatch, HUD part rows only with Custom (recipe "Mod Settings layout").
- [ ] **Collectibles on the map**: one switch, found ones hidden by default; legend rows keep their text after
  reopening the map or switching dungeon / overworld; dark backing (recipe "Collectibles legend").
- [ ] **Arena after its last wave**: a stuck last enemy is brought back (recipe "Arena fight after its last wave").
  F2: "Arena: keep the spawn points".
- [ ] **Redemption on Despair** (user, 2026-11-28): shots go where aimed from the horse (recipe "Redemption on
  Despair"). F2: "Horse: the game's aim camera".
- [ ] **Elevator / lift camera** (user, 2026-11-28): a jump on a moving lift, then an elevator ride with Height 28
  (recipe "Lift camera"). F2: "Lift: camera rides along", "Lift: jumps keep the game's camera", "Rail cameras: no
  height/side offset".
- [ ] **Ultrawide minimap icons** (#20): markers stay on the minimap at 21:9 / 32:9 (recipe "Minimap markers").
  F2: "Minimap: markers on wide screens".
- [ ] **Abyssal Forge balls** (#42, #43): `DS2Fix_balltest` "stuck=1" passes; does a put-back ball roll again (recipe
  "Abyssal Forge balls"). F2: "Ball: Shadow Helm bridge", "Ball: Abyssal Forge stuck balls".
- [ ] **Foundry third heartstone** (#38): `DS2Fix_foundrytest` on a Foundry save with Karn (recipe). F2: "Foundry:
  third heartstone".
- [ ] **Scene stuck at its end** (#19, Guardian): `DS2Fix_scenestucktest`, then `boss=guardian` to the real chain's end
  (recipe "Stuck scene finished"). F2: "Stuck scene: finish it".
- [ ] **Hidden menu closed** (#18): `DS2Fix_menustucktest`, `mode=race` to find the menu pair (recipe). F2: "Hidden
  menu: close it".
- [ ] **Phasewalker after Lilith** (#48): `DS2Fix_gearswaptest` (recipe); a save before her scene for the real check.
  F2: "Gear refresh after a story swap".
- [ ] **Scene skips**: Esc / Start that skip a scene don't open the pause menu; no slow scripted walk after a skip
  (Samael's intro, recipe "Samael's intro"). F2: "Esc / Start after a scene", "Control back after a skip".
- [ ] **Soul Splitter**: carried bomb ball / stone / lantern / gun get the middle click; an aim that is already up can
  be left. F2: "Splitter: carried objects win", "Splitter: aim can always be left".
- [ ] **Pickup guns**: hold to drop works on every gun (DLC demon gun too); enemy name / level keep the lock-on size
  while aiming. F2: "Hold to drop: every gun", "Aim: target name at lock-on size".
- [ ] **Keys and Alt-Tab**: Alt-Tab fires no DS2Fix key (camera editor, F2, HUD); key rows show names; the camera
  editor opens only from its button.
- [ ] **Bloom above 1.0**: Forge lava doesn't wash out (recipe "Bloom at the Forge lava"). F2: "Bloom above 1: soft
  limit".
- [ ] **Photo mode**: G also hides Death's gear effects, trails and glows. F2: "Photo: hide Death's effects too".
- [ ] **Boss name**: centred between the health bars and the gear icon, bigger; `boss=<name>` dev command (recipe "Boss
  name at any boss").
- [ ] **Griffon flight skip** (user, 2026-12-01): only on inside `DS2Fix_ridetest`; from a save before Cutscene 15.1
  check the RideTest RESULT, a normal landing at Z3_LD_Rm01 and the autosave, then switch it on always.

Released in v0.6.0, F2 test switches still in:
- [ ] **Climbing at high FPS** (#32, #33): `DS2Fix_climbtest` on a vine wall at 60, 144+ and uncapped, once with Caps
  Lock held (recipe "Climbing at 60 and 144+ FPS"). F2: "Climb: stuck check per time", "Move: stuck check per time".
- [ ] **Middle-click split stops first** (footsteps loop) and **gear wheel with one lock-on target**. F2: "Middle-click
  split: stop first", "Gear wheel with one focus target".
- [ ] **Photo mode near fade / close-ups** and the **right-side HUD medallion**. F2: "Photo: keep Death unfaded",
  "Photo: close-up near plane", "Right side: medallion unflipped".
- [ ] **Still jump landings**: confirmed by the user (2026-12-02, "camera is better"); drop F2 "Landing: wait for the
  game's camera" and "Landing: skip the landing shake".

Waiting for the user's decision:
- [ ] F2 menu hidden in release builds?
- [ ] Per-part HUD Hide / Always show: keep applying with every preset (as now) or only with Custom?
- [ ] Compile the test probes with less optimization (faster builds)?

## Open

### Before 1.0
- [ ] README screenshots for the 1.0 release (user, 2026-12-03): a few images of the main features (photo mode, HUD layouts / corners, Mod Settings page, world map collectibles, item panel explanations), taken in game by a test session at 2560x1440 and stored in docs/images/.
- [ ] **Movable minimap** (user, 2026-12-02): MinimapX / MinimapY / MinimapScale in [HUDLayout] (Custom); presets and HUD
  corners free to place it (e.g. Bottom right swaps it to the opposite corner). Markers follow through the #20 draw
  hook's placement; check 16:9 / 16:10 / 21:9 with quest markers, Dust and the waypoint in a screenshot test.
- [ ] **Hitches** of 75-190 ms every minute or two with no streaming (other PC, RTX 4060 at 2560x1440, 2026-12-01):
  read the long-frame log lines from a new report and fix if it's DS2Fix.
- [ ] **Courtyard shadow black-out** (Tri-Stone, user screenshots, 2026-11-28): the meadow cause is fixed (v0.5.0); the
  DX9 / Vulkan place sweep didn't show it; needs the user's look there. Same sweep: Bloom 0 and AO off barely visible.
- [ ] **Controller test**: gear buttons, menu scrolling, XInput, Steam Input in the background, plug / unplug mid-session
  (`Input: controller slot ...` lines); then remove the controller gear-button settings. (2026-11-28)
- [ ] No "untested" rows in docs/features.md; a clean run from the release zip, ideally on another PC.

### After 1.0
- [ ] **Accessibility** (user, 2026-12-01; analysis in docs/accessibility.md; no damage sliders, no game speed), in
  order: subtitle size / box; rarity as a word and a "level too high" marker; no blur at 0 % shake, centre dot, mono
  audio; aim as a toggle (and other holds); hold instead of mashing; captions for important sounds; flash reduction;
  later colour-blind filter, larger menu text, controller remapping, narration, aim assist, one-handed play.
- [ ] **Screen-space graphics**: contact shadows, reflections, global illumination and an "Ultra RT" preset (no
  "RTX" in the name); notes in docs/renderers.md. (2026-11-28)

### Low priority
- [ ] Jump while holding a pickup gun (vanilla: the gun's move state has no jump); try the player's forceJump on the
  jump press in game first. (2026-11-30)
- [ ] Appearance: "Appearance..." opens the Inventory page directly (needs the character menu's page switch); check that
  icons of looks never picked up load.
- [ ] Floating props (upside-down car over the street in the rainy city): find the prop in level data; collect more
  cases first. (2026-11-28)
- [ ] Blocked cave mouth in the Forge Lands (user screenshot, 2026-11-30): not identified; next time, a problem report
  export right there (Where / Arena lines) tells whether it is an arena gate or another blocker.

### Game bugs not fixed yet (docs/known-bugs.md)
- [ ] Ivory Citadel statue stops at the grate (#34): `DS2Fix_portaltest` in Z3_LD_Rm02 at 60 and 144+ FPS, also with
  "Move: stuck check per time" off (recipe); then fix that state only (no forced cap).
- [ ] Karn: stuck in chains / frozen in the Foundry (#37, logged after 120 s still), first heartstone (#38), won't talk
  about the carved stone (#39; way out `objective=quest_sq13_shamans_craft/Z1SQ13_obj3b_return_to_karn_ask_stone=complete`);
  Foundry construct wedged in a corner (#40). Each needs a save in that state.
- [ ] Minimap door icons stay red (#21): no report found; needs a save with such a door.
- [ ] Argul's Tomb crashes (#3 Frostwyrm stagger, #4): need a DS2Fix crash dump from there.
- [ ] Blurry inventory model (#76): capture the doll view's render target / viewport in game, then size it with the
  resolution.
- [ ] Ash Town doors (#44): the arena fix covers it; edge cases (wave 2 trigger, DLC3_Rm05a legion) need a repro save.
- [ ] Space jump from beams on a French layout (#29): no layout path found; needs the reporter's bindings.
- [ ] Tri-Stone moss flicker (#77): z-fighting decal, needs the asset.
- [ ] Single reports needing a save or dump (#83, #85-#91, #95): Abyssal Gauntlets lost, Interdiction not on the wheel,
  "Other Campaigns" crash, Redemption with a middle-mouse binding on the horse, wrath potions with Black Death scythes,
  Judicator's Tomb lantern, Ivory Citadel portal device, Russian VO clipped, Steam Controller trackpads.

## Done (released)
"confirmed" = the user saw it work in game. Details per release in CHANGELOG.md.

### v0.6.0 (2026-12-02)
- [x] Photo mode: freeze, free camera, filters, PNG + Steam screenshots (confirmed).
- [x] Faster loading screens, every load timed (Restart from checkpoint 6.25 s -> 2.6 s, confirmed).
- [x] HUD always on screen (confirmed); HUD corner Top left / Top right / Bottom left / Bottom right.
- [x] Boss name at the top (confirmed); right click leaves a conversation (confirmed).
- [x] Aim: circle size for all aimed gear, up to 80 degrees, side offset instead of zoom (all confirmed).
- [x] Pickup guns (Salvation etc.): no recoil, steady aim, hold to drop, a tap opens chests (confirmed); No overheat
  cheat.
- [x] Jump camera holds through jumps, combos and slams (confirmed); smooth keyboard movement and key combos (50 ms)
  always on (confirmed); in-game scene skip always on.
- [x] Soul Splitter: aim / gear keys and wheel; gear wheel in the inventory's Gear order (confirmed).
- [x] Item panel ability explanations readable again (confirmed); skill descriptions scroll (confirmed).
- [x] Pause and title menus without flicker, pause menu fits 8 rows, no logo flash (confirmed); Mod Settings in three
  columns with a help box.
- [x] Start in your last save (skip title), Vulkan renderer (DXVK): automated checks only.
- [x] Collectibles: item art, floor / revealed rooms, turned-in counts; problem report says where Death is, export
  off the game thread; long frames logged.
- [x] Game bug fixes, not seen in game yet: climbing at high FPS (#32, #33), Uriel's barriers on Earth, GnoMAD (#53),
  BFA (#54), Archon level-up soft-lock (#2), possessed weapon level reset (#96), many-core CPUs (#72), key bindings
  saved (#23), empty controller slots, stereo sound behind 5.1 / 7.1 (#63), green-screen cutscenes (#64), light
  shafts (#75).

### v0.5.0 (2026-11-30)
- [x] Mod Settings in the pause / title menu, Restart from checkpoint, camera options and editor, Reset Keys popup,
  key combos, clickable button prompts (world map too), keep running in the background, 42-slot inventory, cheats
  (confirmed in game or by automated checks).
- [x] Graphics presets, draw distance, stable lighting, shadow resolution, post effects, ambient occlusion (automated
  gfxtest).
- [x] Borderless at the game's resolution, resolution / fullscreen / VSync changed live and honoured at start.
- [x] Armor and weapon looks with the catalog, collectibles on the world map, HUD layout presets, save backups,
  diagnostics and problem reports, special abilities explained, possessed weapon ability carry-over.
- [x] Enemy randomizer and enemy level scaling (off by default, no in-game check yet); sound voice limit.
- [x] Game bug fixes: high-FPS streaming stutter, HUD memory crash, Foundry second heartstone (tested on a stuck save),
  stuck arena enemies, the Bloodless, Drenchfort ball, FOV shadow cascades, missing sounds, mouse pointer, lift and
  rail cameras, gear switching (shop crash, horse), world map quest list.

### v0.4.0 and earlier
- [x] Map waypoints, menu scrolling, story recap skip, world map zoom / pan / fast travel, mouse wheel gear switching,
  radial menu with the mouse, damage numbers crash, borderless, FOV, HUD hide / move, intro skip, F2 menu.
