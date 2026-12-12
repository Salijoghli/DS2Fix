# DS2Fix to-do

The one list of open work. Managed with the `todo` skill (`.claude/skills/todo/SKILL.md`): add, list, move and
finish items here, never in scattered notes. Dates are when an item was added. Test recipes (flag files, places,
log lines) are in docs/test-recipes.md; bug numbers (#) are rows of "Known game bugs: research list" in docs/development.md.

## In progress (built, waiting for a check in game)
Each item: what to check in game. "F2:" names the F2 Dev > Testing switch that goes once it is confirmed.

- [ ] **Teleport Slash on the lock-on target** (2026-12-12, branch work/tpslash, static research only): locked on
  in a group of enemies, Teleport Slash goes to the locked enemy (docs/development.md "How Teleport Slash picks its
  target"). Check in game: several casts at a group (some enemies higher / lower), log `TpSlash: ... moved first`,
  the hit on the locked enemy; switch off for comparison. F2: "Teleport Slash: lock-on target first".
  2026-12-12 (Z2_MD2_Rm14 mummies, key 6 = ABILITY4): ~10 locked casts (floor, during jumps, from a bone-pile slope
  ~70 units up) all took the direct path (no `TpSlash: search found` line); the height-fail case needs a spot with
  the locked enemy 50+ units above / below and still in reach (dev `sw=tpslash=0` for the off side).
  2026-12-12 work/f2bundle (NG+ save, Rm14, `tools/session/f2bundle.py tpslash`: dev `tpcast=<dz>` raises Death and
  presses 6, `tpland` names the target the dash went to): no Teleport Slash search and no dash in 16 casts; the run
  was spoiled by a leftover swingtest round that started in the middle (it teleported Death to RN02a's coordinates
  inside Rm14 and logged a first-chance AV at exe+0x446e7f, dump kept in the session folder). Not checked yet.
- [ ] **Cut weapons in chests** (2026-12-11, branch work/cutweapons): chest rolls, share, panels checked in game
  (docs/development.md "Cut weapons in chests"). Equipped and swung in hand: done (all five). Open: a fight with an enemy that
  really spawns (boss=gharn/skip didn't start Gharn) and damage numbers landing; then the user opens a few chests at 17-30 with
  the option on. Option `[Loot] CutWeapons` (no F2 switch).
- [ ] **Easier jump off poles** (2026-12-11, branch work/polejump; approved by the user after the RN02a swing passes):
  on a pole, Jump alone jumps off backwards (fed stick away from the pole), stick away + Jump jumps off instead of
  climbing; other stick + Jump moves and stick-only climbing as in the game. Check in game: RN02a pillars 1 / 2 with
  pad and keyboard, how it feels (the 0.25 s window). F2: "Pole jump: stick away + Jump jumps", "Pole jump: Jump
  alone jumps off". Session 2026-12-11 (virtual pad, pillar 1 halfway, 30 and 60 fps): Jump alone jumps off, stick
  away + Jump jumps off where it climbed before, stick alone climbs, switches off = the game's; keyboard not checked
  (test keys didn't reach gameplay with the virtual pad plugged in): the user tries Space alone / W + Space on a pole.
  2026-12-12 keyboard (swingtest `polejump=0.8`, `polestick=back`, pillar 1 at 60 FPS): Space alone and S + Space
  (`climb blocked (away)`) jump back with the switches on, but Space alone with `polejump=10` also jumped back: 0.8 s
  is still the catch (`PoleClimb From Jump`), where the game takes Jump itself; redo from `Idle` (polejump=2).
- [ ] **Death Grip hook swings at low frame rates** (2026-12-11, branch work/gripwindow; eighth pass in
  docs/development.md): the ceiling hook's release into the swing (frames 13..15 of the grab) is lost when one frame
  steps over it (spike of 100+ ms, steady 12 FPS): Death hangs 2 s, turns round, falls. DS2Fix takes the release in
  that frame. Measured in a test session (switch off / on): spiked grabs 3 of 7 -> 0 of 24 hangs, steady 12 FPS 1 of 3
  -> 0 of 4, human-like play at 20-40 FPS with spikes 0 of 15. Check in game at a low cap (`[FrameLimiter] MaxFps`
  15, or with spikes): hook chains swing on, combos and other moves feel the same. F2: "Moves: windows crossed in
  one frame count". 2026-12-12 swingtest RN02a 20 FPS `hitch=100,300,500 hitchat=pregrab,grab` (hitch at hook 1):
  no hang off or on (Grab Ceiling 0.43-0.60 s in all 12 tries): those moments don't hit the release window; needs a
  hitch on grab frames 13-15.
  2026-12-12 work/f2bundle: dev `winhitch=150` makes exactly that hitch (a 150 ms frame when the release
  transition's time is in 0.400-0.433, so the next 0.1 s step lands past 0.5). Not measured: on the NG+ save at RN02a
  (25 FPS, pad and keyboard rounds) Death never zipped (0 zips in 16 tries, gear button pressed with a target in
  reach, `selgear=1` after `gear=deathgrip`): check which gear is active first (pre-NG+ save, or the right selgear).
- [ ] **Quick presses at low frame rates** (2026-12-11, branch work/gripfps; Death Grip swings at 20-40 FPS, seventh
  pass in docs/development.md): the game drops a press let go before its next once-per-frame input read; DS2Fix keeps
  it for one frame (keyboard, mouse, controller). Measured: 20 FPS taps 1-5 of 6 -> 6 of 6, RN02a hook chain with
  quick taps 0 of 3 -> 3 of 3 runs. Check in game at a low cap (`[FrameLimiter] MaxFps` 20-30): quick taps of jump /
  Death Grip register, a Death Grip chain works with quick presses, nothing feels held longer, menus and typing as
  before. Always on (2026-12-12 swingtest `tap=1` at RN02a, 20 FPS, gear press down and up in one frame: off 0 of 36
  taps acted, on 2 of 2 started the zip; switch removed).
- [ ] **High-FPS white overlay after a menu (#17)** (2026-12-12, branch work/loadfreeze): cause candidate found
  statically (MenuTransitionOut defines its start call in root frame 2; a call in the first 1/30 s is lost, the
  wipe's white first frame stays); not reproduced here at up to ~400 FPS (70 menu closes, 7 loads). Wait for a
  `Transition: ... function MISSING` or `still up after 5 s` line in a player's log before turning the F2 switch
  "Menus: hold the transition call" on. Guess: a faster PC loads the HUD category under 33 ms.

- [ ] **Faster loading screens** (2026-12-11, branch work/loadfast): zlib-ng unpacks the archives, and a load's
  frame-counted start (~110 frames before the loader unpacks) runs at 240 FPS. Measured in a test session (same
  loads, switches off / on): travel 5.27-5.55 s -> 3.26-3.38 s, other world 4.48 -> 2.65 s, Restart from checkpoint
  4.77-4.91 -> 2.88-2.92 s. Check in game: travels and restarts feel quicker; the loading screen looks as before; no
  hang on a loading screen (the 240 FPS start is above the ~120 FPS where players reported loading screen freezes:
  watch for one). Both always on (no switch).
  Left: the ~110-frame wait itself (a loader thread request loop, not found yet); after the start, loads are still
  partly frame-paced (uncapped they took 2.5 s against 3.3 s at 60 FPS); libdeflate would unpack about 2x faster
  than zlib-ng but needs whole streams (the reader feeds 2 KB pieces from a shared file stream).

- [ ] **Controller Bindings** (2026-12-11, branch work/padactions; the user's design: rows are actions, press the
  button, swap popup): Mod Settings > Controller > Controller remapping on (off by default until confirmed), then the
  action rows. To check: the look of the rows and the popup with a pad in use; a taken button twice swaps; in
  gameplay the moved actions work; menus keep A / B; Reset controller buttons; the Move List's icons follow;
  Soul Splitter on a moved gear button. Not done: gameplay button prompts still show the game's default buttons.
  Session 2026-12-11 (virtual pad): rows, icons, swap popup, X/A swap in gameplay, ini keys, Move List icons, Reset,
  Soul Splitter on LB all pass, no crash; the user: the look and feel with a real pad.
- [ ] **Gear buttons in the Controller tab** (2026-12-11, branch work/gearrows): the Gear section's "Pad next / prev
  gear" rows are gone; the Controller tab's "DS2Fix: next / prev gear" rows take a button like the action rows (swap
  popup; the game action goes to the old gear button), also with Controller remapping off (then only those rows).
  Writes `[Gear] ControllerNext / ControllerPrev`; Reset puts D-pad right / left back. To check: the user with a pad.
- [ ] **Whole picture darkening inside an ambient volume** (2026-12-11, the user's Weeping Crag shadow bug; branch
  work/shadowzone). Checked by the game MCP (2026-12-11): the crag ride's drop is gone with the switch on and back
  with it off; courtyard, Tree area and a dungeon room unchanged. Open: the user's look in game; the Tree entrance
  toggles (not reproduced in that launch); `regress.py --changed` on the branch.
  F2: "Shadows: ambient volume around the camera". NOT confirmed: the user still sees the darkening at Vulgrim (end of the same ride) and at the Tree (2026-12-11).

- [ ] **Soul Splitter on the controller** (2026-12-11, 0.7 report "Soul Splitter: nothing works"; branch
  work/padsplit): with Soul Splitter selected by the D-pad, RT went to the game, which can't use it, so a pad never
  split. RT now splits / rejoins as middle click does (same rules: carried objects, Deathgrip targets, aim, the horse,
  menus keep RT), hidden from the game for that press only (gearscroll.cpp OnPadState, splitterclicklogic.h PadStep,
  test_splitterclick; probe splitaimtest `pad=1` in the R launch). Check in game with a real pad: D-pad to Soul
  Splitter, RT splits, RT rejoins, B (Switch Forms) between the souls, RT with Redemption / Deathgrip / Voidwalker as
  before; whether B (Switch Forms, Hold) switches souls after a pad split: holding B on the virtual pad didn't
  (2026-12-11). The probe's round was tightened after its only run (waits for a free state before RT; rejoin judged
  by the body): rerun it once. Always on (no switch; the regression run's pad round passes).

- [ ] **Soul Splitter and the wheel follow Key Bindings** (2026-12-11, 0.7 keyboard report: "this ability ignores the
  bindings and uses the default scheme"; branch work/kbsplit): DS2Fix's Soul Splitter selection splits / rejoins on
  whatever key or mouse button is bound to Use Gear (read live from the input map), and middle click no longer splits
  when it isn't the Use Gear key; DS2Fix's wheel gear stepping leaves the wheel to the game when another game action
  is bound to it. Soul Splitter prompt (E Switch Forms (Hold)) Auto by default again. Probe splitaimtest `key=1` passed
  (2026-12-11 session A). Check in game: move Use Gear to a key, wheel to Soul Splitter, the key splits / rejoins,
  middle click does what it is bound to; radial (Caps Lock) pick of Soul Splitter untested. Always on (no switch).

- [ ] **Chests from level 21 on** (2026-12-10, the user chose "chest bands" from the loot research; branch
  work/chestbands): Loot_ChestSmall / Medium / Large's 21-25 / 26-28 / 29-30 bands copy 1-9 / 10-16 / 17-20; the
  loaded tables are changed in memory so 21-30 roll the 17-20 band (src/fixes/chestbands.cpp, chestbandslogic.h,
  test_chestbands; probe chestbandstest in the R launch). Check in game: chests opened at level 21+ give
  Enchanted / Rare / Elite gear as at 17-20 (feel). Always on (no switch).

- [ ] **Shop keys: Q / E switch Buy / Sell, A / D the item categories** (2026-12-10, branch work/shopkeys; replaces
  "Q / R switch the shop's Buy / Sell tabs": the user now wants Q / E, plus A / D for the categories). The pad does it
  with LB / RB (tabs) and LT / RT (categories); no keyboard key did. DS2Fix gives Q / E / A / D those pad events in
  the merchant screens (merchants, Vulgrim, the trainer: one movie), not while a question / popup is open, not for a
  key the player bound in the menus. Passed in game (regression launch, Vulgrim: Q E D D A, D with the switch off, E,
  Q read back as expected; shots). Check by hand: the keys feel right in a few shops (Tri-Stone, Vulgrim); the pad
  prompt boxes beside the tabs show no key letter with the keyboard (could show Q / E / A / D later). F2: "Shop: Q / E
  and A / D switch tabs".
- [ ] **Absalom's fight lines get a speaker name** (2026-12-09, branch work/absalom): his fight lines are also the DLC
  Hunter's (same recordings), so they had no name; now named by the world Death is in (the Hunter only in the Belial
  DLC, Absalom in his fight, the Crucible and World); Thane's shop lines / the Mad Smith's the same way. Also named
  now: Wicked K, Ghorn, the Guardian, the Wailing Host, Belial, the Ice Dragon, Kargon's / Wicked K's Crucible lines,
  Vulgrim's `vo_vulgrim_*` lines. Unit tested; seen in game (session 2026-12-09, `boss=absalom/skip`): his
  `vo_player_ko_absalom_02` showed "Avatar of Chaos: Feel the power you birthed!" (the game's own boss name). Check
  in game: the name feels right; the Hunter's side (Belial DLC) isn't reachable by the tools. Always on (seen again
  2026-12-12: `vo_player_ko_absalom_01_a` in `z5_world` -> "Avatar of Chaos"; switch removed).
- [ ] **Hide head piece** (2026-12-07 Reddit request "Abyssal shoulders without the horn"; branch work/headhide):
  General > Appearance "Hide head piece" (`[Appearance] HideHeadPiece`, off) takes the shoulder parts on Bone_Head
  (the Abyssal horns) out of the scene on every body of Death's; the pauldron stays. Checked by probe and screenshots
  (headpiecetest). Check in game: the Abyssal shoulders with it on and off, in the inventory too.
- [ ] **Room above Death's head in the inventory** (2026-12-09, branch work/dollcam): the Abyssal shoulders' horns on
  his head were cut flat at the picture's top by the game's own camera framing. The camera now moves back and
  up after the game's update (10 % more room on top, same bottom). Checked by screenshots (default look, Abyssal,
  Angel of Death, Crow, Maker, Darksiders shoulders; turned left / right / back): horn tips 47 px below the top at
  1440p, feet in. Check in game: the picture with your look; Death is about 9 % smaller. F2: "Inventory: room above
  Death's head".
- [ ] **HUD in its layout from the first frame** (2026-12-09, report after 0.7.0; branch work/hudstart): after
  Continue, a load / travel or a resolution change the HUD appears in the chosen preset / Custom layout at once (no
  game layout for a second, no jump). Regress HudStartTest: 0 wrong frames on Continue, travel and 4 resolution
  changes (1-2 frames off screen each). Check in game: Continue and a death reload with Compact and with Custom.
  Always on (no switch).

- [x] **Deathgrip under Soul Splitter pulls to enemies** (2026-12-09 report, branch work/gripenemy): checked by probe
  2026-12-10 (session s1210 B, griptest `pull=12` at `boss=samael/skip`): with Soul Splitter selected over Deathgrip and
  the camera on Samael, 5 of 5 middle clicks zipped to him (`GripTest: pull N result DEATHGRIP`, shots
  B_grip_pull_3/4/6/7/8), facing away the click split (A: `middle click used Soul Splitter`). The Swarm's encounter
  isn't reachable (done in the test save); its record is the same as Samael's. For the user: the feel in a fight (the
  split needs the camera off the enemy while Deathgrip is under Soul Splitter). Done 2026-12-12: switch removed after
  the on/off game test at normal enemies (Z2_MD2_Rm14 mummies: on = Deathgrip, off = split; dev `sw=enemywins=0`).
- [ ] **Sound captions redesign** (2026-12-08, user; branch work/captions2; `[Captions] Enabled` on for the checks):
  enemy captions now come from the game's AI, only for actors it counts as hostile to Death (isEnemy); no enemy sound
  names; one fixed place at the bottom centre in the menu font. Check in game:
  - a fight with a large enemy (e.g. Absalom, Z5_WS): "Absalom: attack" / "Absalom: heavy attack" as each attack
    starts (not "Large enemy moving"), with `◄` / `►` (or `<` / `>`) on the side the enemy really is (swap the side
    test in `captionlogic::SideOnScreen` if mirrored), "(behind)" when it is behind the camera;
  - small enemies (a group): "Enemy alerted" once when they notice Death, "Enemy attack" per attack; an arena wave:
    "Enemies appearing"; with an ally / NPC / summoned ghouls / on Despair nearby: no enemy line for them;
  - a puzzle (right / wrong), a relic, low health: their lines as before;
  - the lines stay in one place, above the subtitles and the boss bar, never over them; at most three; fade after 2 s;
    Size 75 / 250 %; screenshot each.
  Log: `Captions: HUD text in $MenuFontMedium ... arrows drawn / not in the font`, `Captions: action '<id>' (move
  state ..., attack type N) of <creature> -> <caption>` once per distinct action: read it after the fights and fix
  `captionlogic::ClassifyAction` words for actions that got the wrong line or none.
- [ ] **Rarity and level in item names** (2026-12-09, branch work/itemtags; enabled, `[ItemPanel] RarityName` on by
  default, `LevelMarker` off): checked by agent in game (inventory every rarity, all four on/off combinations, level 40
  talismans "level too high", longest names shrunk to fit, 150 % text size, renamed possessed weapon, sacrifice screen).
  For the user: the look (words Common / Uncommon / Rare / Epic / Legendary / Possessed, "Double Scythes (Possessed)",
  a long name slightly smaller). Not checked: a shop (Vulgrim's shop didn't open in the test save: interact gave no
  context at all three spots) and the tome; the merchant movies' name fields are unknown, so no shrink there.
- [x] **New Game Plus again** (confirmed by the user in play 2026-12-12, F2 switch removed; 2026-12-08, user; branch work/ngplus): the end-game pop-up ("start New Game Plus?")
  now also comes after an NG+ run (`ngplus.cpp`; the handler's isNewGamePlus check is answered "no"; the game's own
  NG+ save does the rest). F2: "New Game Plus again". Check: finish an NG+ run (or use the recipe in
  docs/test-recipes.md): the pop-up comes, Yes -> title shows Continue Game+, Continue asks the difficulty and starts
  the new run at your level with your gear. One NG+ step only (no higher tier).
- [ ] **No AO stutter every 10 s; listener timing** (2026-12-08, branch work/perf; docs/development.md, Performance):
  the ambient occlusion depth check no longer waits for the GPU; the long frame line names the slowest DS2Fix listener
  and the Perf / long frame lines count DS2Fix's HUD work. Check (objective, in one session): AO 100 %, 3 minutes
  standing and walking in an open area (e.g. Tri-Stone), then Esc twice in and out of the pause menu: no long frames
  with `render` above 5 ms (before: one every 10.0 s, 50-90 ms), the `PostFX: depth buffer ... ->` line still once,
  AO still visible; the Perf lines show `HUD` (expected well under 0.1 ms). Then split and rejoin with Soul Splitter
  five times: the long frame lines must name a `slowest listener` (input for the Soul Splitter item below).
- [ ] **Space skips dialogue lines again after a talk that ended at its topic choice** (2026-12-08, report
  14-15-19; branch work/talkskip2): a game bug (docs/development.md, Dialogue line skip with Space). DS2Fix clears the
  dialog manager's "early topic wheel" flag once it has stayed on 0.5 s with no dialog running (`dialogskiplogic.h`),
  log line `DialogSkip: ... cleared`. Check: load `dssave3 2026-12-08 14-12-56 lvl2 (2).dsav` (DS2Fix backups, right
  before Thane's talk), talk to Thane, take the sparring topic, fight, then talk to Alya: the log must show the
  DialogSkip line after Thane's talk, and Space must skip Alya's intro lines.
- [ ] **Name editor controls in the game's button bar** (2026-12-08, user decision; branch work/renameprompts): the
  help line at the top is gone; while the weapon name editor is open the inventory's bottom bar shows only "Enter
  Accept", "Esc Cancel" (A / B on a pad) and "Empty: original name", clicks on them accept / cancel, and the game's
  prompts come back when it closes (`navbar::SetPrompts`). Check: the rename probe (now clicks Cancel and Accept in
  the bar) and its screenshots; by hand with a pad: A / B glyphs.
- [x] **Exceptions after the end credits** (2026-12-08, build 54eab70; branch work/creditsexc): the read was the (quit to title + reload confirmed 2026-12-08, session 4: no exceptions, no dump)
  wheel gear switch's kept gear owner (the player) after its world was freed (`gearscroll::OwnerAlive`); the 13:58:59
  dump was the gun fix calling into the same stale owner after a save load at the title. Fixed: the owner is dropped
  when getPlayer has no player and re-checked after every load (`gearownerlogic.h`). Check: finish the game (or load
  a save just before the end and watch the credits) and go back to the title, then load a save from the title: no
  `Exception (first chance)` lines and no crash dump; `GearScroll: no player any more ...` once after the credits;
  the mouse wheel still switches gear after a load, a fast travel and a Soul Splitter split / rejoin.

- [x] **Rename a fully upgraded possessed weapon** (2026-12-08, user request; branch work/rename): built as the (probe PASS 2026-12-08, session 6) Scope confirmed by the user 2026-12-08: possessed weapons at max level only.
  game's own UserCustomName (docs/development.md, How weapon renaming works). F2 switch dropped (v0.7.1). Checks: (1) probe `DS2Fix_renametest` (docs/test-recipes.md, Weapon renaming): popup row,
  typing with the menu key in the name, Enter / Esc / empty name, the longest name fits the header (first test
  2026-12-08: all passed except a 32 x W name cut off in the header; fixed on work/rename2: measured in the Label's
  TextField), name read back from the item, grid and header; `RenameTest: RESULT PASS`. (2) By hand: a real name, then save, back to the title, Continue: the
  name is still there (inventory, sacrifice screen title, Vulgrim's sell list); drop the weapon and pick it up again:
  name kept. (3) The level-up path: feed a possessed weapon one level short of its cap until the last level-up: the
  editor opens by itself after the choice (log `Rename: the movie asks for a name (... after a level-up ...): editor
  opens`); an earlier level-up opens nothing. (4) Long names (32 x W, mixed accents) on the sacrifice screen title and
  the merchant list: not cut off. (5) Steam Big Picture with a pad: Change Name opens Steam's keyboard and its text
  is used. Left out: typing a name with a pad without Steam's keyboard (no on-screen picker yet).

Cutscene skip options (2026-12-06/07; Mod Settings > Controls > Scenes):
- [x] **Skip in-game scenes off**: no prompt, nothing skips (confirmed 2026-12-07).
- [x] **Esc in a story cutscene** opens the pause menu (confirmed 2026-12-07).
- [x] **Show skip prompt off**: no prompt, and a click or key skips a story cutscene (Z5_WS_Cinema17a, Absalom's
  intro: skipped twice, the fight started with Death in the arena; confirmed 2026-12-07).
- [x] **Mouse button combos and the key prompt hint** (2026-12-08; Mouse 4 / 5 combos confirmed by the user, open: the hint's new text fits): Shift / Ctrl / Alt + middle / Mouse 4 / Mouse 5 (hint fits: confirmed 2026-12-08, session 4)
  record and play (label "Shift + Mouse 4", ini and the copy next to controls.dcon), plain buttons unchanged, Shift +
  left / right still attack, nothing stuck after Alt+Tab; the hint line fits under the prompt.
- [x] **Skip prompt off the subtitles** (2026-12-08): in a story cutscene with subtitles (Z5_WS_Cinema17a) with the (confirmed 2026-12-08, session 4: moved 51-55 px at 100-200 %; no log line for the move back yet)
  Compact layout, the Skip prompt sits above the subtitle line, never on it, and goes back down after the last
  line; same with Original (nothing moves there) and Size 200 %. Log: `HUD: button prompts ... moved ... px off the
  subtitles`.
- [ ] **Speaker names for every character** (work/speakers, 2026-12-08): with Speaker names on, Thane's lines in Z1
  MQ1 ("Hmph. The Reaper...") start with "Thane:", not none; Karn, Muria, Nathaniel, the Chancellor and co. get a
  name; the log's `Subtitles: speaker name for ...` lines show the game's own text for each key (not "not found").
- [x] **Gilt, coins = Hidden** (2026-12-08): the Boatman coin counter goes with the gilt; Always shown keeps both. (confirmed 2026-12-08, session 4)
- [x] **Minimap = Hidden** (2026-12-08): the whole minimap goes (picture, ring, markers), Auto brings it back. (confirmed 2026-12-08, session 4)
- [x] **Mod Settings tooltips below their row** (2026-12-08): every tab, a row's name and value stay readable; near (confirmed 2026-12-08, session 4, every tab; box made opaque and flush after it)
  the bottom the tooltip goes above.
- [ ] **Videos**: both options apply to the 3 pre-rendered videos.
- [ ] **Esc always pauses** (work/escpause, 2026-12-07), keyboard: in a story cutscene with the prompt shown, in a
  video and in a short DS2Fix scene (camera pan, boss intro), Esc opens the pause menu once, shows no Skip prompt,
  skips nothing, and no second pause menu comes after the scene; with the prompt already up (any other key first),
  Esc pauses without confirming it and Enter still skips afterwards. Space / click / Enter skip as before; pad
  unchanged. Probe: `DS2Fix_cutscenetest` `first=3` (scenes 3 and 5). Test sessions 2026-12-07: passed in a short
  scene (prompt shown and hidden) and in Z5_WS_Cinema17a (prompt shown and hidden). Open: a video; the user's feel.
  Seen once: in a story cutscene a W / Enter press sometimes didn't bring up the prompt (a click did); look into it.
- [x] **Skip prompt shows the left click** (confirmed 2026-12-08, user screenshot; drop the F2 switch) (keyboard / mouse) instead of Esc, in story cutscenes and the short
  scenes; the pause menu's Back keeps Esc (work/icons, 2026-12-07: the picture is chosen when the HUD loads; checked
  by screenshot in a DS2Fix scene, the mouse with its left button lit; menus' footers kept Esc). Log:
  `CutsceneSkip: UI_CANCEL picture for ui_hud/!button_cancel-nopack.dds: the left click (skip prompt)`. To confirm:
  how it looks to the user (story cutscene Z5_WS_Cinema17a: shown, test session 2026-12-07-2). F2 switch dropped (v0.7.1).

Gear icon after scrolling off Soul Splitter (2026-12-07): back to the gear under it showed Soul Splitter; now
another gear, then the real one 2 frames later. Test session 2026-12-07-3: 6 of 6 (Deathgrip, Voidwalker).
- [ ] **Gear icon**: the user's look (a short switch glow shows); with a controller.

Accessibility, input (work/acc-input, 2026-12-06; Mod Settings > Controls > Accessibility, all off by default; the
controller rows in the Controller tab, greyed out until Controller remapping is on):
- [ ] **Lock-on toggle (pad)**: with a controller, LT press locks on, the next press lets go; off again in menus and
  on Despair. Log: `AccessInput: lock-on on / off (controller toggle)`.
- [ ] **Hold to mash**: hold the mash button in a grab / finisher / struggle prompt (e.g. a Leg Cut Off
  finisher): it must succeed like mashing. Log: `AccessInput: mash button N held ...`.
- [ ] **Aim assist** at 50% and 100%: aiming Redemption / a pickup gun near an enemy pulls the view onto it; no pull
  far off. Log: `AccessInput: aim assist pulls ...`; a `... doesn't match its yaw / pitch` line means it can't work.
- [ ] **Auto-run** key and a pad button set to AutoRun; **camera turn keys** (feel of the speed).
- [ ] **Swap sticks** (Controller remapping on): in gameplay only, menus standard. (The per-button remap rows were
  replaced by Controller Bindings, see In progress.)
- [ ] **Controller tab** (work/padtab, 2026-12-07): Mod Settings has a Controller tab after Controls (Controls now
  has the Key Bindings icon: the game's own Key Bindings tab icon in the character menu, the grey pad) with the remap
  rows, greyed out until Controller remapping is on. No Start row: Start always pauses (other buttons can send it).
  work/icons (2026-12-07, screenshots): on keyboard the icons are drawn (the game keeps its pad icon package loaded
  only while it shows pad prompts; log `Mod Settings: controller icons drawn ...`), left: the button, right: what it
  sends, none for Nothing / Auto-run, dimmed while greyed out; the tab strip's box is stretched so all 7 icons sit
  inside it. To check: the look; with a pad in use the game's own icons (`controller icons from ui_buttons_x360`).

Built for v0.6.1 (CHANGELOG.md):
- [ ] **Pause menu rows** (2026-12-02): Mod Settings / Restart / Photo mode still there after Vulgrim's Sell list;
  the Sell list and the tome open without a crash (item panel search is off there).
- [ ] **Rail camera** (2026-11-28): an elevator ride with Height 28 (recipe "Lift camera"). F2: "Rail cameras: no
  height/side offset". The lift camera itself is done (2026-12-12, switches removed). Rail: the Z2_MD2 Rm03 chain elevator didn't
  start (`event=` found no `Z2_MD2_Rm03_Elevator_PlayerOnSwitch` object; attacks at the top platform's crystal missed).
  2026-12-12 work/f2bundle: PASS. Rm03 walkway rail (`Z2_MD2_Rm03_FocusCam_VSM`, trigger TrgReg_01 at 6611,-6894;
  `pos=6500,-6950,-6105`, `walk=6800,-6750,-6105/1.0`, then the same walk held: no ground there), Height 28 / Side 20:
  `TrackCameraState` entered; applied offset (dev `camoff`) switch on 0 / 0, off +28 / +20, on again 0 / 0; free
  camera before +28 / +20. No lift ride line meanwhile. The switch can go.
- [ ] **Abyssal Forge balls** (#42, #43): `DS2Fix_balltest` "stuck=1" passes; does a put-back ball roll again (recipe
  "Abyssal Forge balls"). F2: "Ball: Shadow Helm bridge", "Ball: Abyssal Forge stuck balls".
- [ ] **Phasewalker after Lilith** (#48): `DS2Fix_gearswaptest` (recipe); a save before her scene for the real check.
  F2: "Gear refresh after a story swap".
- [ ] **Scene skips**: Esc / Start that skip a scene don't open the pause menu; no slow scripted walk after a skip
  (Samael's intro, recipe "Samael's intro"). F2: "Esc / Start after a scene". Control back after a skip is always on
  (2026-12-12, `cutlate=1`: on ended the late walk 3.7 s after the skip, off left Death walking; switch removed).
  2026-12-12 work/f2bundle (`f2bundle.py guardpad`, scene Z2_MD2_Rm14_Cine, key held from 5.5 s to 1.5 s after the
  end): PASS. Pad Start off: pause menu; on: none (`controller 0 Start released after the scene ... kept`); a fresh
  Start after it: pause menu. Esc the same (off pause, on kept, fresh Esc pauses). Space still skips (2.0 of 8.0 s).
  One pad A press only shows the prompt (as designed: a second press confirms). The switch can go.
- [ ] **NG+ / new game story video: keyboard and mouse** (work/videokeys, 2026-12-12; F2 Dev > Testing "Videos: keyboard /
  mouse skip the story video", OFF): the video is the level load's video player, not a scene; its prompt reads only
  the pad once a pad is the game's active user (a pad connected at startup). On: Space / click skip, Esc / other keys
  show the prompt, Enter confirms, pad A / B as the game. The game can't pause during it (Esc did nothing).
  Game tests (videokeystest): with a pad PASS 11/11; keyboard only 8/9: a fresh Enter right after the probe took the
  prompt down confirmed it (the game had put it up again the next frame and the "up since" time was old; fixed since,
  not re-run). Keyboard only, the game's own check saw no test key (Esc, W, Enter, Space), only a click (showed the
  prompt): test input may not reach the game's keyboard device there; a real keyboard is unchecked. To do: re-run
  `phases=on:esc,~esc,w,~enter,enter,~w,space,click;real:space` without padtest, then the user's feel; then drop the
  switch (default on).
- [ ] **Hang on close right after a story video skip** (game behaviour, 2026-12-12 videokeys2): WM_CLOSE within ~0.5 s
  of the skip hangs the game in its shutdown, with the game's own pad B skip (DS2Fix's keys off) as with DS2Fix's
  Space skip: main thread in `while (game+0x38 object busy) Sleep(100)` (0x1409EB6C8, called from 0x1401324E4; game
  singleton 0x141FF3210), no frame for minutes. A close 2 min after the skip is clean. Not tried without DS2Fix at
  all. Look at what that object waits for (post-load streaming?) and whether DS2Fix can let the close go on.
- [x] **Enemy name while aiming**: enemy name / level keep the lock-on size while aiming a gun. Done 2026-12-12:
  switch removed after the on/off game test (Redemption at the Z2_MD2_Rm14 mummies; dev `sw=aimscale=0`).
- [x] **Legendary sacrifice question**: the game's sacrifice question also before a legendary. Done 2026-12-12:
  switch removed after sacrificetest's question checks passed (dev `sw=sacwarn=0`).
- [ ] **Jump camera hold** (off by default, 2026-12-05: still needs work): the user judges the feel. F2: "Jump camera:
  hold through jumps". 2026-12-12 rework: the landing release catches up with the game's camera within about a second
  (critically damped ease; the game's own settle toward the held view is taken out instead of shown; pitch at most
  45 deg/s) instead of the 4 s blend; "skip the landing shake" removed (normal landings have no game shake).
  Measured after it (`DS2Fix_jumpcamtest`, meadow + RN06c ledge, off / hold, driven with the virtual pad; numbers from
  `tools/jumpcam.py --table`): running jump hold: landing offset 11.4 units / 4.3 deg, caught up (within 2 units /
  1 deg) after 0.58 s, largest step after landing 0.08 deg / 0.6 units; air combo: 11 deg off, caught up 0.83 s, step
  0.12 deg; real air slam (hell maul, Heavy - Air Slam Start / Fall / Strike): 47 units / 16 deg off, caught up 0.90 s,
  step 0.45 deg / 1.3 units; air evade: 14 deg off, caught up 0.79 s, step 0.31 deg. In the air the hold stays still
  (0.00 deg steps; one 1.1 deg framing turn in an air evade, KeepInFrame) where the game snaps 4-8 deg per frame (off:
  air combo 7.3 deg at landing, slam 5.0 deg, air evade 7.7 deg). Standing jump: no change (the game's camera doesn't
  move); ground roll: never held; double jump: none on foot (second presses do nothing, as documented). Not measured
  with the hold: the ledge walk-off (Z2_OS_RN06c 6592,-3100,-1900 facing +y: the off run fell 660 units into a "Land -
  Heavy", the three later runs didn't move Death off the platform) and run / air combo in round 1 (input lost, see
  below). Probe: in a launch with DS2Fix_padtest the probe's keyboard / mouse input doesn't reach the game (pad mode),
  so the camera alignment and the keys do nothing; this session drove the cases with the pad from a log-synced
  script. TODO: a `pad=1` mode in jumpcamtest (A jump, X attack, Y secondary, RB evade, left stick forward, right
  stick for the camera alignment).
- [ ] **Griffon flight skip** (2026-12-01): only on inside `DS2Fix_ridetest`; from a save before Cutscene 15.1
  check the RideTest RESULT, a normal landing at Z3_LD_Rm01 and the autosave, then switch it on always.

Built on work/acc-gameplay (accessibility, not released):
Accessibility (2026-12-06, off by default):
- [ ] **Mono audio** (`[Audio] Mono`): with headphones, a sound from one side (an enemy left of Death) is heard in both
  ears, turning it off brings the stereo back; `Audio: mono on` in the log (no "NOT applied"); also on a 5.1 / 7.1
  device if one is at hand.
- [ ] **Menu narration** (`[Narration] Enabled`): Mod Settings rows / tab names / changed values, pause menu (title
  "Paused" first), title menu rows (also the DLC / campaign lists), a merchant or load list, inventory item names
  while moving the highlight; each new focus cuts off the last; the Voice / Rate / Volume rows speak a sample (also with
  narration off) and every listed voice works (OneCore voices such as Mark through SAPI: if one fails the log says
  "could not be used"); no hitch when a row is read (`Narration: Windows text-to-speech started` once). What is read is
  in the log (`Narration: says "..."`, first 30).

Released in v0.6.0, F2 test switches still in:
- [ ] **Climbing at high FPS** (#32, #33): `DS2Fix_climbtest` on a vine wall at 60, 144+ and uncapped, once with Caps
  Lock held (recipe "Climbing at 60 and 144+ FPS"). F2: "Climb: stuck check per time", "Move: stuck check per time".
  2026-12-12 (climbtest v2, virtual pad): wall found: Z2_LD_Rm07 roots, Death at (5120,5300,-2870) facing
  (5120,5600,-2700) + Jump -> on the wall at (5120,5386,-2811) (strip only ~115 wide: x 5057-5172). The 144 cap gave
  only 100-111 fps here. Climb up / down / up+jump: 108 / 103 / 108 u/s fix off, 106 / 106 / 108 on, 103-105 at 60;
  refused 0 up and down at every phase. Right / left refused at every phase incl. 60 fps (the strip's edges), so no
  difference off vs on at ~110 fps: bug not reproduced (the threshold, 1.22 u/frame, is ~134 u/s at 110 fps, yet the
  climb's steps move in bursts so the counter never ran up). Next: uncapped on a faster machine, or a slower vine wall.
  Move switch not exercised: the move runs started with Death still on the wall (pos= doesn't take him off a
  climb), 0 move checks. Next run: let go of the wall first (Jump with the stick back / Down to the floor).
- [ ] **Middle-click split stops first** (footsteps loop). F2: "Middle-click split: stop first" (dev `sw=splitstill=`).
  2026-12-12: on, W held, the split came ~50 ms after the click ("used after the move stick was held at rest"), off at
  once; the loop itself not measured (the captions event log names each event once): needs a repeat count (idletest).
  Probe `DS2Fix_splitsteptest` (tries=5, delay=12; recipe: devtest god=1, gear=soulsplitter,
  goto=Z1_OS_03/12956,-4499,13042) run 2026-12-12 (devtest also gear=deathgrip, so Soul Splitter is a
  DS2Fix selection; DS2Fix_padtest): 5 off / 5 on splits mid-run, all split. Not reproduced by this signal: every 3 s window
  (off, on, from standing) had the same 3 x armor_base_foley_walk, the no-split control 1; the only "other" trigger object
  fired in the control too (not a split body); no trigger from a left-behind body in any try. Split delay off 38-50 ms, on
  313-317 ms (the 0.25 s fallback, not the 3 still reads: the virtual pad was plugged in). Needs another signal (per-emitter
  Wwise game object, or the left soul's animation state) or the user's ear. The gear wheel with
  one lock-on target is always on (2026-12-12 at Samael: on stepped the gear, off left the wheel to the game).

Accessibility (picture), work/acc-visual:
- [ ] **No blur at 0 % camera shake** (2026-12-06): Camera shake 0 % in a fight (hits, a slam, a heavy landing) and in
  a cutscene with a shake: no radial blur (log `Camera: shake blur removed`); 50 % = half the blur.
- [x] **Colour-blind filter** (2026-12-06): each type at 100 % and 50 % in a colourful scene, screenshots compared with (screenshots 2026-12-08, session 4; the user's look still open)
  off (greys unchanged, reds / greens shifted); Colour filter on HUD: the HUD, inventory rarity colours and the title
  screen filtered too, no double filtering; log `PostFX: colour-blind filter (...) running ...`.
  Confirmed objectively 2026-12-08 (work/cbcheck, docs/development.md): matrices are Machado 2009, the daltonize
  is Fidler's, confusable pairs go from dE00 0.1-11.8 to 7.3-44 as the simulated viewer sees them, greys unchanged,
  the clamp costs nothing measurable, the in-game shots match the matrix. Left: a colour-blind player's opinion; the
  50 % and ColorBlindHud screenshots; the method's trade-off (seen contrast -3 to -10 % in a dark blue scene without
  reds / greens) - if players find it too strong, consider a lower default strength.
- [ ] **Flash reduction** (2026-12-06): at 50 % and 100 %, a white hit flash, lightning (a storm area) and an explosion
  dimmed; walking out of a cave into daylight brightens within about a second; no dark trails behind moving lights
  or when turning the camera; the HUD and opening menus never dimmed; frame time cost (perf overlay); does the
  game draw some flashes in the HUD (`HudScreenFade`), which this can't reach? Log `PostFX: flash reduction running`.
- [x] **Centre dot** (2026-12-06): screenshots at size 1 / 3 / 10 and opacity 10 / 80 / 100 (round, centred, rim (screenshots 2026-12-08, session 4: sizes 1 / 3 / 10 differ, round, rim)
  visible on a white sky); gone in the pause menu, inventory, a cutscene, NPC dialogue, a loading screen and photo
  mode, back after each. Log `PostFX: centre dot drawn`.

Open decisions:
- [x] F2 menu hidden in release builds? No: it stays in releases (user decision 2026-12-08).
- [x] Per-part HUD Hide / Always show: keep applying with every preset, as now (user decision 2026-12-08).
- [ ] Compile the test probes with less optimization (faster builds)?

## Open

- [ ] **Doorway zone fix looks wrong** (2026-12-12, the user: "it added more shadows which are broken with that fix"):
  envvolume.zoneDoorway (F2 "Shadows: zones seen through a doorway") is now OFF by default. Get the user's
  screenshots / the spot, compare on vs off there, and decide whether the game's mixed lighting at the Tree entrance
  is actually the intended look.

- [ ] **Frame capture** (2026-12-11, the user: "frame capture would be cool"; local only, like the game MCP): one
  command writes a whole D3D9 frame to disk (every draw: shaders, constants, states, textures, targets), and a diff
  of two captures (normal vs bad frame) lists what changed. For darkening / flicker bugs in fewer launches.
- [ ] **Show the DS2Fix version in game** (2026-12-11, the user): today only the log and the report header have it.
  Ideas: the bottom of the Mod Settings page (e.g. "DS2Fix 0.7.2"), the title menu corner, and the F2 window title.
- [ ] **Route replay** (2026-12-11): the problem report records the path (position, camera, input); test agents
  replay it frame by frame to reach a spot as the user did (the Despair ride to Vulgrim got stuck by teleports).
- Not supported: Steam's publicbeta branch (2026-12-11, the user). The game version notice stays; no fixes for it.

- [x] **Dust frozen in the air when Death rides off** (2026-12-10 ~14:09-14:12, the user, Z1_OS_06 near
  16238,275,12737; screenshots, reports 14-12-09 / 14-12-24): done 2026-12-12, the F2 switch dropped after the
  automated on/off comparison (dusttest call=1; regression row in docs/regression.md). 2026-12-12: dusttest
  at the user's spot on Despair (pre-NG+ save) found no Dust in 90 s (`RESULT SKIP Dust never perched on Death`),
  as the user's "Dust never came" when calling him. Checked 2026-12-12 (dusttest call=1, pre-NG+ save): after the
  goto Dust hung in TravelToTarget with a null Target (27 s on foot, 28 s 114 units from Death on Despair) and the fix
  never saw him, as it found him only once he perched: now found as Death's script member Crow at once (sent back
  after 1.1 s). The call itself: the game answers with UI_Call_Crow + UI_Error (no quest waypoint for Dust's
  guidance at that point of the save), fix on and off alike: game state, not DS2Fix.
  Cause (game MCP tracks, 2026-12-10): after the take-off from Death his wander behavior (Filter e.g.
  OS_06_Wander_A) finds no waypoint of its filter near Death (getValidTargets empty, Behavior.Target null), so he holds
  his take-off pose at one spot in mid-air (TravelToTarget): 1.0 s / 1.4 s while Death rode into range, over 10 s
  with Death stopped. Vanilla script; DS2Fix's background mode is not involved. In the meadow (Z1_OS_03) the target is
  set at once and the game's own 0.5 s teleport hover (Teleport_DLC) to his far wander area follows instead: not a bug.
  Fix (src/fixes/dust.cpp): after 1 s of that, his own forceIdleOnPlayer(): he lands on Death; checked 2026-12-10 at
  the user's spot (switch on: sent back after 1.1 s, perched at once, took off normally on the next ride; off: frozen
  5.9 s and on) and in the meadow (teleport unchanged, nothing sent).
  2026-12-11 the user: it loops (take off, back to Death, take off again) while riding there. Their choice (option b):
  keep him on Death until a perch is in range. Branch work/dustloop: while he is on Death with no waypoint in range
  (and while he lands on Death) his DefaultBehavior points at the idle behavior he is in, so "Death moves" doesn't
  send him off; once a perch is in range he takes off as usual; the 1 s send-back stays for a freeze in the air.
  Measured on foot (game MCP, 2026-12-11): held with 0 take-offs at the user's spot and over 1470 units of the
  meadow's no-perch stretch, took off normally (flight / teleport) once in range, 0 holds on a normal run, switch off
  frozen 10.3 s. Waiting for the user's check on Despair (the test sessions couldn't summon him).
- [ ] **Skeleton bones block Death after a kill** (2026-12-10, the user): killed skeletons leave bones that still have
  collision and stop Death when he touches them. Find where a skeleton's death leaves its bone pieces (physics debris /
  ragdoll / breakable spawn) and their collision against Death; fix by letting Death pass through them (collision
  filter) without changing how they look. Reproduce first with a skeleton spot from the randomizer notes (Z2_MD2_Rm14).
  Not reproduced (2026-12-11, 6 launches, work/skelbones): the death pieces are ragdoll bones that vanish after
  ~10 s; Death walked / ran through the spot from 4 sides at full speed and touched only the dead skeleton's own
  body (layer 2, no slowdown), never a bone. Untested: a skeleton killed while rising (SpawnVertical), and the
  user's own spot. Next step needs a problem report exported there.
- [ ] **Startup crash in the camera code while its hooks go in** (2026-12-10, regression launch, test build with the
  test input layer, game in the background): access violation (read 0x0) at Darksiders2.exe+0x151CD8 (a matrix copy
  from a null pointer) on the game thread, stack through 0x14011C990 / 0x14011C9D0, in the same millisecond the hook
  thread logged `Camera: height/side offset hooked at 0x14011cf18` (FOV at 0x14011cb58 just before), during the title
  load. The game thread stopped there. Every log has the camera hooks going in during the title load, so the window is
  there in foreground runs too; this start was ~0.3 s quicker than usual. Look at installing the camera hooks before
  the game thread can run that code (or with the game thread held), log: build/session/regress-2026-12-10-2/R in
  the work/bgtests worktree. **Cause found, fixed on work/startcrash** (2026-12-10): the dump shows GetViewMatrix
  0x1409E7EF8 got null back from the hooked GetCameraMatrix 0x14011CF18: the detour ran between safetyhook writing
  the jump and `g_matrixHook` being assigned, and `call()` on the empty hook returns nullptr. Every inline hook now
  goes in through `hooks::Inline` (created disabled, stored, then enabled) and every import hook stores its original
  first (docs/development.md "Code layout", tests/test_hookrace.cpp).

- [ ] **Name editor after a sacrifice-screen level-up** (2026-12-09, user: "maxed out the weapon but there was no
  popup for the name change"): the sacrifice screen (PossessedFeedInterface) commits level-ups with
  `parent.mPossessedHelper.chooseLevelUpAndCommit` and never calls `nameWeapon`; DS2Fix only watched the inventory
  popup's `selectPossessedOption`, which the probe drove. rename.cpp now snapshots the possessed weapons below their
  cap at that call and, when one reaches its cap unnamed, opens the editor once the sacrifice screen is closed and the
  inventory shows that weapon (60 s, else Change Name stays). Not built yet (game was running). Check: build, then a
  weapon one level below its cap, sacrifice to max it, close the sacrifice screen: log `Rename: the sacrifice screen's
  level-up maxed ...` and the editor opens; renametest should drive this path too.
- [ ] **Reset Keys popup: faint rectangle line** (2026-12-09, user screenshot at 2560x1440; fixed on work/uibatch
  2026-12-10): the popup no longer copies the window (whose own shrunk dimmer met DS2Fix's dimmer edge to edge): ONE
  dimmer of DS2Fix's over the stage and the ink frame band drawn from the movie's exported bitmap
  (`BitmapData.loadBitmap`, the shape's fill matrices, an explicit flash.geom.Matrix: without one Scaleform maps it in
  twips and the band came out as a plain black box). Screenshots `build/shots/session-2026-12-10/B_reset_1440.png`,
  `B_reset_1080.png`; the per-row / per-column dim ratio against the page without the popup is flat (no 1 px line;
  only the nav bar's edge, which is drawn above every dimmer). Check in game: the frame's look.
- [ ] **Faster regression runs** (2026-12-09, user: "takes much time, don't need it every time"): done in
  tools/regress.py, waiting for its first real run: `--changed` (file -> probe map, unit tests always, docs only =
  unit only, shared parts = full run; base = the last full run's commit), `--dry-run`, delays computed from measured
  durations (full run planned 444 s of game, was 589 s), per-probe limits (2 x expected, 3 min silent = STUCK FAIL,
  the run goes on). To confirm in game: one full run (all PASS, no probe overlapping the next; `--measure` on its log
  against the table) and one `--changed` run of a single probe (renametest at delay=12 right after the goto). Later,
  if wanted: a start signal the probes read mid-session (C++ in every probe) so each starts on the previous RESULT
  instead of on a computed delay.

### Release 0.7.0 (released 2026-12-08)
- [x] Weapon renaming merged and checked in game; the captions redesign is merged but stays disabled (in-game test later).
- [x] A test session over the open In progress items a session can reach (probes: balls, Foundry, climb, Phasewalker,
  scene skips, no blur at 0 % shake, flash reduction, pause menu rows); the user: controller, feel items.
- [x] Drop the F2 Testing switches of confirmed fixes (Skip prompt shows the click, ...).
- [x] Unreleased -> 0.7.0 in CHANGELOG, README (confirmed features only), a clean run from the release zip.

### Release 0.7.1 (prepared 2026-12-10, waiting for the tag)
- [x] Unreleased -> 0.7.1 in CHANGELOG (the randomizer seed line left out: the randomizer is still disabled).
- [x] README unchanged: nothing since 0.7.0 is confirmed by the user yet; the untested items ship behind their F2
  Testing switches (In progress above). The two switches 0.7.0 dropped on main only (Skip prompt shows the click,
  Rename: Change Name) dropped here too.
- [ ] Full regression run and a clean run from the release zip (`regress.py --dll` with the zip's dll does both in one
  launch): both tries on 2026-12-10 never got a game, Steam stayed on "Launching..." for 240 s. Run it again.

### Release 0.7.2 (prepared 2026-12-11, waiting for the tag)
- [x] Unreleased -> 0.7.2 in CHANGELOG, with a line for the "Coming in a later update" rows; features.md says the
  fast loading start is off by default and Controller remapping is available.
- [x] README: three lines confirmed in play (Weeping Crag darkening, the shop's key letters, the Controller tab's
  button icons). The other items ship behind their F2 Testing switches (In progress above).
- [x] Full regression run and a clean run from the release zip (`regress.py --dll` with the zip's dll), 2026-12-11:
  26 checks, 26 PASS. regress.py now accepts its documented `--wait` option.

### Before 1.0
- [ ] **Gear icon 2 px (y 57 vs 55) for 8 frames after a pause menu opens** (2026-12-09, regress-2026-12-09-2, after
  pause open 3): reproducible in both runs; compare with the F2 switch of the HUD-start fix off to see whether it's
  older; log the game's own gear box frame by frame around the pause menu. (HudStartTest logs these windows as INFO.)
  2026-12-10 (work/uibatch): not seen with the user's DS2Fix.ini (3 pause openings, no gear viewport change); the gear
  box follows its measured content (c 76.75,0 -> 91,4.01 right after Continue moved it 57 -> 59). Cause found
  (regress-2026-12-10-2 / -3, temporary per-frame log of the gear box inputs): DS2Fix's. The gear box is placed from
  the icon movie's measured content (Measure, getBounds of _root), which has two states: 91,4 209x276 stage units at
  rest and 76.8,0 223x280 for a few seconds after a menu closes (and after Continue). SteadyRect takes a new one after
  2 s, so after some pause openings the anchor switches and the box moves 2 px (y 57 -> 55 at 1440p), and back about
  20 s later. Tried: the hold on HUD update time instead of the wall clock (a pause no longer counts as held): the
  after-menu state still lasts over 2 s of gameplay, so it only moved the switch later (62 wrong frames instead of 2):
  reverted. The fix that would hold: anchor the gear icon on a part of its art that doesn't change with that state
  (GearIconArt: the icon art's box, already measured for the pips) instead of the movie's whole bounds; that moves
  every gear placement (presets, corners, followers), so it needs its own change and a full HUD regression run.
- [ ] **Regression run: the minimap check's live resolution switches** (2026-12-09; built on work/uibatch 2026-12-10):
  minimaptest now uses only sizes the monitor holds (minimaplogic::FitToMonitor, unit tested): a larger one becomes
  the largest of its shape that fits (3840x1080 -> 2560x720 on a 2560x1440 monitor; logged `MinimapTest: ... is larger
  than the ... monitor`), so 16:9, 16:10, 21:9 and 32:9 placement stay covered. (A size larger than the monitor gave
  the 3620x2036 back buffer: Windows caps the window the game sizes.) Left: whether a frame of garbage still shows at
  a switch to a size that fits (only visible to someone watching the game).
- [ ] **Option to hide the dark fade at the bottom in dialogue** (2026-12-09, the user): when a subtitle shows, the
  bottom of the screen darkens. Not DS2Fix's subtitle background box (the user, a different thing): the game's own
  dialogue / subtitle gradient. Find the clip that draws it (subtitle or conversation movie), then a setting to
  hide it (Accessibility > Subtitles), keeping the text readable. 2026-12-10 (work/uibatch): not in subtitles.swf,
  NPCDialog.swf or hudcanvas.swf (no gradient there; docs/development.md, subtitle options); Vulgrim's attention line
  showed no fade and his interact opens the shop, so no conversation was reached. No setting built yet. Next: a
  conversation with options (recipe needed), dev `movies` / `movieset=<swf>|<clip>._visible=0` there (they now run in
  menus and conversations).
- [ ] **Death Grip swings at low frame rates** (2026-12-09, player question: "my pc is laggy so death grip swing
  points are a nightmare"; FPS jumping between 20 and 40, Death wall-runs or swings backwards / sideways, never
  forward). Investigated on work/lowfps (2026-12-09): **not reproduced, nothing frame-rate dependent found**
  (docs/development.md "Deathgrip swing points at low frame rates"). `DS2Fix_swingtest` at the Z2_OS_RN02a ceiling hook
  chain and the Z2_OS_RN06c cross, at 60 / 30 / 20 fps and a cap alternating 20 / 40: same states, same grabs, jump path
  within 2%. Backwards / sideways happens at every frame rate when Forward is held with the camera not along the
  chain (the hook jump faces the stick, camera-relative); a wall hook ends in a wall run by design. Left: the user
  tries a swing chain by hand at a 20 / 30 cap (feel, and with a pad), and the reply to the player (hold no direction
  or point the camera along the hooks; the press during the jump grabs the next hook).
  Second pass on work/lowfps2 (2026-12-10): single long frames (100-500 ms mid-zip, before the grab switch, on the
  grab, in the jump; 60 / 30 / 20 base) change nothing (the engine clamps dt to 0.1 s: one 0.1 s step); a virtual
  XInput pad (RT = gear) behaves like the keyboard at 60 / 20 / alternating 20 / 40 (stick free, stick forward with the
  camera along the chain or 37 degrees off, every-frame 20 / 40 plus a 200 ms frame); hooks next to a wall
  (Z2_OS_RN06c) give no wall run at any rate or hitch; the ceiling / wall choice is the hook's own orientation
  (0x1404BA75B), not the approach or the frame step.
  Third pass on work/lowfps3 (2026-12-10; docs/development.md "Third pass: traversal and platforming at low frame
  rates"): static audit of the traversal states and conditionals (table there): the only per-frame thresholds are the
  climb / move stuck checks (more lenient at low FPS); grab zones and the wall-run query are per-frame point samples
  (no miss measured). Measured at 60 / 30 / 20 / alternating 20 / 40 and with 100-500 ms frames: a vertical wall run
  with its two wall hooks (Z2_OS_RN06c, the wall hooks are taken during the run) is the same at every rate; the RN02a
  gap after the third hook is crossed by a climbable pillar (caught at every rate) and pressing Deathgrip in that jump
  with no hook in reach stops Death in the air and drops him (any rate); a running jump peaks 6 units (10%) lower and
  lands 8 units (5%) shorter at 20 fps (the jump's Euler step), the only frame-rate effect found. No fix. Left: the
  user's feel check above, a jump to a ledge grab and a long horizontal wall run (no spot reachable by goto yet), and
  the reply to the player (no direction held or the camera along the hooks; don't press Deathgrip between hooks
  without a target).
  Seventh pass on work/gripfps (2026-12-11, game MCP with frame jitter, per-frame tracks): the only frame-rate effect
  found is input: a press let go before the game's next once-per-frame read is dropped (taps at 20 FPS, ordinary
  presses in a frame spike), which in a swing means a fall. Fixed there (In progress: "Quick presses at low frame
  rates"). Jitter / spikes in the chain, one-frame presses, targeting (600 units, 20 degrees off Death's heading),
  zip speed and DS2Fix's own dt: ruled out with data.
- [ ] **Map icon size** (2026-12-09, player comment: "the icons on the map are veeeery tiny"; built on work/uibatch
  2026-12-10): a mid hook in the quad drawer scales IconScreenSizeScale by sqrt(viewport height / 1080, at least 1) on
  the full map, so every icon there (the game's, the collectibles, the waypoint) keeps its 1080p share; the
  collectibles' spread follows (mapiconlogic, unit tested). In game: quest marker 24 / 32 / 48 px at 1080 / 1440 /
  2160 viewport height (2.2 % each); screenshots `build/shots/session-2026-12-10/A_map_1080/1440/4k.png`. The minimap
  already keeps its share (A_world_*.png), unchanged. 4K on this 2560x1440 monitor is a 3620x2036 back buffer (Windows
  caps the window). Check in game: the map at your resolution. F2: none (always on; the decision was no setting).
- [ ] **Loot system** (2026-12-09, the user: investigate): how the game rolls drops (loot tables, rarity chances,
  item level vs Death's / the area's level, gilt, legendaries and set pieces, chests vs enemies, NG+ and difficulty
  effects, merchants' stock and Vulgrim's boxes); write it up in docs/development.md with addresses, then list
  what could be improved (bugs, options) for the user to decide.
  Player complaints (reviews / Steam posts): lots of junk drops to sift and sell (inventory clutter); few elite /
  better items outside the Crucible, best gear from vendors; chest contents scale to the level they are opened at
  (opening early is a waste); loot "too random". Measure the real rates first (drops per rarity over a fight /
  chests, item levels), then options such as fewer-but-better drops or auto-sell junk.
  Researched 2026-12-10 (work/research, docs/development.md "How the game rolls loot"; static, rates computed from
  the tables and the generator code, not counted in game): every drop is rolled at Death's level at that moment
  (chests too), no difficulty / NG+ input; stats are table values at each modifier's level (the "random" part is which
  attributes, 0-3 by rarity, and a level walk of +0..~33 %); shops and Vulgrim's boxes roll modifiers 2-3 levels
  higher; chests at levels 21-30 use copies of the 1-20 bands (worse than at 17-20). Open: the user picks from the
  options there (fixed stats per item, fewer-but-better, chest bands, auto-sell junk, chests at the area's level).
  Chest bands chosen and built (2026-12-10, In progress "Chests from level 21 on"); the other options still open.
- [ ] **Camera pulls closer on a Soul Splitter split** (2026-12-09, the user): when Death splits, the camera moves
  in closer. The game's own behaviour (the user, 2026-12-09; not DS2Fix). Find the split's camera change (a camera
  preset / distance for the souls) and decide: keep the distance as before the split, or a setting.
  Investigated 2026-12-10 (docs/development.md "Soul Splitter split and the camera distance"): each split makes a new
  PlatformCameraState for the soul (one update reads a desc with min 150 instead of 120, then Death's 120..200);
  the measured distance stayed 200 in the open meadow and ~104 next to a rock, the focus stayed Death; the camera
  re-frames for ~2 s. Not reproduced as "closer" there. Decide: carry the old state's distance / pose into the new
  state (a fix), or a setting; a report export from a spot where it shows would help.
- [x] **Soul Splitter hitch** (2026-12-08, work/splithitch): not DS2Fix's. The split's 40-60 ms is the game creating
  the second body inside its own gear setter (game thread profile: ~90 % game code, ~10 % heap, DS2Fix 0-2 of ~400
  samples), the same call as a Tab radial pick; rejoins cost under 1 ms. DS2Fix can't make it cheaper or spread it.
  The long frame line now counts it as the game's (`game work started by DS2Fix ... (Soul Splitter split / rejoin)`)
  instead of `slowest listener gearscroll.cpp`.
- [x] **8192 shadow maps cost** (2026-12-08, performance audit): 19-22 ms of GPU per frame against 1-5 ms at 4096
  (a mid-range laptop GPU): Ultra+ runs at 33-38 fps instead of 70-95. Decide with the user: keep 8192 in Ultra+ and say
  in the setting's help that it costs about half the frame rate, or make Ultra+ use 4096 (a defaults change).
  Decided 2026-12-09 (the user): keep as is, no change and no extra text; players pick by their PC.
- [x] **Regression suite findings** (2026-12-08, docs/regression.md "Runs"): PauseTest opening 7 fixed (rows told
  apart by a marker in the movie, not its address); HudTest overlap FAILs were stale probe rules, fixed; suite 16/16
  PASS. The crash on WM_CLOSE after the Samael intro (+0x524b1f) was a game bug (an actor light released twice),
  fixed (actorlight.cpp).
- [ ] **Regression suite: remaining gaps** (2026-12-08, docs/regression.md): code gaps in other areas: damage numbers /
  HUD memory and the streaming stutter (no logic header: after the hitches / uimemory work), the key combos' copy next
  to controls.dcon, radial menu selection; game gaps for a probe in the launch: gilt / Boatman / minimap clips in
  hudhidetest, enemyinfotest via `boss=samael/skip`, menustucktest, right click in a conversation, key bindings saved;
  need a save in a story state: Foundry, Lilith, DLC balls, Archon level-up, Bloodless by summons, end credits; need
  a controller: pad gear buttons, lock-on toggle, remapping; need the user: camera / caption / narration feel.
- [ ] **Test tools** (session 2026-12-08-4): ingame.py matched an old "HUD: in world" line after a return to the
  title; a dev set= sent during a cutscene is dropped ("gameplay HUD not up") instead of queued; the Captions
  event log switch has no dev command.
- [ ] **Turn back on after an in-game check** (2026-12-08): features not checked in game ship disabled ("Being
  designed, disabled for now": rows greyed out, ini ignored; tests/test_settings.cpp lists them). Check each in game,
  then set its gate to true and update that test, the ini comment, CHANGELOG and docs/features.md:
  menu narration (`narration.h` kAvailable), mono audio (`audio.h` kMonoAvailable), flash reduction (`postfx.h`
  kFlashAvailable), and in
  `accessinput.h`: lock-on toggle (pad) kLockOnToggleAvailable, hold to mash kHoldToMashAvailable, aim assist
  kAimAssistAvailable, auto-run key / pad button kAutoRunAvailable, camera turn keys kCameraKeysAvailable,
  controller remapping (the Controller tab) kRemapAvailable.
- [ ] **Enemy level scaling and the enemy randomizer: the user plays a while with both on** (feel, XP, loot, NG+ save,
  a quest fight), then they get `kAvailable = true` (`src/fixes/levelscaling.h` / `randomizer.h`). Still disabled
  (rows greyed out, ini ignored); the probe flag files install them for a test session.
  In-game check done 2026-12-09 (work/scaletest, 2 launches, god=1, level 30; logs and shots in
  build/session/session-2026-12-09, build/shots/session-2026-12-09):
  - Scaling, arena `Z1_OS_06_01` (`DS2Fix_scalingtest count=5 raise=0`): PASS. `06_01_Final_Stalker level 23 -> 30
    (XP 444 -> 865)`, `Transformer` / `Enc01_Breaker 23 -> 30 (XP 148 -> 288)`, Health / Damage exact against the
    class table, first frame full health, 2 s later `level 30 (kept) ... PASS`, `RESULT PASS 5 of 5 (5 at spawn, 0
    after loading)`; lock-on shows the red level 30 (A_lockon_scaled_1). Not reached: the `(after loading)` case (needs
    a save that loads into an area with enemies; this save starts at the Tree).
  - Boss put back (`boss=samael/skip`): PASS. `Samael_Boss level 29 -> 30`, `registered as a boss: back to its own
    level 30 -> 29 (health 84393 -> 80437)`, `ScalingTest: boss ... level now 29 ... PASS`. The boss bar shows no level
    number (A_enemyinfo_boss_name, A_samael_lockon).
  - Randomizer: the plan's arena `Z1_OS_06_01` can't test it: all its spawn points have an NPCName (`kept (named by
    the level's scripts)`). Fights that swap (worlds.bin: no NPCName, 2+ types of one group): `goto=Z2_MD2_Rm06` +
    `walk=7100,-9900,-6225/5` (mummies / skeleton soldiers, Z2MD2_Rm06_CombatRtn) and `goto=Z2_MD2_Rm14` +
    `walk=6973,-3300,-8271/4` (skeletons / skeleton soldiers, visible: B_rm14_swapped). `RandomizerTest: RESULT PASS`
    both launches (`levels: 4 swaps ... 0 off by more than 3; slowest swapped spawn 5.3 ms`), no SLOW / NOT a Monster.
    The Rm06 ambush enemies (originals too) are created at (0, 0, 0) and unseen; DS2Fix's arena rescue brings them
    into the room (same with the randomizer off? not checked).
  - Seed: bug found and fixed. A type counted only once its class was loaded, so the first spawns of a fight (whose
    order changes per load) kept their type on one load and swapped on the next. Now the encounter's own types count
    from its first spawn: seed 1 gave the same 4 swaps (Spwnr_02/03/05/06) on a fresh launch and on a reload; seed 2
    (`set=Randomizer/Seed=2`) other swaps (Rm14: 04 and 02 instead of 04, 01, 03).
  - Both together: PASS, swapped enemies are scaled (`Z2MD2_Rm06_CombatRtn_Spwnr_05 ... level 27 -> 30 (XP 217 ->
    288)`, the skeleton soldier's XP).
  - DLC: not tested: `Cave_Rm07`, `DLC2_Rm01`, `DLC3_Rm05a`, `Spire_Rm07` spawn nothing in this save (cleared).
    Candidates (worlds.bin): Spire_Rm07 (ice skeleton soldiers with skeletons), DLC2_Rm01 ambient constructs,
    DLC3_Rm05a legion fights.
- [ ] README screenshots for the 1.0 release (2026-12-03): a few images of the main features (photo mode, HUD layouts / corners, Mod Settings page, world map collectibles, item panel explanations), taken in game by a test session at 2560x1440 and stored in docs/images/.
- [ ] **Movable minimap** (2026-12-02): MinimapX / MinimapY / MinimapScale in [HUDLayout] (Custom); presets and HUD
  corners free to place it (e.g. Bottom right swaps it to the opposite corner). Markers follow through the #20 draw
  hook's placement; check 16:9 / 16:10 / 21:9 with quest markers, Dust and the waypoint in a screenshot test.
- [ ] **Hitches** of 75-190 ms every minute or two with no streaming (reported at 2560x1440, 2026-12-01):
  read the long-frame log lines from a new report and fix if it's DS2Fix. Checked 2026-12-08: the hitches right after
  `UI arena 1 created` are not the UI memory extension (its block stays untouched, same times without it) nor the save
  backup (0.2-0.5 ms): HUD back after the pause menu ~50 ms (game rebuilds the HUD movie), first frame after a loading
  screen 90-140 ms with 11-16k page faults (game's new-level frame + autosave). Both vanilla; details in
  docs/development.md (UI memory). Open: what in the game's first frame after a load faults ~45 MB, and whether it
  can be moved into the loading screen.
  Answered 2026-12-10 (work/research, probe DS2Fix_loadfaulttest, docs/development.md "the first frame after a loading
  screen"): the HUD movie rebuilt by Scaleform on fresh UI arena pages, and the NVIDIA driver compiling the new area's
  shaders on its thread; faults are 1-3 ms of a 150-440 ms frame, the cost is the work. Nothing worth moving into the
  loading screen; no fix. Open only: the every-minute hitches without a load (need a new report).
- [ ] **Courtyard shadow black-out** (Tri-Stone, screenshots from play, 2026-11-28): the meadow cause is fixed (v0.5.0); the
  DX9 / Vulkan place sweep didn't show it; needs a look in game there. Same sweep: Bloom 0 and AO off barely visible.
  2026-12-10 player report: "sudden shadow and AO pop-in / pop-out at certain viewing angles", e.g. the Weeping Crag
  before Vulgrim's first serpent hole. Add that spot to tools/gfxplaces.txt and run the camera-turn sweep there at FOV
  1.0 (vanilla?) and wider, AO on / off, to see if it is the game's or still a cascade / AO edge case.
  Player follow-up: there since the remaster's launch (so likely the game's, not FOV), in that area and a few others;
  "looking in certain directions the shadows disappear drastically and everything becomes flat". They offered to
  send spots: a problem report exported at each spot (it has Death's place) plus a screenshot each way.
  2026-12-10 (work/research): Weeping Crag spot added (tools/gfxplaces.txt weepingcrag; gfxtest -Cascades -Places
  orbits there). Orbit at FOV x1.7 and x1.0: sun cascades fitted at every angle, full coverage with DS2Fix's fix,
  sun setup has no view-direction check (docs/development.md "shadows vanishing ... Weeping Crag"). Not reproduced
  there, no fix. Next: ask the player for the report exports + screenshots they offered, orbit at those spots; the
  game's SSAO isn't measured by the orbit yet.
  2026-12-10 (work/shadowdir): the user's own spot (screenshots, Z1_OS_06/14970,-1754,13066, place `shadowdir`),
  orbits on foot and on Despair at FOV x1.7 / x1.0 with a new shadow-only measure (no-caster frame) and the cascade
  near plane pulled back for comparison: no angle loses its sun shadow, the near plane clips nothing (development.md
  "The user's spot, the cascade near plane"). Not reproduced. Regression check: `gfxtest -Cascades -Places shadowdir`
  ("Sun shadow at every camera angle"). Next: the game's SSAO / eye adaptation by angle; the player's spots.
  2026-12-10 user videos: REPRODUCED at the Tree spot (gfxtest watch with a slow turn): the whole sun shadow goes off
  exactly when the view's zone type (view+0x14, written at 0x1409BBE25 from the camera's zones) is 2 instead of 1;
  shadow map still drawn every frame. Next: find the reader of view+0x14 that drops the shadow (read breakpoint, now
  safe), then the fix behind an F2 Testing switch (development.md "Whole sun shadow on / off").
  Follow-up: the shadow is off exactly while the camera is also inside one type-2 zone; forcing the type to 1 (view,
  manager, the zone's environment) does not stop it. Next: what that zone's membership switches (its lights / light
  mask), development.md.
- [ ] **Controller test**: gear buttons, menu scrolling, XInput, Steam Input in the background, plug / unplug mid-session
  (`Input: controller slot ...` lines); then remove the controller gear-button settings. (2026-11-28)
- [ ] No "untested" rows in docs/features.md; a clean run from the release zip, ideally on another PC.
- [ ] **Reddit report, 2026-12-08** (v0.6.1 player):
  - Gun ammo pips show after hiding the whole HUD with H and switching to the pistols; the gear icon itself hides (bug).
  - Done (Unreleased, tested 2026-12-08): H keeps ammo pips / boss bar hidden; one row per HUD part (Auto / Always /
    Hidden) incl. gear icon and wrath quick menu. The quick menu pops up for a moment after casting an ability that
    is in one of its slots (seen with a Shift+E combo cast); Hidden keeps it away. Not seen: the in-combat trigger,
    the pickup guns' overheat meter under H (no pickup gun in the test).
  - Key combos "don't work": maybe the reinstall loss (fixed in Unreleased); ask for a problem report.
  - Wishes: a separate **Hide gear icon** row under HUD (done, Unreleased); rotate Death in the inventory by dragging with the mouse (built, In progress).

### After 1.0
- [x] **Soul Splitter split frame** (closed 2026-12-12, the user: "soul splitter is enough, its fine as it is": 20.2-20.4 ms per split in play, from ~40) (2026-12-08, work/splitread): read in full (docs/development.md Performance, item
  2): each split builds both souls anew; per soul Death's inventory is deep-copied onto it, and binding it to the
  world copied Death's inventory, quests and gifts into the game's player record, twice per split. Done: that record
  copy once per split (once per split, later replaced by the store after the split; switch removed 2026-12-12): 40 -> 35 ms per split. Check
  in game: split, plates, rejoin, a map load / save after splits feel and work as before. Checked and dropped
  (work/soulinv, docs/development.md): a partial inventory copy for the souls (the menu works while split and an equip
  there is passed on to the souls by finding the item in their inventories: they need every item), keeping the souls
  between splits (nothing keeps them in step).
  Smoother split (2026-12-09, work/splitsmooth; every option measured, table in docs/development.md Performance item 2;
  33 ms of game work per split now: record store 8, inventory clones 10.6, inventory add 7.3, bodies ~6.5):
  - [x] Record store: done (2026-12-09): no store inside the split, a catch-up a frame later only if the game's own
    store after the split doesn't come, skipped stores' in-flight gilt replayed (confirmed by the user 2026-12-12,
    "soul splitter feel smoother now"; switch removed 2026-12-12): 32.8-33.5 -> 24.9-27.0 ms per split. Check in game: split / rejoin / plates, the
    character menu while split, a map load and a save after splits; gilt from pickups in flight at a split.
  - [ ] Prebuilt inventory clones for the souls (-13.4 ms measured): not built (2026-12-09). No change signal covers
    every change to Death's inventory (container add / remove catch pickups, drops, buying, selling, sacrifice and quest
    items; equips, upgrades, item level scaling and property edits by script don't go through it), and a complete
    fingerprint needs a walk over every reflected property (the clone's own walk, 0x1400FEE44 / 0x1400FF0A8, boxed
    values per type), cost unmeasured. Next step if wanted: a read-only property walk hashing what the clone copies,
    timed at the split; worth it only if it stays well under the 5.3 ms a clone costs. Still not built (2026-12-11,
    work/splitperf): the clone copies through each class's own copy function (vtable +0x50), not only the reflected
    properties, so a property-walk hash can't be shown complete without reading every such function; no data yet.
    Measured 2026-12-11 (docs/development.md Performance item 2, "Prebuilt inventory clones"): writers are open-ended
    (269 game functions in 10 minutes; no counter possible); a hash of the clone's read set costs 0.17-0.30 ms and
    caught every change seen (3 per-frame gear fields masked), but its completeness is not proven. Not built; next
    step only if wanted: an exact read set and a clean two-clone compare first.
  - [x] Interned-string table: done (2026-12-11, work/splitperf): rebuilt with more buckets under its own lock
    (8.8 -> 1.2 nodes per lookup), confirmed by the user 2026-12-12 (switch removed 2026-12-12): split median 22.2 -> 20.4 ms.
    Check in game: split / rejoin / plates, the character menu while split, map loads and saves; any hitch at the
    one-time rebuild (1-4 ms) or after it.
  - Dropped (measured or read): soul 2's copy a frame later (it holds the wrong weapon), lazy copy, shared items,
    copying on another thread, keeping the souls, a faster allocator, pre-touching pages (0.35 ms).
- [ ] **GearScroll: exceptions during a travel right after a rejoin** (2026-12-09): fixed on work/splitsmooth (gear
  owner with a torn-down component list not read, `gearowner::ComponentsIntact`). Seen once (5 exceptions + a crash
  dump); not reproduced in 8 more travels after rejoins (4 with the build before the store change, 4 with the fix):
  check that `GearScroll: the gear owner ... is being taken apart` replaces the exceptions if it comes again.
  2026-12-12: came again after a travel while split, through gun.cpp's input context detour (it read
  `gearscroll::Owner()` without that guard); `Owner()` now returns null for an owner being taken apart.
- [ ] **Cut content** (2026-12-07, a Reddit request): find out what of the unused weapons (axes, claws) and cut
  Death voice lines is still in the game files, and whether it can be made obtainable / played.
  Researched 2026-12-10 (docs/development.md "Cut content"): unused complete weapons `weapon_axe_l01`,
  `weapon_claws_l01`, `weapon_noss_hammer_c01`, `weapon_noss_polearm_a01`, `weapon_noss_tonfa_a01` (their looks are
  already in the appearance catalog with Offer every look); cut move trainers (per-weapon specials), Mistwalk, Lore
  Stones, two enhancements, gun ammo items. Voice lines (packed in media.upak) not looked at. Open: the user decides
  whether to make the weapons drop (added to the loaded loot tables) or sell at Vulgrim.
- [ ] **Accessibility** (2026-12-06; Mod Settings > Accessibility; no damage sliders, no game speed: the game's
  difficulty covers them). Built, waiting for an in-game check (details under In progress): subtitle size and
  background box, speaker names, larger menu text, rarity word and "level too high" marker, no blur at 0 % shake,
  centre dot, flash reduction, colour-blind filter, mono audio, sound captions, menu narration. Not started yet:
  aim as a toggle (and other holds), hold instead of button mashing, controller remapping, aim assist, one-handed
  play (being built on work/acc-input).
- [ ] **Accessibility ideas** (2026-12-01; not started; no damage sliders, no game speed), in order:
  - subtitle size and background box
  - rarity as a word, a "level too high" marker
  - no blur at 0 % camera shake, a centre dot
  - mono audio
  - aim as a toggle (and other holds): built (work/acc-input, see In progress); aim is a toggle in the game already
  - hold instead of button mashing: built (work/acc-input)
  - captions for important sounds
  - flash reduction
  - colour-blind filter
  - larger menu text
  - controller remapping: built (work/acc-input)
  - menu narration
  - aim assist: built (work/acc-input)
  - one-handed play: auto-run, camera keys, layouts in features.md (work/acc-input)
- [ ] **Less heat: frame limiter timer wait, pause menu at 30 FPS** (2026-12-09, branch work/cpuheat): always on
  (2026-12-12 cputest: timer 60.01 fps, CPU in the wait 0.011 against 1.289 ms/frame; pause menu 30 fps, process CPU
  32-36 % against 51-57 %; switches removed). Check in game: frame pacing feels the same as before; the pause menu
  feels normal at 30.
- [ ] **Screen-space graphics**: contact shadows, reflections, global illumination and an "Ultra RT" preset (no
  "RTX" in the name); notes in docs/development.md, "Renderers". (2026-11-28)

- [ ] **Performance follow-ups** (2026-12-08, performance audit; numbers in docs/development.md, Performance):
  - **Queued next (the user, 2026-12-09), in this order:** (1) loadtimes bookkeeping off outside loads (our code,
    measure before / after); (2) job workers measured in a heavy scene; (3) a still picture behind the pause menu: built (work/pausestill, always on since 2026-12-12;
    stilltest PASS incl. a resolution change while paused, camera editor PASS); still to check in game: Restart from
    checkpoint and Quit from the pause menu with the still on, photo mode entered from the pause menu, alt-tab in the
    pause menu (cursortest), Options / Mod Settings and back, exclusive fullscreen; (4) measure NVIDIA's threaded optimization on / off (a player
    setting in the NVIDIA Control Panel; document the result, DS2Fix doesn't change it).
  - Done 2026-12-09 (docs/development.md, CPU per thread): (1) loadtimes' call timing only during loads (its cost was
    below the probe's noise); (2) 3 instead of 7 job workers measured in the meadow and the Samael fight: no win (the
    game thread takes the work over, tick +0.15-0.5 ms), cap left at 8; (4) NVIDIA threaded optimization not measured:
    no scriptable way to switch it on this machine. Open: a crowded fight / streaming while running for (2), if the
    dev toolkit ever spawns enemies.
  - The HUD hooks re-set some Flash values every frame while a part is hidden (`_visible` of the boss bar, potion
    slots, wrath menu, minimap, health; a string built per call). Throttle or skip when unchanged if the new `HUD`
    figure in the Perf line is above ~0.1 ms.
  - Measure what the FOV shadow cascade fix (camera moved back) and `[Graphics] DrawDistance` 3 cost: the same spot,
    each on and off, Perf line shadow ms and game tick.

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
- [ ] Blurry inventory model (#76): the doll's render target is a fixed 1024 x 1024 (read 2026-12-09; sharp at 1440p,
  stretched above). Find where the shared target (render manager `0x141EEC2C0` +0x210) is made, then size it with the
  resolution.
- [ ] Ash Town doors (#44): the arena fix covers it; edge cases (wave 2 trigger, DLC3_Rm05a legion) need a repro save.
- [ ] Space jump from beams on a French layout (#29): no layout path found; needs the reporter's bindings.
- [ ] Tri-Stone moss flicker (#77): z-fighting decal, needs the asset.
- [ ] Single reports needing a save or dump (#83, #85-#91, #95): Abyssal Gauntlets lost, Interdiction not on the wheel,
  "Other Campaigns" crash, Redemption with a middle-mouse binding on the horse, wrath potions with Black Death scythes,
  Judicator's Tomb lantern, Ivory Citadel portal device, Russian VO clipped, Steam Controller trackpads.

### F2 switches removed 2026-12-12 (the user's decision; behaviour always on)
- [x] **Camera editor without the pause menu** (2026-12-11, branch work/camedopen): from the Mod Settings page the
  menus close by their own Back (no Esc presses) and the pause menu that comes back is hidden. Run 3 (camedtest PASS): the
  Esc way 22 visible pause list frames; direct from the page, F2 over the page and F2 over the pause menu 0 visible
  (15 / 15 / 6 list draws), 0 Esc, the same end state as the Esc way (window, pause, input block, cursor). Then the user tries
  it. Confirmed by the user ("works fine", 2026-12-12); switch removed 2026-12-12.
- [x] **Appearance... without the pause menu** (2026-12-11, branch work/appearopen; approved by the user): the camera
  editor's direct closing, now shared (menu/menuclose.h), also for "Appearance...". Run 1 (camedtest with the Appearance
  hand-offs): the Esc way 23 visible pause list frames; direct from the page, F2 over the pause menu and F2 over the
  page 0 visible (15 / 6 / 13 list draws), 0 Esc, the page / list closed by their own Back, the inventory with the
  catalog open by itself, the same state as the Esc way apart from the window name's case (the game's own naming;
  the test now compares without case, not rerun); camera editor hand-offs unchanged (0 visible). Then the user
  tries it. Confirmed by the user ("works fine", 2026-12-12); switch removed 2026-12-12.
- [x] **Possessed names in red** (2026-12-09, user; branch work/itemtags): possessed weapons' names in every item list
  use the possessed red (0xff3f3f = the game's ItemEdgeRarityColors[5], the outline of the item on the ground) instead
  of the name table's cream gold (0xffe2a0, legendary 0xede27c). Kept by the user (2026-12-12); switch removed 2026-12-12, always on. Checked by agent
  in game (inventory header, sacrifice list header); the pickup popup keeps the game's colour. For the user: the look.
- [x] **Turn Death in the inventory** (2026-12-08, Reddit wish; branch work/dollrotate): drag with the left button
  on Death, or right stick left / right (`dollrotate.cpp`). Kept by the user (2026-12-12); switch removed 2026-12-12, always on. Check: open the inventory;
  log `DollRotate: inventory doll ...` once (note its values for the horns item); press on Death's chest and drag
  right / left: he turns with the pointer (across the picture = one turn), release stops; a press on an item tile, the
  scroll bar, the stats panel, a category button or a prompt works as before and never turns him; dragging from a
  tile across Death does nothing; with the item popup open no drag; right stick left / right turns him, up / down
  still moves the grid; close and reopen: he faces front. Direction: drag right should turn his front to the right
  (if it feels reversed, flip the sign in DragYaw / StickYaw). 2026-12-08: first test FAIL (no visible turn: the game's
  yaw is in degrees, DS2Fix added radians); fixed on work/dollrotate2 and checked by agent in game (drag right / left
  turns him, release holds, reopen faces front, refusals as before). Open for the user: the feel (speed, direction)
  and the right stick (the session can't drive a pad).
- [x] **Foundry third heartstone** (#38): `DS2Fix_foundrytest` on a Foundry save with Karn (recipe). Kept by the user (2026-12-12); switch removed 2026-12-12, always on.
- [x] **Hide Upgrade on a fully upgraded possessed weapon** (2026-12-09, user; built on work/uibatch 2026-12-10): a
  named weapon at its cap loses the greyed Upgrade row (taken out of the popup array before the list gets it, so the
  popup is one row shorter; appearancemenu's rows get the slot). renametest checks it (no Change Name, no greyed
  Upgrade, one row less, Cancel last; SHOT named-popup: the popup drawn with its two rows, regress 2026-12-10). Check in game: the popup of a
  named maxed weapon. Kept by the user (2026-12-12); switch removed 2026-12-12, always on.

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
