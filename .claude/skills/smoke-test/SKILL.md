---
name: smoke-test
description: Launch Darksiders II with the current DS2Fix build, wait for the main menu, close it and check DS2Fix.log for expected and problem lines. Use after building a change that affects startup, hooks, the renderer or the window (borderless, frame limiter, new hooks), when the user asks to "test it", "run the game", "check the log", or before merging/releasing.
---

# Smoke test in the real game

`tools/smoketest.ps1` automates a startup check: launch via Steam, wait until the first loading screen ends
(main menu), settle a few seconds, close the game, then check `DS2Fix.log`.

It proves the mod loads, every hook installs, the D3D9 device is created windowed, the frame limiter sees
loading -> gameplay, and nothing crashed or failed. It does **not** test gameplay (loading a save, combat,
opening the map): use the `game-test` skill for those, and don't run both (a gameplay test checks the
same log).

## Before running

1. **The game takes over the user's screen** (borderless, full monitor) for ~15-30 s. Tell the user in one
   line before launching. If they're clearly away or asked you to test, just go ahead.
2. The script refuses to start if `Darksiders2.exe` is already running (exit code 3). Never kill a game the
   user is playing; ask them to close it.
3. Build first: `cmd /c build.bat` must pass (tests + patchcheck).

## Run

```
powershell -ExecutionPolicy Bypass -File tools\smoketest.ps1 -Install
```

- `-Install` copies `build\dinput8.dll` into the game folder (and `DS2Fix.ini` only if the game has none;
  it never overwrites the user's ini, which holds their settings such as the map zoom).
- `-Expect 'regex1','regex2'` adds required log lines for the change being tested, e.g.
  `-Expect 'Borderless: device created .* \(game asked for fullscreen\)'`.
- `-TimeoutSec` (default 120) and `-SettleSec` (default 5) if Steam or the game is slow.

Run it in the background (it takes up to ~2 minutes) and wait for the completion notification.

## Read the result

- Exit 0 **PASS**: report it in one line plus anything notable in the log (e.g. measured FPS).
- Exit 1 **FAIL**: the script lists missing lines and problem lines (`CRASH`, `not found`, `failed`,
  `NOT applied`, `not valid`, `different game version`). Investigate before committing.
- Exit 2: the game exited early (crash: check `DS2Fix_crash.dmp` and the CRASH lines) or never reached the
  menu (Steam not running, timeout).
- Exit 3: the game was already running.

## Keep it current

When a new fix adds a hook or a startup log line, add its line to `$required` in `tools/smoketest.ps1`
in the same change, so the smoke test covers it from then on.
