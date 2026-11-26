---
name: game-test
description: Test a DS2Fix change in the real game - launch, get into the world reliably, drive keys/mouse, take screenshots, check DS2Fix.log, close. Use whenever a change needs checking in gameplay (HUD, gear, radial menu, world map, input, crashes in combat), when the user says "test it in game", "check it in game", or before merging a gameplay feature.
---

# Test a change in the game

`tools/play.ps1` drives the game: one launch, a list of steps, screenshots into `build\shots`, close.
One gameplay test replaces the smoke test: it checks the same log. Never run `smoketest.ps1` before or
alongside it; that launches the game a second time for nothing.

## Before launching

1. **Build**: `cmd //c "D:\\dev\\DS2Fix\\build.bat" > build/tmp/build.log 2>&1` must end with `PASSED`.
2. **Is the game running?** `tasklist | grep -i darksiders`. If it is, the user is playing: don't install,
   don't launch, don't kill it. Ask them to close it.
3. **Install**: `cp build/dinput8.dll "/d/steam/steamapps/common/Darksiders II Deathinitive Edition/"`.
   Never overwrite the user's `DS2Fix.ini`; add a new section to it only when a new feature needs one.
4. **Tell the user in one line** that the game will take over the screen, unless they asked for the test.
   The user may be watching: keep the test short and the input purposeful.

## Get into the world: always `launch; waitlog:Menu: ready; ingame`

- `launch` starts the game through Steam and waits for the main menu. Steam starts the exe twice (the
  first process exits early); the script tolerates that gap.
- `ingame` taps Space (skips intros, picks Continue, skips the loading screen) **only until DS2Fix logs
  `HUD: in world`**. Then it stops. If the save opens on a cutscene, it taps Space until the log shows the
  gameplay camera (max 30 s). It fails after 120 s with "never got into the world".
- Never get into the world with fixed `wait:`s and blind `key:Space` taps. The load time varies, and Space
  in the world is jump: blind taps leave Death jumping and break the test.
- `HUD: in world` comes from `src/fixes/hud.cpp` (the gameplay HUD's gear display appears). Keep that line.

## Drive the test

The steps are in the header of `tools/play.ps1`: `key:`, `hold:<key>:<ms>`, `wheel:<n>`, `mmid`,
`mmove:`, `drag:`, `mclick`, `click:`, `wait:`, `shot:<name>`, `waitlog:<regex>`, `close`. Always end with `close`.

Useful in-game keys (the user's bindings, from `%LOCALAPPDATA%\Darksiders2\controls.dcon`). Ask the user rather
than guess a key from one test run:

| Key | Action |
|---|---|
| W A S D / arrows | move (on the world map: pan) |
| Space | jump; in menus: confirm/skip; on the map screen: toggle the overworld map |
| O | the game menu: every tab (character, items, skills, map, ...) lives there; switch tabs to reach the map |
| Tab | radial menu (gear/abilities wheel); on the map screen: quest display |
| Escape | back / pause menu |
| middle click | use the active gear |
| F2 | DS2Fix menu |

Example: test the world map.

```
powershell -ExecutionPolicy Bypass -File tools/play.ps1 "launch; waitlog:Menu: ready; ingame; key:O; waitlog:WorldMap: opened; wait:1; shot:map_0; wheel:-3; wait:1; shot:map_1; hold:W:600; wait:0.5; shot:map_2; key:Escape; wait:1.5; close"
```

Use a 300000 ms timeout on the Bash call. If the user interrupts or says the test misbehaves, stop at once:
kill the `play.ps1` PowerShell process, and leave the game alone unless they want it closed.

## Check the result

- **Log**: `grep -E "<Feature>|CRASH|NOT applied|failed" "/d/steam/steamapps/common/Darksiders II Deathinitive Edition/DS2Fix.log"`.
  Add temporary `logger::Info("DBG ...")` lines when a value matters, and remove them before committing.
- **Screenshots** are 1280x720 (half size). To view several at once, paste them into one grid with PIL:
  ```
  cd build/shots && python -c "
  from PIL import Image
  ims=[Image.open(f'map_{i}.png').resize((640,360)) for i in range(3)]
  w=Image.new('RGB',(1920,360*((len(ims)+2)//3)))
  [w.paste(im,(640*(i%3),360*(i//3))) for i,im in enumerate(ims)]
  w.save('grid.png')"
  ```
  Then Read `build/shots/grid.png`. Crop the relevant part (e.g. the top-right HUD icon) when it's small.
- Report what each screenshot shows against what was expected, and say plainly what wasn't tested (the
  controller can't be driven from the script: XInput isn't simulated).

## Keep it working

- When a test step misbehaves, fix `play.ps1` first, and update this skill in the same change.
- When a feature adds a startup log line, add it to `$required` in `tools/smoketest.ps1` too.
