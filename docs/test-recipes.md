# Test recipes

One ready setup per in-game check: the flag files to put into the game folder before the launch, how to drive it with
`tools/session/` (see its README), and the log lines that mean it worked. Use the recipe as it is; a check that needs a
place and has no recipe here is SKIPPED with "recipe missing", not explored. Timebox: 3 minutes per check from
"in world". When a recipe turns out wrong, fix it here in the same change.

Writing the flag files (Git Bash, game folder in `$G`): `printf 'god=1\ngoto=Z1_OS_03/12956,-4499,13042\n' > "$G/DS2Fix_devtest"`.
`DS2Fix_devtest` lines run in order after `delay=<s>` seconds of gameplay (default 3), each logged as `Dev: ...`, then
`DevTest: RESULT PASS|FAIL`. Probe flag files (`DS2Fix_<name>test`) are deleted by the probe at launch. Settings for a
check: `set=<Section>/<Key>=<value>` lines (live, through the same path as F2 / Mod Settings, never written to
DS2Fix.ini; logged `Dev: set [Section] Key: <old> -> <new> (this session only, DS2Fix.ini unchanged)`).

The game runs in the background in every recipe (see docs/development.md "How background test sessions work"): it
opens behind the other windows, the probes and `tools/session/` drive it through DS2Fix, screenshots are its own
picture. Never bring it to the front; "the game window in front" in a probe's header means "or a test session".

Planning launches: after a new build the first launch is **Plain** (it catches a crash in default settings). Then
bundle: probes that only watch can share a launch with anything; at most one key-pressing probe per launch unless their
`delay=` keeps them apart (jumptest ~1 min, phototest ~1 min, aimpitchtest ~30 s, itemtexttest ~3 min); menu tests
(Mod Settings) and key-pressing probes never share a launch; checks at another place get their own launch.

