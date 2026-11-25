# DS2Fix

Quality-of-life fixes for **Darksiders II Deathinitive Edition** (Steam, 64-bit).

DS2Fix is a `dinput8.dll` proxy: the game loads it at startup, and it patches the game in memory.
No game files are modified. To uninstall, delete `dinput8.dll` and `DS2Fix.ini`.

## Fixes

| Fix | Status | Notes |
|---|---|---|
| World map zoom | Working | The full map has no zoom control and shows too little at high resolutions. Hold **Page Down** / **Page Up** on the map to zoom out/in, **Home** to reset. The level is saved to the ini. |
| Crash logger | Untested | Logs crash address and registers to `DS2Fix.log` and writes `DS2Fix_crash.dmp`. `[General] CrashLog`. |
| High-FPS menu/loading freeze | Researching | |
| Damage-numbers crash | Researching | |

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
