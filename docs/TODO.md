# DS2Fix to-do

The one list of open work. Managed with the `todo` skill (`.claude/skills/todo/SKILL.md`): add, list, move and
finish items here, never in scattered notes. Dates are when an item was added. Test recipes (flag files, places,
log lines) are in docs/test-recipes.md; bug numbers (#) are rows of "Known game bugs: research list" in docs/development.md.

## In progress (built, waiting for a check in game)
Each item: what to check in game. "F2:" names the F2 Dev > Testing switch that goes once it is confirmed.

Built for v0.6.1 (CHANGELOG.md):
- [ ] **Pause menu rows** (2026-12-02): Mod Settings / Restart / Photo mode still there after Vulgrim's Sell list;
  the Sell list and the tome open without a crash (item panel search is off there).
- [ ] **Elevator / lift camera** (2026-11-28): a jump on a moving lift, then an elevator ride with Height 28
  (recipe "Lift camera"). F2: "Lift: camera rides along", "Lift: jumps keep the game's camera", "Rail cameras: no
  height/side offset".
- [ ] **Abyssal Forge balls** (#42, #43): `DS2Fix_balltest` "stuck=1" passes; does a put-back ball roll again (recipe
  "Abyssal Forge balls"). F2: "Ball: Shadow Helm bridge", "Ball: Abyssal Forge stuck balls".
- [ ] **Foundry third heartstone** (#38): `DS2Fix_foundrytest` on a Foundry save with Karn (recipe). F2: "Foundry:
  third heartstone".
- [ ] **Phasewalker after Lilith** (#48): `DS2Fix_gearswaptest` (recipe); a save before her scene for the real check.
  F2: "Gear refresh after a story swap".
- [ ] **Scene skips**: Esc / Start that skip a scene don't open the pause menu; no slow scripted walk after a skip
  (Samael's intro, recipe "Samael's intro"). F2: "Esc / Start after a scene", "Control back after a skip".
- [ ] **Enemy name while aiming**: enemy name / level keep the lock-on size while aiming a gun. F2: "Aim: target name
  at lock-on size".
- [ ] **Legendary sacrifice question**: the game's sacrifice question also before a legendary. F2: "Sacrifice: ask
  before a legendary".
- [ ] **Jump camera hold** (off by default, 2026-12-05: still needs work): rework, then check jumps, combos, slams and
  landings. F2: "Jump camera: hold through jumps", "Jump camera: skip the landing shake".
- [ ] **Griffon flight skip** (2026-12-01): only on inside `DS2Fix_ridetest`; from a save before Cutscene 15.1
  check the RideTest RESULT, a normal landing at Z3_LD_Rm01 and the autosave, then switch it on always.

Built on work/acc-gameplay (accessibility, not released):
- [ ] **Damage taken / dealt** (2026-12-06): at 50 % taken and 200 % dealt, fight a few enemy types, an enemy with a
  ranged attack and a boss (its phases still change); fall into a pit and step on a trap (damage unchanged); use
  Exhume / Murder and Soul Splitter (their hits count). Read the `Assist: damage ...` lines (attacker / victim
  vtables, kept hits). Then 200 % taken / 50 % dealt once.
- [ ] **Game speed** (2026-12-06): 50 %, 75 % and 125 % in combat, climbing (a vine wall), on the horse and with a
  push ball; a cutscene and an NPC conversation run at normal speed; the game's own slow motion (finishers) still
  works; sound pitch unchanged; camera turning still feels right; the Speed key switches it. Also at 144+ FPS at
  50 % (the world then steps like at 288 FPS: watch climbing and the known high-FPS spots).
Accessibility (2026-12-06, off by default):
- [ ] **Mono audio** (`[Audio] Mono`): with headphones, a sound from one side (an enemy left of Death) is heard in both
  ears, turning it off brings the stereo back; `Audio: mono on` in the log (no "NOT applied"); also on a 5.1 / 7.1
  device if one is at hand.
- [ ] **Sound captions** (`[Captions] Enabled`): a fight with telegraphing enemies (Absalom's slam, Legion roars), a
  puzzle (right / wrong), a relic pickup, low health: captions come, `<` / `>` point the right way (swap the side test
  if mirrored), nothing for Death's own sounds; caption size at 75 / 250 %. F2 > Dev > Testing "Captions: log sound
  event names" lists the names heard: add the useful ones to `src/captionlogic.h`, drop rules that caption noise.
- [ ] **Menu narration** (`[Narration] Enabled`): Mod Settings rows / tab names / changed values, pause menu (title
  "Paused" first), title menu rows (also the DLC / campaign lists), a merchant or load list, inventory item names
  while moving the highlight; each new focus cuts off the last; the Voice / Rate / Volume rows speak a sample (also with
  narration off) and every listed voice works (OneCore voices such as Mark through SAPI: if one fails the log says
  "could not be used"); no hitch when a row is read (`Narration: Windows text-to-speech started` once). What is read is
  in the log (`Narration: says "..."`, first 30).

Released in v0.6.0, F2 test switches still in:
- [ ] **Climbing at high FPS** (#32, #33): `DS2Fix_climbtest` on a vine wall at 60, 144+ and uncapped, once with Caps
  Lock held (recipe "Climbing at 60 and 144+ FPS"). F2: "Climb: stuck check per time", "Move: stuck check per time".
- [ ] **Middle-click split stops first** (footsteps loop) and **gear wheel with one lock-on target**. F2: "Middle-click
  split: stop first", "Gear wheel with one focus target".
- [ ] **Right-side HUD medallion**. F2: "Right side: medallion unflipped".

Accessibility (picture), work/acc-visual:
- [ ] **No blur at 0 % camera shake** (2026-12-06): Camera shake 0 % in a fight (hits, a slam, a heavy landing) and in
  a cutscene with a shake: no radial blur (log `Camera: shake blur removed`); 50 % = half the blur.
- [ ] **Colour-blind filter** (2026-12-06): each type at 100 % and 50 % in a colourful scene, screenshots compared with
  off (greys unchanged, reds / greens shifted); Colour filter on HUD: the HUD, inventory rarity colours and the title
  screen filtered too, no double filtering; log `PostFX: colour-blind filter (...) running ...`.
- [ ] **Flash reduction** (2026-12-06): at 50 % and 100 %, a white hit flash, lightning (a storm area) and an explosion
  dimmed; walking out of a cave into daylight brightens within about a second; no dark trails behind moving lights
  or when turning the camera; the HUD and opening menus never dimmed; frame time cost (perf overlay); does the
  game draw some flashes in the HUD (`HudScreenFade`), which this can't reach? Log `PostFX: flash reduction running`.
- [ ] **Centre dot** (2026-12-06): screenshots at size 1 / 3 / 10 and opacity 10 / 80 / 100 (round, centred, rim
  visible on a white sky); gone in the pause menu, inventory, a cutscene, NPC dialogue, a loading screen and photo
  mode, back after each. Log `PostFX: centre dot drawn`.

Open decisions:
- [ ] F2 menu hidden in release builds?
- [ ] Per-part HUD Hide / Always show: keep applying with every preset (as now) or only with Custom?
- [ ] Compile the test probes with less optimization (faster builds)?

## Open

### Before 1.0
- [ ] **Test enemy level scaling and the enemy randomizer** in game (2026-12-06: untested, so both are
  disabled for now: `kAvailable = false` in `src/fixes/levelscaling.h` / `randomizer.h`, rows greyed out, ini ignored).
  Test with `DS2Fix_scalingtest` / `DS2Fix_randomizertest`, then set `kAvailable = true` and re-list them.
- [ ] README screenshots for the 1.0 release (2026-12-03): a few images of the main features (photo mode, HUD layouts / corners, Mod Settings page, world map collectibles, item panel explanations), taken in game by a test session at 2560x1440 and stored in docs/images/.
- [ ] **Movable minimap** (2026-12-02): MinimapX / MinimapY / MinimapScale in [HUDLayout] (Custom); presets and HUD
  corners free to place it (e.g. Bottom right swaps it to the opposite corner). Markers follow through the #20 draw
  hook's placement; check 16:9 / 16:10 / 21:9 with quest markers, Dust and the waypoint in a screenshot test.
- [ ] **Hitches** of 75-190 ms every minute or two with no streaming (reported at 2560x1440, 2026-12-01):
  read the long-frame log lines from a new report and fix if it's DS2Fix.
- [ ] **Courtyard shadow black-out** (Tri-Stone, screenshots from play, 2026-11-28): the meadow cause is fixed (v0.5.0); the
  DX9 / Vulkan place sweep didn't show it; needs a look in game there. Same sweep: Bloom 0 and AO off barely visible.
- [ ] **Controller test**: gear buttons, menu scrolling, XInput, Steam Input in the background, plug / unplug mid-session
  (`Input: controller slot ...` lines); then remove the controller gear-button settings. (2026-11-28)
- [ ] No "untested" rows in docs/features.md; a clean run from the release zip, ideally on another PC.

### After 1.0
- [ ] **Accessibility ideas** (2026-12-01; damage sliders and game speed built on work/acc-gameplay, see In progress),
  in order:
  - subtitle size and background box
- [ ] **Accessibility ideas** (2026-12-01; not started; no damage sliders, no game speed), in order:
  - subtitle size and background box: In progress: built, waiting for an in-game check (Accessibility > Subtitles;
    check the size at 100 / 150 / 200 % with a long line, in a dialogue and over a video cutscene, the box, the log's
    "Subtitles: layout" lines)
  - speaker names in subtitles: In progress: built, waiting for an in-game check (needs the log's "Subtitles: voice
    event" / "line" lines from a conversation: are the voice events named after the line, posted before the text?)
  - rarity as a word, a "level too high" marker
  - no blur at 0 % camera shake, a centre dot (both built, In progress)
  - rarity as a word, a "level too high" marker: In progress: built, waiting for an in-game check (the rarity words
    against the name colours; the longer name in the item panel's header)
  - no blur at 0 % camera shake, a centre dot
  - mono audio
  - no blur at 0 % camera shake, a centre dot
  - mono audio (built, In progress)
  - aim as a toggle (and other holds)
  - hold instead of button mashing
  - captions for important sounds
  - flash reduction (built, In progress)
  - colour-blind filter (built, In progress)
  - captions for important sounds (built, In progress)
  - flash reduction
  - colour-blind filter
  - larger menu text: In progress: built, waiting for an in-game check (More Info, DS2Fix's panel text, Mod Settings
    tooltips, the pause menu zoomed at 150 %); the game's fixed-size fields (property rows, Options, stats) stay
  - controller remapping
  - menu narration (built, In progress; button prompts not read)
  - aim assist
  - one-handed play
- [ ] **Screen-space graphics**: contact shadows, reflections, global illumination and an "Ultra RT" preset (no
  "RTX" in the name); notes in docs/development.md, "Renderers". (2026-11-28)

### Low priority
- [ ] Jump while holding a pickup gun (vanilla: the gun's move state has no jump); try the player's forceJump on the
  jump press in game first. (2026-11-30)
- [ ] Appearance: "Appearance..." opens the Inventory page directly (needs the character menu's page switch); check that
  icons of looks never picked up load.
- [ ] Floating props (upside-down car over the street in the rainy city): find the prop in level data; collect more
  cases first. (2026-11-28)
- [ ] Blocked cave mouth in the Forge Lands (screenshot from play, 2026-11-30): not identified; next time, a problem report
  export right there (Where / Arena lines) tells whether it is an arena gate or another blocker.

### Game bugs not fixed yet (docs/development.md, known game bugs)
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
"confirmed" = seen working in game. Details per release in CHANGELOG.md.

### v0.6.1 (to be released)
- [x] Confirmed in game or by automated checks: bloom above 1 at the Forge lava, ultrawide minimap icons (#20),
  hidden menu closed (#18), stuck scene finished (#19), arena after its last wave, merchant list scrolls after No,
  map icons steady when zooming, boss name at the top centre, scene skip at once (script delays run on), photo mode
  hides all of Death, split-body gun keys, horse aim, Soul Splitter aim / radial / icon, pause-menu camera, aiming
  steeply up, Mod Settings layout and tooltips.
- [x] Pickup guns: hold to drop removed (a tap drops as in the game); enemy level scaling and the randomizer
  disabled until tested.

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