Places used below (all from `src/devplaces_list.h` or a session's `Where:` line):

| Place | `goto=` | Why |
|---|---|---|
| Snowy meadow, first world | `Z1_OS_03/12956,-4499,13042` | open flat ground, no enemies: jumps, aiming, photo mode |
| Forge lava hall | `Z1_OS_08_BN/Z1_OS_08_BN_KillRegWaypoint_01` | lava in view on arrival (bloom) |
| Vulgrim, first world | `Z1_OS_RN_5B/-15637,-19585,12720`, then `pos=-15490,-19700,12680` | the goto is ~250 units from his spawn point (-15424,-19716,12683); the pos 68 (interact reach) |
| Samael's arena door | `Z4_LD_08/5,6900,3470` | in front of `Z4_LD_08_StartFight_Trig` (box around -5,5251,3517) |
| Root climbing wall (Kingdom of the Dead, Z2_LD room 3) | `Z2_LD_Rm03/12560,5380,-2880` | the room's floor, ~180 in front of the foot of the root wall `Z2_TRV_WC_Roots_A_03` / `_B_01` / `_B_02` (12570-12590, 5557-5602, -2880; `_A_05` higher up at 5790, -2446): a `_WC_` (wall climb) mesh from worlds.bin. Not walked yet |
| Ivory Citadel statue hatch | `Z3_LD_Rm02/Z3_LD_Rm02_StatueDownGrate_Waypoint` | on the hatch (25815,41827,1000) the statue drops through; target grate at Z3_LD_Rm08's entrance (29517,42141,983) |

## Plain launch (always first after a new build)

```
DS2Fix_devtest:  god=1
```
`python -I tools/session/start.py A`, wait 30 s in the world, `close.py`, `restore.py A`.
Expected: `Menu: ready, key F2`, `Dev: toolkit ready (...)`, `patches: N found, 0 missing`, `HUD: in world`,
`DevTest: RESULT PASS`; no `CRASH`, `NOT installed`, `NOT applied`, `Exception`. close.py: `DS2Fix: the game is closing`,
`DS2Fix: closed cleanly`, exitcheck `PASS`.

## Exit check

Every launch: `close.py` sends WM_CLOSE and runs `tools/exitcheck.ps1` on the log. Expected `PASS` (the last run has
`DS2Fix: the game is closing`, then `DS2Fix: closed cleanly`, no crash after). Never kill the game for a test unless
it hangs (then say so: the exit wasn't checked).

## Jump camera (jumptest)

```
DS2Fix_devtest:   god=1
                  give=weapons/weapon_hammer_hell_maul
                  goto=Z1_OS_03/12956,-4499,13042
DS2Fix_jumptest:  weaponkey=0x2
                  delay=40
```
The slam round needs a **heavy** secondary weapon equipped. If the save's secondary isn't a hammer / axe: in the 40 s of
`delay`, `do.py "key:o; wait:2; pclick:456,234"`, highlight the hammer with the arrow keys (mouse hover doesn't update
the panel), Space, Equip, Esc out. Expected: `Dev: gave 1 x weapons/weapon_hammer_hell_maul` (if it says "not an item
class", fix the class here), `JumpTest: keys (VK): ... secondary 0x2 ...`, per round lines, SHOT lines (the watcher
takes them: `<tag>_jump_r<round>_<nn>`), `JumpTest: RESULT PASS 7 of 7 rounds passed`. A round dropped for a menu logs
`JumpTest: paused` and reruns.

## Jump camera measurements (jumpcamtest)

```
DS2Fix_devtest:      god=1
                     goto=Z1_OS_03/12956,-4499,13042
DS2Fix_jumpcamtest:  delay=3
                     weaponkey=0x2
                     rounds=2
```
~6 min after the goto: 8 cases (stand, run, double, aircombo, slam, dodge, airdodge, fall) x off / hold / hold+skip
shake, Death put back with pos= before each. Rows in `DS2Fix_jumpcam.csv` (restore moves it into the work dir), then
`python -I tools/jumpcam.py <csv> <out.md>`. The watcher's SHOT screenshots lag 1-2 s behind the cues: use the CSV for
timing. The fall case starts with a teleport 600 up, which the hold reads as a jump (not a real ledge fall). Dev
`sw=jumphold=0|1`, `sw=landshake=0|1` flip the two F2 switches.

## Black bars (barstest)

```
DS2Fix_devtest:   god=1
DS2Fix_barstest:  lockon=0
```
Anywhere in gameplay; presses nothing (`lockon=1` needs an enemy in reach and holds the lock-on key). Expected:
`BarsTest: SHOT bars_cutscene_forced_game`, `..._hidden`, `bars_lockon_forced_game`, `..._hidden` (screenshots: bars in,
then none), `BarsTest: RESULT PASS 2 part(s) passed, 0 failed`. Can share a launch with a key-pressing probe.

## Photo mode (phototest)

```
DS2Fix_devtest:    god=1
                   gear=deathgrip
                   gear=voidwalker
                   goto=Z1_OS_03/12956,-4499,13042
DS2Fix_phototest:  gear=deathgrip,voidwalker
                   delay=20
```
Not `gear=all`: it can open an item popup (Interdiction) that halts the dev queue until Space is pressed. Expected:
`Dev: gave 1 x gear_ghosthook/death_ghosthook`, `... gear_voidwalker/death_voidwalker`, `PhotoTest: SHOT
photo_<gear>_shown|hidden|effects_only|back` for both gears, `PhotoTest: RESULT PASS entered from the pause menu,
frozen picture still, focus loss kept it, ...`. Look at the shots: `hidden` has no Death and no gear effect,
`effects_only` shows the effect without Death.

## Aim pitch (aimpitchtest)

```
DS2Fix_devtest:       god=1
                      gear=redemption
                      goto=Z1_OS_03/12956,-4499,13042
DS2Fix_aimpitchtest:  delay=20
```
Other gear: `gear=deathgrip` or `gear=voidwalker` instead (one aim per launch). Expected: `AimPitchTest: SHOT
aimpitch_start|top|fire1|fire2|bottom`, `AimPitchTest: RESULT PASS aim higher on: top pitch 170.0 (+80.0 from level;
limit used 170, ...)`. `off` in the flag file gives the game's limits to compare (`top pitch 125` or so).

## Item text (itemtexttest)

```
DS2Fix_devtest:       god=1
DS2Fix_itemtexttest:  delay=5
```
Opens the character menu itself; nothing else may press keys meanwhile. Expected: `ItemTextTest: SHOT ...` lines,
`ItemTextTest: RESULT PASS - 126 item panels (21 with DS2Fix help), 33 skills, skill scroll (... end reached, drag ok)`
(counts depend on the save). FAIL lines name the item and the field.

## Title and Start in your last save (titletest)

```
DS2Fix_devtest:    god=1          (arms the save guard before the title: the Continue autosave goes to a temp folder)
DS2Fix_titletest:  (empty)        or: skip=1   (Start in your last save, this run only; settle=<s> to compare)
```
`python -I tools/session/start.py B --menu` (start.py must not tap: the probe presses the keys), then
`python -I tools/session/waitfor.py "TitleTest: RESULT" 300`. Expected (plain): `TitleTest: RESULT PASS | launch->press-
any-key 5.3 s, key->save list 0.37 s, load asked->main menu 4.4 s, main menu->gameplay 1.8 s ...`; (skip=1):
`TitleTest: RESULT PASS | skip title (in gameplay, settle 1.00 s) | launch->press-any-key ...`. Startup timings include
the press-any-key wait. One variant per launch.

## Minimap markers on wide screens (minimaptest)

```
DS2Fix_devtest:      god=1
                     goto=Z1_OS_03/12956,-4499,13042
DS2Fix_minimaptest:  delay=20
                     sizes=2560x1080,3840x1080,1920x1200
```
The test monitor is 16:9, so ultrawide is simulated: the probe changes the game's resolution live through the options
screen's own call (never saved to options.dopt; `[Borderless]` on, the default, scales a 3840x1080 picture to fit the
monitor with bars) at each size, then goes back to the start size. To start at another size instead, add
`res=2560x1080` to the flag file (read at launch). The place: open ground in the first world; any place with the
minimap works. A marker on the minimap's edge is guaranteed: unless the save has a waypoint, the probe places DS2Fix's
waypoint 30000 units east of Death (on the ring, pointing the way) and clears it at the end; the save's own quest
markers (gold, at the ring when far) are measured too. Presses no keys; can share a launch with watching probes, not
with menu tests. Expected: `Minimap: installed ...`, `MinimapTest: waypoint placed ...`, per size `MinimapTest: live
change to WxH asked for`, `now at WxH`, `Minimap: 2560x1080: markers placed on the minimap (... wider than 16:9)`,
two phase lines per phase (`game`: fix off, `fixed`: on) with the clip circle, the ring's offset in stage units and
`N marker draws, K outside`, `SHOT minimap_<W>x<H>_<game|fixed>` (the watcher's screenshots: at 2560x1080 / 3840x1080
the `game` shots show the gold markers / red waypoint off to the right of the minimap, the `fixed` shots on its ring),
and `MinimapTest: RESULT PASS ... 2560x1440 fixed: unchanged (the game's own placement); 2560x1080 fixed: on the
minimap; ...`. At the start size (16:9) the `fixed` phase must report 0 draws with DS2Fix's placement. After a live
change the game keeps its minimap values from the start size (it doesn't redo the minimap's init), so at 1920x1200 its
own `game` phase is wrong (`the game's own values were kept from another size`) and the fix places the markers for
16:10 (`Minimap: 1920x1200: markers placed ... (made for the size the game started at ...)`); the probe checks those
are exactly the game's values for 16:10 started fresh (`1920x1200 fixed: the game's placement for this size started
fresh ...`). To see 16:10 with nothing changed at all, start there: `res=1920x1200` and `sizes=none`. ~45 s in all.
Known oddity (session 2026-12-06, 9058b51): at 2560x1080 and 3840x1080 the black bars under the picture are not
cleared; the screenshots show garbage there (red noise and a second copy of the minimap at 2560x1080, a white blob and
orange orbs at 3840x1080), in the `game` and `fixed` phases alike. Not a marker failure; note it, don't FAIL on it.

## Mod Settings layout (modmenutest)

```
DS2Fix_devtest:    god=1
DS2Fix_pausetest:  normal         (turns the test mode on; never "modsettings" at launch: the title menu would
                                   preselect Mod Settings and start.py's Space taps would open it and flip rows)
```
No key-pressing probe in this launch. `start.py C --menu`, then
`powershell -ExecutionPolicy Bypass -File tools/modmenutest.ps1 -Attach -Title -Label C` (title section, ends on the
title menu), `python -I tools/session/ingame.py`, then `tools/modmenutest.ps1 -Attach -Label C` (pause section; it
writes `modsettings` into the flag file for its section and puts `normal` back). Expected per tab: `ModMenuTest: tab
k/N ... layout ok`, `ModMenuTest: N of N settings have a row`, `ModMenuTest: READY to toggle ...`, `Mod Settings: page
closed`; the script prints PASS/FAIL and writes build\modmenutest\report.txt. It toggles one ini value and checks the
file is byte-for-byte back (restore.py checks again).

## Collectibles legend on the Z4 overworld map (collecttest)

```
DS2Fix_devtest:       god=1
                      goto=Z4_LD_08
DS2Fix_collecttest:   delay=30
```
The probe opens the map itself (the Chronicle key; clicks the map tab when the menu opens on another page), logs the
dungeon map, presses Space for the overworld (Z4_OS), glides to a dungeon group and checks the panel. By hand instead:
`do.py "key:o; wait:2; pclick:640,234; wait:2; shot:D_map; key:space; wait:2.5; shot:D_map_z4os"` (O opens the game
menu on its last page; the map tab is the 4th icon; Space toggles dungeon / overworld; Tab shows quests). Expected:
`Collectibles: map Z4_LD floor 1: 12 icons drawn ...`, `WorldMap: opened`, `WorldMap: legend waypoint row added ...`,
`Collectibles: legend 6 rows`, `Collectibles: map Z4_OS floor 1: 0 icons drawn (0 in view), 3 dungeon groups`,
`Collectibles: panel for dungeon map Z4_LD: Book of the Dead pages 0 / 4;...`, `CollectTest: SHOT dungeon_panel`,
`CollectTest: RESULT PASS`.

## Samael's intro: scene skip (cutscenetest) and the boss name (enemyinfotest)

```
DS2Fix_devtest:        delay=3
                       god=1
                       level=30
                       goto=Z4_LD_08/5,6900,3470
                       flag=Z4_LD/Z4_LD_08_BossFightStarted=False
                       pos=5,6900,3470
                       walk=5,5608,3460/3
DS2Fix_cutscenetest:   scenes=1
DS2Fix_enemyinfotest:  delay=5
                       wait=300
```
The flag is cleared **after** arriving (the level load sets it True again); the walk enters the trigger box and the
intro `Intro_Cine` starts. No `gear=all` (its popup halts the queue). The F2 menu must be closed before the skip (the
probe closes it). Expected: `Dev: flag Z4_LD/Z4_LD_08_BossFightStarted: True -> False`, `CutsceneSkip: scene Intro_Cine
started (12.0 s, no skip in the game); skippable from 5.3 s`, `CutsceneSkip: skip (key) held until 5.3 s`,
`CutsceneSkip: skipped Intro_Cine at 5.3 of 12.0 s (key) ...`, `CutsceneSkip: CinematicModule Intro_Cine got a normal
finish -> onCinematicComplete (output 1)`, `CutsceneTest: RESULT PASS 1 of 1 scenes skipped with their end events`;
Death free at `Z4_Boss_DeathStart_Present` (a `Where:` line). Then the fight: `EnemyInfo: boss name at the top`,
`EnemyInfoTest: SHOT boss_name` (the name "Samael" at the top, in the reticle's style), `EnemyInfoTest: RESULT PASS`.
To repeat the intro in the same launch: F2 > Dev command `flag=Z4_LD/Z4_LD_08_BossFightStarted=False`, then
`pos=5,6900,3470`, `walk=5,5608,3460/3` (dev.py). In a save past Samael the intro plays but no fight follows (session
2026-12-02): use `boss=samael/skip` (below) for the boss name. Not yet seen in a session: the boss bar and name after a skipped
intro (run34 closed right after the skip); the first run confirms and updates this line.

## Boss name at any boss (boss=)

`boss=<name>[/skip]` starts a boss fight the way its level script does (`boss=list` lists them: guardian, gharn,
archon, samael, absalom, ...) and finishes at `Dev: ... boss registered: <name>`. Merged (test/v05). `boss=samael/skip`
worked in session 2026-12-02; `boss=gharn/skip` did not ("trigger Z1_MD1_RM09_ENC01_TRG not in world now", no boss). Recipe:
```
DS2Fix_devtest:        god=1
                       set=HUD/BossName=Top
                       boss=gharn/skip
DS2Fix_enemyinfotest:  wait=300
```
Expected: `Dev: set [HUD] BossName: ... -> Top (this session only, DS2Fix.ini unchanged)`, `Dev: boss registered:
Gharn ...`, `EnemyInfoTest: SHOT boss_name`, `EnemyInfoTest: RESULT PASS`. The probe switches BossName itself (Game,
then Top); the `set=` line is what a check without the probe uses (`set=HUD/BossName=Game` must show no name).

## Bloom at the Forge lava (graphics, set=)

```
DS2Fix_devtest:  god=1
                 goto=Z1_OS_08_BN/Z1_OS_08_BN_KillRegWaypoint_01
                 wait=4
                 set=PostFX/Bloom=1
                 wait=6
                 set=PostFX/Bloom=3
                 wait=6
                 set=PostFX/Bloom=0
                 wait=6
                 set=PostFX/Bloom
```
Right after start.py: `python -I tools/session/do.py "waitlog:Bloom: .* -> 1\.00; wait:2; shot:C_bloom1;
waitlog:Bloom: .* -> 3\.00; wait:2; shot:C_bloom3; waitlog:Bloom: .* -> 0\.00; wait:2; shot:C_bloom0"`. The lava
falls are in view on arrival (`Where: world Z1_OS_08_BN (map Z1_08) at 36163,10116,11905`). Expected: the three
`Dev: set [PostFX] Bloom: <old> -> <new> (this session only, DS2Fix.ini unchanged)` lines, `PostFX: bloom above 1x
through the soft limit (x2.00 extra, game scale 1.000) ...` once at 3, and the last line reading the value back. In the
shots: at 3 a stronger glow in the dark around the falls while the lava itself keeps its yellow / orange (no white
blob or cream haze on the near left fall); at 0 no glow. Other graphics
settings the same way (`set=PostFX/Sharpen=...`); the full sweep is `tools/gfxtest.ps1`.

## Vulgrim's shop (shoptest)

The probe opens Vulgrim's shop itself, anywhere (the test save's meadow is fine): the game's own Shop path without
the conversation (`ShopTest: direct open: showMerchant(...) called`), his real stock. No travel, no recipe:

```
DS2Fix_devtest:   god=1
DS2Fix_shoptest:  (empty: buys the Legacy Artifact and a Gilded Box)
```

Through Vulgrim in the world instead (`go=1` travels there itself; `open=0` waits for Death to be put next to a
merchant):

```
DS2Fix_devtest:   god=1
                  goto=Z1_OS_RN_5B/-15637,-19585,12720
                  pos=-15490,-19700,12680
DS2Fix_shoptest:  open=0
```
The `pos=` matters: the interact reaches only ~70 units, and the goto spot is ~250 from him ("interact did nothing",
sessions 2026-12-06 / 10, with Vulgrim there). Other spots (see `src/shoptest.h`): `Z1_OS_06/18694,764,13090`,
`Z2_OS_Cave/-18297,-7108,2950`, `Z3_AO_01/2671,-42671,-700` (each also needs Death moved next to him). Not
`fasttravel=Z1_OS_05_Vulgrim_Icon_01`: it arrives at Z1_OS_05's Start, far from him. The probe interacts and picks Shop
itself: within 700 of a spot it logs `ShopTest: Death N units from a merchant spot (<spawn point>): interact used`
every 3 s until the conversation opens. Expected: `ShopTest: SHOT shop_fixed`, `ShopTest: SHOT shop_rolled`,
`ShopTest: RESULT PASS`.

Variants (flag file lines): `buy=0` opens the shop and leaves it to `do.py` (pad: `DS2Fix_padtest` at launch, then
`ptap:rb` ...); `trace=1` logs the movie's calls; `keys=1` is the regression launch's shop keys check (opens the shop
directly, see docs/regression.md). Read what the shop shows mid-session: `dev.py "movieget=merchantmenu|_root.g_Mode"`
and `"movieget=merchantmenu|_root.m_PageMC.m_Merchant.m_Inventory.selectedCategory"`. Tri-Stone's trainer (same
movie): `goto=Z1_Twn_Rm02/3130,-14944,14085` (Thane; the test save shows his "no moves" message at once).

