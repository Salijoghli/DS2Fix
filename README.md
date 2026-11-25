# DS2Fix

Quality-of-life fixes for **Darksiders II Deathinitive Edition** (Steam, 64-bit).

DS2Fix is a `dinput8.dll` proxy: the game loads it at startup, and it patches the game in memory.
No game files are modified. To uninstall, delete `dinput8.dll` and `DS2Fix.ini`.

## Fixes

| Fix | Status | Notes |
|---|---|---|
| World map zoom | Working | The full map has no zoom control and shows too little at high resolutions. Hold **Page Down** / **Page Up** on the map to zoom out/in, **Home** to reset. The level is saved to the ini. |
| Damage-numbers crash | Untested | Guards four unchecked Scaleform calls in the floating damage numbers, so the in-game damage display option can stay on. `[DamageNumbers] CrashGuard`. |
| Crash logger | Untested | Logs crash address and registers to `DS2Fix.log` and writes `DS2Fix_crash.dmp`. `[General] CrashLog`. |
| High-FPS menu/loading freeze | Researching | |

## Install

Copy `dinput8.dll` and `DS2Fix.ini` next to `Darksiders2.exe`.
`DS2Fix.log` is written there on startup.

## Build

Requires Visual Studio 2022 Build Tools (C++ workload, includes CMake and Ninja). Dependencies
([safetyhook](https://github.com/cursey/safetyhook) and Zydis) are fetched by CMake.

```
build.bat
```

Output: `build/dinput8.dll`.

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
