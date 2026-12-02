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

Planning launches: after a new build the first launch is **Plain** (it catches a crash in default settings). Then
bundle: probes that only watch can share a launch with anything; at most one key-pressing probe per launch unless their
`delay=` keeps them apart (jumptest ~1 min, phototest ~1 min, aimpitchtest ~30 s, itemtexttest ~3 min); menu tests
(Mod Settings) and key-pressing probes never share a launch; checks at another place get their own launch.

Places used below (all from `src/devplaces_list.h` or a session's `Where:` line):

| Place | `goto=` | Why |
|---|---|---|
| Snowy meadow, first world | `Z1_OS_03/12956,-4499,13042` | open flat ground, no enemies: jumps, aiming, photo mode |
| Forge lava hall | `Z1_OS_08_BN/Z1_OS_08_BN_KillRegWaypoint_01` | lava in view on arrival (bloom) |
| Vulgrim, first world | `Z1_OS_RN_5B/-15637,-19585,12720` | ~250 units from his spawn point (-15424,-19716,12683) |
| Samael's arena door | `Z4_LD_08/5,6900,3470` | in front of `Z4_LD_08_StartFight_Trig` (box around -5,5251,3517) |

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
`pos=5,6900,3470`, `walk=5,5608,3460/3` (dev.py). Not yet seen in a session: the boss bar and name after a skipped
intro (run34 closed right after the skip); the first run confirms and updates this line.

## Boss name at any boss (boss=)

`boss=<name>[/skip]` starts a boss fight the way its level script does (`boss=list` lists them: guardian, gharn,
archon, samael, absalom, ...) and finishes at `Dev: ... boss registered: <name>`. It is on the branch work/boss-cmd,
not merged yet: until then use the Samael recipe above. Recipe once merged:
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
shots: at 3 a wider glow that levels off on the lava instead of washing it white; at 0 no glow. The soft limit's on/off
switch is an F2 Dev > Testing checkbox, not a setting (click it with `do.py "f2:open; mclick:..."`). Other graphics
settings the same way (`set=PostFX/Sharpen=...`); the full sweep is `tools/gfxtest.ps1`.

## Vulgrim's shop (shoptest)

```
DS2Fix_devtest:   god=1
                  goto=Z1_OS_RN_5B/-15637,-19585,12720
DS2Fix_shoptest:  qty=3
```
Other spots (see `src/shoptest.h`): `Z1_OS_06/18694,764,13090`, `Z2_OS_Cave/-18297,-7108,2950`,
`Z3_AO_01/2671,-42671,-700`. Not `fasttravel=Z1_OS_05_Vulgrim_Icon_01`: it arrives at Z1_OS_05's Start, far from him.
The probe interacts and picks Shop itself. Expected: `ShopTest: SHOT shop_quantity`, `ShopTest: SHOT shop_summary`,
`ShopTest: SHOT shop_fixed`, `ShopTest: RESULT PASS`. "interact did nothing": Vulgrim isn't at that spot in this save's
story; try the next spot.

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
(`shot:` it), then **No** (Backspace) so nothing is sacrificed. Expected: the game's sacrifice popup with DS2Fix's
text and the game's title and Yes / No, fitted (no text under the buttons); log `Sacrifice: the game's sacrifice
question: '<title>' / '<game text>'`, `Sacrifice: <class> is a legendary: the game's sacrifice question is asked`,
`Native menu: popup text '$UI.FeedItem.Confirmation' -> '...'`, `Native menu: confirmation fitted (...)`. A possessed
weapon in the same list keeps the game's own text (no `popup text` line). F2 Dev > Testing "Sacrifice: ask before a
legendary" off: Sacrifice on the legendary goes through at once (vanilla), so only test that with a throwaway item.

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