## Cut weapons in chests (cutweaponstest)

```
DS2Fix_devtest:        god=1
DS2Fix_cutweaponstest: delay=5; equipat=30
DS2Fix_itemtexttest:   delay=25; tabs=SecondaryWeapon; shots=42; skills=0; hold=1
```
Anywhere in the world (no chest needed: the probe rolls the loaded chest table as dropLoot does). The probe sets the
option itself for each step (the ini value comes back at the end). Expected: `CutWeaponsTest: off: ... 0 cut
weapons`, five `share:` lines near 33 % (axe, claws) / 25 % (Noss), `not a chest: ... 0 looked at`, `chest (forced)`
with all five out, five `gave <label>: '<name>' (...), rarity 0-3`, the `gift text` lines, then per weapon `equip ...`
and `SHOT cut_<n>_idle / _swing1 / _swing2` (the secondary attack, right mouse by default), `RESULT PASS`.
itemtexttest (opens the menu between the rolls and the equip part; gameplay time stops while it is open) logs every
secondary weapon panel's rows and takes a SHOT of each: the cut ones are the names the `gave` lines list.

## Sacrifice carry-over and the question before a legendary (sacrificetest)

```
DS2Fix_devtest:        god=1
DS2Fix_sacrificetest:  (empty)
```
Needs a save with a possessed weapon and a legendary (special ability weapon) in the inventory. The probe runs once
in gameplay, in one frame, and changes nothing. Expected: `SacrificeTest: sacrifice question for <class>: "This is a
legendary item: ..."`, `ok   a legendary gets the sacrifice question`, `ok   possessed weapons keep the game's own
question`, `ok   <ability>: the weapon's special abilities come after its stats`, `SacrificeTest: RESULT PASS`
(SKIP names what the save lacks). After a real carry-over and a level-up: the possessed weapon's panel lists the
ability last, the next feed's "The following attributes will increase" has no `INVALID ID` row (log `Sacrifice:
level-up preview: 1 entry without an attribute left out`).
The popup itself (by hand, after the probe): inventory, possessed weapon, Upgrade, highlight the legendary, Sacrifice
(`shot:` it), then **Cancel** (Down, then Space; Backspace does nothing there) so nothing is sacrificed. Expected: the game's sacrifice popup with DS2Fix's
text and the game's title and Yes / No, fitted (no text under the buttons); log `Sacrifice: the game's sacrifice
question: '<title>' / '<game text>'`, `Sacrifice: <class> is a legendary: the game's sacrifice question is asked`,
`Native menu: popup text '$UI.FeedItem.Confirmation' -> '...'`, `Native menu: confirmation fitted (...)`. A possessed
weapon in the same list keeps the game's own text (no `popup text` line). F2 Dev > Testing "Sacrifice: ask before a
legendary" off: Sacrifice on the legendary goes through at once (vanilla), so only test that with a throwaway item.

## Weapon renaming (renametest)

```
DS2Fix_devtest:     god=1
DS2Fix_renametest:  delay=5
```
Needs a save with a possessed weapon in the inventory (a maxed one is used if there is one; otherwise the first one is
set to its cap for the check and put back). Presses keys (its own launch, no menu tests alongside). The probe opens
the Character Menu with the Chronicle Menu key, the Inventory tab and the weapon's category, presses Accept on the
weapon, clicks Change Name, types "rename probe" (real key presses), Backspace, Enter; then a mouse click on the bottom
bar's Cancel on a second edit, then 40 x 'w' committed (as many as fit the header's room; the header must show them all, `RenameTest: long name
committed: N characters, header textWidth W, room R`) and an empty name committed with a click on the bar's Accept. While the editor is open the bar must show only
Accept (Enter) / Cancel (Esc) / the note (`RenameTest: bar while editing: ...`), and after each close the game's prompts
exactly as before (`the game's prompts are back after ...`). Each SHOT state is held 1.2 s. Screenshots at `RenameTest: SHOT popup / editor / typed / renamed / long / cleared`.
Expected: `Rename: item popup: Change Name shown`, `Rename: editor open for ...`, `Rename: weapon named "rename prob"`,
`Rename: editor closed (Esc), name unchanged`, `Rename: weapon name cleared`, every `RenameTest:   ok`, then
`RenameTest: RESULT PASS <container> <index>`; the weapon's name and level are put back, nothing is saved (the dev
toolkit's save guard is on from `god=1`). Read the screenshots: the popup's row reads "Change Name" (the game's text
or English), the typed text with the caret sits in the item header's font, the long name ends before "Level:" with no letter cut.
FAIL lists the checks that failed; SKIP: no possessed weapon.

## Carried-over abilities in combat (sacrificetest fight=)

```
DS2Fix_devtest:        god=1
                       boss=gharn/skip
DS2Fix_sacrificetest:  fight=60
```
Needs a save with a possessed weapon equipped; if it has no special ability, the probe copies one from the inventory
onto it for the fight (Defile first) and takes it off at the end (restore.py puts the saves back anyway). After the
normal check it turns god mode on and taps the primary attack key every 0.3 s for 60 s; Death must be next to an
enemy (the boss fight above, or an arena). Expected: `Sacrifice: watching <ability> ...`, `Sacrifice: hit #1 by
Death (HitInfo flags ...)` (a crit shows `critical`), `Sacrifice: <ability> fired: <enhancement> applied ...` or
`Sacrifice: <ability> script ran: onHitVictim`, the per-minute line, then `SacrificeTest: FIGHT RESULT PASS fired:
<ability> (N hits, C crits)`. SKIP: no possessed weapon equipped / no hit landed. FAIL lists what never fired; also
look for `- not working?` warnings.

## Lift camera (lifttest) and the elevator rail camera

