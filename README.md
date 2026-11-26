# DS2Fix

Quality-of-life fixes for **Darksiders II Deathinitive Edition** (Steam, 64-bit).

DS2Fix is a `dinput8.dll` proxy: the game loads it at startup, and it patches the game in memory.
No game files are modified. To uninstall, delete `dinput8.dll` and `DS2Fix.ini`.

## In-game menu

Press **F2** in game (configurable: `[Menu] Key`) to open the DS2Fix menu. Every setting in `DS2Fix.ini` is
there, grouped in tabs; changes are saved to the ini immediately and most apply live (FOV, HUD, HUD layout, map
zoom, FPS cap, crash guard). Settings marked *(restart)* apply the next time the game starts. While the menu is
open the game doesn't receive mouse, keyboard or gamepad input.

The menu is a Dear ImGui overlay drawn at `IDirect3DDevice9::Present`. It is generated from the settings
registry in `src/settings.cpp`; a unit test fails if any key in the shipped `DS2Fix.ini` is missing from the
registry (or the other way round), so new settings always show up in the menu.

## Fixes

| Fix | Status | Notes |
|---|---|---|
| World map zoom | Working | The full map has no zoom control and shows too little at high resolutions. Hold **Page Down** / **Page Up** on the map to zoom out/in, **Home** to reset (keys configurable). The zoom is remembered. |
| Damage-numbers crash | Working (high damage) | Fixes the crash with very high damage while the damage display is on (reproduced and fixed in game), and guards four unchecked Scaleform calls in the floating damage numbers. `[DamageNumbers] Enabled`. |
| Crash logger | Working | Logs crash address, registers and a stack hint to `DS2Fix.log` and writes `DS2Fix_crash.dmp`. `[CrashLog] Enabled`. |
| Borderless fullscreen | Working | Forces a borderless window covering the monitor, and a windowed Direct3D 9 device (the game renders with D3D9) so it never takes exclusive fullscreen. Hooks the exe's imports (no patterns). `[Borderless]`. |
| Intro videos | Working | Skips the studio logo videos at startup (`[IntroVideos] Skip`). Cutscenes untouched. |
| Field of view | Working | Widens the gameplay camera (`[FOV] Scale`, tangent-scaled so the game's own zooms stay intact). Cinematic cameras keep their framing (`SkipCutscenes`). Verified by in-game screenshots at 1.0 vs 1.4. |
| HUD | Working (partly verified) | Hide the whole HUD (`[HUD] HideAll`, or the toggle key, default **H**) via the game's own hide-UI flag; menus and key pop-ups stay. Hide individual parts: minimap, button prompts, boss health, combo counter, souls, reticle. Verified in game: toggle key and minimap; the other parts use the same code but weren't on screen to check. |
| HUD layout | Working (partly verified) | Move and resize HUD parts (`[HUDLayout]` X/Y/Scale): health block, potions, top-right icon, boss health, button prompts, souls. Applied through the HUD's Flash movies (`_x/_y/_xscale/_yscale` via Scaleform SetVariable). Verified in game: health, potions, top-right icon. The minimap can't be moved (its markers are engine-drawn). |
| High-FPS menu/loading freeze | Working | Loading screens and pause menus are always held at 60 FPS (not configurable; it is the fix). Gameplay stays uncapped unless `[FrameLimiter] MaxFps` is set. State changes and measured FPS are logged. |

## Install

Copy `dinput8.dll` and `DS2Fix.ini` next to `Darksiders2.exe`.
`DS2Fix.log` is written there on startup.

## Build

Requires Visual Studio 2022 Build Tools (C++ workload, includes CMake and Ninja). Dependencies
([safetyhook](https://github.com/cursey/safetyhook), Zydis, doctest) are fetched by CMake.

```
build.bat [path\to\Darksiders2.exe]
```

This builds `build/dinput8.dll`, runs the unit tests, and runs the patch check against the game exe
(default: the Steam install path). Any failure stops the script with a non-zero exit code.

## Testing

| Check | Where | What it catches |
|---|---|---|
| Unit tests (`ds2fix_tests`) | `build.bat` and GitHub Actions | Pattern parsing/scanning, ini parsing, a malformed or overlapping patch table |
| Patch check (`patchcheck`) | `build.bat` (needs the game exe, so not on CI) | A pattern that no longer matches or matches twice, a hook at the wrong address, a skip target that isn't an instruction boundary or leaves the function |
| Game driver (`tools/play.ps1`) | Local, launches the game | Scripted launch, key presses (DirectInput-visible scan codes), mouse clicks and screenshots, e.g. to load the save and compare a setting visually |
| Smoke test (`tools/smoketest.ps1`) | Local, launches the game | Launches via Steam, waits for the main menu, closes the game, and checks `DS2Fix.log` for every expected hook/startup line and for crash or failure lines |
| Fault injection (`[Test] FailDamageNumbers`) | In game, manual | Simulates the failure behind the damage display crash, so the guard can be tested without waiting for the real bug |

All hook locations live in `src/patches.h`. Fix code resolves them from there, and `patchcheck` verifies the
same table, so the two can't drift apart. Add new hooks to that table.

GitHub Actions builds and tests every push. Pushing a tag like `v0.1.0` also publishes a release with
`DS2Fix.zip`.

## How the world map fix works

The map object (shared by minimap and full map) computes its view each frame at `0x140918B38`.
It reads the active `MapParams` (`MinimapParams` or `FullmapParams` from the level's `MapInfo`) and shows
`ViewWidth (+0x50) * Zoom (+0x14) * ZoomMultiplier (+0x18)` world units across. Byte `+0x10` of the map
object is 0 when rendering the full map. DS2Fix mid-hooks right after the zoom product is computed and
scales it for the full map only.

## How the damage numbers guard works

Floating damage numbers are Scaleform clips built by `HudDamageIndicator` (spawn at `0x1402A1598`). The game
calls into the HUD movie (`_root.addDamageIndicator`, `AttachMovie`, `GetMember("_parent")`) and dereferences
the returned `GFx::Value` without checking that the call worked. If the HUD movie can't respond (loading, menus,
cutscenes during combat) that is a null read. DS2Fix mid-hooks before each of the four dereferences
(`0x1402A1DFC`, `0x1402A240E`, `0x1402A25CC`, `0x1402A1B61`) and, when the value is invalid, jumps to the game's
own cleanup path so only that number or digit is skipped. Blocked cases are logged to `DS2Fix.log`.

## How the high-damage fix works

Every digit of a floating damage number is its own animated Flash clip, and the HUD movie has a fixed-size
Scaleform heap. Long numbers fill it after a few hits (damage above 2^31 overflows to `-2147483648`, 11
characters). Scaleform's character factory (`0x140AC855C`) then gets null from the allocator but still
constructs a sub-object at `null+0x140`, which crashes at `0x140BB5B64`. DS2Fix hooks the three affected factory
cases and returns null instead, like the factory's other cases do: that digit isn't drawn, and the heap frees up
as older numbers fade. Reproduce with `[Test] ForceDamage = 2000000000` and `[DamageNumbers] Enabled = 0`.