Both need a save that has reached the Kingdom of the Dead's dungeons (Z2_MD3 for the lift, Z2_MD2 for the chain
elevator); the goto travels there. The settings from the report: `set=` lines below (session only).
```
DS2Fix_devtest:   god=1
                  set=Camera/Height=28
                  set=Camera/Side=16
                  goto=Z2_MD3_Rm10/Z2_MD3_Rm10_Elevator_WP_Low
DS2Fix_lifttest:  delay=20
                  rides=2
```
How the Z2_MD3 room 10 lift runs (its level script `Z2_MD3_Rm10_Elevator_VSM`, worlds.bin): two **crystal switches
on the platform that Death hits with a weapon** (`onhitscriptmodule`), not the round pressure switches
(`Z2_MD3_Rm10_PressureSwitch_01x` / `02x` at the middle floor only lower spikes; session 2026-12-02 stood on one and
pressed E for 40 s: nothing). `Z2_MD3_Rm10_Switch_Two` (the numeral II crystal, placed at 10976, -33760, -2548: ~230
north-west of the Low waypoint 11136, -33920, -2560) sends the lift to the top floor (z -1152); `Z2_MD3_Rm10_Switch_One`
(numeral I, 11296, -34080, -2548: ~230 south-east) sends it back to the bottom. Both ride with the platform. Save
needs: the room's corruption cleared (flag `Z2_MD3/Z2_MD3_Rm10_Corruption_Removed` True; without it switch II only
goes to the middle floor, which is still a ride) and the lift at the bottom on arrival (flags
`Z2_MD3_Rm10_Elevator_F1` True / `_F2` False; if it sits at the top, use `goto=Z2_MD3_Rm10/Z2_MD3_Rm10_Elevator_WP_High`
and switch I). Works without steering (2026-12-12): `dev.py "pos=11033,-33817,-2556" "face=10976,-33760,-2548"` (80
units from crystal II, facing it), then `do.py "click:lmb; wait:0.4; click:lmb"`: the lift rode up; at the top
`pos=11239,-34023,-1145` + `face=11296,-34080,-1140` and the same attack rode it down. Older notes: ride 1: turn toward crystal II (look at the arrival shot; `do.py "move:<dx>,0"`), walk up to it
(`do.py "hold:w,400"`) and attack (`do.py "click:lmb; wait:0.4; click:lmb"`); stand still for the ride. Ride 2 (down
with switch I): jump once mid-ride (`do.py "key:space"`). The shortcut `dev.py "event=Z2_MD3_Rm10_Switch_Two/onHit"`
does NOT work (session 2026-12-06: `Dev: executeEvent(Z2_MD3_Rm10_Switch_Two, onHit) -> false`), and `pos=` next to
the crystal plus attacks in the facing or a held direction did not hit it: Death has to be turned toward the crystal
and walked into reach by hand (a tester, or an agent allowed to steer), or the toolkit needs a command that hits /
fires an `onhitscriptmodule` switch; without either, SKIP the lift. That session's save had the right state on
arrival (flags read: `Z2_MD3_Rm10_Corruption_Removed` True, `Z2_MD3_Rm10_Elevator_F1` True, `_F2` False). Expected: `Camera: moving platform ride: Death stands on a ...
moving up|down`, `LiftTest: ride 1 ended ...`, on ride 2 `Camera: jump on a moving lift: the jump camera hold is left
out`, then `Camera: moving platform ride ended (...)` and `LiftTest: RESULT PASS` (camera-to-Death height within 6
units; the jump ride may read FAIL in the probe's sample: what counts there is the log line and that the camera stays
with Death in the shots). Off comparison: dev `sw=liftride=0` / `sw=liftjump=0`, ride again: the camera drifts (needs the game's Camera Autocenter off) / stays high on a jump.
Session 2026-12-02: the Low waypoint is on the platform (confirmed); the switches above are from the level data, not
ridden yet.

Chain elevator (rail camera, `TrackCameraState`) in the same session or its own launch:
```
DS2Fix_devtest:   god=1
                  set=Camera/Height=28
                  goto=Z2_MD2_Rm03/Z2_MD2_Rm03_Elevator_Wpt_Level_01
```
Ride it with its switch (`Z2_MD2_Rm03_Elevator_PlayerOnSwitch`). Expected: `Camera: camera state TrackCameraState (rail
camera: height/side offset eased out)`, then `Camera: camera state PlatformCameraState (free camera again)`; shots
during the ride frame the lift as the game does (no view pushed up). F2 Dev > Testing "Rail cameras: no height/side
offset" off for comparison (the view sits 28 higher, looking over the scene).

## Redemption on Despair (horsetest aim=1)

```
DS2Fix_devtest:    god=1
                   gear=redemption
                   goto=Z1_OS_03/12956,-4499,13042
DS2Fix_horsetest:  delay=20
                   aim=1
                   shots=4
```
Meadow: open ground where Despair can be summoned. `gear=redemption` can open an item popup that halts the dev queue
until Space (session 2026-12-02). The probe summons Despair (the Mount key), rolls the wheel (gear
must stay Redemption), fires 4 normal + 4 one-frame clicks, then aims (aim key held 0.4 s) and fires 4 with the game's
aim camera and 4 with DS2Fix's, then ends aim mode (checked) and gets off: the mount key only while the riding flag is
set (up to 3 tries), the flag must stay off 1.5 s, then one jump must lift Death (`HorseTest: jump after getting off:
Death rose N (on foot)`). It presses keys, so nothing else may press keys meanwhile (~45 s). Session 2026-12-02 read
"Death stayed on Despair" from a jumptest in the same launch: the log shows he did get off (`GearScroll: off the
horse`, landing 46 below the saddle), then no jump of that jumptest lifted him and its roll round put him back on
Despair ("Mounted - Normal"). Keep jumptest in another launch until the new jump line shows on-foot jumps work.
Expected: `GearScroll: riding Despair, ...`, `HorseTest: after wheel ... -> ok` x4, `Camera: riding Despair: the aim
camera is the game's own (distance .., side 38 ...)` (side near 38 = over the shoulder), `HorseTest: aim round 1 (the
game's aim camera): aim camera running, side ..`, `HorseTest: aim round 2 (DS2Fix's aim camera): ... side 0 ...`,
`HorseTest: SHOT horse_aim_game`, `..._game_fired`, `horse_aim_ds2fix`, `..._ds2fix_fired` (the watcher takes them),
`HorseTest: RESULT PASS wheel checks 4/4 ok, normal clicks 4/4 shots, ..., aiming: 4/4 shots with the game's aim
camera, 4/4 with DS2Fix's ..., off the horse (riding flag off, a jump works)` (`STILL RIDING` = FAIL: get off by
hand with the mount key before the next check). The ammo counts a shot even when it goes into Despair, so look at the `*_fired` shots:
with the game's aim camera the reticle sits right of Death and the shots fly off; with DS2Fix's the reticle sits on
Death / Despair's head. Report both pictures (the cause is not proven by the count alone).

## Arena fight after its last wave (arenatest done=1)

A fight spawned by a `SpawnMonsterEventModule`, with Death standing in it until every wave is out. Best: a save made
right before an arena fight (or the DLC cave rooms `Cave_Rm07`, `goto=Cave_Rm07/56174,-18952,-2850`, if that
save hasn't done them). Without one, the Forge Lands construct fight, re-armed:
```
DS2Fix_devtest:    god=1
                   goto=Z1_OS_06_01/Z1_OS_06_01_Enc01_Home_Wpt
DS2Fix_arenatest:  done=1
                   wait=600
```
Only the one goto (confirmed session 2026-12-06, `RESULT PASS`): on arrival the stalker fight there is already live
(`Arena: encounter ...: 1 enemies alive, 0 spawn points (1 seen), area around (17494, 1997, 13248) radius 1000, Death
inside`) and the probe starts at once. Don't add the old re-arm lines (`flag=z1os0801/gatecombatdone=False`, a goto to
`Z1_OS_06_01_Respawn_Wpt_02` and back): the second goto unloads the encounter while the probe holds its enemy, which
ends in `RESULT SKIP the enemy left the fight's list during the hold`. Use them only in a save where nothing spawns on
arrival, and then let the probe's RESULT come before any further goto. Stand still (god mode) so the
fight doesn't end first. Expected: `Arena: encounter 0x...: N enemies alive, M spawn points (M seen), ...`,
`Arena: encounter 0x...: spawning done (the game emptied its spawn point list); the area stays the M spawn points
seen (radius ...)`, `ArenaTest: fight's spawn points: 0 in the game's list, M kept by DS2Fix`, `ArenaTest: fight area
around ... (0 spawn points in the game's list, M kept); holding the enemy at ...`, `Arena: enemy from spawn point ...
stuck: outside the fight's area ...; brought it back ...`, `ArenaTest: RESULT PASS enemy at ...: still on the fight's
list, inside the area ...`. Several launches may be
needed: the fight's gates close once (autosave guard: the dev toolkit's save guard is on from its first command).
## Climbing at 60 and 144+ FPS (climbtest; #32 vine walls, #33)

```
DS2Fix_devtest:    god=1
                   goto=Z2_LD_Rm03/12560,5380,-2880
DS2Fix_climbtest:  fps=60,144,240,0
                   wait=600
```
No flags or gear needed; any save that has reached the Kingdom of the Dead (the goto travels there). The old spot
(`Z3_LD_Rm06/29671,45837,1258`, the "Sycophant climb") was a stone floor under an arch with no wall in reach
(session 2026-12-02): don't use it. The place is the floor of Z2_LD room 3 in front of a root wall (`_WC_` = wall
climb meshes in worlds.bin, the vine-like walls of #32): the roots start at floor height (-2880) at y ~5560 and rise
toward +y, so the wall faces the room's Start (12480, 4896). **2026-12-12: the spot is wrong**: (12560, 5380) and
(12575, 5200) are over a kill pit (Death falls to z -3253 at y 5260-5470 and respawns at the entrance, 13751, 4896);
dropped at (12575, 5610, -2700) he lands on a floor at (12514, 5767, -2877) facing a stone pillar, no climb. Find
the wall's real face (worlds.bin bounds) before the next run. Get on it: look at the arrival shot, turn toward the roots
(`do.py "mmove:..."`), then `do.py "hold:W:800; key:space"` (jump into the wall). Not walked yet: the first run
confirms the spot (or notes a better one here). Other root walls from the same data: Z2_LD_Rm07 (`z2_ld_rm07_wc_axx`,
4992, 4896, -2240), Z2_OS_RN03b (`Z2_TRV_WC_Roots_B_01`, -6529, -2017, 1492; overworld), Z1_MD2_Rm08 (the
Drenchfort, `Z1_Trav_WC_SPC_Root_A_01`, -10812, -30452, 14864: 700 above that room's Start). A save standing at a
reported vine wall works the same without `goto=`. The probe
starts once Death has hung on the wall for 1 s, then holds Forward / Back for 2 s each per cap and the last cap once
more with the fix off. Expected: `ClimbTest: Death is climbing; keys ...`, one `ClimbTest: cap <n> fps: <speed>
units/s climbing ...; move refused as stuck in 0 updates` line per cap, the vanilla phase with `refused` > 0 at 240 /
uncapped, `ClimbTest: RESULT PASS climb speed is the same at every cap (fix on): ...; ... (the vanilla check blocks
it: the fix is what helps)`. By hand: F2 Dev > Testing "Climb: stuck check per time" off at 144+ FPS: one step, then
Death hangs still (the bug); on: he climbs. Once more with Caps Lock held (the players' workaround) to compare.

## Ivory Citadel statue flight at 60 and 144+ FPS (portaltest; #34)

```
DS2Fix_devtest:     god=1
                    gear=voidwalker
                    gear=soulsplitter
                    flag=Z3_LD/Z3_LD_Rm02_Intro_Cine_Played=True
                    flag=Z3_LD/Z3_LD_Rm02_Initial_Enc_Complete=True
                    flag=Z3_LD/Z3_LD_Rm02_Statue_Puzzle_Completed=False
                    goto=Z3_LD_Rm02/Z3_LD_Rm02_StatueDownGrate_Waypoint
DS2Fix_portaltest:  count=1
                    wait=1800
```
By hand (the probe only watches): with the Voidwalker below the hatch make the two portals charged (hold the fire
button until it releases): one on the floor under the hatch, one on the wall facing the grate; go up, stand on the
hatch (`Z3_LD_Rm02_SplitterTriggerRegion`), split with Soul Splitter, put the two souls on the pressure plates
(`Z3_LD_Rm02_Switch_PressurePlate_01` at 26155,42211,1146 and `_02` at 25498,41130,996). The hatch opens, the statue
drops into the floor portal and flies out of the wall portal to the grate (Z3_LD_Rm08 entrance, 29517,42141). A save
from before the puzzle is safer than the flags (the room's other state is not set by them). Run it once at 60 FPS
(`fps=60` in the probe file, or `[FrameLimiter] MaxFps = 60`) and once at 144+ (`fps=144` / `fps=0`), and at 144+
once more with F2 Dev > Testing "Move: stuck check per time" off. Expected per flight: `PortalTest: flight 1 starts:
... push-out <n> units/s ... near the Ivory Citadel grate`, `PortalTest: through the portal after ...`, one `+<t> s:
<d> units from the exit (<v> u/s this second) ... stuck counter <n>, blocked <yes|no>` line a second, `PortalTest:
flight 1 ended (...)`, `PortalTest: flight 1 reached|stopped short of the Ivory Citadel grate (closest <d> units)`,
then `PortalTest: RESULT PASS|FAIL`. Compare distance per second, the stuck counter and `blocked` between 60 and
144+: a counter above 10 / `blocked yes` only at 144+ points at the move check; same speeds but a shorter flight
point at the fall physics. Any other portal flight (Death through charged portals anywhere) is measured too (`RESULT
SKIP ... none near the grate` with the numbers).
## Deathgrip swing points at low and changing frame rates (swingtest)

```
DS2Fix_devtest:    god=1
                   gear=deathgrip
                   goto=Z2_OS_RN02a/-8608,21430,1490
DS2Fix_swingtest:  delay=20
                   place=-8608,21430,1490
                   face=-8608,25408,1728
                   nubs=-8608,21824,1728;-8608,22336,1728;-8608,22848,1728;-8608,23872,1728;-8608,24384,1728;-8608,24896,1728;-8608,25408,1728
                   caps=60,20,alt
                   runs=4
                   runtime=7
                   click=0.4
                   mash=1
                   forward=both
                   camera=1
```
The ledge before the Kingdom of the Dead ceiling hook chain (seven `z2_trv_gh_nub_c` along +y at z 1728, 512 apart, a
1024 gap after the third). Self-driving, ~3.5 min: per cap two tries pressing only the gear button and two holding
Forward; `camera=1` turns the camera along the chain first (`camoff=40` puts it 40 degrees off: Death then jumps 40
degrees sideways and misses, at every cap). Expected per try: `SwingTest: try <n> at <cap> ended ... 3 nub grab(s)
[nubs 1,2,3]` (the third hook's jump never reaches the fourth: `GhostHook - Grab Air Miss`, at every cap) and
`SwingTest: RESULT PASS`. A try that starts while Death is still in a hook state can turn him away (0 zips): look at
its state chain before reading it as a failure. A second spot with a wall hook next to ceiling hooks:
`goto=Z2_OS_RN06c/6592,-3100,-1900`, `place=6592,-3100,-1900`, `face=6592,-1504,-1900`,
`nubs=6592,-2880,-1728;6592,-2368,-1728;6592,-1856,-1728;6592,-1504,-2048;6592,-1504,-2304;6080,-2368,-1728;7104,-2368,-1728`
(three ceiling hooks, then the wall hook is out of reach).

Long single frames (hitches), same place, ~4.5 min: add `hitch=100,300,500`, `hitchat=zip,pregrab,grab,jump`,
`caps=60,30,20`, `runtime=6`, `forward=0` (runs default to 12 = every hitch at every moment). Each try logs
`SwingTest: +<t> s HITCH <ms> ms <moment> in '<state>'` and the frame after it (`moved 110.0` in the zip, `37.5` in the
jump: the engine clamps dt to 0.1 s, so every hitch is one 0.1 s step), then `try <n> at <cap>: <ms> ms frame <moment>
injected`. Expected: 3 nub grabs per try (2 when the try started inside the chain), 0 wall runs, heading within ~7
degrees of the chain in every hook state, `RESULT PASS`. `hitchnth=<n>` puts the hitch at the n-th time the moment
comes (3 = the third hook). Next to a wall: Z2_OS_RN06c with `place=6592,-2200,-1880` (in the air under the third
ceiling hook, 350 units before the wall), `face=6592,-1504,-1880`, `click=0.05`, `runtime=4`: every try zips to that
hook; expected `Grab Ceiling` and 0 wall runs at every cap and hitch.

Controller (virtual XInput pad, no real pad needed), same place: `pad=1`, `padgear=rt` (the game's gear button on the
pad; the HUD's gear icon shows "RT" once the game has the pad), `forward=both`, `camera=1` (turned with the right
stick: the game ignores the mouse once a pad is in), `caps=60,20,alt`, `runs=4`. Needs `pad=1` in the file at launch:
the game looks for pads only at startup. `camoff=40` for the camera 40 degrees off.

Quick presses: `tap=1` (each gear press down and up in the same frame), `caps=20`, `runs=2`, `click=0.05`,
`stopafter=3`, `camera=1`, Deathgrip selected (dev `selgear=1` on the pre-NG+ save; check the HUD icon): every tap
starts a zip; with dev `sw=shortpresses=0` none does (2026-12-12: 0 of 36). Pole jump with a key: `polestick=back|fwd`
holds that key with the `polejump=` Jump (keyboard).

Rounds in one launch: after `SwingTest: RESULT`, drop a new `DS2Fix_swingtest` into the game folder (for another
place first `python -I tools/session/dev.py "goto=<region>/<x>,<y>,<z>"`); it starts with its own options after its
`delay` (default 3 s). Wall hooks (`z*_trv_gh_nub`) are no Deathgrip target from the ground or a fall (RN06c, RN06d:
target type 0 at 180-600 units): they are taken during a vertical wall run (next recipe).

The hook chain into the pillar (RN02a): `mash=1` presses the gear button in the third hook's jump too, which stops
Death in the air (`GhostHook - Grab Air` -> `Grab Air Miss`, at every cap); add `stopafter=3` (no presses after the
third hook) and Death flies into the climbable pillar between hooks 3 and 4: expected `Traversal PoleClimb From Jump`
at about (-8608, 23328, 1340-1380). One cap per round (`caps=20`, `runs=1`, `runtime=8`): a try that ends on the pole
leaves the next try in `PoleClimb Idle` in mid air (a teleport doesn't take him off the pole); between rounds
`dev.py "goto=Z2_OS_RN06c/6592,-3100,-1900"` and back to `Z2_OS_RN02a/-8608,21430,1490` clears it. (Since
work/swingkotd the probe jumps Death off a pole before the next try's teleport, so several caps fit in one round.)

### The whole RN02a section: the player's spot (hooks 4-7, both pillars)

Report 2026-12-10 (20-40 fps): every swing fails except short ones, "a lot on the swing section from when you enter the
world of the dead, the one that's hidden at the end of the bridge". That is Z2_OS_RN02a: the Kingdom of the Dead
overworld path (Z2_OS_01, along x -8608 at z ~2300, respawn point (-8608, 22336, 2304)) runs right above it, and the
section is a hidden spot under it: ledge (-8651, 21424, 1471) -> ceiling hooks 1-3 (y 21824 / 22336 / 22848, z 1728)
-> climbable pillar `Z2_TRV_896_PillarClimb_NC_01` (y 23360, base 928, 896 high) -> hooks 4-7 (y 23872 / 24384 /
24896 / 25408) -> pillar `Z2_TRV_640_PillarClimb_NC_01` (y 25920, base 1248, 640 high) -> platform at y 26336 z 1376
with two chests, a rope and a rare chest (y 27488). The earlier rounds covered only hooks 1-3 and the first pillar.
(Found with a worlds.bin listing of every `*gh_nub*` object in z2_world: RN02a holds the only long ceiling hook chain
on the Kingdom of the Dead overworld.)

Second half (hooks 4-7, from the air just past the first pillar):
```
DS2Fix_devtest:    god=1
                   gear=deathgrip
                   goto=Z2_OS_RN02a/-8608,21430,1490
DS2Fix_swingtest:  delay=20
                   rest=-8651,21424,1474
                   place=-8608,23500,1760
                   face=-8608,25408,1728
                   nubs=-8608,21824,1728;-8608,22336,1728;-8608,22848,1728;-8608,23872,1728;-8608,24384,1728;-8608,24896,1728;-8608,25408,1728
                   caps=60,20,30,alt
                   runs=5
                   runtime=4
                   click=0.05
                   mash=1
                   stopafter=2
                   camera=1
```
`rest=` (the ledge) is needed: without it a try is teleported while Death is still in the last try's CeilingJump /
Grab Air Miss, and at 20 / 30 fps (never at 60) that turned him ~160 degrees around or missed hook 4. Expected
(2026-12-10): hook 4 in 20 of 20 tries at every cap, then `Grab Air Miss` from hook 4 at every cap (hook 5 never becomes
a target: corruption crystals sit on it, `Z2_OS_Rn02_corruptionBreakable_09..11` at z 1872; the player breaks them
first). Hooks 6-7 and the second pillar: `place=-8608,24500,1700`, `stopafter=2`, `runtime=7`, one cap per round
(`runs=1`; between rounds `dev.py "goto=Z2_OS_RN06c/6592,-3100,-1900"` then `"goto=Z2_OS_RN02a/-8651,21424,1474"`:
the probe's jump off the pole doesn't always work): expected nubs 6,7 then `Traversal PoleClimb From Jump`.
Whole section from the ledge (next round, same place): `place=-8608,21430,1490`, `caps=60,20,alt`, `runs=2`,
`runtime=16`, `click=0.4`, `mash=1`, `stopafter=3` (counted again after each pole catch), `polejump=0.8` (Jump 0.8 s
after catching a pillar). Without `mash` the probe never presses in the CeilingJump: the target record only changes on
a press, so the next hook never shows as a target. Expected (2026-12-10, identical at 60 / 20 / alternating): hooks
1-3, `Traversal PoleClimb From Jump`, `PoleClimb JumpBack Launch` (the jump off a pillar with the stick free goes
backwards), then hooks 3, 2, 1 back to the ledge.

## Traversal at low frame rates: jumps, wall runs, wall hooks (swingtest movement rounds)

Same probe without `nubs=`: `jumpat=<s>` presses Jump, each try logs `SwingTest: measure try ...` (takeoff, apex,
landing, distance; the first wall run: in, up, along, the state after it; ledge grab states) and the RESULT compares
the caps. `click=60` keeps it off the gear button. Rounds in one launch as above (`dev.py goto` between places).

Running jump on flat ground (Z1_OS_03 meadow, ~45 s):
```
DS2Fix_devtest:    god=1
                   goto=Z1_OS_03/12956,-4499,13042
DS2Fix_swingtest:  delay=1
                   place=12956,-4499,13047
                   face=11456,-4499,13047
                   forward=1
                   camera=1
                   jumpat=1.0
                   runtime=3
                   caps=60,30,20,alt
                   runs=3
                   click=60
```
Expected (2026-12-10): apex 59 / 56 / 53 / 55, distance 164 / 160 / 156 / 156 (the jump's Euler step), RESULT PASS.
Hitches: `caps=60,20`, `hitch=100,300,500`, `hitchat=air` (3rd jump frame): apex 4 units lower.

Vertical wall run with two wall hooks (Z2_OS_RN06c, the pit floor under the wall hooks; ~65 s for 8 tries):
```
DS2Fix_devtest:    god=1
                   gear=deathgrip
                   goto=Z2_OS_RN06c/6592,-1750,-2100
DS2Fix_swingtest:  delay=3
                   place=6592,-1850,-2560
                   face=6592,-1000,-2560
                   forward=1
                   camera=1
                   jumpat=1.1
                   runtime=6
                   caps=60,30,20,alt
                   runs=2
                   click=60
```
Expected per try: `Jump > Traversal WallRunV > [WallRunV Reach >] Traversal BeamNub Grab From WallRunV > Traversal
WallRunV > Traversal WallRunV Reach > Traversal BeamNub Grab From WallRunV > Traversal WallRunV > Traversal WallRunV
Cling` (cling at z -1840), apex +689..698. The RESULT line can read FAIL on "up" alone: the first wall run segment
ends at the first hook either straight (up ~54) or after `WallRunV Reach` (up ~96), which differs from try to try;
compare the chains and the end height. Hitches: `hitch=100,300,500`, `hitchat=wallrun,grab`, `caps=60,20`,
`runtime=5`. Horizontal wall run at the same wall (`place=6350,-1850,-2560`, `face=7350,-850,-2560`, `jumpat=1.55`;
the mirror `place=6834,...`, `face=5834,-850,...`): `WallRunR` / `WallRunL` ends after ~0.25 s without moving at
every cap (a vertical-only wall). Finding walls: `scan=<radius>` + `scanstep=<units>` lists what the wall-run query
(layer 0x16) finds around Death (objects, their box, their steep faces); it doesn't tell which walls carry a run, a
try does.

## Abyssal Forge balls (balltest stuck=1)

Shadow Helm bridge (#42), launch 1:
```
DS2Fix_devtest:   god=1
                  goto=DLC2_SD_R05
DS2Fix_balltest:  stuck=1
                  ball=DLC2_SD_Rm05
                  delay=10
```
Save needs: the Abyssal Forge DLC, and the Shadow Helm's room 5 puzzle **not** done: a ball resting on
DLC2_SD_Rm05_ConSwitch_01 (10816, 6208, 128) or the plate is a solved puzzle that the fix never moves, and the probe
passes it over (`BallTest: passing over ...: on its puzzle's plate (solved)`, then `RESULT SKIP ... (passed over:
...)`). The probe takes a ball only after the devtest commands have run (the goto arrived) and the toolkit was idle
2 s, and with `ball=` only that one: session 2026-12-02's save stood in DLC2_Rm06, whose rolleyball_02 updated at once
and was taken before the travel. A move that doesn't hold ends in `RESULT SKIP ... the move did not hold` (the ball is
held by its puzzle), not FAIL. `goto=DLC2_SD_R05` arrives at the room's Start (13184, 6208, 392), 1600 from the bridge's pivot (11584, 6208, 128):
the ball (DLC2_SD_Rm05_rolleyball_01) on its ledge at (11840, 6208, 768) loads with the room. Death must stay put (no
keys). The probe moves the ball onto the bridge (11834, 6208, 200) and shortens the fix's wait to 8 s. Expected:
`Rolleyball: put-back fix installed (9 balls: ...)`, `BallTest: DLC2_SD_Rm05_rolleyball_01 is updating at ...`,
`BallTest: moved DLC2_SD_Rm05_rolleyball_01 into its trap (the bridge) to (11834, 6208, 200): ok`, about 8 s after it
comes to rest `Rolleyball: DLC2_SD_Rm05_rolleyball_01 was stuck where it can't be moved at (...) (Death ... from it,
resting 8 s); put back on its spot (11840, 6208, 768): done, now at (11840, 6208, 768)`, then `BallTest: RESULT PASS
... put back; 2 s later at (...), N from its placed position` (N <= 300). Before the probe's move (the 10 s of
`delay`) there must be no `Rolleyball:` line for a ball resting on its ledge. By hand afterwards (optional, 2 min):
stand on DLC2_SD_Rm05_pressureplate_01 (12736, 6848, 638): the ball drops onto the bridge again; turn the crank
(12736, 5568, 640) and roll it west onto DLC2_SD_Rm05_ConSwitch_01: the chest appears; while the bridge is turned or
the ball rolls there is no `Rolleyball:` line. F2 Dev > Testing "Ball: Shadow Helm bridge" off: no put-back
(`BallTest: RESULT FAIL no put-back within 40 s`), which is the comparison.

Other Abyssal Forge balls (#43), launch 2:
```
DS2Fix_devtest:   god=1
                  goto=DLC2_Rm09
DS2Fix_balltest:  stuck=1
                  ball=DLC2_Rm09
                  delay=10
```
Arrives at DLC2_Rm09's Start (5504, -2304, 201); DLC2_Rm09_Rolleyball starts at (5219, -1744, -576). The probe puts
the ball 200 units from Death; stand still (Death within 400 counts as trying). Expected: `BallTest: moved
DLC2_Rm09_Rolleyball next to Death ...`, about 8 s later `Rolleyball: DLC2_Rm09_Rolleyball was stuck where it can't
be moved ... put back on its spot (5219, -1744, -576): done`, `BallTest: RESULT PASS`. If the ball rolls away from
Death (a slope) the probe FAILs with "no put-back within 40 s": then use `goto=DLC2_Rm06` with `ball=rolleyball_02` or
`goto=DLC2_Rm02` with `ball=rolleyball` (the main quest's ball; `rolleyball` also matches `rolleyball_02`, which
updates only in Rm06) instead. Session 2026-12-02 (no goto, the save's own DLC2_Rm06): rolleyball_02 sat on its spot
and read back there right after the probe's move (`RESULT FAIL no put-back`): the move didn't hold, which now ends in
SKIP; a save before that room's puzzle is needed for it. Both in one launch: `ball=DLC2_SD_Rm05,DLC2_Rm09` (devtest `goto=DLC2_SD_R05`), then after the first RESULT
`dev.py "goto=DLC2_Rm09"`. Session 2026-12-12 (the NG+ save): both moves did not hold (SKIP), so neither switch is
proven yet. A world name hash line `Rolleyball: a ball named ... in
another world` means the DLC world check didn't recognise the world: the DLC rules are then off (report it).

## Foundry third heartstone (foundrytest)

Needs a save in The Foundry (first world, Z1_LD) with Karn in it, before the third heartstone is placed (any time
after the Foundry's start). The flags make the fix see a fallen, never-picked-up third stone:
```
DS2Fix_devtest:      god=1
                     flag=Z1_LD/Z1_LD_Rm12_ENC_Complete=True
                     flag=Z1_LD/Z1_LD_Rm12_HeartstoneOnGround=True
                     flag=Z1_LD/HasHeartStoneRm12=False
                     flag=Z1_LD/Z1_LD_BossConstructed=False
                     goto=Z1_LD_Rm12
DS2Fix_foundrytest:  karn=1
                     delay=5
```
The flags go first (they are read by the room's scripts when Rm12 loads: with ENC_Complete True its fight doesn't
start). Rm12's Start is (3200, -51872, 13561); the stone hangs at (3200, -53056, 14012). The probe puts the stone on
the floor (3200, -53000, 13620) and Karn by his wait spot (2997, -52977, 13580) and shortens the fix's wait to 5 s.
Expected: `Foundry: third heartstone on the ground but Karn doesn't have it (Z1_LD_Rm12_HeartstoneOnGround=True,
Z1_LD_Rm12_ENC_Complete=True, HasHeartStoneRm12=False, Z1_LD_BossConstructed=False, Karn state ..., stone at ...)`,
5 s later `Foundry: Karn never picked up the third heartstone; asking him again (onGround on Youngin_Rm12_HeartStone:
sent; ...)`, then `Foundry: Karn picked up the third heartstone (Karn at ... state HS_...; HasHeartStoneRm12=True)`,
`FoundryTest: SHOT foundry_karn_pickup` (screenshot: Karn holding the stone) and `FoundryTest: RESULT PASS`. FAIL
"the fix never asked Karn": read the `Foundry:` line's flag values (a `flag=` that didn't take shows in the devtest
lines). The real test is a save where
Karn left the third stone lying (#38): just load it and wait 30 s in Rm12.

Karn watch (#37), same launch or any Foundry save: leave Karn behind (`goto=` another Foundry room, e.g.
`goto=Z1_LD_Rm06`, Karn stays where he was) and wait 2 min in gameplay. Expected once: `Foundry: Karn hasn't moved for
120 s of play, N from Death (Karn at (...) state ...; ...; catch-up flags or "no catch-up flag set"). Logged only`.
Nothing about Karn changes.
## Stuck scene finished (scenestucktest, #19)

```
DS2Fix_devtest:          delay=3
                         god=1
                         level=30
                         goto=Z4_LD_08/5,6900,3470
                         flag=Z4_LD/Z4_LD_08_BossFightStarted=False
                         pos=5,6900,3470
                         walk=5,5608,3460/3
DS2Fix_scenestucktest:   delay=2
```
The Samael intro (`Intro_Cine`, 12 s, started by its CinematicModule) is let play to its end: press nothing (no
cutscenetest in this launch, it would skip it). The probe holds its normal end back as if stuck. Expected:
`ScriptFixTest: scene: armed ...`, `CutsceneSkip: probe: scene Intro_Cine held at its end as if stuck`,
`ScriptFixTest: SHOT scenestuck_held`, `CutsceneSkip: scene Intro_Cine sits at its end ... finishes it in 4 s`,
`CutsceneSkip: scene Intro_Cine stuck at its end (12.0 of 12.0 s) for 5 s with no popup or menu up: finished by DS2Fix
as a normal finish`, `CutsceneSkip: Intro_Cine stopped ...`, `CutsceneSkip: CinematicModule Intro_Cine got a normal
finish -> onCinematicComplete (output 1)`, `ScriptFixTest: SHOT scenestuck_after` (Death free, Samael's fight on),
`ScriptFixTest: RESULT scene PASS Intro_Cine: its CinematicModule got a normal finish ...`. A FAIL "still held after
15 s" is the vanilla hang (Restart from checkpoint gets out). The real Guardian chain (Heart of the Mountain boss, `boss=guardian`) only after beating him: look for
`CutsceneSkip: scene Z1_Boss_Corruption_Cinematic ...` and the objective (`objective=quest_mq6_heart_of_the_mountain/
Z1MQ6_obj4_kill_heart_of_mountain` reads it: done).

## Hidden menu closed (menustucktest, #18)

```
DS2Fix_devtest:        god=1
                       goto=Z1_OS_03/12956,-4499,13042
DS2Fix_menustucktest:  delay=20
```
Simulated (default `mode=sim`): the probe opens the character menu with the input map's Chronicle menu key (command
0x10, O by default; never the key of command 0x11, I, which opens the PAUSE menu: session 2026-12-02 pressed I and left
the game paused for 3 min), then lets the fix see it as drawing nothing. A key that opens the pause menu ends in
`RESULT menu SKIP the key opened the PAUSE menu ...`; after any result the probe presses Esc (held, up to 5 times)
until gameplay is back. Nothing else presses keys in the game (the game may be in the background). Expected: `ScriptFixTest: menu: sim (keys ...)`,
`ScriptFixTest: menu menu open: active ui_inventory/..., under it ui_hud/hud..., ...`, `ScriptFixTest: SHOT
menustuck_1_menu_open`, `MenuStuck: probe: the active menu window now counts as drawing nothing`, `MenuStuck: <window>
is the active window but none of its N movie(s) drew for 1.0 s while the gameplay HUD shows (probe: simulated) (...);
closing it with its own exit (onExit, what Back does)`, `MenuStuck: onExit ran on <window>; the game closes it at its
own point`, `MenuStuck: 0.xx s after onExit: active window now ui_core/transitionscreenOut...` then `... now
ui_hud/hud, game ...`, `ScriptFixTest: SHOT menustuck_2_after` (gameplay, no menu), `ScriptFixTest: RESULT menu PASS
the fix closed the menu (onExit) ...` (within 8 s). The menu line shows `under it ui_hud/hud (N movie(s) not loaded)`:
with the character menu open the HUD's UI category is unloaded, which is why popWindow is not used there (it crashed
the game, session 2026-12-06-2). `MenuStuck: ... is still the hidden active window a second after its own exit` and
`NOT closed: ...` mean onExit didn't close it: note the names and the reason.

The vanilla race, a separate launch (key-pressing): `DS2Fix_menustucktest: delay=20 mode=race` (optional
`gaps=0,30,60,100,150,250`): per gap the menu key (O), then the second menu key (command 0x11's, I: the pause menu) that many ms later; logs the
windows 3 s after (`ScriptFixTest: menu 3 s after the try: ...`, `SHOT menustuck_<n>_try`) and Esc's out. Expected:
`RESULT menu SKIP not reproduced ...` (the race didn't hit) or `PASS ... gap X ms: hidden menu closed by the fix`;
FAIL names the gap whose hidden menu stayed (`hidden yes` in the try line; then Restart from checkpoint, or quit).

## Gear refresh after Lilith's swap (gearswaptest, #48)

```
DS2Fix_devtest:        god=1
                       gear=voidwalker
                       goto=Z4_LD_04
                       wait=3
                       event=LilithNPC/onLilithAddPhasewalker
DS2Fix_gearswaptest:   wait=120
```
Watches only. `event=` runs Lilith's own handler (removeItem Voidwalker, addItem Phasewalker) on her NPC (spawned in
Z4_LD_04 from `Z4_LD_04_LilithNPC_Spawn` only while the story has her there: `Dev: ... not found` = this save is past
or before her; then use a save right before her scene and play it, with only the gearswaptest flag). Save needs: Lilith
still in Z4_LD_04, i.e. before she swaps the Voidwalker for the Phasewalker. The test save (session
2026-12-02: `executeEvent(LilithNPC, onLilithAddPhasewalker) -> false`) is past her: SKIP this check unless a save
is given from before that scene; don't try other places. The NG+ save (2026-12-12) is before her: `no object
LilithNPC in z4_world`. The probe's `wait` runs from launch (the NG+ intro took 139 s): use `wait=600` there. Expected:
`ScriptFixTest: gear now: Redemption (equipped), ..., Voidwalker / Phasewalker (equipped) [active]`, `GearScroll: gear
swap by a script: Voidwalker / Phasewalker item ... left the inventory, new item ... came in its place; refreshing it as
a load does after 1 s of gameplay`, `GearScroll: gear refresh after the swap (Voidwalker / Phasewalker): unequip +
equip done, made the active gear ...; now equipped yes, active gear is it`, `ScriptFixTest: SHOT gearswap_after` (the
Phasewalker icon top right), `ScriptFixTest: RESULT gear PASS slot 3: equipped 1, the active gear yes`. Then by hand:
aim and throw a portal at the next Phasewalker portal (middle click / the gear key): it must open. F2 Dev > Testing
"Gear refresh after a story swap" off gives the vanilla state for comparison (the swap is still logged).

## Angel gun on Earth (earthguntest)

No spawn command is needed: Salvation (`angel_gun_itemactor`) lies in the Earth levels (worlds.bin; 15 placements, e.g.
`Z3_Earth_01_Angel_Gun_01` (2413,4893,-172), `angel_gun_02` in Z3_Earth_04 (-1785,-1217,-199), respawning ones in
Z3_Earth_08 / Z3_Earth07a / Z3_Earth08b). The Z3_Earth_08 respawn gun lies next to a chest and is there in a save past
Earth (session 2026-12-06):

```
DS2Fix_devtest:      god=1
                     goto=Z3_Earth_08/-1110,-13813,-620
DS2Fix_earthguntest: auto
                     chest
                     delay=45
```
The goto lands ~70 units from `Z3_Earth_Rm8_Respawn_angel_gun_01` (-1039,-13813,-620); `dev.py "pos=-1039,-13800,-620"`
puts Death on it, a tap of the interact key (E; `Gun: aiming angel_gun/angel_gun`) picks it up. For "chest": inside the
45 s `delay`, `dev.py "pos=-1732,-13050,-625"` (next to `Z3_Earth_08_Chest_Nrml_Loot_Small_01` at (-1732,-12964,-631);
it was still closed in that save). The probe starts as soon as it waits and sees the gun in hand. Ghouls attack there
(god=1 keeps Death alive; their hits show in the log). Without "chest" skip the second pos. "game" instead of DS2Fix
behaviour: put `game` in the flag file. Since 9058b51 hold to drop is off: a tap of interact drops the gun as in the
game, also next to a chest (session 2026-12-06 on the build before: the chest tap dropped it, chest not opened), so the
"chest" / "tap keeps" steps of the auto script report that behaviour. Drop the gun before using Soul Splitter: the auto script's charged shots are
middle clicks, which split Death once the gun is gone. A split body picks the gun up with the same tap (log
`Gun: the body you control holds a gun but the game's input context is 0 ... gun keys (context 6) for it`).

## New Game Plus again (ngplustest)

```
DS2Fix_devtest:     god=1
DS2Fix_ngplustest:  delay=5
                    choose=yes
```
Needs an NG+ save (the user's dssave0: NG+, level 30, Z5_WS). Presses one key (its own launch, or the last check of
one). After 5 s in the world the probe switches the save guard on and opens the end-game handler the way the epilogue's
"Show New Game Plus Prompt" module does (`WindowManager.setWindow(ui_hud/endcreditshandler)`). Expected:
`NewGamePlus: the end-game handler asked on an NG+ save: answered 'not NG+' ...`, `NgplusTest: SHOT ngplus_popup` (the
pop-up reads "New Game+" with its question), Space (Yes; Enter does nothing there), `SaveBackup: dev mode, save (fopen) ... redirected`,
`NgplusTest: save written to the dev folder: difficulty d, NG+ true, NG+ again true, played false, level <same>`, the
title (`SHOT ngplus_title`, first row Continue Game+), `NgplusTest: RESULT PASS`. `choose=no`: Escape, the title,
nothing saved. With F2 "New Game Plus again" off (`set=` is not available for it; switch it in F2) the handler goes
straight to the title (vanilla) and the probe FAILs with "no pop-up". The real save is untouched: check with
`restore.py` (ALL MATCH). Offline afterwards: `python -I tools/saveinventory.py "%TEMP%\DS2Fix dev saves\dssave0.dsav"`
against the real slot (same gear counts).

## CPU per thread and the frame limiter wait (cputest)

```
DS2Fix_cputest:     delay=5
                    win=10
                    phase=70
                    phases=sleep,timer
                    pauseab=2
                    total=600
```
Stand still during the phases (sleep = the old Sleep(1) + 2 ms spin, timer = the high-resolution timer; `timer200`
adds a 200 us spin): `CpuTest: phase N (...)` summary lines (fps, CPU in the wait per frame, lateness, interval spread,
game thread CPU per frame). Then drive the screens (`do.py`: move, `key:o` + `pclick:456,234` inventory, `key:esc`
pause menu, `key:o` + `pclick:640,234` map), ~30 s each so a whole 10 s window falls in. Each window: the screens seen,
process CPU, the threads over 0.5 % of a core (cycles, user / kernel ms/s, switches/s, start address), and the game's
busiest Sleep / wait call sites. `pauseab=2` flips the pause menu cap every 2 windows after the phases (stay ~80 s in the
pause menu to get both). Session 2026-12-09: docs/development.md, Performance, CPU per thread.

Job workers and the call timing (session 2026-12-09): `DS2Fix_cputest` with `delay=10`, `win=15`, `phases=` (none),
`callsab=2` (loadtimes' call timing on / off every 2 windows; `calls=0` keeps it off) and a `DS2Fix_workerstest` with
`cap=4` (3 job workers, that launch only) in a second launch; devtest `goto=Z1_OS_03/12956,-4499,13042`, after 9
windows `dev.py "boss=samael/skip"` and 10 more windows standing in the fight. Each window logs `per frame (...): game
tick .. ms, Present .., limiter wait ..; Sleep / wait timing outside loads on|off`.
## Pause menu still picture (stilltest)

```
DS2Fix_devtest:     god=1
DS2Fix_stilltest:   delay=10
                    res=1920x1080
```
No other key-pressing probe in the same time. Expected: `StillTest: ok` lines for open / again / newsize / backsize
(copy taken and shown, ~30 frames from the copy per second at the 30 FPS pause cap, `still against live ... mean
difference` under 2), `GPU x% with the still, y% live`, `Esc: the menu closed, live frames`, `StillTest: RESULT PASS`;
SHOT still_on_* / still_off_* pairs look the same. CPU per thread with and without: `DS2Fix_cputest` with
`phases=` (none), `stillab=3`, `profile=1`, ~60 s in the pause menu.

## Ambient volume fix (envvolume): Tree entrance and Weeping Crag
Pre-NG+ save (it starts at the Tree), `DS2Fix_devtest` = `god=1`. Compare the same camera view live with
`dev.py "envvolume=1"`, `"envvolume=0"`, `"envvolume=1"` (1 s each, screenshot each): no camera move, so a diff
between on and off is the fix alone (the second "on" shot = the noise: Death's idle, the portal, clouds).
- Tree: `pos=-8114,53568,6260`, turn with `do.py "move:<dx>,<dy>"`. Expected: on = off (one box, -8874,56828,6328).
- Crag: `goto=Z1_OS_06/14839,-1374,13065`, then `pos=15609,-367,12966` (inside box B): off is darker (x0.4-0.6), on
  not. Don't use `pos=15087,-1027,13009` (Death falls through the world) or fast `walk=` lines through the rocks
  (the camera ends up inside them: false dips).
