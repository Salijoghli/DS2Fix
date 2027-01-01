#pragma once
// Every code location DS2Fix hooks, in one table. The DLL locates hooks from these specs at runtime, and
// tools/patchcheck verifies them offline against Darksiders2.exe (unique match, expected address, skip
// targets on instruction boundaries). Add new hooks here, never as inline patterns in fix code.
#include <array>
#include <cstdint>

struct PatchSpec {
    const char* name;
    const char* pattern;
    int hookOffset;        // pattern start -> hooked instruction
    uint32_t expectedRva;  // RVA of the hooked instruction in the v1.0 Steam exe (ImageBase 0x140000000)
    int skipOffset;        // hooked instruction -> jump target used when skipping, 0 = none
};

namespace patches {
// World map: right after xmm6 = ZoomMultiplier * Zoom in the map view function (0x140918B38).
inline constexpr PatchSpec kWorldMapZoom{
    "worldmap.zoom", "F3 0F 10 70 18 F3 0F 59 70 14 F3 0F 10 78 50 44 0F 28 CF", 10, 0x918D6B, 0};
// World map: right after the map center is fetched (rax = center x, y), before it is added to the view origin.
inline constexpr PatchSpec kWorldMapCenter{
    "worldmap.center", "F3 0F 58 38 F3 44 0F 58 58 04 F3 0F 11 BD 80 00 00 00", 0, 0x918E01, 0};
// Map icon size: in the map's quad drawer (0x140919E94; rcx = rsi = map, rdx = rdi = icon), right after
// xmm6 = MapParams IconScreenSizeScale (+0x30) is loaded, before it scales the icon size by scale^2 / viewport. The
// viewport rect is at [rsp+0x50] left, [rsp+0x30] top, [rsp+0x40] right, [rsp+0x58] bottom.
inline constexpr PatchSpec kMapIconSize{
    "worldmap.iconSize", "48 8B 45 C0 F3 0F 10 70 30 8B 44 24 40 2B 44 24 50", 9, 0x91A253, 0};
// Waypoint: in the map view function, right after the icon list at +0x70 is drawn (`mov rax,[rdi]` before the
// map's vtbl[0xC8] overlay call). Also reached when there is no map data (then the icon pass flag is 0).
inline constexpr PatchSpec kWaypointDraw{
    "waypoint.draw", "48 8B 07 41 0F 28 CA 48 8B CF FF 90 C8 00 00 00", 0, 0x9194ED, 0};
// Waypoint: where DSMapManager init creates its player indicator icon (0x1405E0B08). Not hooked: the call at +0x11
// is the Name constructor (Name* out, const char*, bool), the call at +0x2E creates a MapTileIcon by class name
// (Handle* out, const Name* className) (0x1405E45C0).
inline constexpr PatchSpec kMapTileCreate{
    "waypoint.tileCreate",
    "45 33 C0 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 8D "
    "15 ?? ?? ?? ?? 48 8D 4D 58 E8 ?? ?? ?? ?? 90 48 8B 38 48 3B BB 28 02 00 00",
    0, 0x5E0D09, 0};
// Waypoint: in the map's HUD icon pass (0x140919730, called by HudMinimap's draw 0x140289688), after the icon list
// at +0x70 is drawn with vtbl[0x250], at the setup of the map's vtbl[0xD8] call. rbx = map, rsi = canvas,
// xmm8 = dt, xmm6 = ring radius (pixels), [rsp+0x30] = view matrix, r12d = shown level.
inline constexpr PatchSpec kWaypointHud{
    "waypoint.hud",
    "F3 0F 11 74 24 28 48 8D 4C 24 30 48 89 4C 24 20 4C 8B CE 4D 8B C7 41 0F 28 C8 48 8B CB FF 90 D8 00 00 00", 0,
    0x919A5D, 0};

// Minimap markers (#20): HudMinimap's draw (0x140289688; rcx = HudMinimap, rdx = canvas). It translates the canvas by
// +0x1C8 / +0x1CC and calls the map's HUD icon pass (0x140919730) with +0x1C4 (MapRadius, pixels) and +0x1A0
// (RadiusOffset, pixels), values its init (0x1402893C8) computed for a stage scaled to the window's width. Inline hook:
// DS2Fix puts the values for the stage as the movie shows it in for the call and puts the game's back after.
inline constexpr PatchSpec kMinimapDraw{
    "minimap.draw", "48 89 5C 24 10 55 56 57 48 83 EC 30 83 B9 B8 01 00 00 03 48 8B FA 48 8B D9", 0, 0x289688, 0};
// Minimap markers, probe only (reads, changes nothing): in the base MapTileIcon HUD draw (vtbl[0x250], 0x14096928C),
// at the canvas translate to the icon's place: rcx = the canvas' top matrix (3x3 row-major, column vectors),
// xmm8 / xmm9 = the icon's offset from the minimap centre (pixels, on the ring when out of range), r15b = out of range.
inline constexpr PatchSpec kMinimapIconPos{
    "minimap.iconPos", "41 0F 28 D1 41 0F 28 C8 E8 ?? ?? ?? ?? 83 7F 18 00 7E 1A", 0, 0x969684, 0};

// Damage numbers: before each unchecked GFx::Value dereference. Skip = the game's cleanup path for that step.
inline constexpr PatchSpec kDmgAddResult{
    "damagenumbers.addDamageIndicator", "FF 90 60 01 00 00 49 8D 8E F8 01 00 00 48 8D 55 F0 E8", 6, 0x2A1DFC, 0x26};
inline constexpr PatchSpec kDmgAttachDigit{
    "damagenumbers.AttachMovie", "48 8B 4C 24 78 48 8B 01 4C 8D 45 10 48 8B 55 88", 0, 0x2A240E, 0x105};
inline constexpr PatchSpec kDmgParent{
    "damagenumbers._parent", "66 89 9D 04 01 00 00 48 8B 4D 98 48 8B 01 4C 8D 45 30", 7, 0x2A25CC, 0x4A};
inline constexpr PatchSpec kDmgEvict{
    "damagenumbers.evict", "48 8B 4D 98 4C 8B 11 88 44 24 20 4C 8D 4D C0", 0, 0x2A1B61, 0x70};
// Damage value: right after `r15d = (int)round(event->damage)` in Populate (0x1402A204C). Used to log huge
// values and, in test mode, to force one.
inline constexpr PatchSpec kDmgValue{
    "damagenumbers.value", "F3 44 0F 2C F8 41 8B F4 0F 28 05", 5, 0x2A2051, 0};

// Damage numbers live limit. The spawn keeps at most 5 numbers (`cmp [r14+0x200], 5` at 0x1402A1A96) and evicts
// one when full. kDmgEvictStep = start of that evict step (a jump target, not hooked); kDmgAfterEvict = right
// after it, where DS2Fix jumps back to the evict step to remove more than one when numbers are long.
inline constexpr PatchSpec kDmgEvictStep{
    "damagenumbers.evictStep", "41 83 BE 00 02 00 00 05 0F 8C 4D 01 00 00 4D 8D A6 F8 01 00 00", 14, 0x2A1AA4, 0};
inline constexpr PatchSpec kDmgAfterEvict{
    "damagenumbers.afterEvict", "48 8B 4D 98 48 8B 01 4C 8B 45 A8 48 8D 55 98 FF 50 10 E8 ?? ?? ?? ?? 48 8B 98 A8 00 00 00",
    0x12, 0x2A1BF1, 0};
// Damage numbers spawn rate: the spawn's "at most 5 new numbers per frame" check (`cmp [rcx+0x1F4], 5`, rcx =
// HudDamageIndicator) near the top of the spawn (0x1402A1598). Skip = that check's own exit (nothing created yet).
inline constexpr PatchSpec kDmgSpawnCap{
    "damagenumbers.spawnCap", "4D 8B E8 4C 8B F1 45 33 E4 44 89 64 24 60 83 B9 F4 01 00 00 05 0F 83", 14, 0x2A160C,
    0x861};
// Damage numbers test only (flag file DS2Fix_dmgtest): spawn entry (indicator, -, damage event), inline hook that
// runs it several times per damage event.
inline constexpr PatchSpec kDmgSpawn{
    "damagenumbers.spawn",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 28 FC FF FF 48 81 EC A0 04 00 00 48 C7 85 C0 00 00 00 FE FF FF "
    "FF 48 89 58 10 0F 29 70 B8",
    0, 0x2A1598, 0};
// `mov rcx, [rip+X]` loading Scaleform's global MemoryHeap (Memory::pGlobalHeap) in the character factory. Not
// hooked. MemoryHeap (HeapPT, vtable 0x1416785F8): +0x78 GetAllocHeap(ptr), +0xA0 GetFootprint, +0xA8
// GetTotalFootprint, +0xB0 GetUsedSpace; fields +0x08/+0x10 sibling links, +0x60 limit, +0x70 arena, +0x88 child list
// head, +0x98 CRITICAL_SECTION.
inline constexpr PatchSpec kGfxGlobalHeap{
    "gfx.globalHeap", "48 8B 0D ?? ?? ?? ?? 48 8B 01 4C 8D 4D E0 41 B8 78 00 00 00 49 8B D7 FF 50 70", 0, 0xAC8777, 0};
// DSMemoryArena acquire (0x14015EAFC), first use: right after it built the arena's Scaleform::SysAllocStatic over a
// fixed block of game memory and before pGlobalHeap->CreateArena(id, sysAlloc). rbx = SysAllocStatic (or null),
// rdi = DSMemoryArena ([+0x10] arena id), r14 = block, ebp = block size. Mid hook.
inline constexpr PatchSpec kUiArenaCreate{
    "uimemory.arenaCreate", "48 8B 0D ?? ?? ?? ?? 48 63 57 10 48 89 5F 20 48 8B 01 4C 8B C3 FF 50 08", 0, 0x15EBAF, 0};
// Scaleform::SysAllocStatic::AddMemSegment(this, void* mem, size_t size) (up to 4 blocks per allocator). Not hooked.
inline constexpr PatchSpec kSysAllocStaticAdd{
    "uimemory.addMemSegment", "40 53 48 83 EC 20 48 8B 41 08 48 8B D9 48 8D 4A FF 48 03 C8 4C 8D 48 FF", 0, 0xA1B6F4,
    0};
// HudDamageIndicator destructor: `lea rax, [rip+X]` = its vtable. Not hooked; identifies the indicator the HUD
// finds by its control id ([hud+0x1E4]).
inline constexpr PatchSpec kDmgIndicatorVtbl{
    "uimemory.indicatorVtbl",
    "48 8D 05 ?? ?? ?? ?? 48 89 01 48 8D 05 ?? ?? ?? ?? 48 89 41 10 E8 ?? ?? ?? ?? 90 48 8D 8B F8 01 00 00", 0, 0x2A14EE,
    0};

// Frame limiter: Game::Tick(Game*) entry, called once per frame by the main loop (0x1409E4142). Inline hook.
inline constexpr PatchSpec kGameTick{
    "framelimiter.GameTick",
    "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 58 48 C7 45 E0 FE FF FF FF 48 8B D9 45 33 E4 EB 0B",
    0, 0x9E5A5C, 0};
// Frozen world: in Game::Tick, the store of the frame's game time (seconds since start, from QPC: wall clock, it runs on
// while paused) to Game +0x38: `movss [rbx+0x38], xmm0`. The renderer's frame setup (0x14076AE54) gets it as gTime.x
// (shader constant c51, VS and PS: rain on surfaces, water, scrolling / animated materials). Mid hook: xmm0 = time.
inline constexpr PatchSpec kGameTime{
    "framelimiter.gameTime", "F2 0F 5E C1 66 0F 5A C0 F3 0F 11 43 38 44 84 6B 18 75 0A", 8, 0x9E5CFC, 0};

// Game timing: at the end of Game::Tick, the streaming manager (singleton 0x141EEC2D0) finishes queued resource
// work until a deadline: `call 0x1409F10C8(mgr, edi ms)` with edi = max(5, 20 - ms spent in this tick), i.e. it
// pads frames to ~20 ms (50 fps) while there is work. kStreamSlice = the `mov edx, edi` before that call
// (edi = budget); kStreamSliceEnd = right after it (also reached when the slice is skipped).
inline constexpr PatchSpec kStreamSlice{
    "gametiming.streamSlice", "48 8B 0D ?? ?? ?? ?? 8B D7 E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 90 B0 00 00 00", 7,
    0x9E60EA, 0};
inline constexpr PatchSpec kStreamSliceEnd{
    "gametiming.streamSliceEnd", "48 8B 0D ?? ?? ?? ?? 8B D7 E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 90 B0 00 00 00",
    0x0E, 0x9E60F1, 0};

// Load times: the streaming manager's blocking load (0x1409F173C, `this` = the manager): while packages are pending
// (+0x154 > 0) it runs a streaming slice with a 1000 ms budget (0x1409F10C8) and then Sleep(10). Called by the game's
// startup (0x1409E42D4), level transitions (0x1409F0C28) and 0x14011F6DC; the frame waits until it returns.
// kBlockingLoad = the entry (inline hook: timed).
inline constexpr PatchSpec kBlockingLoad{
    "loadtimes.blockingLoad",
    "40 53 48 83 EC 20 8B 81 54 01 00 00 48 8B D9 EB 1E BA E8 03 00 00 48 8B CB E8 ?? ?? ?? ?? B9 0A 00 00 00 FF 15", 0,
    0x9F173C, 0};
// Load times: an idle heartbeat thread (0x140A175A8): while (obj+0x18) { EnterCriticalSection(0x141FEE4B0);
// LeaveCriticalSection(same); Sleep(100); }. No work and nothing waits on it. Not hooked: the hooked instruction is the
// one after its Sleep call (the call's return address), so the Sleep hook can leave it out of the loader threads' total.
inline constexpr PatchSpec kIdleHeartbeat{
    "loadtimes.idleHeartbeat",
    "40 53 48 83 EC 20 80 79 18 00 48 8B D9 74 2B 48 8D 0D ?? ?? ?? ?? FF 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? FF 15 ?? "
    "?? ?? ?? B9 64 00 00 00 FF 15 ?? ?? ?? ?? 80 7B 18 00 75 D5",
    0x34, 0xA175DC, 0};

// Faster unpacking (fastunpack.cpp): the zlib 1.2.5 inflate built into the exe. The game calls only these three
// (inflateReset is called from inflateInit alone): inflateInit(strm) 0x140D300B4 (windowBits 15, no version / size
// arguments; callers: the archive stream reader 0x1401056E4 and 0x140AACE74), inflate(strm, flush) 0x140D30290 (the
// reader 0x1401057D4 and 0x140AACE74) and inflateEnd(strm) 0x140D319B0. Inline hooks at the entries.
inline constexpr PatchSpec kInflateInit{
    "fastunpack.inflateInit",
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B D9 48 85 C9 75 08 8D 79 FE E9 ?? ?? ?? ?? 48 83 61 20 00 48 83 "
    "79 30 00 75 10 48 83 61 40 00 48 8D 05 ?? ?? ?? ?? 48 89 41 30 48 83 79 38 00 75 0B 48 8D 05 ?? ?? ?? ?? 48 89 41 "
    "38 48 8B 49 40 BA 01 00 00 00 41 B8 E8 1B 00 00 FF 53 30",
    0, 0xD300B4, 0};
inline constexpr PatchSpec kInflate{
    "fastunpack.inflate",
    "89 54 24 10 55 53 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 58 33 C0 4C 8B E1 48 85 C9 0F 84 ?? ?? ?? ?? 48 "
    "8B 79 28 48 85 FF 0F 84 ?? ?? ?? ?? 48 39 41 10 0F 84 ?? ?? ?? ?? 48 39 01 75 09 39 41 08 0F 85 ?? ?? ?? ?? 83 3F "
    "0B 75 06 C7",
    0, 0xD30290, 0};
inline constexpr PatchSpec kInflateEnd{
    "fastunpack.inflateEnd",
    "40 53 48 83 EC 20 48 8B D9 48 85 C9 74 36 48 8B 41 28 48 85 C0 74 2D 4C 8B 41 38 4D 85 C0 74 24 48 8B 50 38 48 85 "
    "D2 74 07 48 8B 49 40 41 FF D0 48 8B 53 28 48 8B 4B 40 FF 53 38 48 83 63 28 00 33 C0",
    0, 0xD319B0, 0};

// Background running: the game window's "suspend" (0x1400A18E0), called by the window procedure (0x1400A19E4) on
// WM_ACTIVATEAPP (deactivate), WM_SIZE (minimized), WM_MOVE and WM_ENTERSIZEMOVE. It sets the inactive flag
// (0x14074F828()->+0x40), pauses the game through the script pause object (0x140142EB8 -> Game::SetPaused
// 0x1409E7B44: pauseCount +0x188 += 1) and pauses / fades the sound. Its counterpart (0x1400A196C, on activate,
// restore and WM_EXITSIZEMOVE) only undoes it while that flag is set. Inline hook at the entry.
inline constexpr PatchSpec kFocusSuspend{
    "background.focusSuspend", "48 83 EC 28 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? C6 40 40 01 48 85 C9", 0, 0xA18E0, 0};
// The suspend's counterpart (0x1400A196C, `void()`): if the inactive flag is set, resumes the sound, lowers the pause
// (0x140142EB8 with dl = 0) and clears the flag. Not hooked: called on the game thread when the game paused itself
// before the suspend hook was in (a focus loss in the first second after launch).
inline constexpr PatchSpec kFocusResume{
    "background.focusResume", "48 83 EC 28 E8 ?? ?? ?? ?? 80 78 40 00 74 ?? E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 D2", 0,
    0xA196C, 0};
// Both call the platform object's getter (0x14074F828) at +4 (read from the resume: the suspend's is under the hook's
// jump); its `mov rax, [rip+X]` at +4 loads the object (null until made), whose byte +0x40 is the inactive flag.
inline constexpr int kFocusPlatformCall = 4, kPlatformGetterLoad = 4, kPlatformInactiveFlag = 0x40;

// Mouse cursor: in the per-frame player input update, where the game decides whether the Windows cursor shows
// (0x14011AF42 / 0x14011AFA3): input controller +0x48 = window in front with a mouse mode other than 3 ? mode == 1 :
// paused (game+0x188 > 0) || no player controller || its vtbl[0xF0](). The controller update (0x14026A208) then calls
// ShowCursor(TRUE) until the count is >= 0 if +0x48 is set, else ShowCursor(FALSE) until it is < 0 (when the input
// manager's +0x34 allows hiding). Hook offset = the `mov rcx, [rip+X]`; X holds the input controller. Not hooked;
// fixes/cursor.cpp reads +0x48 for its state log.
inline constexpr PatchSpec kCursorControllerRef{
    "cursor.controllerRef",
    "FF 90 F0 00 00 00 84 C0 75 05 40 32 F6 EB 03 40 B6 01 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 2A", 0x12, 0x11AF6D, 0};

// Intro videos: per-frame end check in the Bink video player, `if (bink->FrameNum >= bink->Frames) finish()`.
// Hook at the load of the Bink handle; skip = the finish call (same path as a video ending by itself).
inline constexpr PatchSpec kVideoEndCheck{
    "introvideos.endCheck", "48 8B 8B 90 00 00 00 8B 41 08 39 41 0C 72 09 48 8B 03 48 8B CB FF 50 30", 0, 0x74391D,
    0x0F};

// Same player update, where its two paths meet before the frame is put into the video's textures (vtable +0x80) and
// drawn (`cmp byte [rbx+0x1F0], 0`): the first update after the open (decodes the first frame, no BinkWait) and every
// later one (BinkWait said a frame is due). rbx = player, [rbx+0x90] = Bink handle. For a logo video the hook jumps
// straight to the end check above, so not even the first frame reaches the screen.
inline constexpr PatchSpec kVideoBeforeDraw{
    "introvideos.beforeDraw", "48 8B 03 8B 93 24 01 00 00 48 8B CB FF 90 80 00 00 00 80 BB F0 01 00 00 00 0F 84", 0,
    0x7437DA, 0};

// Story recap ("storyboard" load screen) shown when a save loads. In the load-state update (0x14015CC9C), when
// SaveGameHelper.AllowStoryboardLoadScreen (+0x3F) is set and the storyboard object's ID (+0x30) is > 0, the
// state sets its storyboard flag (+0x72) and adds the ui_core/storyboardloading package. Hook at that flag store;
// skip = the `jle` target used when there is no storyboard (normal loading screen only).
inline constexpr PatchSpec kStoryboardLoad{
    "introvideos.storyboardLoad", "41 39 76 30 7E 2E C6 43 72 01 41 B0 01 48 8D 15 ?? ?? ?? ??", 6, 0x15CEBD, 0x2E};

// FOV: World::GetFOV(World*) -> float vertical degrees. Every FOV consumer (render projection, culling
// frustum, picking) reads it. Inline hook.
inline constexpr PatchSpec kWorldGetFov{
    "fov.WorldGetFov", "48 8B 89 D8 01 00 00 48 85 C9 74 0A 48 8B 01 48 FF A0 98 00 00 00 F3 0F 10 05 ?? ?? ?? ?? C3",
    0, 0x11CB58, 0};
// FOV: references to the cinematic camera-state class globals inside World::GetNear (0x14011FEA8), which uses
// the same IsA checks to tell cinematics apart. Not hooked; the rip-relative operand gives the global.
inline constexpr PatchSpec kAttachObjectCamClassRef{
    "fov.AttachObjectCameraStateRef",
    "48 8B 15 ?? ?? ?? ?? 48 8B C8 41 FF 50 20 84 C0 74 1B 48 8B 87 80 00 00 00 48 85 C0 74 0A F3 0F 10 B0 90 00 00 00",
    0, 0x11FEF7, 0};
inline constexpr PatchSpec kAnimCamClassRef{
    "fov.AnimCameraStateRef", "48 8B 15 ?? ?? ?? ?? 48 8B C8 41 FF 50 20 84 C0 74 1E 80 BF 65 01 00 00 00", 0,
    0x11FF30, 0};
// FOV: World::GetNear(World*) -> float, the near plane every projection (render, culling) is built with: the cinematic
// camera's own near, else the World default (0x1409E7D84). Inline hook; photo mode lowers it for close-ups.
inline constexpr PatchSpec kWorldGetNear{
    "fov.WorldGetNear",
    "48 8B C4 57 48 83 EC 40 48 C7 40 D8 FE FF FF FF 48 89 58 08 48 89 70 18 0F 29 70 E8 48 8B F1 48 8D 50 10 E8 ?? ?? "
    "?? ?? 90 48 8B 5C 24 58 48 85 DB 0F 84 81 00 00 00 48 8B BB 80 01 00 00 48 85 FF 74 75 48 8B 07 48 8B CF FF 50 08 "
    "4C 8B 00 48 8B 15 ?? ?? ?? ?? 48 8B C8 41 FF 50 20 84 C0 74 1B 48 8B 87 80 00 00 00 48 85 C0 74 0A F3 0F 10 B0 90 "
    "00 00 00",
    0, 0x11FEA8, 0};

// Camera: PlatformCameraState (the normal on-foot / combat / climbing camera; GhostHookCameraState shares these)
// getters for its follow distance. Each returns the World camera-settings override (script, -1 = none; +0x30 max,
// +0x34 min) or else PlatformCameraStateDesc MaxFocusActorDistance (+0x44) / MinFocusActorDistance (+0x48). Their
// only callers are the distance clamps (0x14017B880, and inside GhostHook's update 0x1401DF8E8) that keep the camera between min and max
// from the focus point; the rest of the camera update (collision included) runs unchanged on the result. Inline hooks.
inline constexpr PatchSpec kCamPlatformMaxDist{
    "camera.platformMaxDistance",
    "40 53 48 83 EC 40 48 C7 44 24 20 FE FF FF FF 0F 29 74 24 30 48 8B D9 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 0C E8 ?? ?? "
    "?? ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 89 44 24 58 BA 01 00 00 00 48 85 C0 74 09 F0 01 50 08 48 8B 44 24 58 "
    "48 85 C0 74 10 F3 0F 10 70 30",
    0, 0x17F5B4, 0};
inline constexpr PatchSpec kCamPlatformMinDist{
    "camera.platformMinDistance",
    "40 53 48 83 EC 40 48 C7 44 24 20 FE FF FF FF 0F 29 74 24 30 48 8B D9 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 0C E8 ?? ?? "
    "?? ?? 48 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 89 44 24 58 BA 01 00 00 00 48 85 C0 74 09 F0 01 50 08 48 8B 44 24 58 "
    "48 85 C0 74 10 F3 0F 10 70 34",
    0, 0x17F648, 0};
// Camera: WallClimbCameraState's distance clamp (0x1401E2874) right after it fetched max (xmm7; override +0x30 or
// WallClimbCameraStateDesc MaxFocusActorDistance +0x20) and min (xmm8; +0x34 or desc +0x24). rbx = state. Mid hooks.
inline constexpr PatchSpec kCamWallClimbMaxDist{
    "camera.wallClimbMaxDistance",
    "48 8B 4B 40 F3 0F 10 79 20 48 85 C0 74 1E F0 FF 48 08 75 18 48 8B 8D 98 00 00 00 C7 40 08 AD DE AD DE 48 8B 01 BA "
    "01 00 00 00 FF 10 48 8B 0D ?? ?? ?? ?? 48 85 C9",
    0x2C, 0x1E299B, 0};
inline constexpr PatchSpec kCamWallClimbMinDist{
    "camera.wallClimbMinDistance",
    "48 8B 4B 40 F3 44 0F 10 41 24 48 85 C0 74 1C F0 FF 48 08 75 16 48 8B 4C 24 50 C7 40 08 AD DE AD DE 48 8B 01 BA 01 "
    "00 00 00 FF 10 F3 0F 10 17 F3 0F 10 4F 04 F3 0F 10 47 08",
    0x2B, 0x1E2A0B, 0};
// Camera: TargetCameraState (aiming: Redemption, Deathgrip, ...) blend step (state, float dt) (0x1401C51BC). Eases
// the state's side offset (+0xC0), up offset (+0xC4), distance (+0xC8) and FOV (+0xCC, written to the camera's FOV)
// toward TargetCameraStateDesc LeftRightOffset (+0x3C), UpDownOffset (+0x40), Zoom (+0x38), FieldOfView (+0x64).
// The only reader of those desc fields besides the state constructor. Inline hook.
inline constexpr PatchSpec kCamAimBlend{
    "camera.aimBlend",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 41 40 F3 0F 10 91 C0 00 00 00 0F 28 D9 F3 0F 10 89 C4 00 00 00 48 8D B9 CC 00 "
    "00 00",
    0, 0x1C51BC, 0};
// Camera: TargetCameraState update (state, Matrix* out, float dt) (0x1401C3EB4; vtable slots of TargetCameraState and
// one subclass, not BirdCameraState). In order: the blend step (kCamAimBlend), mouse / stick look (0x1401C4E04: adds
// to yaw +0xA0 / pitch +0xA4, then clamps the pitch to TargetCameraStateDesc MinTiltAngle +0x50 .. MaxTiltAngle +0x4C),
// the aim ray from the reticle through the previous frame's `out` (0x1401C5284: aim yaw / pitch +0xB0 / +0xB4, copied
// to the player +0xA70 / +0xA74), the focus point (+0x80), the recoil kick (added to the pitch, clamped to the same
// limits), then `out` = T(+0xC0 side, +0xC4 up, +0xC8 distance) * Rx(pitch) * Rz(yaw) * T(focus) (rows right, up,
// back, position) and the look-at +0x90 = position - back * 250. The state's activation (0x1401C34E4) clamps the
// starting pitch to the same limits. Inline hook.
inline constexpr PatchSpec kCamAimUpdate{
    "camera.aimUpdate", "48 8B C4 55 57 41 55 41 56 41 57 48 8D A8 38 FE FF FF 48 81 EC A0 02 00 00 48 C7 85 A0 00 00 00",
    0, 0x1C3EB4, 0};
// Camera: TargetCameraState focus point (0x1401C3418) = player position + desc FocusActorHeightOffset (+0x44): at the
// add, xmm0 = the height offset. Mid hook.
inline constexpr PatchSpec kCamAimHeight{
    "camera.aimHeight", "48 8B 43 40 F3 0F 10 40 44 F3 0F 58 83 88 00 00 00 F3 0F 11 83 88 00 00 00", 9, 0x1C34CB, 0};
// Camera: CameraShakeManager add-shake (mgr, const Vec3* pos, float horizontalPower, float verticalPower, ...)
// (0x140989438). Every shake goes through it: CameraShakeTrigger (hits, landings, explosions), the script functions
// shake / shakeblur / shakeblurLoop / blur, and a few native callers. A shake whose powers are both ~0 is not added
// (its blur part still is). Mid hook at the entry (xmm2, xmm3 = powers).
// The blur part: the 12th argument, a float at [rsp + kShakeBlurArg] at the entry (read as `movss xmm0, [rsp+0xF8]`
// after the `sub rsp, 0x98`). Above ~0 and above the blur already running (manager +0x70) it replaces it; the manager's
// update (0x14098A3C9) fades it over its times and distance and sets it as BlurWidth (with the screen point as Center)
// on a radial blur material it adds to the post effects list while a blur runs (+0x100 material, +0xF8 entry). Shake
// triggers (hits, landings, explosions) pass their own blur power (trigger +0x2C); the script `blur` passes only this.
inline constexpr PatchSpec kCamShakeAdd{
    "camera.shakeAdd",
    "48 81 EC 98 00 00 00 8A 84 24 08 01 00 00 F3 0F 10 84 24 F8 00 00 00 F3 0F 10 8C 24 F0 00 00 00", 0, 0x989438, 0};
inline constexpr int kShakeBlurArg = 0x60;
// Camera: World vtbl[0xF8] GetCameraMatrix(World*, Matrix* out) (0x14011CF18): copies the active camera's final
// world matrix (camera +0xE0: rows right, up, back, position; Z up). World::GetViewMatrix (render view), picking and
// the other camera-matrix users read it. The camera states write their own matrix (camera +0xA0), copied to +0xE0
// each frame, so changing the returned copy never feeds back into the camera. Inline hook.
inline constexpr PatchSpec kCamWorldMatrix{
    "camera.worldCameraMatrix", "4C 8B 81 D8 01 00 00 4D 85 C0 0F 84 A1 00 00 00 41 8B 80 E0 00 00 00 89 02", 0,
    0x11CF18, 0};
// Camera: NPCCutsceneCameraState::Update(state, Matrix* out, float dt) (0x140173970), the NPC dialogue camera. Mid
// hook at the entry, only to note which state is the dialogue camera (rcx).
inline constexpr PatchSpec kCamNpcUpdate{
    "camera.npcDialogueUpdate",
    "48 89 5C 24 08 57 48 83 EC 20 F3 0F 10 89 98 00 00 00 0F 28 DA F3 0F 10 15 ?? ?? ?? ?? 48 8B FA 48 8B D9 E8 ?? ?? "
    "?? ?? 0F 10 83 A0 00 00 00",
    0, 0x173970, 0};
// Camera auto-centering. The Options flag CameraAutoCenter (Options +0x39, the "Camera Autocenter" checkbox) is read
// in two places, both in PlatformCameraState:
//  - its update (0x140179EB8): when the option is off and the player moved, the camera is moved along with the
//    player instead of being dragged behind (no swing). Hook at the instruction after the options pointer is loaded
//    into rbx (`movss xmm11, [1.0]`); rbx is only used for that flag check until it is reloaded. Before the
//    follow step and the distance clamp, every frame: rdi = state, rsi = focus character, r14 = the camera matrix
//    the state writes (rows right, up, back, position), which the moving-platform ride also adjusts here.
//  - its auto-rotate step (0x14017CC04): yaw / tilt recentering (after AutoCenterDelay without camera input, or when
//    a script forces it with setForceAutoCenter) is skipped when the option is off. Hook right after
//    `mov r13, [options handle]`; r13 is only used for the flag checks.
inline constexpr PatchSpec kCamAutoCenterFollow{
    "camera.autoCenterFollow",
    "E8 ?? ?? ?? ?? F3 44 0F 10 05 ?? ?? ?? ?? 0F 57 FF F3 44 0F 10 1D ?? ?? ?? ?? 84 C0 0F 84 32 02 00 00 48 85 DB 0F "
    "84 29 02 00 00 44 38 63 39",
    0x11, 0x17A000, 0};
inline constexpr PatchSpec kCamAutoCenterRotate{
    "camera.autoCenterRotate",
    "48 8D 95 48 01 00 00 E8 ?? ?? ?? ?? 4C 8B 28 48 8B 8D 48 01 00 00 48 85 C9 74 17", 0xF, 0x17CE30, 0};
// WallClimbCameraState (0x1401E31B8) recenters on its own (WallClimbCameraStateDesc AutoCenterDelay, ignores the
// option): flag +0x130 = recenter now, checked here (`cmp byte [rbx+0x130], 0`). Mid hook.
inline constexpr PatchSpec kCamAutoCenterWallClimb{
    "camera.autoCenterWallClimb",
    "44 88 A3 30 01 00 00 80 BB 30 01 00 00 00 0F 84 7F 03 00 00 F3 0F 10 83 24 01 00 00", 7, 0x1E334E, 0};
// Camera height during jumps. PlatformCameraState keeps a look-at point (+0x150) whose height is stepped once per
// frame by its vtbl[0x108] (0x14017C434, (state, float dt)) from the focus point (+0x140 = focus actor position +
// FocusActorHeightOffset, 0x14017F8F4; +0x130 / +0x160 = last frame's focus / look-at). Two branches there:
//  - spring: SmoothCD of the look-at height toward the focus height (LookatHeightAdjustSmoothTime, desc +0x58,
//    velocity in state +0x1C8), taken while the state's grounded flag (+0x1D4) is set or the desc flag
//    ForceLookatHeightAdjust (desc +0x80 bit 2, on by default) is;
//  - air (0x14017C949): the look-at height stays until the focus rises CameraAirTiltUpOffset (desc +0x50, default
//    95) above it or drops CameraAirTiltDownOffset (+0x54, default 10) below it, then follows by the focus's own
//    per-frame change. Move states carry their own camera descs (scripts.obsp): fall states set
//    ForceLookatHeightAdjust 0 ("Dark - Fall", "Melee - Air Combo 4 - Fall"), "Jump - Double" tunes the air margin,
//    while the aerial attack states (CharMoveStateDesc AirAttack, +0xD0 bit 11; "Ranged - Air Combo 1", "Heavy - Air
//    Slam - Start") only shorten LookatHeightAdjustSmoothTime (0.3) and keep the spring.
// After the height step, 0x14017B478 and the distance clamp 0x14017B880 (around the look-at +0x150, also reading the
// focus actor's raw position, 0x14014D670) place and turn the camera, so holding the look-at alone doesn't keep the
// view still. Hooked for the Soul Splitter camera and the lift ride (fixes/camera.cpp).
// The grounded flag +0x1D4 is set by the update right before this point (0x14017A456..0x14017A4B5: the character's
// movement component +0x3A8 on ground, kept through a "walk" move state type 1, cleared by type 7).
// kCamAerialUpdate: in PlatformCameraState::Update (0x140179EB8; rcx state, rdx focus character, r8 out matrix,
// xmm3 dt), right before that vtbl[0x108] call: rdi = state, rsi = character (its current move state at +0x3B0,
// whose desc is at +0x10; the update reads both itself). Mid hook.
inline constexpr PatchSpec kCamAerialUpdate{
    "camera.aerialUpdate", "48 8B 07 F3 0F 10 8D C8 01 00 00 48 8B CF FF 90 08 01 00 00 4C 8D 85 C8 01 00 00", 0,
    0x17A53E, 0};

// StateCamera update (0x14028B934; rdi = camera): the active state (+0x180) runs through the CameraState base update
// 0x14014D238 (state, camera matrix +0xA0, dt), which blends the camera matrix toward the state's pose while the
// state's transition timer (+0x6C, from +0x68) runs (0x14014D784). kCamStateCameraUpdated: right after that call
// (`lea rbx, [rdi+0xE0]`, before the matrix is copied to +0xE0 for shake and the view); rsi = camera + 0xA0. Mid hook.
inline constexpr PatchSpec kCamStateCameraUpdated{
    "camera.stateCameraUpdated",
    "48 8D B7 A0 00 00 00 0F 28 D6 48 8B D6 48 8B 8F 80 01 00 00 E8 ?? ?? ?? ?? 48 8D 9F E0 00 00 00", 0x19, 0x28B9FC,
    0};

// Ground contacts of a character (moving platforms). The character physics component's contact loop (0x1407359A0;
// r14 = component, its character at +0x130; rbx = the current entry of its contact list; r13 = a direction) hands
// each contact to the game's filter (0x14073559C) and contact handler (0x140735A9C). A contact: normal at +0x10, its
// collidable at +0x30 (owner entity = collidable + (int8)collidable[+0x20], the engine's body at entity +0x18, the
// game object at body[+0x58][+0x18], none for static level geometry). The handler records a ground object (+0xA0)
// only for actors whose type (vtbl[0x258]) is 0x40 and whose normal points against r13 (dot < -0.75; r13 is the
// cast direction, zero for some callers); the Z2_MD3 room 10 lift never got there (2026-12-12: "ground object none"
// for a 1380-unit ride). The camera reads every contact here, before filter and handler: a nearly vertical normal
// (|z| >= 0.75) with an actor is ground. Contact +0x1C = distance. Mid hook at the loop's
// `cmp byte ptr [rsp+0x80], 0` (the loop's jump target).
inline constexpr PatchSpec kCamGroundContact{
    "camera.groundContact", "80 BC 24 80 00 00 00 00 48 8B 2B 74 10 48 8B 55 30 49 8B CE E8", 0, 0x7359EA, 0};

// Black bars (src/fixes/blackbars.cpp). The StateCamera (World +0x1D8) keeps two bar sets of 0x14 bytes: cinematic at
// +0x70, lock-on at +0x84, each {u8 on, f32 amount +4, f32 size +8 (1.0 / 0.4), f32 rate +0xC (1/s), f32 bar height
// in pixels +0x10, written by the draw}. StateCamera::Update (0x14028B934) eases each amount toward its flag; the
// camera's overlay draw (vtable +0x70, 0x14028BBB8; rsi = camera) then calls the bar draw (0x1402D9D70: bars,
// renderer, float width +0x64, float height +0x68) once per set: two black rectangles at the top and bottom, alpha =
// amount, nothing else (no viewport or FOV change). Mid hooks at the `lea rcx, [rsi+0x70]` / `[rsi+0x84]` that start
// each call's set-up; skip = past that call (the second set-up / the copy after it).
inline constexpr PatchSpec kBarsDrawCinematic{
    "blackbars.drawCinematic",
    "48 8D 4E 70 48 8B D5 66 0F 6E 5E 68 66 0F 6E 56 64 0F 5B DB 0F 5B D2 E8", 0, 0x28BC25, 0x1C};
inline constexpr PatchSpec kBarsDrawFocus{
    "blackbars.drawFocus",
    "48 8D 8E 84 00 00 00 48 8B D5 66 0F 6E 5E 68 66 0F 6E 56 64 0F 5B DB 0F 5B D2 E8", 0, 0x28BC41, 0x1F};

// HUD: Hud::Update(Hud*, float dt), once per frame on the game thread before the HUD movie advances. Inline hook.
inline constexpr PatchSpec kHudUpdate{
    "hud.HudUpdate",
    "48 8B C4 55 53 56 57 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0 00 00 00 48 C7 45 07 FE FF FF FF", 0, 0x29D760,
    0};
// HUD: `mov rax, [rip+X]` in the UIManager getter (0x140124C24); X holds the UIManager pointer. Not hooked.
inline constexpr PatchSpec kUiManagerRef{
    "hud.UIManagerRef",
    "48 83 EC 28 48 8B 05 ?? ?? ?? ?? 48 85 C0 75 0C E8 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 48 83 C4 28 C3 CC CC CC 48 89 4C 24 08",
    4, 0x124C28, 0};
// HUD always-show ([HUD] AlwaysShow*, fixes/hud.cpp):
// HudGear (the potion slots, hudcanvas _root.gearmenu) update(this, float dt), vtable 0x141448B10's entry. Past the
// game's own gates (hide-UI flag, menu, player state) it calls _root.stayGearActive(this+0x1A4 || this+0x1A5): +0x1A4
// is set by the player's input code each frame, +0x1A5 by the health bars' update (bars on). Inline hook.
inline constexpr PatchSpec kHudGearUpdate{
    "hud.GearUpdate",
    "40 57 48 83 EC 60 48 C7 44 24 30 FE FF FF FF 48 89 5C 24 70 48 89 74 24 78 48 8B F9 33 DB 48 8B 05 ?? ?? ?? ?? "
    "38 18 0F 85",
    0, 0x256EE8, 0};
// Constructor of the health / wrath bar controller (HudHealthWrathControl+0x1D0); the `lea rax,[rip+X]` at +0x2E
// loads its vtable (0x141449078). Not hooked.
inline constexpr PatchSpec kHealthBarCtor{
    "hud.HealthBarCtor",
    "48 8B C4 48 89 48 08 57 48 83 EC 30 48 C7 40 E8 FE FF FF FF 48 89 58 18 48 89 70 20 48 8B D9 48 8D 05 ?? ?? ?? ?? "
    "48 89 01 33 F6 89 71 08 48 8D 05 ?? ?? ?? ?? 48 89 01 48 89 51 18",
    0x2E, 0x258B46, 0};
// Constructor of the HudSouls control (gilt counter); the `lea rax,[rip+X]` at +0xE loads its vtable (0x14144BCE8),
// whose slot 0x228 is the control's update (0x140261E70, runs the display timer +0x1E4). The live control is a
// subclass (vtable 0x14144C140, same update), so hud.cpp matches the update slot, not the vtable. Not hooked.
inline constexpr PatchSpec kHudSoulsCtor{
    "hud.SoulsCtor",
    "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 03 48 8D 05 ?? ?? ?? ?? 48 C7 83 D0 01 00 00 "
    "00 00 80 40",
    0x0E, 0x261BD6, 0};

// Scaleform AS2::MovieRoot methods (vtable 0x141695D28 slots 0x128 / 0x160 / 0x120).
inline constexpr PatchSpec kGfxGetVariable{
    "gfx.GetVariable", "48 8B C4 57 48 83 EC 70 48 C7 40 C8 FE FF FF FF 48 89 58 08 48 89 68 10", 0, 0xB9D92C, 0};
inline constexpr PatchSpec kGfxInvoke{
    "gfx.Invoke", "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 4C 8B 11", 0, 0xB9F088, 0};
inline constexpr PatchSpec kGfxSetVariable{
    "gfx.SetVariable", "48 8B C4 55 48 8B EC 48 83 EC 70 48 C7 45 D8 FE FF FF FF", 0, 0xB9DA40, 0};
// Scaleform GFx::MovieImpl::SetViewport(movie, const Viewport*) (vtable 0x141678978 slot 0x50). Every UIFlashControl
// draw (0x140A0458C) calls it each frame with the control's screen rectangle in pixels; the movie is fitted (ShowAll)
// into that rectangle and clipped to it.
inline constexpr PatchSpec kGfxSetViewport{
    "gfx.SetViewport",
    "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 54 41 56 41 57 48 81 EC 80 00 00 00", 0, 0xA202D0,
    0};
// Scaleform GFx::MovieImpl's destructor (0x140A1F594; its only caller is the deleting destructor 0x140A1F1C4, vtable
// 0x141678978 slot 0, run when the last reference goes): the two vtable stores at its start. Entry, inline hook.
inline constexpr PatchSpec kGfxMovieDtor{
    "gfx.MovieDtor",
    "48 8B C4 48 89 48 08 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 30 48 C7 40 B8 FE FF FF FF 48 89 58 20 48 8B F9 "
    "48 8D 05 ?? ?? ?? ?? 48 89 01 48 8D 05 ?? ?? ?? ?? 48 89 41 10 48 8B 99 68 2E 00 00",
    0, 0xA1F594, 0};
// The game's GFx::ExternalInterface::Callback(this, Movie*, const char* method, const Value* args, unsigned n)
// (0x140A12FE8, vtable 0x14140A850 slot 1): every ActionScript ExternalInterface.call. Method "A" goes to
// 0x140A137A0, which resolves args[0] (target: "parent", "this" or a global script object such as "Sound") and
// calls the script function named by args[1] with the rest. Inline hook.
inline constexpr PatchSpec kGfxExternalCall{
    "gfx.ExternalCall", "40 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 40 48 89 74 24 48 49 8B F9", 0,
    0xA12FE8, 0};

// Active gear (the item middle click uses; top-right HUD icon). Member functions of the gear owner, bound to
// script as getActiveGear / getGearByHotKey / canSetActiveGear; kSetActiveGear is the setter behind script
// setActiveGear(slot): (this, Handle* gear, int flag); the handle is passed by value (one reference consumed). Handles are intrusive
// ref-counted pointers (refcount at +8). Only getActiveGear is hooked (to learn the owner); the rest are called.
inline constexpr PatchSpec kGetActiveGear{
    "gear.getActiveGear",
    "40 57 48 83 EC 30 48 C7 44 24 28 FE FF FF FF 48 89 5C 24 40 48 8B DA 48 8B F9 83 64 24 20 00 8B 05 ?? ?? ?? ?? "
    "A8 01 75 2C 83 C8 01 89 05 ?? ?? ?? ?? 45 33 C0 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D "
    "0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 4C 8D 05 ?? ?? ?? ?? 48 8B D7 48 8B CB E8 ?? ?? ?? ?? 48 8B C3 48 8B 5C 24 40 "
    "48 83 C4 30 5F C3 CC CC CC 40 57",
    0, 0x4A2B3C, 0};
inline constexpr PatchSpec kGetGearByHotKey{
    "gear.getGearByHotKey",
    "48 8B C4 48 89 50 10 57 48 83 EC 30 48 C7 40 F0 FE FF FF FF 48 89 58 08 48 89 70 18 41 8B F8", 0, 0x4A2DAC, 0};
inline constexpr PatchSpec kSetActiveGear{
    "gear.setActiveGear", "48 89 54 24 10 55 56 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 50 41 8B E8", 0,
    0x4A2648, 0};
inline constexpr PatchSpec kCanSetActiveGear{
    "gear.canSetActiveGear",
    "48 8B C4 57 48 83 EC 30 48 C7 40 E8 FE FF FF FF 48 89 58 18 48 89 70 20 48 8B F9 48 8D 91 B0 03 00 00",
    0, 0x4A24FC, 0};

// Skill hotkeys (test tooling: dev skill= / skills). kSetSkillHotkey (0x1404A2FC8) is what the Tab radial's
// setRadialSelectionHotkey calls for a skill or consumable: (player, Handle* item consumed, int hotkey); it takes the
// hotkey off a gear and the item that had it, sets the item's hotkey (item vfunc 0x528), tells the player (vfunc
// 0x700) and equips the item (vfunc 0x540). kGetSkillByHotkey (0x1404A3258): (player, Handle* out, int hotkey), the
// item of the "Skills" container with that hotkey, else of "Consumables". Hotkey n = HOTKEY_ABILITY(n+1).
inline constexpr PatchSpec kSetSkillHotkey{
    "skills.setHotkey",
    "48 8B C4 48 89 50 10 55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 60 48 C7 45 F8 FE FF FF FF 48 89 58 08 "
    "41 8B F0 48 8B FA 4C 8B F1",
    0, 0x4A2FC8, 0};
inline constexpr PatchSpec kGetSkillByHotkey{
    "skills.byHotkey",
    "48 89 54 24 10 55 57 41 56 48 8B EC 48 83 EC 40 48 C7 45 F0 FE FF FF FF 48 89 5C 24 60 48 89 74 24 70 41 8B F0 "
    "48 8B FA 4C 8B F1",
    0, 0x4A3258, 0};

// The game's gear-by-hotkey lookup (0x140715868): calls the inventory getter at +0x39 and the container getter
// (by Name) at +0x8B. Its item scan (0x14071596C) reads the gear item class global at +0x53 (mov rdx,[rip+X]).
inline constexpr PatchSpec kGearLookup{
    "gear.lookup",
    "48 8B C4 41 56 48 83 EC 50 48 C7 40 E8 FE FF FF FF 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 8B E9",
    0, 0x715868, 0};
inline constexpr PatchSpec kGearFind{
    "gear.find",
    "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 18 48 89 78 20 41 56 48 83 EC 30 83 64 24 20 00 45 8B F1", 0,
    0x71596C, 0};

// Gear-button handler of PlayerState (0x1406185BC): uses the active gear only if the current state's desc allows gear
// (mov rsi, [rcx+0x10] at +0x1F, desc offset byte at +0x22; mov eax, [rsi+0x144], disp at +0x25; shr eax, 0xD,
// count at +0x2B). Read by the gear wheel, then hooked inline by it (after the reads): with Soul Splitter selected it
// answers the state's own "no gear" transition (mov rax, [r14+0x10]; mov eax, [rax+0xDC] at +0x250).
inline constexpr PatchSpec kGearInputState{
    "gear.inputState",
    "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 58 48 C7 45 E8 FE FF FF FF 4C 8B F1 48 8B 71 10 8B 86 "
    "44 01 00 00 C1 E8 0D 41 BD 01 00 00 00 41 84 C5 0F 84",
    0, 0x6185BC, 0};

// GhostHookConditional evaluate (0x1403621EC), the move-state condition "Deathgrip target available": finds the
// player's Deathgrip gear (call at +0x65, (player, false) -> gear or null) and, when the condition wants a target,
// tests the gear's target record type (cmp dword [rsi+X], 0 at +0x83, X at +0x85) and target-valid flag
// (cmp byte [rsi+Y], 0 at +0x8C, Y at +0x8E). Read by the gear wheel (not hooked).
inline constexpr PatchSpec kGhostHookConditional{
    "gear.ghostHookConditional",
    "40 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 48 48 89 74 24 50 48 8B F9 C6 41 10 00 48 8B 41 18 48 8B "
    "58 30 48 85 DB 74 1E 48 8B 03 48 8B CB FF 50 08 4C 8B 00 48 8B 15 ?? ?? ?? ?? 48 8B C8 41 FF 50 20 84 C0 75 02 33 "
    "DB 48 89 5C 24 40 48 85 DB 74 04 F0 FF 43 08 48 85 DB 74 39 33 D2 48 8B CB E8 ?? ?? ?? ?? 48 8B F0 48 85 C0 74 27 "
    "8A 57 30 48 8B C8 E8 ?? ?? ?? ?? 80 7F 31 00 74 12 83 BE ?? ?? ?? ?? 00 74 0D 80 BE ?? ?? ?? ?? 00",
    0, 0x3621EC, 0};

// Character isCarrying (0x140543174, script native "isCarrying"; also asked by the aim camera): (character) -> true
// if any of its attach points (+0x430 array of 16-byte entries, count +0x438) holds an object: a carried bomb ball,
// held bomb, lantern, stone, pickup gun. The gear wheel calls it (not hooked).
inline constexpr PatchSpec kIsCarrying{
    "gear.isCarrying", "48 63 91 38 04 00 00 85 D2 7E 1F 48 8B 81 30 04 00 00 33 C9 48 83 C0 08 48 83 38 00 75 0F", 0,
    0x543174, 0};

// Class isA by name (0x1400AA134): (class, const Name*) -> walks the class chain (name = class vtbl+0x10 call,
// parent at +0x10) comparing each class name's 8-byte hash with the Name's. The radial menu's gear lookup uses the
// same test (by class object) to fill its gear slots; the gear wheel calls it with the radial's class names.
inline constexpr PatchSpec kClassIsAName{
    "gear.classIsAName",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B FA 48 8B D9 48 8B 03 48 8B CB FF 50 10 4C 8B 07 4C 39 00 74 0D 48 8B 5B 10",
    0, 0xAA134, 0};

// Key Bindings: CharacterMenu FindConflict(menu, device, key, context) -> list index of another action bound to
// the key, or -1 (0x1401A8C00). Inline hook. Its `mov rcx, [rip+X]` at +0x32 reads the object holding the input
// map. SetBinding(inputMap, command, context, device, key) replaces a command's keys in one context (0x14016E940);
// called, not hooked.
inline constexpr PatchSpec kKeyRemapFindConflict{
    "keybinds.FindConflict",
    "48 8B C4 44 89 48 20 48 89 48 08 55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 50 48 C7 45 E0 FE FF FF FF "
    "48 89 58 10 41 8B F1 41 0F B7 F8 8B DA 48 8B 0D ?? ?? ?? ?? 45 33 E4",
    0, 0x1A8C00, 0};
inline constexpr PatchSpec kKeyRemapSetBinding{
    "keybinds.SetBinding", "48 8B C4 89 50 10 55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 50", 0, 0x16E940, 0};
// Achievements (#54): the Steam achievement object's UserStatsReceived handler (0x140D42D68, (this, param)) and
// its unlock (0x140D4299C, (this, const char* name) -> bool). Inline hooks: DS2Fix checks BFA after each.
inline constexpr PatchSpec kAchStatsReceived{
    "achievements.statsReceived",
    "48 89 5C 24 18 48 89 6C 24 20 56 57 41 56 48 81 EC B0 00 00 00 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 84 24 A0 00 "
    "00 00 80 B9 E5 00 00 00 00",
    0, 0xD42D68, 0};
inline constexpr PatchSpec kAchUnlock{
    "achievements.unlock",
    "48 8B C4 56 57 41 56 48 83 EC 70 48 C7 40 B0 FE FF FF FF 48 89 58 18 48 89 68 20 48 8B 05 ?? ?? ?? ?? 48 33 C4 "
    "48 89 44 24 60 48 8B F2 48 8B D9 80 B9 E4 00 00 00 00",
    0, 0xD4299C, 0};
// Job workers (#72): in the platform object's lazy init (0x14074F828), `lea rax, [rip+X]` (0x14074F876) puts its
// vtable in place; slot +0x20 is the processor count (0x1409E2208) the ThreadSystem sizes its workers by. Data patch.
inline constexpr PatchSpec kPlatformVtable{
    "workers.platformVtable", "F3 0F 11 05 ?? ?? ?? ?? 66 0F 7F 0D ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 88 15", 16, 0x74F876,
    0};
// Key Bindings: the keyboard input map's save (vtable slot 0x150, 0x14016C99C): writes controls.dcon. The game
// calls it only from the input owner's shutdown (0x140268554, when map+0x2D, set by the load, is set), so bindings
// were lost when the game wasn't left through its menu. Called (through the map's vtable, checked against this).
inline constexpr PatchSpec kKeyBindingsSave{
    "keybinds.save", "40 55 53 57 48 8B EC 48 83 EC 50 48 C7 45 F0 FE FF FF FF 48 8B F9 48 83 79 78 00 0F 84", 0,
    0x16C99C, 0};
// Key Bindings: CharacterMenu getMoveList(menu, movie, callbackName, category) (0x1401A7A90), the script call that
// fills the list and answers with CallbackMoveList. Inline hook (to know the menu during that answer).
inline constexpr PatchSpec kKeyRemapGetMoveList{
    "keybinds.getMoveList", "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 38 FE FF FF 48 81 EC 90 02 00 00", 0,
    0x1A7A90, 0};
// Startup resolution: in the game's startup (WinMain init, 0x1400A2xxx), `mov eax, [rbx+0x40]` where the options
// object's resolution (rbx = options: +0x40 width, +0x44 height, +0x48 fullscreen) is copied into the window size it
// creates its window and device with (0x1400A3507 -> 0x14074ADC4). The options file has not been read at that point.
inline constexpr PatchSpec kStartupResolution{
    "resolution.startup", "8B 43 40 89 46 08 89 46 10 8B 43 44 89 46 0C 89 46 14 40 8A 7B 48", 0, 0xA324F, 0};
// Live resolution change (fixes/resolution.cpp). The options screen's setDisplayResolution(w = edx, h = r8d)
// (0x1401AB66C, the AS2 ExternalInterface "setDisplayResolution" handler): only stores the size in the options object
// (+0x40 / +0x44). Entry, inline hook; `mov rcx, [rip+disp]` at +0xF loads the game app singleton (0x141EEC2C0).
inline constexpr PatchSpec kSetDisplayResolution{
    "resolution.setDisplayResolution",
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 8B 0D ?? ?? ?? ?? 41 8B F8 8B F2 48 85 C9 75 0C E8 ?? ?? ?? ?? 48 "
    "8B 0D ?? ?? ?? ?? 48 8D 54 24 48 E8",
    0, 0x1AB66C, 0};
// The app's display size setter (vtable +0x110, a leaf without unwind data; not hooked, called):
// (app, u16 w, u16 h, u16 w2, u16 h2) stores +0xE0/+0xE2 and +0xE4/+0xE6 (w2/h2 = w/h when 0) and sets the dirty bit
// (+0x18 bit 7). The app's frame update (0x1409E5A5C) then runs its apply (vtable +0x180, 0x14011CDA8 -> 0x1409E81AC):
// the D3D9 renderer resets the device at the new size (0x14074B3C4 -> 0x14074E7F8), sizes the window, and the UI
// manager gets the size and refreshGlobalScale.
inline constexpr PatchSpec kDisplaySetSize{
    "resolution.displaySetSize",
    "0F B7 44 24 28 66 45 85 C9 66 89 91 E0 00 00 00 66 44 0F 44 CA 66 85 C0 66 44 89 81 E2 00 00 00", 0, 0x9E8164, 0};
// The options file writer (options object = rcx, stream = rdx; writes "DOPT", ..., height +0x44, width +0x40).
// Entry, inline hook.
inline constexpr PatchSpec kOptionsWrite{
    "resolution.optionsWrite",
    "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 48 89 74 24 18 48 89 7C 24 20 55 41 56 41 57 48 8B EC 48 83 EC 20 48 8B "
    "02 48 8B DA 48 8B F9 33 F6 48 8D 15",
    0, 0x77F380, 0};
// UI controls after a size change. The UI manager's frame update (0x140C8F4C4), with its "size changed" flag
// (+0x1B9, set by the app's apply 0x14011CDA8), calls every control's vtable +0x308: the base ReInit (0x140C9BC5C)
// fires the script event "onReInit", calls vtable +0x2A0 and recurses into the child controls. For the Scaleform
// movie controls +0x2A0 is 0x140A05A44: vtable +0x318 (screen rectangle from the new size, 0x140C9BDF4), then the
// movie from vtable +0x358 (0x140A074F4: loads it when it was never loaded, returns +0x188, nullptr for a control
// without a SWF), then movie->vtable +0x60 and Advance with no null check: a crash on the first control without a
// movie (run 11). Both entries, inline hooks.
inline constexpr PatchSpec kUiControlReInit{
    "resolution.uiControlReInit",
    "40 53 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 8B D9 8B 05 ?? ?? ?? ?? A8 01 75 2C 83 C8 01 89 05 ?? ?? ?? ?? 45 "
    "33 C0 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 8D 15 ?? "
    "?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 90 A0 02 00 00",
    0, 0xC9BC5C, 0};
inline constexpr PatchSpec kUiMovieReInit{
    "resolution.uiMovieReInit",
    "40 53 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 8B D9 48 8B 01 FF 90 18 03 00 00 48 8B 03 48 8D 54 24 40 48 8B CB "
    "FF 90 58 03 00 00 90 48 8B 4C 24 40 48 8B 01",
    0, 0xA05A44, 0};
// The movie controls' movie getter (vtable +0x358, see above; not hooked, compared): +0x17A "load tried", +0x188 the
// movie.
inline constexpr PatchSpec kUiMovieGetter{
    "resolution.uiMovieGetter",
    "48 8B C4 55 57 41 54 41 56 41 57 48 8D 68 C8 48 81 EC 10 01 00 00 48 C7 45 E0 FE FF FF FF 48 89 58 18 48 89 70 20 "
    "48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 08 4C 8B FA 48 8B F1 83 64 24 58 00 41 BE 01 00 00 00 80 B9 7A 01 00 00 00",
    0, 0xA074F4, 0};
// Live Fullscreen / VSync (fixes/displaymode.cpp). The options screen's setDisplayFullscreen(bool = dl) (0x1401AB6E4,
// the AS2 ExternalInterface handler): only stores the option (+0x48 of the options object; the store is the pattern's
// last instruction). Entry, inline hook; `mov rcx, [rip+disp]` at +0xA loads the game app singleton (0x141EEC2C0).
inline constexpr PatchSpec kSetDisplayFullscreen{
    "displaymode.setDisplayFullscreen",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 0D ?? ?? ?? ?? 40 8A FA 48 85 C9 75 0C E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 "
    "8D 54 24 40 E8 ?? ?? ?? ?? 48 8B 4C 24 40 48 8B 18 48 85 C9 74 17 F0 FF 49 08 75 11 C7 41 08 AD DE AD DE 48 8B 01 "
    "BA 01 00 00 00 FF 10 48 85 DB 74 04 40 88 7B 48",
    0, 0x1AB6E4, 0};
// The script native "updateVSync"(bool = dl) (0x140144A28, what the options screen's VSync toggle reaches through
// setOption "vsync"): stores the option (+0x49, the pattern's last instruction) and runs the options apply (options
// vtable +0x80, 0x14012FFAC), which hands it to the renderer (renderer vtable +0x60, below) - no device reset, so
// the new present interval waits for the next one. Entry, inline hook.
inline constexpr PatchSpec kUpdateVSync{
    "displaymode.updateVSync",
    "40 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 40 40 8A FA 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 0C E8 ?? ?? "
    "?? ?? 48 8B 0D ?? ?? ?? ?? 48 8D 54 24 50 E8 ?? ?? ?? ?? 90 48 8B 5C 24 50 48 85 DB 74 11 40 88 7B 49",
    0, 0x144A28, 0};
// The app's fullscreen setter (vtable +0x118, right after the size setter kDisplaySetSize; a leaf, not hooked,
// called): (app, bool = dl) stores +0xE8 and sets the dirty bit (+0x18 bit 7). The app's apply (0x1409E81AC) then,
// when +0xE8 differs from the renderer's mode: the D3D9 renderer's mode change (0x14074B3C4: window style 0x90000000
// popup / 0x10CA0000 caption, ShowWindow, device Reset with Windowed = !fullscreen, swap effect DISCARD / COPY) and
// SetWindowPos (HWND_NOTOPMOST, the size adjusted for the style, SWP_NOMOVE).
inline constexpr PatchSpec kAppSetFullscreen{
    "displaymode.appSetFullscreen",
    "66 89 81 E6 00 00 00 0F BA 69 18 07 C3 CC CC 88 91 E8 00 00 00 0F BA 69 18 07 C3", 15, 0x9E81A0, 0};
// The game's pointer read (0x14075265C, the input's mouse position): GetCursorPos, GetClientRect, then the render
// settings getter (0x14074F828: `mov rax, [rip+disp]` at +4 loads its global, 0x141FF8C58) and `test byte [rax+0x44],
// 1`: with that bit set (fullscreen) it takes the screen position as it is, otherwise it subtracts the client origin
// (ClientToScreen). The bit is copied from the options object only when the options file is read (0x1400A3265), so a
// live Fullscreen change (above) leaves it stale. Not hooked; the E8 call to the getter (pattern +0x20) is resolved
// (fixes/displaymode.cpp).
inline constexpr PatchSpec kCursorReadSettings{
    "displaymode.cursorReadSettings",
    "48 3B 47 28 75 ?? 48 8D 4C 24 20 FF 15 ?? ?? ?? ?? 48 8B 4F 28 48 8D 54 24 28 FF 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? F6 "
    "40 44 01",
    0x20, 0x7526A1, 0};
// The D3D9 renderer's VSync setter (vtable +0x60; not hooked, compared to identify the renderer): stores the mode at
// +0x30C (1 = on: D3DPRESENT_INTERVAL_ONE, 2 = off: IMMEDIATE, 0: TWO) and the interval in its present parameters
// (+0x150, interval +0x18C). Its device Reset (0x14074E7F8) takes the interval from +0x30C again.
inline constexpr PatchSpec kRendererSetVSync{
    "displaymode.rendererSetVSync",
    "3B 91 0C 03 00 00 74 ?? 89 91 0C 03 00 00 85 D2 75 05 8D 42 02 EB ?? 41 B8 01 00 00 00 B8 00 00 00 80 41 3B D0 41 "
    "0F 44 C0 89 81 8C 01 00 00 C3",
    0, 0x74B650, 0};
// The D3D9 renderer's device recovery (vtable +0x28; not hooked, compared): TestCooperativeLevel, then when the
// device can be reset or the last reset failed (+0x3B8 set) a Reset at the current size (0x14074E7F8, which clears
// +0x3B8 when it succeeds). Game::Tick runs it when the renderer's present step (vtable +0xC8) returns false, which it
// does without presenting while +0x3B8 is set: setting +0x3B8 makes the game reset its device on its own lost-device
// path, at the next frame.
inline constexpr PatchSpec kRendererRecover{
    "displaymode.rendererRecover",
    "40 53 48 83 EC 20 48 8B D9 48 8B 49 18 48 8B 01 FF 50 18 85 C0 75 ?? 38 83 B8 03 00 00 74 ?? 44 0F B7 83 54 01 00 "
    "00",
    0, 0x74B374, 0};
// Shadows: in the D3D9 renderer's shadow map setup (0x1407639F0), `cmp cx, [rdi+0xD3A]` right after the shadow map
// size is computed (cx = size, rdi = renderer, r15d = shadow quality option) and before it is stored and the maps are
// created.
inline constexpr PatchSpec kShadowSize{
    "shadows.size", "0F B7 08 66 89 4C 24 30 66 3B 8F 3A 0D 00 00 75 0D 48 39 B7 D8 0A 00 00 0F 85", 8, 0x763C24, 0};
// Shadow pass (0x1407645E4): right after its loop over the lights' shadow map entries (renderer +0xD60, a std::map by light
// id) that clears "used this frame" (node +0x5E); r12 = that map. Entry = node +0x28: 6 map references, +0x30 kind, +0x34
// size, +0x38 "a still light's map is drawn" (spot: 1, point: a bit per face; 0 = draw it, as a new entry has).
inline constexpr PatchSpec kShadowEntries{
    "shadows.entries", "48 3B C2 75 BD 4C 8D 05 ?? ?? ?? ?? 0F 57 F6 F3 0F 10 3D", 5, 0x7646E7, 0};
// Sun (graphics self-test probes): in the sun shadow setup (0x1407CC8C8), `movss xmm1, [rdi+0x20]` where the sun's
// two angles are read (rdi = sun light data: +0x1C / +0x20 the angles it builds the light rotation from).
inline constexpr PatchSpec kSunAngles{
    "shadows.sunAngles", "F3 0F 10 4F 20 83 65 C3 00 83 65 BF 00 F3 0F 5C 0D ?? ?? ?? ?? 83 65 BB 00 83 65 D3 00", 0, 0x7CC952, 0};
// Sun cascade fit (0x140821400, once per cascade, rcx = cascade light, rdx = view): entry. The cascade's light
// rotation rows are at rcx+0x40 / +0x50 / +0x60.
inline constexpr PatchSpec kSunCascadeFit{
    "shadows.sunCascadeFit", "48 8B C4 48 89 58 10 48 89 70 18 48 89 78 20 55 41 56 41 57 48 8D A8 48 FE FF FF 48 81 EC A0 02 00 00",
    0, 0x821400, 0};
// Sun cascade fit (0x140821400): `movss [rbp+4], xmm2` where the shadow camera's position is stored: the cascade's
// bounding-sphere centre minus the light direction (rdi+0x60) times 20000 (40000 * 0.5); xmm3 / xmm2 / xmm9 = x / y / z,
// xmm13 = the sphere radius, rbp+0x70 + 16 * i = the slice's 8 corners (world), rdi = cascade light. The depth range is then fitted to the view slice in front of it,
// with the near plane clamped at 0 (0x140821BCB).
inline constexpr PatchSpec kSunCascadeEye{
    "shadows.sunCascadeEye", "F3 0F 5C D1 F3 0F 5C D8 F3 44 0F 5C CC F3 0F 11 55 04 F3 0F 11 5D 00 F3 44 0F 11 4D 08 E8",
    13, 0x821914, 0};
// Sun shadow setup (0x1407CC8C8, vtable slot 0x68 of the sun light; rcx = sun data, rdx = view): entry (graphics
// self-test probe: why a frame has no sun shadow).
inline constexpr PatchSpec kSunSetup{
    "shadows.sunSetup", "48 8B C4 48 89 58 10 48 89 70 18 55 57 41 54 41 56 41 57 48 8D 68 A1 48 81 EC B0 00 00 00 80 79 18 00",
    0, 0x7CC8C8, 0};
// Zone lighting (fixes/shadows.cpp, the sun shadow at zone edges). The per-frame zone update (0x1409BB778) finds the
// zones round the camera and combines their types into [mgr+0x18] (0x1409BBEAC, once per zone: the first zone's type,
// a zone of another type makes it 2), then gives it to the view at +0x14: 1 = the sun with its shadow, 2 = the sun
// without it (also the value with no zone), 0 = no sun. Start of the combine: `or dword ptr [rdi+0x18], -1`.
inline constexpr PatchSpec kZoneCombineStart{
    "shadows.zoneCombineStart", "83 4F 18 FF 45 8B FC 44 39 67 38", 0, 0x9BBCBE, 0};
// The combine of one zone (0x1409BBEAC, rcx = zone manager, r8 = zone; the zone's type = its vtable +8): entry.
inline constexpr PatchSpec kZoneCombine{
    "shadows.zoneCombine", "4C 89 4C 24 20 4C 89 44 24 18 48 89 54 24 10 53 55 56 57 48 83 EC 58 8B 41 10", 0, 0x9BBEAC, 0};
// The combined type given to the view: `mov [r14+0x14], eax` (r14 = view).
inline constexpr PatchSpec kZoneToView{
    "shadows.zoneToView", "8B 47 18 48 8D 55 D0 4D 8B CE 41 89 46 14 4C 8B 47 28", 10, 0x9BBE25, 0};
// Test only (diagnosis of things vanishing as the camera turns): in the combine, an object of the zone that passed the
// frustum test is added to the view: `call [rax+0x20]` (rdi = object, [rsp+0x30] = its box when tested).
inline constexpr PatchSpec kZoneObjectAdd{
    "shadows.zoneObjectAdd", "48 8B 07 48 8B 94 24 98 00 00 00 48 8B CF FF 50 20 C6 47 29 01", 14, 0x9BBFFC, 0};
// Test only: a doorway in view narrows the frustum to its opening before the zone behind it is combined:
// `call [rax+0x20]` (rcx = doorway, r8 = the frustum at manager +0xD0); skipping it keeps the whole frustum.
inline constexpr PatchSpec kZonePortalClip{
    "shadows.zonePortalClip", "48 8B 0F 48 8B 94 24 88 00 00 00 48 8B 01 48 8D AB D0 00 00 00 4C 8B C5 FF 50 20", 24, 0x9BC0B0, 3};
// World occluders (fixes/shadows.cpp, diagnosis of a cave wall vanishing as the camera turns). The zone update builds
// one occlusion volume per WorldOccluder / WorldPlaneOccluder in view (manager +0x50 list, item = occluder +0x90;
// item vtable +0x20 = 0x14096571c: 4 planes from the eye through the quad's edges plus the quad's own plane) right
// after `call [rax+0x20]` (rax = the volume: planes at +0x10, count +0x18; [rbx] = the item; [rbp-0x30] = the eye).
inline constexpr PatchSpec kOccluderBuilt{
    "shadows.occluderBuilt", "48 8D 55 D0 48 8B 01 FF 50 20 4C 8B F0 4D 39 65 00", 10, 0x9BB99C, 0};
// The occlusion test of one box against one volume (0x1409bae50, rcx = volume, rdx = box min / max): 1 = every corner
// inside every plane = hidden. Called by the visual frustum test (0x1409bac78, box = visual +0xC0) and the zone object
// frustum test (0x1409baaa8). Inline hook.
inline constexpr PatchSpec kOccluderTest{
    "shadows.occluderTest", "48 8B C4 48 83 EC 58 4C 63 41 18 0F 29 70 E8 0F 29 78 D8 49 C1 E0 05", 0, 0x9BAE50, 0};
// The frustum test of one box (0x1409bac78, rcx = frustum: planes at +0x10 (n, d at +0x10, 32 bytes each), count +0x18,
// planes on at +0x31, occlusion volumes at +0 / +8 when +0x30; rdx = box min / max; r8b = use the occluders): 1 = in
// view. The zone update's per-visual job (0x1409bafec) calls it with the visual's box (+0xC0). Inline hook.
inline constexpr PatchSpec kVisualFrustumTest{
    "shadows.visualFrustumTest",
    "48 8B C4 48 89 58 08 48 89 70 10 57 48 83 EC 60 80 79 31 00 0F 29 70 E8 0F 29 78 D8 48 8B FA 44 0F 29 40 C8 44 0F 29 "
    "48 B8 0F 84 4A 01 00 00 48 8B 41 10 4C 63 49 18",
    0, 0x9BAC78, 0};
// The frustum test of a zone object's box (0x1409baaa8; same layout as kVisualFrustumTest): lights and ambient volumes
// of a zone (zone combine 0x1409bbfe5). Inline hook (test only).
inline constexpr PatchSpec kZoneObjectFrustumTest{
    "shadows.zoneObjectFrustumTest",
    "48 8B C4 48 89 58 08 48 89 70 10 57 48 83 EC 60 80 79 31 00 0F 29 70 E8 0F 29 78 D8 48 8B FA 44 0F 29 40 C8 44 0F 29 "
    "48 B8 0F 84 4A 01 00 00 48 8B 41 10 4C 63 41 18",
    0, 0x9BAAA8, 0};
// The frame list's per-item pass (0x1409bd924, rdi = item: a visual's interface, Visual +0xA0): after the visibility
// update (vtable +0x48), `mov ecx, [rdi+0x70]`: bit 5 = skipped, else bit 2 (in the frustum) -> +0x38 (main passes) or
// +0x40. Mid hook (test only, dev envlog).
inline constexpr PatchSpec kFrameListItem{
    "shadows.frameListItem", "48 8B 3B 48 83 C3 08 F6 47 70 01 74 0C 48 8B 07 48 8B D6 48 8B CF FF 50 48 8B 4F 70 8B C1", 0x19,
    0x9BD96B, 0};
// Ambient volume draw loop (0x140766CE8, light type 13): `test eax, eax; je` after the near-plane test of the volume's
// box (eax != 0: the box reaches the camera's near plane). Taken with the camera inside the box bounds, the volume is
// drawn as a screen quad (identity transform, [renderer+0x10] vtable +0x270) instead of its box; that path leaves
// everything right of x = 2500 pixels without the volume's ambient at any resolution (Forge Lands Z1_OS_08_01, #8).
inline constexpr PatchSpec kVolumeQuad{
    "envvolume.volumeQuad",
    "33 C0 F3 0F 10 45 50 0F 2F 0D ?? ?? ?? ?? 72 0B 8D 48 02 0F 2F C1 0F 47 C1 EB 0C 41 0F 57 CD 0F 2F C1 0F 97 C0 FF C0 85 C0 74 5A 41 B4 01",
    39, 0x766FBC, 0};
// Sun cascade fit (0x140821400): `movss [rdi+0xDC], xmm0`, the store of the cascade's near plane (xmm0 = the nearest
// slice corner's depth - 18, clamped at 0; rdi = cascade light), right before 0x140821244 builds the projection.
inline constexpr PatchSpec kSunCascadeNear{
    "shadows.sunCascadeNear", "F3 41 0F 59 C0 F3 0F 11 87 DC 00 00 00 E8", 5, 0x821C1E, 0};
// Sun shadow setup (0x1407CC8C8): right after each cascade's fit returns (`inc r15d`); [rsi] = cascade light, r14 = view,
// r15d = cascade index.
inline constexpr PatchSpec kSunCascadeFitDone{
    "shadows.sunCascadeFitDone", "44 89 B8 A4 02 00 00 48 8B 0E E8 ?? ?? ?? ?? 41 FF C7 48 83 C6 08 44 0F 28 CE 44 3B BB A0 02 00 00",
    15, 0x7CCBDD, 0};
// Actor omni light removal (0x140524AD4, Actor::enableOmniLight(false, now) and the end of the light's fade-out):
// The final boss freeze (fixes/focusfreeze.cpp). Target point (0x14069716C, rdi = target handle, rbx = the point): its end.
inline constexpr PatchSpec kTargetPoint{
    "focusfreeze.targetPoint", "0F 10 47 40 F3 0F 7F 03 4C 8D 5C 24 50 48 8B C3 49 8B 5B 28 49 8B 73 30", 8, 0x697303, 0};
// Creature set yaw (vtbl 0x270; rcx = creature, xmm1 = yaw, r8b = force): entry.
inline constexpr PatchSpec kCreatureSetYaw{
    "focusfreeze.setYaw",
    "48 8B C4 48 89 58 10 48 89 70 18 55 57 41 56 48 8D 68 C8 48 81 EC 20 01 00 00 0F 29 70 D8 48 8B F9 48 8B 49 58 83 CB FF", 0,
    0x53A5F0, 0};
// Lock-on camera (state update 0x1402184E8), the search for a distance that fits: after `inc eax` (eax = steps). Skip = the end of
// the search (0x140219B47).
inline constexpr PatchSpec kFocusCameraSearch{
    "focusfreeze.search", "FF C0 89 85 A8 04 00 00 E9 ?? ?? ?? ?? 8B 85 A8 04 00 00 85 C0 74 3D F3", 2, 0x219AF5, 0x52};
// `mov rcx, [rbx+0x258]` right after the light is taken out of the scene, the first of its two releases (rbx = actor,
// [rbx+0x258] = the light). Skip = the second release (`mov rcx, [rbx+0x258]` at 0x140524B13), which also clears the
// pointer. The second `lock dec` (0x140524B1F) was the exit crash.
inline constexpr PatchSpec kActorLightRelease{
    "actorlight.release",
    "40 53 48 83 EC 20 48 8B D9 C6 81 60 02 00 00 00 48 8B 89 58 02 00 00 48 85 C9 74 ?? E8 ?? ?? ?? ?? 48 8B 8B 58 02 "
    "00 00 F0 FF 49 08 75 ?? C7 41 08 AD DE AD DE 48 8B 01 BA 01 00 00 00 FF 10 48 8B 8B 58 02 00 00",
    0x21, 0x524AF5, 0x1E};
// Teleport Slash (fixes/tpslash.cpp). AOESelectorCEffect apply (0x1403FFCB8; rsi = the selector, rdi = the effect
// context): `mov r14d, [rsi+0x6C]` (its max target count) right after the loop that built the list of targets found
// ([rbp+0x100] pointer, [rbp+0x108] count), before the child effects run for each of them in list order.
inline constexpr PatchSpec kAoeTargetsBuilt{
    "tpslash.aoeTargetsBuilt",
    "8B 9D 08 01 00 00 8B 44 24 40 FF C0 89 44 24 40 49 83 C4 50 49 FF CD 0F 85 ?? ?? ?? ?? 44 8B 76 6C 41 3B DE 0F 8D",
    0x1D, 0x40015E, 0};
// Soul Splitter (fixes/splitstore.cpp). splitApart (0x1404EFA08; this = DeathSplitter): builds the two souls, each
// with 0x1404EF868 (the soul class instantiated from its template, bound to the world, Death's Inventory cloned onto
// it). Entry, inline hook.
inline constexpr PatchSpec kSplitApart{
    "splitter.splitApart",
    "40 55 53 56 57 41 54 41 55 41 56 48 8B EC 48 83 EC 50 48 C7 45 F0 FE FF FF FF 4C 8B F2 48 8B D9 E8 ?? ?? ?? ?? 48 "
    "8B 7B 38",
    0, 0x4EFA08, 0};
// The body's "store player data" (0x1406DA90C; this = the body): deep-copies its Inventory, QuestComponent and
// GiftComponent into the game app's player record (0x1404A19E4). Reached through vtable slot 0x748 (0x1406DA8E4), which
// for a split soul (body +0xE24 bit 0) forwards to Death; called when a body is bound to the world (0x14049D5D8, so
// once per soul) and by the record's getter before every read (0x1404A22E0). Entry, inline hook.
inline constexpr PatchSpec kStorePlayerData{
    "splitter.storePlayerData",
    "48 89 5C 24 18 57 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 ?? E8 ?? ?? ?? ?? 48 8B 0D "
    "?? ?? ?? ?? 48 8D 54 24 30 E8",
    0, 0x6DA90C, 0};
// Inside the store's body (0x1404A19E4, also called through the record's vtables): `add [rsi+0x30], r15d`, the gilt of
// pickups still flying to Death (r15d) added to the player's gilt (rsi = player data). Mid hook: a store ran; the
// catch-up store's add is held back (r15d = 0) because the skipped stores' adds were replayed.
inline constexpr PatchSpec kStoreGiltAdd{
    "splitter.storeGiltAdd", "44 01 7E 30 F3 0F 2C C6 89 46 38 F3 0F 11 7E 3C 48 8B 87 D0 03 00 00", 0, 0x4A1D95, 0};
// The store's lookup of the world's pickups in flight: `lea r8, [MonsterFlySplineManager class]` then `call` the
// component lookup (0x1400E3854) on world +0x170; the list is at component +0xD0 (count +0xD8), each pickup's value at
// +0x90 (float) and category at +0x108 (0 = gilt). Read only (rip-relative targets).
inline constexpr PatchSpec kStoreFlyList{
    "splitter.storeFlyList",
    "48 8B 49 58 41 83 CD FF 48 85 C9 0F 84 ?? ?? ?? ?? 48 81 C1 70 01 00 00 4C 8D 05 ?? ?? ?? ?? 48 8D 55 A0 E8",
    0x18, 0x4A1A57, 0};
// The game's interned-string table (fixes/stringtable.cpp): one global, built by 0x1400FA3D4 with a fixed 3,001
// buckets for ~46,000 strings in play (8.8 nodes visited per lookup). Read only (call / rip-relative targets).
// Its constructor: `call` the game allocator (0x1400C2D00) for the bucket array (heap 1, size = count * 4).
inline constexpr PatchSpec kStringTableCtor{
    "stringtable.ctor",
    "4C 8B DC 57 48 83 EC 50 49 C7 43 E8 FE FF FF FF 49 89 5B 10 48 8B F9 49 89 4B 08 C7 01 B9 0B 00 00 48 83 61 10 00 "
    "83 61 18 00 C7 41 1C 00 00 00 80 83 49 20 FF 83 61 24 00 44 8B 01 49 C1 E0 02 C7 44 24 38 45 01 00 00 48 8D 05 ?? "
    "?? ?? ?? 49 89 43 D8 83 64 24 28 00 49 83 63 C8 00 45 33 C9 33 D2 8D 4A 01 E8 ?? ?? ?? ??",
    0x65, 0xFA439, 0};
// A lookup wrapper (0x1400C1920): `mov rcx, [rip + table pointer]` (0x141FF4838), built on first use.
inline constexpr PatchSpec kStringTableGet{
    "stringtable.get",
    "40 53 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 8B D9 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 ?? 88 0D ?? ?? ?? ?? 48 8D "
    "0D ?? ?? ?? ?? 48 89 4C 24 40 E8",
    0x12, 0xC1932, 0};
// The release (0x1400FA71C): `call` the game's free (0x1400C2EFC, heap 1) for a string whose count reached 0.
inline constexpr PatchSpec kStringTableRelease{
    "stringtable.release",
    "48 8B C4 57 48 83 EC 30 48 C7 40 E8 FE FF FF FF 48 89 58 10 48 89 68 18 48 89 70 20 48 8B F2 48 8B F9 48 8D 51 28 "
    "48 8D 48 08 E8 ?? ?? ?? ?? 90 33 D2 8B 06 F7 37 48 8B 47 08 33 DB 83 CD FF 39 2C 90 74 0E 48 63 14 90 48 C1 E2 05 "
    "48 03 57 10 EB 03 48 8B D3 48 85 D2 0F 84 C6 00 00 00 48 8B 0E 48 39 4A 08 74 1C 48 63 02 3B C5 74 0D 48 8B D0 48 "
    "C1 E2 05 48 03 57 10 EB 03 48 8B D3 48 85 D2 75 DE 48 85 D2 0F 84 98 00 00 00 8B 42 18 8D 48 FF 33 C8 41 B8 FF FF "
    "FF 7F 41 23 C8 33 C8 89 4A 18 41 85 C8 75 7D 45 33 C9 45 33 C0 48 8B 52 10 41 8D 49 01 E8 ?? ?? ?? ??",
    0xB5, 0xFA7D1, 0};
// Lighting: in the light submit (0x1408BF930), `mov eax, [rsi+0x170]` where all the LOD fade paths join; xmm6 =
// the final intensity factor about to be multiplied into the light colour (rsi = light component, rdi = record).
inline constexpr PatchSpec kLightFade{
    "lightfade.factor", "4C 8D BE A0 00 00 00 8B 86 70 01 00 00 89 87 D0 00 00 00 80 A7 E8 02 00 00 FB", 7, 0x8C00E9, 0};
// Post effects (fixes/postfx.cpp), in the D3D9 renderer's post chain.
// DoF pass (0x140D5F8A4): after xmm1 = MaxBlur ([renderer+0x62C]), before it goes into BlurParams.z.
// Post effects (fixes/postfx.cpp), in the D3D9 renderer (vtable 0x1415DE3D0). The exe also has an unused D3D11
// renderer with near-identical code (0x140D4xxxx-0x140D7xxxx); these patterns are extended so they match only the
// D3D9 copy.
// DoF pass (0x14076943C): after xmm1 = MaxBlur ([renderer+0x62C]), before it goes into BlurParams.z.
inline constexpr PatchSpec kPostDofBlur{
    "postfx.dofBlur", "F3 0F 10 8F 2C 06 00 00 F3 0F 10 87 24 06 00 00 F3 0F 11 45 D7 F3 0F 5E B7 28 06 00 00", 8,
    0x769677, 0};
// DoF pass: `shr eax, 5` on the renderer flags; bit 5 picks the colour grading (CLUT) materials.
inline constexpr PatchSpec kPostClut{"postfx.clut", "8B 47 24 C1 E8 05 48 8B 5D 67 A8 01 74 ??", 3, 0x7694E8, 0};
// Post chain: `shr ecx, 0x12` on the renderer flags; bit 0x12 runs the god rays passes.
inline constexpr PatchSpec kPostGodRays{
    "postfx.godRays", "C1 E9 12 41 84 CE 74 ?? 44 38 BE 68 04 00 00", 0, 0x76BE22, 0};
// God-ray pass (0x140768538, renderer in rsi): after the sun's screen point is projected (0x1407EB3E0 from the world
// point at [rbp-0x40] = 0x1407EBC50(camera +0x50, sun angles +0x49C / +0x4A0, 100 units), view-projection at
// renderer+0x190): `movss xmm1,[rbp-0x5C]`, before pLightPosition is set. pRayParams (renderer+0x484, .w = the
// shader's final multiplier) was set to the ray material (renderer+0xA48, handle +0xA58) at -0x7B (`call` to the
// parameter setter 0x1407534BC (material, handle, const float4*), copies). Mid hook: rays faded by the sun's position.
inline constexpr PatchSpec kPostGodRayLight{
    "postfx.godRayLight",
    "4C 8D 86 90 01 00 00 F3 0F 11 74 24 20 0F 28 DF 48 8D 55 C0 48 8D 4D A0 E8 ?? ?? ?? ?? F3 0F 10 4D A4 F3 0F 5E CE",
    0x1D, 0x7687F4, 0};
inline constexpr int kGodRayParamsSetCall = -0x7B, kGodRayWorldPoint = -0x40, kRendererViewProj = 0x190,
                     kRendererRayParams = 0x484, kRendererRayMaterial = 0xA48, kRendererRayParamsHandle = 0xA58;
// Post chain: `shr eax, 0xB` on the renderer flags; bit 0xB runs the distortion (heat haze) composite.
inline constexpr PatchSpec kPostDistortion{
    "postfx.distortion", "8B 46 24 C1 E8 0B 41 84 C6 74 ?? 48 8B CE E8", 3, 0x76BF19, 0};
// Distortion pass (0x1407682E0): right after the distortion buffer is cleared (`call [rax+0x110]`, to 0xFF000000)
// while it is render target 0. The graphics self-test fills the buffer there (postfx::SetTestDistortion).
inline constexpr PatchSpec kPostDistortionClear{
    "postfx.distortionClear",
    "C7 44 24 20 00 00 00 FF 45 33 C9 45 33 C0 B2 01 FF 90 10 01 00 00 45 33 C0 41 8D 50 02 48 8B CD E8", 22, 0x768383,
    0};
// HDR final pass (0x14077A8C0): after `movss xmm0, [rsi+0x38]` (bloom scale), before it goes to pixel shader c6.
inline constexpr PatchSpec kPostBloom{
    "postfx.bloom", "F3 0F 10 46 38 F3 0F 11 45 B7 F3 0F 10 4E 24", 5, 0x77AA1D, 0};
// HDR final pass: right after its full-screen quad is drawn (`call 0x14074C4A8` with the renderer at rsi+0x108), before
// the material ends and its textures are unbound: the pass's target is still render target 0 and its bloom texture
// sampler 1 (linear filtering; sampler 0 = the scene, 2 = the adapted luminance). The bloom texture is a per-frame
// temporary, released at the end of this function. Bloom above 1x adds its soft-knee pass here.
inline constexpr PatchSpec kPostBloomDrawn{
    "postfx.bloomDrawn", "48 8B 8E 08 01 00 00 E8 ?? ?? ?? ?? 48 8B 03 48 8B CB FF 50 68 48 8B 8E 10 01 00 00", 12,
    0x77ADA2, 0};
// Scene pass (renderer vfunc 0xA8, 0x14076B5D8): `shr eax, 4` on the renderer flags right before the game's SSAO pass
// (0x140768D44) is called; bit 4 = SSAO (the Options screen's SSAO switch).
inline constexpr PatchSpec kPostSsaoPass{"postfx.ssaoPass", "8B 46 24 C1 E8 04 41 84 C4 74 08 48 8B CE E8", 3, 0x76B8C0, 0};
// Scene pass: `shr eax, 4` on the renderer flags where the ambient pass is told whether to use the SSAO texture.
inline constexpr PatchSpec kPostSsaoAmbient{"postfx.ssaoAmbient", "8B 46 24 C1 E8 04 41 23 C4 89 45 7F", 3, 0x76B9C9, 0};
// The post chain itself (renderer, called once per rendered view). Inline hook: DS2Fix's sharpen runs after it,
// before the HUD is drawn.
inline constexpr PatchSpec kPostChain{
    "postfx.postChain",
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 41 56 41 57 48 83 EC 20 48 8B F1 E8 ?? ?? ?? ?? 41 BE 01 00 00 00",
    0, 0x76BD74, 0};
// Draw distance (see fixes/drawdistance.cpp).
// Visual fade update (0x14093ED10): `mov rax,[rip+X]` loads the static pointer to the Renderer/FadeDistanceModifier
// cvar (float, default 1.0) that the fade start/end and near fade start/end distances are multiplied by. Not hooked:
// DS2Fix reads the pointer slot (disp32 at +3) and points it at its own value.
inline constexpr PatchSpec kFadeModifierRef{
    "drawdistance.fadeModifierRef",
    "48 8B 05 ?? ?? ?? ?? F3 0F 10 53 3C F3 0F 10 25 ?? ?? ?? ?? 0F 57 DB 0F 2F D3 F3 0F 10 28", 0, 0x93ED74, 0};
// Visual visibility update (0x14093D958): `comiss xmm0, [rbx-0x10]` compares the camera distance (xmm0) with
// CullDistance (Visual+0x90). Mid hook: xmm0 /= multiplier.
inline constexpr PatchSpec kVisualCullCompare{
    "drawdistance.cullCompare", "45 84 FF 74 1A F3 0F 10 83 BC 00 00 00 0F 2F 43 F0 76 07 0F BA 6B 98 16", 13,
    0x93DA44, 0};
// SkinMeshVisual LOD pick (0x1408DCDF4): the sqrtf call on the squared camera distance (xmm0) that is then compared
// with the LODDistances array. Mid hook: xmm0 /= multiplier^2.
inline constexpr PatchSpec kSkinLodDistance{
    "drawdistance.skinLod", "F3 0F 59 D2 F3 0F 58 C2 E8 ?? ?? ?? ?? 39 5F 68 76 1B 48 8B 4F 60", 8, 0x8DCE83, 0};
// SkinMeshVisual draw (0x140905008), near fade: `comiss xmm0, xmm11` with xmm0 = NearFadeStartDistance (Visual+0x20,
// r14 = the visual). Above 0 the character fades out (drawn translucent, then not at all) as the camera comes closer
// than NearFadeStart..NearFadeEnd; 0 takes the far-fade-only path. Mid hook: photo mode clears xmm0.
inline constexpr PatchSpec kSkinNearFade{
    "drawdistance.skinNearFade",
    "F3 41 0F 10 46 20 48 8B 05 ?? ?? ?? ?? 41 0F 2F C3 0F 86 ?? ?? ?? ?? F3 0F 10 30 44 0F 28 CE", 13, 0x905192, 0};
// Character physics contacts (src/fixes/remains.cpp): the per-contact filter (component, collidable) and handler
// (component, hkpRootCdPoint*, ...); false = the contact is dropped. Inline hooks.
inline constexpr PatchSpec kCharContactFilter{
    "remains.contactFilter",
    "48 8B C4 48 89 58 08 48 89 68 10 48 89 70 20 4C 89 40 18 57 41 54 41 55 41 56 41 57 48 83 EC 20 48 0F BE 42 20 "
    "48 8B F9 48 03 C2",
    0, 0x73559C, 0};
inline constexpr PatchSpec kCharContactHandler{
    "remains.contactHandler",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 A8 48 81 EC 20 01 00 00 48 C7 44 24 70 FE FF FF FF 48 89 58 "
    "18 0F 29 70 B8 0F 29 78 A8 44 0F 29 40 98",
    0, 0x735A9C, 0};
// Cheats (src/fixes/cheats.cpp). Damage events: float damage at +0x28, attacker at +0x160 / +0x168. Characters keep
// their stats at [this+0x3D0] (+0 health, +4 wrath, floats).
// Player::applyDamage(this, DamageEvent*), vtable slot 0x2D8 of most player classes. Death's own class (vtable
// 0x1415C4AC8) has its own slot 0x2D8 (0x1406D9858, Soul Splitter aware) that calls this one. Inline hook.
inline constexpr PatchSpec kPlayerApplyDamage{
    "cheats.playerApplyDamage",
    "40 55 53 56 57 41 55 41 56 41 57 48 8B EC 48 83 EC 60 48 C7 45 E0 FE FF FF FF 0F 29 74 24 50 48 8B F2", 0,
    0x49BEC0, 0};
// Character::applyDamage (slot 0x2D8, base characters). Inline hook.
inline constexpr PatchSpec kCharApplyDamage{
    "cheats.charApplyDamage",
    "48 89 5C 24 10 48 89 6C 24 18 56 57 41 56 48 83 EC 30 48 8B D9 48 8B 8A 60 01 00 00 0F 29 74 24 20", 0, 0x5426FC,
    0};
// Creature::applyDamage (slot 0x2D8, monsters and bosses; script registerBoss sets bit 10 of [this+0xCE4]). Inline hook.
inline constexpr PatchSpec kCreatureApplyDamage{
    "cheats.creatureApplyDamage",
    "48 8B C4 48 89 50 10 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC D8 00 00 00 48 C7 45 E7 FE FF FF FF",
    0, 0x57B8D4, 0};
// Creature death (0x14057C260, (creature, DamageEvent*)): right after onKilled was sent to the attacker
// (event+0x160; to the player instead when the attacker isA Horse) by 0x140586F8C (target, unused, Object** victim,
// Handle* hit = creature+0xC0 in r15), at the join of both paths, before onDead goes to the creature
// (`mov rax, [rdi+0x160]`; rbx = creature, rdi = event). Mid hook (src/fixes/bloodless.cpp): kills of the Bloodless
// by Death's summons are sent to Death too. The send call is the E8 at kKillCreditSendCall from the hooked instruction.
inline constexpr PatchSpec kKillCredit{
    "bloodless.killCredit",
    "4D 8B CF 4C 8D 45 BF 48 8B 8F 60 01 00 00 E8 ?? ?? ?? ?? 48 8B 87 60 01 00 00 48 89 45 AF", 19, 0x57C7E0, 0};
inline constexpr int kKillCreditSendCall = -5;
// Rolleyball update (0x14064B67C, (ball, float dt)): the physics push balls' per-frame update. It holds the game's own
// put-back for Z1_LD_Rm11_RolleyBall (name check via vtable +0x58, height via +0x70, setPosition +0x68). Inline hook
// (src/fixes/rolleyball.cpp): the same put-back for the Drenchfort balls, and for the Abyssal Forge balls also when
// stuck. A ball's +0x330 (PhysicsDraggableActor) holds the object dragging it: set by the player's physics drag state
// right before onBeginDrag (0x14043BD99), cleared after onEndDrag (0x14064BB80); read there, not hooked.
inline constexpr PatchSpec kRolleyballUpdate{
    "rolleyball.update",
    "48 8B C4 55 56 57 48 8D 6C 24 80 48 81 EC 80 01 00 00 48 C7 45 F8 FE FF FF FF 48 89 58 18 0F 29 70 D8 0F 29 78 C8 "
    "44 0F 29 40 B8 44 0F 29 48 A8 44 0F 29 50 98 0F 28 F1 48 8B D9 E8",
    0, 0x64B67C, 0};
// The ball's physics body (src/fixes/rolleyball.cpp puts a ball back with these: its setPosition moves only the picture, and a
// resting body pulls it back to the old place).
// 0x14064B604 (ball): the ball's RigidBody wrapper, null when it has none (+0x78 hkpRigidBody*, +0xE4 motion kind, 1 = dynamic).
inline constexpr PatchSpec kRolleyballBody{
    "rolleyball.body", "48 89 5C 24 08 57 48 83 EC 20 48 8B 01 48 8B F9 FF 90 90 01 00 00 48 85 C0 74 51 48 8B CF E8", 0,
    0x64B604, 0};
// hkpRigidBody::setPositionAndRotation (0x140F9C680, (body, const hkVector4* position in Havok units, const hkQuaternion*)): motion
// vtable +0x88, then the broad phase.
inline constexpr PatchSpec kBodySetPosition{
    "physics.bodySetPositionAndRotation", "40 53 48 83 EC 20 48 8B D9 48 81 C1 50 01 00 00 48 8B 01 FF 90 88 00 00 00 48 8B CB", 0,
    0xF9C680, 0};
// RigidBody wrapper set linear / angular velocity (0x14097685C / 0x140976934, (wrapper, const Vector3*)); both wake the body.
inline constexpr PatchSpec kBodySetLinearVelocity{
    "physics.bodySetLinearVelocity",
    "40 53 48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 30 48 8B 59 78 48 85 DB 74 50 F3 0F 10 0D ?? ?? ?? ?? F3 "
    "0F 10 22 F3 0F 10 5A 04 0F 57 D2 48 8B CB F3 0F 59 E1 F3 0F 59 D9 F3 0F 10 42 08 0F 14 DA F3 0F 59 C1 0F 14 E0 0F 14 "
    "E3 0F 29 64 24 20 E8 ?? ?? ?? ?? 48 8D 8B 50 01 00 00 48 8B 01 48 8D 54 24 20 FF 90 98 00 00 00",
    0, 0x97685C, 0};
inline constexpr PatchSpec kBodySetAngularVelocity{
    "physics.bodySetAngularVelocity",
    "40 53 48 83 EC 40 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 44 24 30 48 8B 59 78 48 85 DB 74 50 F3 0F 10 0D ?? ?? ?? ?? F3 "
    "0F 10 22 F3 0F 10 5A 04 0F 57 D2 48 8B CB F3 0F 59 E1 F3 0F 59 D9 F3 0F 10 42 08 0F 14 DA F3 0F 59 C1 0F 14 E0 0F 14 "
    "E3 0F 29 64 24 20 E8 ?? ?? ?? ?? 48 8D 8B 50 01 00 00 48 8B 01 48 8D 54 24 20 FF 90 A0 00 00 00",
    0, 0x976934, 0};
// Game shutdown (0x1401324E4) -> 0x1409EB6C8 on the game singleton's +0x38 object (gfc::SteamLeaderboardManager):
// `while (IsBusy()) { Pump(); Sleep(100); }`. Hooked: the loop's busy test right after IsBusy (vtbl+0x10) returned,
// `mov rcx, rdi; test al, al` (rdi = the manager). Mid hook (src/fixes/exitwait.cpp): al = 0 ends the wait.
inline constexpr PatchSpec kLeaderboardExitWait{
    "exitwait.leaderboard",
    "48 8B 07 FF 50 28 B9 64 00 00 00 FF 15 ?? ?? ?? ?? 48 8B 07 48 8B CF FF 50 10 48 8B CF 84 C0 75 DF",
    26, 0x9EB713, 0};
// PlayerClimb (the climbing move state: vine / handhold walls; vtable 0x141570B30, class global via slot 8) update,
// vtable slot 0x90 (0x140609F84, (state, float dt)): counts down a timer at +0x26C by dt, works out the character's
// new transform and sets +0x263 when this frame's move exceeds 0.5 units (|delta|^2 > 0.25) or the rotation 0.01; the
// position apply (slot 0xA0 -> 0x14060B224) then snaps, or else follows at most 150 units/s (only on moving walls).
// Inline hook (src/fixes/climb.cpp): records dt for kClimbStuckCheck; the climb probe listens through it.
inline constexpr PatchSpec kClimbUpdate{
    "climb.update",
    "48 8B C4 48 89 58 18 F3 0F 11 48 10 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 68 FE FF FF 48 81 EC 60 02 00 00 "
    "0F 29 70 B8 0F 29 78 A8",
    0, 0x609F84, 0};
// PlayerClimb update's stuck check (0x14060B0DC): |position now - at the update's start|^2 < 1.5 -> ++stuck (+0xF4),
// else --stuck; stuck > 10 blocks the move direction (+0x54). Hooked at the addss right after xmm0 = 1.5 (0x14060B11A).
// Mid hook (src/fixes/climb.cpp): xmm0 scaled with dt above 60 FPS.
inline constexpr PatchSpec kClimbStuckCheck{
    "climb.stuckCheck",
    "F3 0F 5C 50 04 F3 0F 5C 00 F3 0F 5C 48 08 F3 0F 59 D2 F3 0F 59 C0 F3 0F 59 C9 F3 0F 58 D0 F3 0F 10 05 ?? ?? ?? ?? "
    "F3 0F 58 D1 0F 2F C2 76 08 FF 87 F4 00 00 00",
    0x26, 0x60B11A, 0};
// The generic move states' stuck check (0x14061A0A0, (state, float dt in xmm6); PlayerMove, PlayerFall, ledge grab,
// ...): move^2 < 0.1 for 11 frames in a row sets the current state's +0x54. Hooked at the mulss right after
// xmm0 = 0.1 (0x14061A2B0). Mid hook (src/fixes/climb.cpp): xmm0 scaled with dt above 60 FPS.
inline constexpr PatchSpec kMoveStuckCheck{
    "climb.moveStuckCheck",
    "F3 0F 10 4D C8 F3 0F 59 D2 F3 0F 59 C0 F3 0F 58 D0 F3 0F 10 05 ?? ?? ?? ?? F3 0F 59 C9 F3 0F 58 D1 0F 2F C2 76 08 "
    "FF 83 F4 00 00 00",
    0x19, 0x61A2B0, 0};
// PlayerPortalExit (a PlayerFall: Death, or his Soul Splitter statue body with the desc "Grabbable_Medium_PortalExit",
// leaving a Voidwalker portal; vtable 0x1415D62D0, class global 0x141EEEB60 = PlayerPortalExitDesc) update, vtable slot
// 0x88 (0x140701E9C, (state, float dt)): while +0x180 is clear it pushes the character out of the exit portal along
// the portal's normal at +0x140 units/s (PortalExitSpeed, desc +0x1A8, times portal ExitSpeed +0x300 / desc ExitSpeed
// +0x1CC; dt-scaled) until he is half his size past the portal plane (+0x170), then sets +0x180 and runs PlayerFall's
// update; after that PlayerFall's post update (slot 0x98) runs the move check (kMoveStuckCheck). Inline hook, portal
// probe only (an in-game check, flag file DS2Fix_portaltest): measures the flight at the current frame rate.
inline constexpr PatchSpec kPortalExitUpdate{
    "portaltest.portalExitUpdate",
    "48 8B C4 48 89 58 08 55 48 8D 68 A1 48 81 EC F0 00 00 00 80 B9 80 01 00 00 00 0F 29 70 E8 0F 29 78 D8 48 8B D9",
    0, 0x701E9C, 0};
// Heading in degrees of a direction (x, y of a Vector3*; 0x1409C418C, float(const Vector3*)): what the move states
// turn Death to (the GhostHook zip update passes it to the character's setHeading, vtable +0x270). Called by the
// swing probe to face Death toward a Deathgrip point, and by the traversal log
// (src/diag/traversal.cpp) twice, to learn the heading's zero and sense.
inline constexpr PatchSpec kHeadingOfDir{
    "swingtest.headingOfDir", "48 83 EC 58 0F 29 74 24 40 F3 0F 10 71 04", 0, 0x9C418C, 0};
// Deathgrip target record: its target position (0x140446DA8, (record, Vector3* out); the record is the gear's
// +0x4A0, switch on its type). Called by the swing probe and the traversal log (src/diag/traversal.cpp, on a hook
// state change only).
inline constexpr PatchSpec kHookTargetPos{
    "swingtest.hookTargetPos", "48 89 5C 24 08 48 89 7C 24 10 55 48 8B EC 48 83 EC 70 83 39", 0, 0x446DA8, 0};
// Sphere overlap query on one collision layer (0x140695C54, int(world, int layer, float radius, const Vector3* centre,
// Result* out, int max, bool); world = character +0x58; results 0x50 bytes each: +0x00 object (traversal type word
// +0x50), +0x10 body, +0x40 normal). WallRunConditional (evaluate 0x1404B9DD4) runs it on layer 0x16 each frame to
// find a wall to run on. Called by the swing probe's `scan=` only, to list wall-run walls near a spot.
inline constexpr PatchSpec kLayerOverlap{
    "swingtest.layerOverlap", "48 8B C4 55 56 57 48 8D A8 18 FE FF FF 48 81 EC D0 02 00 00", 0, 0x695C54, 0};
// Player::addExperience(this, int) (script addExperience, vtable slot 0x5F8). Inline hook. Calls at +0x3CA (character
// desc getter: this, Handle* out) and +0x3E4 (required XP: desc, level) are used for Level up.
inline constexpr PatchSpec kAddExperience{
    "cheats.addExperience",
    "48 8B C4 89 50 10 55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 70 48 C7 45 F0 FE FF FF FF", 0, 0x4A73D8, 0};
// Player::addExperience's level-up check (0x1404A7649): `cmp [rsi+0x24], ebx` (XP into the level vs the XP the level
// needs, from the required-XP call just before) then `jb` past the level-up loop. rdi = player, rsi = XP holder.
// Mid hook (src/fixes/leveldefer.cpp): rbx = 0xFFFFFFFF holds a level-up back during cutscenes / NPC dialogue.
inline constexpr PatchSpec kLevelUpCheck{
    "leveldefer.levelUpCheck",
    "FF 90 50 02 00 00 8B D0 48 8B CB E8 ?? ?? ?? ?? 8B D8 48 8B 4D D0 48 85 C9 74 17 F0 FF 49 08 75 11 C7 41 08 AD DE "
    "AD DE 48 8B 01 BA 01 00 00 00 FF 10 39 5E 24 0F 82",
    0x32, 0x4A7649, 0};
// Player::addCurrency(this, int gold, bool applyGoldBonus) (script addCurrency). Inline hook.
inline constexpr PatchSpec kAddCurrency{
    "cheats.addCurrency",
    "40 56 57 41 56 48 83 EC 40 48 C7 44 24 38 FE FF FF FF 48 89 5C 24 60 48 89 6C 24 68 41 8A F0 8B DA", 0, 0x4A3578,
    0};
// The merchant's sell path calling addCurrency (0x14025020C); hook offset = its return address. Not hooked.
inline constexpr PatchSpec kSellGoldReturn{
    "cheats.sellGoldReturn",
    "8B D0 0F AF D6 45 33 C0 49 8B CF E8 ?? ?? ?? ?? 44 89 A3 14 03 00 00 44 89 B3 18 03 00 00", 0x10, 0x250211, 0};
// Player::addBonusSkillPoints(this, int) (script addBonusSkillPoints). Ignores `this`: adds to the player data
// ([[game+0x1D0]+0x20]+0x10; +0x44 available, +0x48 total skill points; +0x30 is the gold). Not hooked.
inline constexpr PatchSpec kAddSkillPoints{
    "cheats.addBonusSkillPoints",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 0D ?? ?? ?? ?? 8B FA 48 85 C9 75 0C E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8D "
    "54 24 40 E8 ?? ?? ?? ?? 48 8B 4C 24 40 48 8B 18 48 85 C9 74 17 F0 FF 49 08 75 11 C7 41 08 AD DE AD DE 48 8B 01 BA "
    "01 00 00 00 FF 10 48 85 DB 74 3C",
    0, 0x4A72E0, 0};
// Character::addWrath / addHealth(this, float, bool) (script bindings); both clamp to the maximum. addHealth calls
// getMaxHealth(this) -> int at +0x9D. Not hooked.
// Death::addBoatmanCurrency(this, int) (script addBoatmanCurrency, vtable slot 0x708; only Death's own class has it,
// the other player classes have an empty stub there): [[this+0xE18]+0x30] += n (the coin count) and the player
// stats' coins-collected counter (+0xBC) += n. Not hooked.
inline constexpr PatchSpec kAddBoatmanCoins{
    "cheats.addBoatmanCurrency",
    "40 53 48 83 EC 20 48 8B 81 18 0E 00 00 8B DA 01 50 30 48 8D 54 24 30 E8 ?? ?? ?? ?? 48 8B 08 01 99 BC 00 00 00", 0,
    0x6DAA14, 0};
// Collectibles: Death's code creating a tarot card item and giving it to the player (0x1406D6E31):
// `mov rcx, [registry]` (+0, class registry), findClass(registry, Name*, load) (call at +22),
// class->createInstance (vtable +0x30), castToItem(Handle* out, Handle* in) (call at +64). Not hooked.
inline constexpr PatchSpec kItemCreate{
    "cheats.itemCreate",
    "48 8B 0D ?? ?? ?? ?? 48 89 7C 24 20 41 B0 01 48 8D 15 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 85 C0 0F 84 ?? ?? ?? ?? 4C 8B "
    "08 45 33 C0 48 8D 95 B0 00 00 00 48 8B C8 41 FF 51 30 90 48 8B D0 48 8D 4D B8 E8 ?? ?? ?? ?? 90 48 8B 8D B0 00 00 00",
    0, 0x6D6E31, 0};
// The same function handing the new item to Inventory::addItem(inventory, Handle* item) (call at +30; the handle's
// reference is consumed). Script `getInventory().addItem(...)` binds to the same function. Not hooked.
inline constexpr PatchSpec kInventoryAdd{
    "cheats.inventoryAdd",
    "48 8B 45 B8 48 85 C0 74 1E 48 89 85 00 02 00 00 F0 FF 40 08 48 8D 95 00 02 00 00 49 8B CF E8 ?? ?? ?? ?? 48 8B 45 B8",
    0, 0x6D6E9A, 0};
// Blackroot's native stone count (0x1403E26A0): getInventory(player, Handle* out) (call at +7),
// Name::Name(Name*, const char*, bool) (+0x4A), Inventory::getItemByName(inventory, Handle* out, Name*) (+0x5A),
// Name::~Name (+0xB9). Not hooked.
inline constexpr PatchSpec kInventoryFind{
    "cheats.inventoryFind",
    "48 8D 55 48 48 8B CB E8 ?? ?? ?? ?? 4C 8B 30 48 8B 4D 48 48 85 C9 74 19 41 8B C7 F0 0F C1 41 08 41 03 C7 75 0C 44 "
    "89 69 08 48 8B 01 41 8B D4 FF 10 4D 85 F6 0F 84 ?? ?? ?? ?? 33 FF 45 33 C0 48 8D 15 ?? ?? ?? ?? 48 8D 4D B8 E8 ?? "
    "?? ?? ?? 90 4C 8B C0 48 8D 55 58 49 8B CE E8 ?? ?? ?? ?? 90 48 8B D0 48 8D 4D 50 E8 ?? ?? ?? ?? 48 8B 30 48 8B 4D 50 "
    "48 85 C9 74 1A 41 8B C7 F0 0F C1 41 08 41 03 C7 75 0D 44 89 69 08 48 8B 01 41 8B D4 FF 10 90 48 8B 4D 58 48 85 C9 "
    "74 1A 41 8B C7 F0 0F C1 41 08 41 03 C7 75 0D 44 89 69 08 48 8B 01 41 8B D4 FF 10 90 48 8D 4D B8 E8 ?? ?? ?? ??",
    0, 0x3E26A0, 0};
// Quest progress: Death's code checking "The Judicator" (0x1406D6452): getQuestComponent(player, Handle* out)
// (call at +0xA), QuestComponent::getQuestByID(component, Handle* out, Name* id) (call at +0x46; searches active and
// completed quests). Quest vtable +0x78 = status. Not hooked.
inline constexpr PatchSpec kQuestLookup{
    "cheats.questLookup",
    "48 8D 95 B0 01 00 00 49 8B CF E8 ?? ?? ?? ?? 48 8B 38 48 8B 8D B0 01 00 00 48 85 C9 74 11 F0 FF 49 08 75 0B 89 71 08 "
    "48 8B 01 41 8B D5 FF 10 48 85 FF 0F 84 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 55 20 48 8B CF E8 ?? ?? ?? ?? 48 8B 18",
    0, 0x6D6452, 0};
// The same function: Quest::getObjectiveByID(quest, Handle* out, Name* id) (call at +0xE), then the objective's
// status (vtable +0x80; 0 locked, 1 active, 2 completed). QuestObjective (vtable 0x1414C6A28): +0x78 setStatus(int),
// +0x88 setQuantity(int) (0x1403ED1C0: on an active objective, reaching RequiredQuantity ([+0x28]) sets status 2 and
// fires onObjectiveQuantityChange, which is how quest scripts count collected items), +0x90 getQuantity. Not hooked.
inline constexpr PatchSpec kObjectiveLookup{
    "cheats.objectiveLookup",
    "4C 8D 05 ?? ?? ?? ?? 48 8D 55 40 48 8B CE E8 ?? ?? ?? ?? 48 8B 38 48 8B 4D 40 48 85 C9 74 1A 8B C3 F0 0F C1 41 08 03 "
    "C3 75 0F C7 41 08 AD DE AD DE 48 8B 01 41 8B D5 FF 10 48 85 FF 0F 84 ?? ?? ?? ?? 48 8B 07 48 8B CF FF 90 80 00 00 00 "
    "83 F8 02",
    0, 0x6D65F4, 0};
// Container::removeItemByName (0x140600074) followed by Container::removeItemByType(container, Name* class)
// (0x1406000E0): find by class (call at +0x86, (container, Handle* out, Name*)) and Container::removeItem(container,
// Handle* item) (call at +0xA7; the handle's reference is consumed). removeItem is the game's own removal (script
// `item.getContainer().removeItem(item)`, what merchants use when they take an item). Not hooked.
inline constexpr PatchSpec kContainerRemove{
    "cheats.containerRemove",
    "40 53 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 8B D9 4C 8B C2 48 8D 54 24 50 E8 ?? ?? ?? ?? 90 48 8B 44 24 50 48 "
    "85 C0 74 1B 48 89 44 24 58 F0 FF 40 08 48 8D 54 24 58 48 8B CB E8 ?? ?? ?? ?? 48 8B 44 24 50 48 85 C0 74 1C F0 FF "
    "48 08 75 16 C7 40 08 AD DE AD DE 48 8B 4C 24 50 48 8B 01 BA 01 00 00 00 FF 10 48 83 C4 30 5B C3 40 53 48 83 EC 30 "
    "48 C7 44 24 20 FE FF FF FF 48 8B D9 4C 8B C2 48 8D 54 24 50 E8 ?? ?? ?? ?? 90 48 8B 44 24 50 48 85 C0 74 1B 48 89 "
    "44 24 58 F0 FF 40 08 48 8D 54 24 58 48 8B CB E8 ?? ?? ?? ??",
    0, 0x600074, 0};
// Inventory size. Container (Inventory::getContainer 0x1406010BC): +0x10 Name, +0x18 NumSlots (int, engine default
// 1000; Death's script sets 21 on his seven gear containers), +0x30 Item** items, +0x38 count. Container::canAddItem
// (0x1405FF770, called by Container::addItem 0x1405FFA9C and the pickup path 0x14060098C) asks the item's vtable
// slot 0x460 canAddTo(item, container) first; nothing else reads NumSlots. The save keeps NumSlots and every item
// (writer 0x1402C56B0, reader 0x1402C5A6C: it appends all saved items with no slot check).
// Item::canAddTo (0x1405C2600), the base used by every non-stacking item: `return container->count <
// container->NumSlots` (rdx = container). Mid hook at the entry; skip = its `ret` (al = result).
inline constexpr PatchSpec kItemCanAddTo{
    "inventory.itemCanAddTo", "8B 42 18 39 42 38 0F 9C C0 C3", 0, 0x5C2600, 9};
// Stackable items' canAddTo (0x140667478): with no stack of the class in the container yet it does the same check
// (`mov eax,[rdi+0x38]; cmp eax,[rdi+0x18]; setl dil`, rdi = container); a stack that exists only checks its
// quantity. Mid hook there; skip = past the setl (dil = result).
inline constexpr PatchSpec kStackCanAddTo{
    "inventory.stackCanAddTo", "EB 0A 8B 47 38 3B 47 18 40 0F 9C C7 48 85 DB", 2, 0x667529, 10};
inline constexpr PatchSpec kAddWrath{
    "cheats.addWrath",
    "48 89 5C 24 08 57 48 83 EC 30 0F 29 74 24 20 0F 57 C0 0F 28 F1 41 8A F8 48 8B D9 0F 2F C6 76 13 48 8B 81 D0 03 00 "
    "00 F3 0F 58 70 04",
    0, 0x54359C, 0};
// addReaperEnergy (player, float, bool): the same for the Reaper energy (stats +8, maximum attribute 0x20).
inline constexpr PatchSpec kAddReaper{
    "cheats.addReaper",
    "48 89 5C 24 08 57 48 83 EC 30 0F 29 74 24 20 0F 57 C0 0F 28 F1 41 8A F8 48 8B D9 0F 2F C6 76 13 48 8B 81 D0 03 00 "
    "00 F3 0F 58 70 08",
    0, 0x543688, 0};
inline constexpr PatchSpec kAddHealth{
    "cheats.addHealth",
    "48 89 5C 24 08 57 48 83 EC 30 0F 29 74 24 20 0F 57 C0 0F 28 F1 41 8A F8 48 8B D9 0F 2F C6 76 11 48 8B 81 D0 03 00 "
    "00 F3 0F 58 30",
    0, 0x543380, 0};
// Actor::getPlayer (script getPlayer, vtable slot 0x338 of non-player characters; ignores `this`): the player
// character, from the game object (`mov rcx, [rip+X]` at +6, X = 0x141EEC2C0) -> current state -> vtable +0xD0. The HUD
// and Player::isMainPlayer use the same call. Not hooked. (An identical copy of it exists; the bytes after its end
// tell them apart.)
inline constexpr PatchSpec kGetPlayer{
    "cheats.getPlayer",
    "40 53 48 83 EC 20 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 0C E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8D 54 24 38 E8 ?? ?? "
    "?? ?? 48 8B 4C 24 38 48 8B 18 48 85 C9 74 18 F0 FF 49 08 75 12 C7 41 08 AD DE AD DE 4C 8B 01 BA 01 00 00 00 41 FF "
    "10 48 8B C3 48 83 C4 20 5B C3 CC CC 40 55",
    0, 0x51E81C, 0};
// Player isInCombat (0x1401E7D70, the script binding "isInCombat"): bit 7 of the player's +0x9F0. The player's update
// (0x1404A06D8) sets it while the countdown at +0xB60 runs. Called by the HUD that shows only in fights, not hooked.
inline constexpr PatchSpec kIsInCombat{
    "hud.isInCombat",
    "8B 81 F0 09 00 00 C1 E8 07 24 01 C3",
    0, 0x1E7D70, 0};
// Consumable::use (0x14066784C): `add [quantity], ebx` with ebx = -1. Mid hook on the load before it.
inline constexpr PatchSpec kConsumableTake{
    "cheats.consumableTake",
    "48 8B 86 F0 03 00 00 01 18 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 2F 88 0D ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ??", 0,
    0x66795E, 0};
// Creature::applyDamage (0x14057B8D4) asking whether the attacker ([event+0x160]) is a Player: attacker->getClass()
// (vtable +8) -> isA(class, PlayerClass) (vtable +0x20). Hook offset = the `mov rdx, [rip+X]` loading the Player
// class ("Player", parent "Character", registered at 0x140492FB0); X holds the class pointer. Not hooked.
inline constexpr PatchSpec kPlayerClassRef{
    "cheats.playerClassRef",
    "49 8B 8E 60 01 00 00 48 85 C9 74 1E 48 8B 01 FF 50 08 4C 8B 00 48 8B 15 ?? ?? ?? ?? 48 8B C8 41 FF 50 20 84 C0 41 8A "
    "DC",
    0x15, 0x57B992, 0};
// Unlimited horse stamina. Despair's dash meter is Horse+0xE4C (script getDashPips, binding 0x140158638; the HUD's
// DespairPips via setNumPips 0x1405FC514, which also restarts the recharge timer +0xE48 from the horse description:
// +0x684 MaxDashPips, +0x678 DashPipRechargeTime, +0x674 DashFullDrainCooldown when it hits 0). The player's mounted
// dash state (state object: +0x18 = the horse) takes one pip when the dash starts (0x1406FAA78) and one more for every
// +0x670 seconds the dash is held (0x1406FAB40): `mov eax,[rcx+0xE4C]; test; jle; dec eax; mov [rcx+0xE4C],eax; call
// 0x1405FC520` (HUD update). Mid hooks on each `dec eax` (rcx = horse); the recharge (+= 1 per DashPipRechargeTime,
// 0x1405FBAF2) is left alone.
inline constexpr PatchSpec kHorseDashStart{
    "cheats.horseDashStart", "48 8B 4F 18 8B 81 4C 0E 00 00 85 C0 7E 0D FF C8 89 81 4C 0E 00 00", 14, 0x6FAAA6, 0};
inline constexpr PatchSpec kHorseDashHeld{
    "cheats.horseDashHeld", "48 8B 4B 18 8B 81 4C 0E 00 00 85 C0 7E 0D FF C8 89 81 4C 0E 00 00", 14, 0x6FAC6C, 0};
// Unlimited ammo. RangedWeapon (class "RangedWeapon", parent "Weapon") keeps the ammo count at +0x3F0 (script Ammo:
// setter 0x1403B0800, the gun scripts read it for the HUD pips and refill it on their regen timer); its description
// RangedWeaponDesc has +0x424 UseAmmo (byte, default off: only the player's guns set it, Redemption and the pickup
// guns), +0x428 MaxAmmo, +0x42C StartingAmmo. Two native places take ammo for a shot, both only when UseAmmo is set:
//   ProjectileWeapon fire (0x1404FC6C8, r14 = description, rbx = weapon), at its end: `cmp [r14+0x424], r15b; je;
//   dec dword [rbx+0x3F0]`. Mid hook on the dec.
inline constexpr PatchSpec kAmmoFire{"cheats.ammoFire", "45 38 BE 24 04 00 00 74 06 FF 8B F0 03 00 00", 9, 0x4FCA3E, 0};
//   The other weapon class's shot (0x1405B1E78, rbx = description, rdi = weapon): `cmp byte [rbx+0x424], 0; je;
//   mov rax, [rdi+0x490]; mov ecx, [rax+0x20]; sub [rdi+0x3F0], ecx` (ecx = ammo per shot). Mid hook on the sub.
inline constexpr PatchSpec kAmmoShot{
    "cheats.ammoShot", "80 BB 24 04 00 00 00 74 10 48 8B 87 90 04 00 00 8B 48 20 29 8F F0 03 00 00", 19, 0x5B1FA5, 0};
// No overheat. The same ProjectileWeapon fire adds heat to the weapon's overheat amount (+0x590, float, overheated at
// 1; cooled in the weapon update 0x1404FA630 by the fire description's OverheatCoolSpeed +0x98): `inc [rbx+0x518]`
// (shots in a row), xmm0 = shots * OverheatMultiplier (+0x90) + OverheatIncrement (+0x8C) of the fire description
// (rdi), `addss xmm0, [rsi]; movss [rsi], xmm0` with rsi = weapon+0x590. Mid hook on the addss (xmm0 = the heat added).
inline constexpr PatchSpec kOverheatAdd{
    "cheats.overheatAdd",
    "FF 83 18 05 00 00 48 8D B3 90 05 00 00 66 0F 6E 83 18 05 00 00 0F 5B C0 F3 0F 59 87 90 00 00 00 F3 0F 58 87 8C 00 "
    "00 00 F3 0F 58 06 F3 0F 11 06",
    40, 0x4FC7A9, 0};
// Pickup guns (gun.cpp). ProjectileWeapon start recoil (weapon) (0x1404FB338), run by the weapon's animation event
// handler (0x1404FC1E0, event 2): picks the kick from the current fire description (weapon +0x548: RecoilHeightMin /
// Max +0x64 / +0x68, RecoilLeftRightMin / Max +0x6C / +0x70; RecoilUp +0x60) into +0x568 / +0x56C and sets flag 0x20.
// The weapon update grows / decays it (0x1404FB568) and the aim camera (TargetCameraState update 0x1401C3EB4) adds
// what the weapon reports (vtbl 0x648, +0x560 / +0x564) to its yaw / pitch. Inline hook.
inline constexpr PatchSpec kGunStartRecoil{
    "gun.startRecoil", "40 53 48 83 EC 40 48 8B 81 48 05 00 00 0F 29 74 24 30 48 8B D9 0F 29 7C 24 20", 0, 0x4FB338,
    0};
// Pickup guns: ProjectileWeapon update (0x1404FA630, rdi = weapon, rbx = its RangedWeaponDesc, xmm9 = dt):
// `cmp byte [rbx+0x4D0], r12b` (UseMovementScatter); `je` past the movement spread step, which widens the spread
// (+0x580) and grows the reticle (+0x554, up to MaxReticuleSize) with Death's speed. Mid hook on the cmp; skip = the
// je target.
inline constexpr PatchSpec kGunMoveScatter{
    "gun.moveScatter", "45 33 E4 44 38 A3 D0 04 00 00 0F 84 ?? ?? ?? ?? 48 8B 07 48 8D 55 A0 48 8B CF FF 90", 3,
    0x4FA6B7, 0x254};
// Pickup guns: InputMap command query (map, GameplayCommandId, input context) -> bool down (0x14016D448): the
// keyboard / mouse map's controller state builder (0x14016AFB8) and the menu / axis helpers ask it for every command.
// Input context 6 = holding a gun (BFG attach point; 0x14016D30C). Inline hook.
inline constexpr PatchSpec kInputCommandDown{
    "gun.commandDown", "48 89 5C 24 10 48 89 6C 24 18 56 57 41 56 48 83 EC 20 80 79 2F 00 45 8B F0 44 8B CA", 0,
    0x16D448, 0};
// Pickup guns: the game's input context query (0x14016D30C, no arguments -> int; 6 = an item is on the player's BFG
// attach point, i.e. a pickup gun is held). Called, not hooked.
inline constexpr PatchSpec kInputContext{
    "gun.inputContext",
    "40 53 48 83 EC 20 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 0C E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 48 8D 54 24 38 E8 ?? ?? "
    "?? ?? 48 8B 4C 24 38 48 8B 18 48 85 C9 74 17 F0 FF 49 08 75 11 C7 41 08 AD DE AD DE 48 8B 01 BA 01 00 00 00 FF 10 "
    "48 8B 05 ?? ?? ?? ?? 48 85 C0 75 0C E8",
    0, 0x16D30C, 0};
// Pickup guns: ProjectileWeapon shot spread (0x1404FEC4C, rbx = weapon, rcx = fire desc): for a shot in a row the
// spread (+0x580) grows by a random step times the shots in a row (+0x518), clamped to the fire desc's 0x50..0x54.
// Mid hook on the step's first instruction; skip = past the clamp (the spread keeps its value).
inline constexpr PatchSpec kGunShotSpread{
    "gun.shotSpread", "F3 0F 10 71 58 FF 15 ?? ?? ?? ?? F3 44 0F 10 15 ?? ?? ?? ?? 48 8D 8B 80 05 00 00", 0, 0x4FED18,
    0x8C};
// Pickup guns: the aim camera's reticle step (TargetCameraState, 0x1401C45D8): xmm8 = the weapon's reticle scale
// (+0x554: 1 standing, grows with movement / shots), stored as the {w, h} argument of the HUD's Reticle_Scale call
// (0x140283938, the HUD movie multiplies it by its own size). Mid hook on the first store.
inline constexpr PatchSpec kGunReticleScale{
    "gun.reticleScale", "F3 44 0F 11 44 24 70 F3 44 0F 11 44 24 74 48 8D 54 24 70 48 8B 8F 08 01 00 00 E8", 0,
    0x1C4BDB, 0};
// Aim target name (TargetCameraState update, 0x1401C45D8, end): while aiming, the camera places the lock-on reticle
// (reticule_focus: target name, level, health; state +0x100) over the aimed target and scales it by the UIManager's
// +0x1B0 pair (rcx, stored at [rsp+0x58], also used to centre it), not the fixed {1, 1} the focus (lock-on) camera
// gives it (0x140217273). Mid hook on that store (mov [rsp+0x58], rcx).
inline constexpr PatchSpec kAimTargetScale{
    "gun.aimTargetScale", "E8 ?? ?? ?? ?? 48 8B 88 B0 01 00 00 48 89 4C 24 58 48 8B 8F 00 01 00 00 F3 0F 10 81 1C 01 00 00",
    12, 0x1C4D1A, 0};
// Pickup guns: the move state's interact handler (base MoveState 0x140618858) after the player's context manager
// did nothing (no chest, item, NPC, ... to use): the state's own interact transition (vtable +0xA8 to the state id
// at desc +0xE0). With a gun held that transition drops the gun. Mid hook on `mov rax,[rbx]`; the skip goes to
// `mov al, cl` (rcx = 0: not handled).
inline constexpr PatchSpec kGunInteractDrop{
    "gun.interactDrop",
    "48 8B 53 10 8B 82 44 01 00 00 C1 E8 07 A8 01 75 ?? 48 8B 03 8B 92 E0 00 00 00 48 8B CB FF 90 A8 00 00 00", 0x11,
    0x6188D0, 0x14};
// Pickup guns: the same handler's first branch. The state desc's flags +0x144: bit 8 AllowContext (else the handler
// answers "not handled" at once), bit 7 OverrideContext. With OverrideContext set (the gun's move state) the state's
// own interact transition runs BEFORE the context manager, so the drop above is never reached: a tap drops the gun
// even next to a chest. Mid hook on `mov rax,[rbx]` of that early transition; hook +0x23 is the
// `call 0x14065106C` (context manager activate, rcx = [[rbx+0x18]+0xB28]); the skip goes to `mov al, cl`
// (0x1406188E4: the handler returns cl).
inline constexpr PatchSpec kGunInteractFirst{
    "gun.interactFirst",
    "8B 8A 44 01 00 00 8B C1 C1 E8 08 A8 01 74 ?? C1 E9 07 F6 C1 01 74 ?? 48 8B 03 8B 92 E0 00 00 00 48 8B CB FF 90 "
    "A8 00 00 00 8A C8 84 C0 75 ?? 48 8B 43 18 48 8B 88 28 0B 00 00 E8",
    0x17, 0x618891, 0x53};
// Key Bindings: CharacterMenu requestKeyRemapping(menu, movie, callbackName, row) (0x1401A843C), the script call
// that opens the "press a key" prompt: stores the callback (+0x308, name +0x310) and the row (+0x330). The game
// then feeds key presses to its remap handler (0x1401A8488) until it answers CallbackKeyRemapResponse. Inline hook.
inline constexpr PatchSpec kKeyRemapRequest{
    "keybinds.requestKeyRemapping", "48 89 5C 24 08 57 48 83 EC 20 83 64 24 48 00 48 8B D9 48 89 91 08 03 00 00", 0,
    0x1A843C, 0};

// Camera turn speed (src/fixes/turnspeed.cpp). The platform camera's and the wall climb camera's read of the look axes: `mov r9b, 1;
// lea r8, y; lea rdx, x; call 0x14014DB50` (self, float* x, float* y, bool); after the platform one `mov rax, [input object]` (+0x3D =
// controller in use). Inline hook on the call's target.
inline constexpr PatchSpec kLookPlatform{
    "turnspeed.lookPlatform", "41 B1 01 4C 8D 45 30 48 8D 55 20 E8 ?? ?? ?? ?? 48 8B 05", 0, 0x17C2A0, 0};
inline constexpr PatchSpec kLookClimb{
    "turnspeed.lookClimb", "41 B1 01 4C 8D 45 6F 48 8D 55 67 E8 ?? ?? ?? ?? F3 0F 10 7D 67", 0, 0x1E237E, 0};
// Their stick step (self, x, y, dt, float* yaw speed, float* tilt speed) (0x14014D4A4), called by these two only. Mid hook at its start: xmm1 x, xmm2 y, xmm3 dt.
// The climb camera uses rdx and r9 after the call, so an inline hook in C++ breaks it (its camera stood still, 2027-01-01).
inline constexpr PatchSpec kStickTurn{
    "turnspeed.stickTurn", "48 83 EC 18 F3 0F 10 2D ?? ?? ?? ?? 0F 29 34 24 0F 57 F6 0F 2F F1 0F 28 E2 0F 28 C1 76 03 0F 57 C5", 0, 0x14D4A4, 0};
// Keyboard movement: InputMap::GetMoveStick(map, controllerState*, float* x, float* y) (0x14016B66C), vtable slot
// 0x70 of the keyboard / mouse input map (vtable 0x141414CE0; the pad map has its own, 0x140237B90, which reads the
// stick). It asks the input manager (global 0x141FF71A0) for a digital axis per pair of commands (0x140269C14:
// +1.0 if the first command is down, -1.0 more if the second is): x = RIGHT (3) - LEFT (2), y = DOWN (1) - UP (0)
// (GameplayCommandId), and writes x to state+0x8 and *x, y to state+0xC and *y. Inline hook (smooth keyboard movement).
inline constexpr PatchSpec kKeyMoveStick{
    "keymove.getMoveStick",
    "48 8B C4 57 48 83 EC 30 48 C7 40 E8 FE FF FF FF 48 89 58 08 48 89 68 18 48 89 70 20 49 8B F9 49 8B F0 48 8B DA "
    "48 8D 2D ?? ?? ?? ?? 48 8B 0D",
    0, 0x16B66C, 0};
// Keyboard movement: the player controller's update (0x1402D3A28; rsi = controller, [rsi+0x10] = Death,
// [rsi+0x38] = active input map) reading the move stick: `call [rax+0x70]` with x at [rbp+0x1F8], y at [rbp+0x1E0],
// then a 0.35 radial dead zone and the camera-relative move. Not hooked: the address after the call is the return
// address GetMoveStick sees when the player's movement is read (the only caller found).
inline constexpr PatchSpec kPlayerMoveStickRead{
    "keymove.playerMoveRead",
    "48 8B 03 4C 8D 8D E0 01 00 00 4C 8D 85 F8 01 00 00 48 8D 55 90 48 8B CB FF 50 70 F3 0F 10 B5 F8 01 00 00", 0x1B,
    0x2D3DAF, 0};
// Item list entry builder (0x1402BD550): (item, GFx::Value* outObject, movie). Fills one item's list object
// { name, description, image, rarity, levelRequirement, ... } for the character / inventory, chronicle, merchant,
// tome and quick menus. Inline hook.
inline constexpr PatchSpec kItemListEntry{
    "itemhelp.listEntry",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 E8 FC FF FF 48 81 EC E0 03 00 00 48 C7 85 A0 02 00 00 FE FF FF FF",
    0, 0x2BD550, 0};
// Offset in kItemListEntry of `call 0x1400C1BFC` (name string handle -> C string) on the item name (0x1402BD5DD).
inline constexpr int kItemListEntryCStrCall = 0x8D;
// Item details builder (0x1402BE52C): (owner, item, GFx::Value* outArray, movie, bool, bool). Builds the property
// rows { name, attributeID, value, possessable, diff } of an item info panel: one per modifier of `item`, then, when
// comparing, one per property that only the compared (equipped) item has. Inline hook.
inline constexpr PatchSpec kItemDetails{
    "itemhelp.details",
    "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D AC 24 08 FE FF FF 48 81 EC F8 02 00 00 48 C7 85 50 01 00 00 FE FF FF FF",
    0, 0x2BE52C, 0};
// WindowManager get-window-by-name (0x140232F70): (wm, WindowRef* out, const NameHandle* name). Used by the script
// functions pushWindow / swapWindow to find the window they switch to. Inline hook.
inline constexpr PatchSpec kWindowByName{
    "itemhelp.windowByName",
    "48 8B C4 48 89 50 10 53 48 83 EC 30 48 C7 40 F0 FE FF FF FF 48 8B DA 83 60 E8 00 49 8B D0",
    0, 0x232F70, 0};
// WindowManager set-active-window (0x140233930): (wm, WindowRef window). Every window switch goes through it
// (pushWindow, swapWindow, popWindow, ...). Inline hook.
inline constexpr PatchSpec kWindowActivate{
    "itemhelp.windowActivate",
    "48 89 54 24 10 53 56 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 8B F2 48 8B D9 8B 05 ?? ?? ?? ?? A8 01 75 32 83 "
    "C8 01 89 05 ?? ?? ?? ?? 45 33 C0 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 "
    "?? ?? ?? ?? 90 8B 05 ?? ?? ?? ?? 48 8D 3D ?? ?? ?? ?? A8 02 75 28 83 C8 02 89 05 ?? ?? ?? ?? 45 33 C0 48 8D 15 ?? "
    "?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 83 64 24 68 00",
    0, 0x233930, 0};
// Localization lookup (0x1400BAB90): (const char* key, Entry** out) -> bool; Entry+8 = translated text. Called,
// not hooked.
inline constexpr PatchSpec kLocalize{
    "itemhelp.localize",
    "48 8B C4 55 57 41 56 48 8B EC 48 81 EC 80 00 00 00 48 C7 45 B0 FE FF FF FF 48 89 58 18",
    0, 0xBAB90, 0};

// Weapon renaming (src/fixes/rename.cpp). Both called / read, not hooked.
// EquippableItem::getName (0x140673EE0, item vtable slot 0x4F0): (item, Name* out) -> out. Returns the item's
// UserCustomName when it is set (`lea rdx, [rdi+0x358]; cmp qword [rdx], 0` at +0x63: the field's offset is read from
// there), otherwise the generated name or the per-rarity pickup title. Every item list, header and popup asks it. Also
// the check that an object is an EquippableItem (its vtable slot 0x4F0 is this function).
inline constexpr PatchSpec kItemGetName{
    "rename.itemGetName",
    "48 8B C4 55 57 41 56 48 8B EC 48 83 EC 70 48 C7 45 C8 FE FF FF FF 48 89 58 18 48 89 70 20 48 8B 05 ?? ?? ?? ?? 48 "
    "33 C4 48 89 45 F8 48 8B DA 48 8B F9 83 65 C0 00 48 8D 55 B8 E8 ?? ?? ?? ?? 4C 8B 30 48 8B 4D B8 48 85 C9 74 18 F0 "
    "FF 49 08 75 12 C7 41 08 AD DE AD DE 4C 8B 01 BA 01 00 00 00 41 FF 10 48 8D 97 58 03 00 00 48 83 3A 00",
    0, 0x673EE0, 0};
inline constexpr int kItemGetNameField = 0x63;  // `lea rdx, [rdi+disp32]` (48 8D 97): disp32 = UserCustomName offset
// Name constructor (0x1400C183C): (Name* out, const char* text, bool) -> out = the text's 64-bit hash, registered in
// the name table. UIElement getControlByName (vtable +0x240) compares a control's +0x48 with it. Called, not hooked.
inline constexpr PatchSpec kNameCtor{
    "subtitles.nameCtor",
    "48 8B C4 57 48 83 EC 40 48 C7 40 E8 FE FF FF FF 48 89 58 10 48 89 68 18 48 89 70 20 41 8A E8 48 8B FA 48 8B F1 49 83 C9 FF",
    0, 0xC183C, 0};
// Name assign (0x1400C1A4C): (Name* dst, const Name* src); releases dst's old name, takes a reference on src's.
inline constexpr PatchSpec kNameAssign{
    "rename.nameAssign",
    "4C 8B DC 57 48 83 EC 30 49 C7 43 E8 FE FF FF FF 49 89 5B 10 49 89 73 18 48 8B FA 48 8B D9 48 8B 01 48 39 02 0F 84",
    0, 0xC1A4C, 0};

// Foundry second heartstone fix (src/fixes/foundry.cpp). All called, not hooked.
// World::findObjectByName(world, const Name* name) -> WorldObject* (script World.findObjectByName; borrowed pointer).
inline constexpr PatchSpec kFindObjectByName{
    "foundry.findObjectByName",
    "48 89 5C 24 08 48 89 6C 24 18 56 57 41 56 48 83 EC 20 48 83 3A 00 48 8B FA 48 8B F1 75 04 33 C0 EB 64 8B 69 38 33 "
    "DB 85 ED",
    0, 0x90D244, 0};
// The script VM from C++ (src/scriptvm.cpp: Dust's frozen-in-the-air fix). Not hooked. ExternalInterface "A"
// (0x140A137A0): the Name constructor (call at +0xA2), the script function by name (+0xAF, 0x1400FC418: object vtable
// +0x48 lookup, borrowed), the Name destructor (+0xCC).
inline constexpr PatchSpec kScriptExternalA{
    "script.externalA",
    "48 8B C4 48 89 48 08 55 57 41 56 48 8B EC 48 83 EC 70 48 C7 45 F0 FE FF FF FF 48 89 58 10 48 89 70 18 41 8B F1 49 "
    "8B F8 4C 8B F2 41 83 F9 01 7C 1A 41 8B 40 08 C1 E8 06 A8 01 74 09 49 8B 40 10 4C 8B 00 EB 09 4D 8B 40 10",
    0, 0xA137A0, 0};
// The call of a script function with GFx arguments (0x140A1486C): the argument stack's alloc (call +0x73) and
// constructor (+0x85), push (+0xDF: consumes the reference), GFx -> script value typed (+0x19C: (Value** out,
// GFx::Value*, type, movie)), pop (+0x298), the stack's destructor (+0x502) and free (+0x50A, also the game's free for
// its std::string buffers). The function: vtable +8 parameter count, +0x30 untyped, +0x38 invoke(fn, object, stack, 0).
inline constexpr PatchSpec kScriptCallArgs{
    "script.callArgs",
    "48 8B C4 44 89 48 20 4C 89 40 18 48 89 50 10 48 89 48 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 68 B9 48 81 EC "
    "E8 00 00 00 48 C7 45 DF FE FF FF FF 41 8B D9 4D 8B E0 4C 8B FA 48 8B 75 77",
    0, 0xA1486C, 0};
// Test channel (src/testchannel.cpp, test sessions only): the object lists findObjectByName searches, walked to list
// the actors near Death. Not hooked or called; resolved only to check the offsets still match. World (kFindObjectByName):
// levels +0x30 (array of entries, count +0x38; level = entry +0x20), its own object container +0x60. Level (0x1408C90A8,
// findObjectByName per level): sub-levels +0x28 (array, count +0x30; sub-level = entry +0x60, its container +0x20,
// read by 0x1408C97A0), objects +0x58 (array of WorldObject*, count +0x60). Container find (0x14096D590): a list at
// +0xD0 of nodes {next +0, object +8}; an object's Name is its vtbl+0x58 call.
inline constexpr PatchSpec kLevelFindObject{
    "testchannel.levelFindObject",
    "40 53 55 56 57 41 56 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 4C 8B F2 48 8B F9 33 DB 8B 71 30 85 F6 7E 54 44 8B C3 "
    "48 8D 54 24 60 48 8B CF E8 ?? ?? ?? ?? 48 8B 28 48 8B 4C 24 60 48 85 C9 74 17 F0 FF 49 08 75 11 C7 41 08 AD DE AD "
    "DE 48 8B 01 BA 01 00 00 00 FF 10 48 85 ED 74 15 49 8B D6 48 8B 4D 20 E8 ?? ?? ?? ?? 48 85 C0 0F 85 ?? ?? ?? ?? FF "
    "C3 3B DE 7C AC 83 7F 60 00 7E 06 48 8B 5F 58 EB 02 33 DB",
    0, 0x8C90A8, 0};
inline constexpr PatchSpec kSubLevelGet{
    "testchannel.subLevelGet",
    "40 53 48 83 EC 20 48 8B DA 45 85 C0 79 06 48 83 22 00 EB 16 44 3B 41 30 7D F4 48 8B 49 28 49 63 C0 48",
    0, 0x8C97A0, 0};
inline constexpr PatchSpec kContainerFind{
    "testchannel.containerFind",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 99 D0 00 00 00 48 8B FA EB 18 48 8B 4B 08 48 8B 01 FF 50 58 48 8B C8 48 8B 07 "
    "48 39 01 74 15 48 8B 1B 48 85 DB 75",
    0, 0x96D590, 0};
// Live access for in-game tests. Not hooked; called / read through these anchors.
// The script VM: values are ref-counted objects (+8 count; vtable +8 type: 2 int, 3 float, 4 bool, 5 string, 7 object,
// 15 name; +0x70 toString(this, std::string* out), +0x88 the object of an object value). A script object's class:
// vtable +8 getClass; the class: vtable +0x10 name, +0x18 super class (the root class ends the chain), +0x20 isA(class),
// +0x40 findMember(class, const Name*, Class** owner), members +0x28 (array, count +0x30; member: Name +0x10, vtable +8
// type, +0x28 read-only, +0x58 set(member, object, Value** consumed), +0x60 get(member, Value** out, object)).
// (ExternalInterface "A" and the call with GFx arguments: kScriptExternalA / kScriptCallArgs above.)
// The script VM's member read (0x1401111B8, the property opcode): checked only (the class / member vtable slots above:
// `call [rax+0x88]` object of the value, `call [rax+0x40]` findMember).
inline constexpr PatchSpec kScriptGetProperty{
    "gamelive.getProperty",
    "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E1 48 81 EC E8 00 00 00 48 C7 45 07 FE FF FF FF 4C 8B F1 45 33 "
    "E4 41 8A F4 48 8D 55 6F 48 8B 49 38 E8 ?? ?? ?? ?? 90 45 8D 6C 24 01",
    0, 0x1111B8, 0};
// Members of a class chain copied (0x1400FEE44): the root class (`mov r15, [rip+X]` at +0x34) ends the super chain;
// members +0x28 / count +0x30.
inline constexpr PatchSpec kScriptMembersWalk{
    "gamelive.membersWalk",
    "4D 85 C9 0F 84 ?? ?? ?? ?? 48 8B C4 4C 89 40 18 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 40 48 C7 40 B8 FE FF FF "
    "FF 48 89 58 08 4D 8B E1 48 8B FA 4C 8B E9 4C 8B 3D ?? ?? ?? ?? 4C 8B B4 24 A0 00 00 00",
    0, 0xFEE44, 0};
// Objects of a container by class (0x14096D6A4, World.findObjectsByClassName): the list at +0xD0 {next, object}; an
// object that is itself a container (its class isA the class at `mov rdx, [rip+X]` +0x92) is walked too.
inline constexpr PatchSpec kContainerByClass{
    "gamelive.containerByClass",
    "48 8B C4 44 88 48 20 48 89 50 10 55 56 57 48 83 EC 40 48 C7 40 D0 FE FF FF FF 48 89 58 18 41 8A C1 49 8B E8 48 8B "
    "FA 83 64 24 20 00 48 83 22 00 83 62 08 00",
    0, 0x96D6A4, 0};
// A level's objects by class (0x1408C9334): sub-levels (+0x30 count), its own container +0xB0, objects +0x68 (count
// +0x70). Checked only.
inline constexpr PatchSpec kLevelByClass{
    "gamelive.levelByClass",
    "48 8B C4 48 89 50 10 55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 50 48 C7 45 D8 FE FF FF FF 48 89 58 18 45 "
    "8A E9 4D 8B E0 48 8B FA 48 8B D9 83 65 D0 00 48 83 22 00 83 62 08 00",
    0, 0x8C9334, 0};
// A WorldObject's component by class (0x14095FB78, getComponent): components +0x40 (count +0x48). Checked only.
inline constexpr PatchSpec kComponentByClass{
    "gamelive.componentByClass",
    "48 89 5C 24 08 48 89 6C 24 10 48 89 74 24 18 57 48 83 EC 30 83 64 24 20 00 83 79 48 00 49 8B E8 48 8B FA 7E 06 48 "
    "8B 59 40",
    0, 0x95FB78, 0};
// Light block test: the three pushes of a light into the frame's light
// list (zone manager +0xA0), each `call 0x1400FAD9C` with rdx -> the light pointer. A: a zone's light list (0x1409BD7AC),
// B: a zone's second list (0x1409BD878), C: the light-mask collection of the zone update (0x1409BB778). Mid hooks on the
// calls; skip = the instruction after the call.
inline constexpr PatchSpec kLightPushA{
    "gamelive.lightPushA",
    "48 8B 0B 48 83 C3 08 48 89 4C 24 38 39 71 14 74 11 48 8D 8D A0 00 00 00 48 8D 54 24 38 E8 ?? ?? ?? ?? 48 3B DF 75 D9 48 8B 5C 24 30",
    0x1D, 0x9BD7F7, 5};
inline constexpr PatchSpec kLightPushB{
    "gamelive.lightPushB",
    "48 8B 0B 48 83 C3 08 48 89 4C 24 38 39 71 14 74 17 48 8B 01 FF 50 10 48 8D 8D A0 00 00 00 48 8D 54 24 38 E8 ?? ?? ?? ??",
    0x23, 0x9BD8C9, 5};
inline constexpr PatchSpec kLightPushC{
    "gamelive.lightPushC",
    "48 8B 0B 8B 47 10 48 83 C3 08 48 89 4D C0 39 41 14 74 1A 83 61 70 FB 48 8B 01 FF 50 10 48 8D 55 C0 48 8D 8F A0 00 00 00 E8 ?? ?? ?? ?? 49 3B DE 75 CE",
    0x28, 0x9BBDB8, 5};
// WorldObject::executeEvent(object, const Name* event) -> bool (script obj.executeEvent): runs the object's own script
// handler and every listener attached to the object (VisScript AttachEventModules), as the objects' scripts do.
// Its first call (+0x1D, E8) is the script-function call by name (0x140105480: obj, const Name* function -> true when
// it ran), the call InvokeMethodModule makes (0x1408A9AA8); src/fixes/barrier.cpp calls and mid-hooks it.
inline constexpr PatchSpec kExecuteEvent{
    "foundry.executeEvent",
    "48 89 5C 24 10 48 89 6C 24 18 48 89 4C 24 08 56 57 41 56 48 83 EC 20 48 8B EA 48 8B F9 E8 ?? ?? ?? ?? FF 47 78 48 "
    "8B 5F 70",
    0, 0x118E70, 0};
// Dev toolkit's boss command (src/fixes/devtools.cpp). WorldObject::visScriptCall(object, const Name* script,
// const Name* call) (script obj.visScriptCall, 0x14095EBD0; the binding at 0x14095B99D): finds the level script
// (visscriptmodulesystem) named `script` in the object's world (+0x58) with World::findObjectByName, checks its class,
// and runs the first of its modules whose Name at +0x58 is `call` through that module's vtable +0x110: an
// ExternalCallModule (EventName at +0x58) fires its output, as a VisScriptCallModule's call does. Not hooked; called.
inline constexpr PatchSpec kVisScriptCall{
    "devtools.visScriptCall",
    "40 56 57 41 56 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 58 4D 8B F0 48 8B 49 58 48 85 C9 0F 84 ?? ?? ?? "
    "?? E8 ?? ?? ?? ?? 48 8B D8 48 85 C0 0F 84",
    0, 0x95EBD0, 0};
// Save flags (what VisScript SaveDataModule checks / sets): get(unused, Name* out, const Name* world, const Name* level,
// const Name* flag) -> out; set(unused, const Name* world, const Name* level, const Name* flag, const Name* value,
// bool newGamePlusPersistence). The save stores them under hash(level + flag) in the world's section.
inline constexpr PatchSpec kGetSaveFlag{
    "foundry.getSaveFlag",
    "48 8B C4 55 57 41 56 48 8D 68 A9 48 81 EC C0 00 00 00 48 C7 45 CF FE FF FF FF 48 89 58 08 48 89 70 18 48 8B 05 ?? "
    "?? ?? ?? 48 33 C4 48 89 45 37",
    0, 0x2B3280, 0};
inline constexpr PatchSpec kSetSaveFlag{
    "foundry.setSaveFlag",
    "40 55 53 56 57 41 54 41 56 41 57 48 8D 6C 24 E9 48 81 EC C0 00 00 00 48 C7 45 A7 FE FF FF FF 48 8B 05 ?? ?? ?? ?? "
    "48 33 C4 48 89 45 0F 49 8B F8",
    0, 0x2B34C4, 0};

// Stuck enemies in arena fights (src/fixes/arena.cpp).
// SpawnMonsterEventModule's spawn step (vtable slot 0x128, 0x1406B4270; this = the module): spawns one enemy at the
// next of its spawn points (+0xB8 array, count +0xC0) and adds it to the module's alive list (+0xE8 array of
// handles, count +0xF0), the enemies the fight waits for. The module's event handler (slot 0x110, 0x1406B3EF8) takes
// an enemy off that list on its onDead / onExitBroadphase and fires the module's "All Dead" output when the list is
// empty; arena scripts open their gates from there. Inline hook: tells the fix which modules are running a fight.
inline constexpr PatchSpec kArenaSpawnStep{
    "arena.spawnStep",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC B0 00 00 00 48 C7 45 FF FE FF FF FF 48 89 58 10 48 "
    "8B F1 4C 8D A9 B8 00 00 00",
    0, 0x6B4270, 0};
// In that event handler, `mov rdx, [rip+X]` (the class check on the enemy before its spawn point is reset; 0x1406B4146):
// X holds the Monster class (Monster : NPC, every spawned enemy). Not hooked.
inline constexpr PatchSpec kArenaMonsterClassRef{
    "arena.monsterClassRef",
    "48 8B 03 48 8B CB FF 50 08 4C 8B 00 48 8B 15 ?? ?? ?? ?? 48 8B C8 41 FF 50 20 84 C0 75 02 33 DB 48 85 DB 74 65 48 "
    "8D 93 88 09 00 00",
    12, 0x6B4146, 0};
// Monster::warp(monster, const Vector3* pos) (script Monster.warp, 0x14057FE60): setPosition (vtable slot 0x68) and
// the same position to the monster's movement controller (+0x3A8, its vtable slot 0x28), so it continues from there.
// Called, not hooked.
inline constexpr PatchSpec kMonsterWarp{
    "arena.monsterWarp",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B 01 48 8B FA 48 8B D9 FF 50 68 48 8B 8B A8 03 00 00 48 8B D7 48 8B 01 48 8B 5C "
    "24 30 48 83 C4 20 5F 48 FF 60 28",
    0, 0x57FE60, 0};

// Dev toolkit (src/fixes/devtools.cpp). CinematicModule's input handler (vtable +0xD0, 0x140928F7C; edx = input:
// 0 Play, 1 Enable, 2 Disable): Play finds the module's CinematicName (+0x58) in its world (+0x68) with
// World::findObjectByName, gets the object's CinematicComponent (call at +0x4E: (object, Handle* out) -> Handle*,
// 0x1403E4DEC) and, if the component has an owner (+0x10), plays its DSCinematic (+0x20) through
// CinematicComponent::play(component, cinematic, listener) (call at +0x8D, 0x14098D910; listener = the module, may be
// null: script CinematicComponent.playCinematic passes its argument the same way) -> CinematicInstance* (null = not
// started); else it fires output 2 (onFail). Not hooked; the two call targets are used.
inline constexpr PatchSpec kCineModuleInput{
    "devtools.cineModuleInput",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B D9 85 D2 74 1D FF CA 74 10 FF CA 0F 85 ?? ?? ?? ?? 88 51 60 E9 ?? ?? ?? ?? C6 41 "
    "60 01 E9 ?? ?? ?? ?? 80 79 60 00 74 ?? 48 8D 51 58 48 8B 49 68 E8 ?? ?? ?? ?? 48 85 C0 74 ?? 48 8D 54 24 40 48 8B "
    "C8 E8 ?? ?? ?? ?? 48 8B 4C 24 40 48 8B 38",
    0, 0x928F7C, 0};
inline constexpr int kCineModuleGetComponentCall = 0x4E;
inline constexpr int kCineModulePlayCall = 0x8D;

// Skip in-game scenes (src/fixes/cutsceneskip.cpp). The short scripted scenes are DSCinematic sequences (worlds.bin
// "cinematic" objects with a CinematicComponent): a DSCinematicDirector group (Length +0x20, MainCinematic +0x24 = it
// takes the camera, flag word +0x4C: bit 2 Skippable, bit 1 RestoreCameraOnExit, bit 3 ShowBars) plus world-object
// groups, each a list of tracks (camera state, VisScript events, movement, animation, sound, VO, fades, slow time...).
// A CinematicManager (World component) runs one CinematicInstance per playing sequence.
// CinematicInstance (vtable 0x141471A80): +0xA0 the playing DSCinematic (its +0x18/+0x20 = groups; groups[0] = the
// director desc), +0xA8 World, +0xD8 "skipped" flag.
// CinematicInstance::Update(instance, float dt) -> bool still running (vtable +0x68, 0x1408581E8), called by
// CinematicManager::Update each frame. The director instance advances the time (stops once time > Length), then every
// group's tracks are updated to that time (trigger tracks fire every trigger up to it, in order), then it returns false
// when the director is done or +0xD8 is set. Inline hook.
inline constexpr PatchSpec kCineUpdate{
    "cutsceneskip.instanceUpdate",
    "48 89 5C 24 10 55 56 57 48 83 EC 30 48 8B 91 90 00 00 00 48 8B D9 48 8D 4C 24 68 0F 29 74 24 20", 0, 0x8581E8, 0};
// CinematicInstance::Stop(instance) (vtable +0x70, 0x1408582FC): every group's stop, then the director's end handler.
// With +0xD8 set they take the game's own skip path: the camera goes back at once instead of blending over
// TransTimeFromExitState, sounds marked StopOnSkip (the default) stop. After Stop the manager tells the listener
// (CinematicComponent 0x14098D6CC) and it sends onCinematicComplete(cinematic, skipped = +0xD8). Inline hook.
inline constexpr PatchSpec kCineStop{
    "cutsceneskip.instanceStop",
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 48 63 81 98 00 00 00 33 DB 48 8B F9 85 C0 7E 07 48", 0, 0x8582FC, 0};
// DSCinematic pre-update (0x14030B874; rbx = the playing DSCinematic, rdi = instance, xmm6 = time), at the director's
// Skippable test (rax = director desc). Skippable scenes run the game's skip prompt here (0x14030AF0C on the state at
// DSCinematic +0x30: after 2 s any key / pad button shows the HudButtons "Skip" prompt for 5 s, a second press
// confirms) and set instance +0xD8 when confirmed. Mid hook; skip = into that block, as if the scene were Skippable.
inline constexpr PatchSpec kCineSkippable{
    "cutsceneskip.skippableTest",
    "48 8B FA 48 8B D9 0F 28 F2 E8 ?? ?? ?? ?? 44 8A 40 4C 41 C0 E8 02 41 F6 C0 01 74 19 48 8D 4B 30", 14, 0x30B891,
    0x0E};
// In it, the `je` (+0x0C from the hooked instruction, 0x14030B89D) that a scene without the flag takes past the prompt
// block (to 0x14030B8B8). With Skip in-game scenes off the hook sends the game's Skippable scenes there too: no prompt.
inline constexpr int kCineSkippableJe = 0x0C;
// The story video player's update (0x1401EB7D4; the video the new game / NG+ opening plays during the level's load,
// window ui_core/videosubtitles): rbx = the video's desc (+0x30 skippable, +0x34 prompt delay, +0x40 time), r13 = the
// player, whose +0x60 is the same skip prompt state as a DSCinematic's (shown, confirmed, delay, shown at, duration),
// run by the same routine 0x14030AF0C. Right after that call, at `cmp byte [r13+0x61], 0` (confirmed: the video ends
// through the player's finish). Mid hook (cutsceneskip: DS2Fix's keyboard / mouse in story videos).
inline constexpr PatchSpec kVideoPrompt{
    "cutsceneskip.videoPrompt",
    "80 7B 30 00 75 09 45 84 FF 0F 84 ?? ?? ?? ?? 41 80 7D 10 00 74 05 0F 57 C0 EB 05 F3 0F 10 43 34 F3 41 0F 11 45 64 "
    "49 8D 4D 60 F3 0F 10 4B 40 E8 ?? ?? ?? ?? 41 80 7D 61 00",
    0x34, 0x1EB97B, 0};
// UITextureReplacementItem's texture (vtable 0x141432848 entry 0x1401F1904; rdi = item: +0x18 texture name, +0x20
// GameplayAction, +0x28 UIAction). On PC (the PC package; consoles and a pad take the item's own texture) a UI action
// gets its key picture by name: UI_ACCEPT "button_ui_accept_64", UI_CANCEL "button_ui_cancel_64" (the Esc key), ...;
// a gameplay action the picture of the key bound to it ("button_context", "button_activate", "button_attack" by key
// code, else a generic key with its name). Called once per external image when a movie loads (the image
// loader, 0x140A0D68C, dispatches by image name). Here, in the UI_CANCEL branch, right after `lea rdx, name`
// (rdx = "button_ui_cancel_64"), before the Name is built from it and looked up (texture manager vtable +0x80).
// Mid hook (the HUD's skip prompt gets the left-click picture; cutscenelogic::PromptShowsClick).
inline constexpr PatchSpec kUiCancelPicture{
    "cutsceneskip.uiCancelPicture",
    "48 8D 15 ?? ?? ?? ?? 48 8D 4C 24 70 E8 ?? ?? ?? ?? 90 4C 8B 0B 4C 8B C0 48 8D 54 24 20 48 8B CB 41 FF 91 80 00 00 00",
    7, 0x1F1B16, 0};
// Trigger tracks' shared update (0x14030F49C; rdi = track desc, rbx = track instance, xmm6 = time): fires each trigger
// whose time has come through the track's vtable +0x98. At the load of that vtable (rdi = track). Mid hook; skip = past
// the call (the trigger counts as done without firing).
inline constexpr PatchSpec kCineTrigger{
    "cutsceneskip.triggerFire",
    "4C 63 43 20 48 8B 57 18 49 8B C8 48 C1 E1 04 F3 0F 10 04 11 F3 0F 5C C6 0F 2F 05 ?? ?? ?? ?? 77 22 4C 8B 17 4C 8D "
    "4A 08 48 8B D3 4C 03 C9 48 8B CF 41 FF 92 98 00 00 00",
    0x21, 0x30F4DD, 0x17};
// CinematicComponent::play(component, DSCinematic*, listener) (0x14098D910), right after CinematicManager::play
// returned the new instance (rax; rdi = component, [component+0x10] = owner world object). Mid hook (names for the log).
inline constexpr PatchSpec kCinePlayed{
    "cutsceneskip.played",
    "E8 ?? ?? ?? ?? 48 8B D8 48 89 45 7F 48 85 C0 74 26 48 8D 4F 38 48 8D 55 7F E8", 5, 0x98DB06, 0};
// CinematicModule's onCinematicComplete handler (module, ?, bool skipped) (0x14092903C): fires output 1
// (onCinematicComplete), or when skipped output 3 (onSkipped) and output 1 only if FireCompleteOnSkipped (+0x61).
// The level scripts wire the scene's end to output 1. Mid hook at entry (log only; CinematicName = Name at +0x58).
inline constexpr PatchSpec kCineModuleDone{
    "cutsceneskip.moduleDone",
    "40 53 48 83 EC 20 48 83 79 68 00 48 8B D9 74 2A 45 84 C0 74 14 48 8B 01 BA 03 00 00 00 FF 90 C8 00 00 00 80 7B 61",
    0, 0x92903C, 0};
// Module::fireOutput(module, int output) (0x1400D6920, every VisScript module's vtable +0xC8): calls the input
// (target vtable +0x108) of every link (+0x30 array, count +0x38; 0x18 bytes each: int output, int input, Module*
// target) on that output. Mid hook at entry (rcx = module, edx = output): scenes whose finish cancels a walk.
inline constexpr PatchSpec kModuleFireOutput{
    "cutsceneskip.fireOutput",
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 20 83 79 38 00 8B F2 7E 06 48 8B 59 30 EB 02 33 DB 48 63 41 38", 0,
    0xD6920, 0};
// The script's world-time delays run on with a skip (src/fixes/cutsceneskip.cpp).
// CinematicManager::Update(manager, float dt) (0x14099B6F8; a World component, vtable call): calls every playing
// instance's update (kCineUpdate) over its +0x10 array (count +0x18) with the array's begin and end read once, then
// its +0x78 (stop the finished ones: kCineStop, then the listener). A cinematic played while that loop runs is appended
// to the same array (CinematicManager::play 0x14099B414), so a skip's fast-forward, which fires script delays that may
// play one, runs at this function's entry, before the loop. Inline hook.
inline constexpr PatchSpec kCineManagerUpdate{
    "cutsceneskip.managerUpdate",
    "48 89 5C 24 10 48 89 74 24 18 57 48 83 EC 30 83 79 18 00 0F 29 74 24 20 48 8B F9 0F 28 F1 7E 06 48 8B 59 10 EB 02 "
    "33 DB 48 63 41 18 48 8D 34 C3",
    0, 0x99B6F8, 0};
// DelayModule's input handler (vtable +0xD0, 0x140992EB8; edx = input: 0 Start, 1 Enable (+0x5C), 2 Stop (its timers
// removed, +0x5C = 0), 3 Loop (+0x5D)). Start (enabled, world +0x68 set): duration = Delay (+0x58) plus a random
// part (+0x60), a timer made by the call at +0x162 (0x1409930A8: (Handle* out, module) -> a 0x30-byte delegate timer:
// vtable `lea rcx, [rip+X]` at +0x44 (0x1416349F0, shared by every member-function timer), owner at +0x20 (the
// module, referenced), callback at +0x28 = `lea rcx, [rip+X]` at +0x6C (0x140993078: fireOutput(0), then Start again
// when +0x5D is set)), added to the world's (+0x68) timer list at +0xA0 one-shot (0x1408E31D4: (list, Handle*, float
// duration, bool oneShot): timer +0x10 duration, +0x14 elapsed = 0, +0x18 one-shot). Not hooked; addresses read.
inline constexpr PatchSpec kDelayInput{
    "cutsceneskip.delayInput",
    "40 53 48 83 EC 50 48 C7 44 24 20 FE FF FF FF 0F 29 7C 24 40 44 0F 29 44 24 30 48 8B D9 85 D2 74 3E FF CA 74 31 FF CA "
    "74 11 FF CA 0F 85 ?? ?? ?? ?? C6 41 5D 01 E9 ?? ?? ?? ?? 48 8B 49 68 48 8B D3 48 8B 89 A0 00 00 00 E8",
    0, 0x992EB8, 0};
inline constexpr int kDelayMakeTimerCall = 0x162;
inline constexpr int kTimerVtableLea = 0x44;
inline constexpr int kTimerCallbackLea = 0x6C;
// The timer list's tick (list, float dt) (0x1408E32E4; World update 0x14090C598 ticks World +0xA0 with the world's
// dt): +0x34 += dt; for each timer of the +0x10 array (count +0x18): dropped when its vtable +0x10 says it is gone
// (delegate: +0x19 removed flag set, or the owner's last reference), else +0x14 elapsed += dt and when elapsed >
// +0x10 duration: a one-shot (+0x18) is taken off the list, a repeating one keeps elapsed - duration; then vtable +0x8
// fires it (delegate: callback(owner)). Timers added meanwhile wait in +0x20 (+0x30 set while it runs). Not hooked:
// checks the layout the skip relies on.
inline constexpr PatchSpec kTimerTick{
    "cutsceneskip.timerTick",
    "48 8B C4 55 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 50 48 C7 45 D0 FE FF FF FF 48 89 58 10 48 89 70 18 48 89 78 "
    "20 0F 29 70 C8 0F 28 F1 4C 8B F9 0F 28 C1 F3 0F 58 41 34 F3 0F 11 41 34",
    0, 0x8E32E4, 0};
// Control back after a skip (src/fixes/cutsceneskip.cpp). Both called, not hooked.
// Character::stateByName(character, const Name* moveState, bool onlyIfOther) -> bool (0x1405437E4, script
// stateByName, the call the level scripts' setcharactermovestate module makes): looks the move state up by name in the
// character's move state lists, creates it and sets it (Character::setMoveState 0x14053E958); the bool only changes
// what happens when the character is already in that state. Death's current move state: character +0x3B0, its +0x10,
// Name at +0x18 (foundry.cpp).
inline constexpr PatchSpec kCharStateByName{
    "cutsceneskip.stateByName",
    "48 8B C4 57 48 83 EC 50 48 C7 40 D0 FE FF FF FF 48 89 58 08 48 89 68 10 48 89 70 18 41 8A E8 48 8B F2 48 8B D9 E8 "
    "?? ?? ?? ?? 4C 8B C6 48 8D 54 24 78 48 8B C8 E8 ?? ?? ?? ?? 90 48 8B 4C 24 78 48 85 C9 0F 84 ?? ?? ?? ?? 48 83 BB "
    "B0 03 00 00 00",
    0, 0x5437E4, 0};
// Character::interactiveByName(character, const Name* move, Character* other) -> bool (0x14053F48C, script interactiveByName; its address is what the
// script binding of that name registers, as for stateByName): starts a move the two share. Inline hook (src/fixes/warhunt.cpp).
inline constexpr PatchSpec kCharInteractiveByName{
    "warhunt.interactiveByName",
    "40 57 48 83 EC 40 48 C7 44 24 30 FE FF FF FF 48 89 5C 24 50 48 89 74 24 58 49 8B F0 48 8B DA 48 8B F9 E8 ?? ?? ?? ?? "
    "4C 8B C3 48 8D 54 24 20 48 8B C8 E8 ?? ?? ?? ?? 90 48 8B D0 48 8D 4C 24 68 E8",
    0, 0x53F48C, 0};
// Actor::playAnimationByName(actor, const Name* animation) -> bool (0x1406A3BFC, script playAnimationByName, found the same way): the animation of its
// list with that name, over what its move state plays; ...ByNameEx (0x1406A3B54) with the default speed. Called, not hooked.
inline constexpr PatchSpec kPlayAnimationByName{
    "cutsceneskip.playAnimationByName",
    "F3 0F 10 15 ?? ?? ?? ?? E9 ?? ?? ?? ?? CC CC CC 48 8B C4 48 89 50 10 57 48 83 EC 30 48 C7 40 E8 FE FF FF FF 48 89 58 08 "
    "48 89 70 18 48 8B F2 48 8B D9 48 8B 12 48 85 D2 74 7D 48 83 79 58 00",
    0, 0x6A3BFC, 0};
// Game.setEnableCharacterControl(bool) (0x14014351C, the script binding enablecharactercontrolmodule calls; ignores
// rcx): stores dl in the game object's +0x1E0 (1 = the player controls Death). The game object is the `mov rax,
// [rip+X]` at +6 (X = 0x141EEC2C0, as in kGetPlayer); its getter (0x140143548) reads the same byte.
inline constexpr PatchSpec kSetCharacterControl{
    "cutsceneskip.setCharacterControl",
    "40 53 48 83 EC 20 48 8B 05 ?? ?? ?? ?? 8A DA 48 85 C0 75 0C E8 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 88 98 E0 01 00 00",
    0, 0x14351C, 0};
// BirdFlight move state update (state, float dt) (0x1405ABA14, vtable 0x14154C6A0 +0x98): flies a Bird actor (rides:
// the griffon in Z3_AO_03, griffon/griffon_ao) along its path with the rider on its back. State +0x18 = the Bird
// (its vtable +0x338 = the rider, null when none), +0xD8 = the BezierCurve, +0xE0 = its length (curve +0x100),
// +0xE4 = distance flown: += speed * dt each update, position = curve point at that arc length (0x1408B6DD8); at the
// end the next PathToFollowNames path or the land state. Inline hook (src/fixes/cutsceneskip.cpp, ride skip).
inline constexpr PatchSpec kBirdFlightUpdate{
    "cutsceneskip.birdFlightUpdate",
    "48 8B C4 55 53 56 57 41 54 41 55 41 56 41 57 48 8D A8 78 FC FF FF 48 81 EC 48 04 00 00 48 C7 85 E0 00 00 00 FE FF "
    "FF FF",
    0, 0x5ABA14, 0};
// Enemy randomizer (src/fixes/randomizer.cpp). AISpawnPoint::spawn(spawnPoint, Handle* out) (0x140503E14): every
// enemy a spawn point creates comes through here: encounter waves (SpawnMonsterEventModule's spawn step,
// kArenaSpawnStep), enemies placed in the level (the spawn point's own update, AutoSpawn / respawn, kSpawnPointTick)
// and the script spawn module (0x1407404B8). First thing it does: create an instance of the class named by its
// ClassToSpawn (Name at +0x140) through the class registry. Inline hook.
inline constexpr PatchSpec kSpawnPointSpawn{
    "randomizer.spawn",
    "48 8B C4 55 56 57 41 54 41 56 48 8D A8 08 FE FF FF 48 81 EC D0 02 00 00 48 C7 45 20 FE FF FF FF 48 89 58 18",
    0, 0x503E14, 0};
// Offsets in kSpawnPointSpawn: `call 0x140504F34` (create by class Name: (Handle* out, const Name* cls); in it, the
// class registry at [rip+X] (`mov rcx, [rip+X]` at +0x1F) and the registry lookup (registry, const Name*, bool load,
// ...) -> class or null, called at +0x6C), and `call 0x1400C1A4C` (Name assign: (Name* dst, const Name* src), takes a
// reference on the name).
inline constexpr int kSpawnPointCreateCall = 0x6D;
inline constexpr int kCreateRegistryLoad = 0x1F;
inline constexpr int kCreateFindCall = 0x6C;
inline constexpr int kSpawnPointNameAssignCall = 0x105;
// How it levels the new enemy (0x140503EAE on): LevelOverride (spawn point +0x148) if >= 0, then the region table's value
// if > 0: `call 0x14095ECEC` (region of the spawn point, or null; its Name at +0x18), `call 0x14051E4D4` (creature ->
// its class desc; the table's column Name at +0x1F0), `call 0x140502EC4` (const Name* region, const Name* column) -> level
// or -1. Called for the type a replacement stands in for.
inline constexpr int kSpawnPointRegionCall = 0xB4;
inline constexpr int kSpawnPointDescCall = 0xC1;
inline constexpr int kSpawnPointLevelCall = 0xDC;
// Resource packages (src/fixes/respackage.cpp; media/manifest.bin). Package number of a Name (manager, const Name*) -> int,
// -1 = none (0x1409F27B8). Called, not hooked.
inline constexpr PatchSpec kPackageId{
    "respackage.id",
    "4C 8B D2 33 D2 41 83 CB FF 41 8B 02 4C 8B C9 F7 71 28 48 8B 41 30 44 39 1C 90 74", 0, 0x9F27B8, 0};
// Where a picked-up item asks for its package (in 0x140670B08): `mov rcx, [rip+X]` (X = the package manager, 0x141EEC2D0)
// and `call 0x1409F2474` (manager, Handle* request, const Array<int>* numbers): loads them in the background with what they
// depend on; the packages stay while the request object lives. Both called / read, not hooked.
inline constexpr PatchSpec kPackageLoadUse{
    "respackage.use",
    "89 55 17 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 ?? 88 0D ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 89 4D F7", 0, 0x670C97, 0};
inline constexpr int kPackageManagerLoad = 3;
inline constexpr int kPackageLoadCall = 0x4B;
// AISpawnPoint update(spawnPoint, float dt) (0x14050378C, vtable slot 0xD0): runs for every spawn point in the loaded
// world (auto-spawn range, respawn timer). Inline hook, to see which enemy types the loaded area uses.
inline constexpr PatchSpec kSpawnPointTick{
    "randomizer.spawnPointTick",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 A1 48 81 EC E0 00 00 00 48 C7 45 A7 FE FF FF FF 48 89 58 08 0F "
    "29 70 B8 0F 28 F1",
    0, 0x50378C, 0};
// Enemy level scaling (src/fixes/levelscaling.cpp).
// How the game sets an enemy's level: the template's Level property (MonsterDesc overrides, e.g. Level = 20) is copied
// when the creature is created; a Spawner (0x140503E14, also used by SpawnMonsterEventModule) then applies its
// LevelOverride ([spawner+0x148], if >= 0) and the region table base/enemy_levels_by_region (row = region / room
// name, column = CharacterClass, lookup 0x140502EC4; > 0 replaces the level); horde spawners pick MinLevel..MaxLevel
// at random (0x140740838). All through setLevel (vtable slot 0x248: [this+0xA4] = level; getLevel slot 0x250).
// Then the object's init (Character::onInit 0x14053AFD8 -> 0x1406A26C4 -> 0x1405192D8) applies the NG+ scale
// (ScaleLevelInNewGamePlus = bit 17 of [this+0xB8], NG+ active, script allowNGPLevelScale() not false: level =
// MaxPlayerLevel + level / MaxPlayerLevel * (MaxNGPPlayerLevel - MaxPlayerLevel), capped), and right after
// Character::onInit recomputes the attributes from the level (vtable slot 0x468, 0x14053D5E0: each column of the class's
// stat table, CharacterClassDesc+0x30, adds its value at the level; MaxHealth *= +0x4C, attr 7 *= +0x48, attrs 0x3F /
// 0x40 *= +0x50 / +0x54) and sets health to getMaxHealth when it is 0. XP for a kill is the class table's
// ExperienceGiven at the enemy's level (Player::getExperienceValue 0x14049D260, less for enemies below Death's level);
// loot is dropped at the player's level by the monster scripts (dropLoot(..., getPlayer().Level, table)), not the
// enemy's.
// Mid hook in 0x1405192D8 right after the NG+ level block (all its branches join here; `mov rcx, r14` with r14 = the
// object, before `call 0x14051E4D4`): the level the game decided is final, the attributes aren't computed yet.
inline constexpr PatchSpec kScalingInitLevel{
    "scaling.initLevel",
    "49 8B 06 8B 12 49 8B CE FF 90 48 02 00 00 BF AD DE AD DE 49 8B CE E8 ?? ?? ?? ?? 48 8B C8 48 85 C0 0F 84 ?? ?? ?? "
    "?? E8",
    19, 0x5194A2, 0};
// The end of that recompute (it clears every attribute first): the game's own values are final, rdi = the object, the valid flag is
// set next. Mid hook: more health and damage in later New Game Plus runs. The Creature version calls this one.
inline constexpr PatchSpec kAttributesDone{
    "scaling.attributesDone",
    "48 8B 87 D0 03 00 00 44 88 60 11 0F 28 7C 24 70 48 81 C4 88 00 00 00 41 5F 41 5E 41 5D 41 5C 5F 5E 5B 5D C3", 0, 0x53D9D9, 0};
// Monster::registerBoss (script registerBoss, 0x14057D998): sets bit 10 of [this+0xCE4] and makes it the HUD's boss
// (boss health bar). Boss scripts call it after the boss has spawned. Inline hook (puts a scaled boss back).
inline constexpr PatchSpec kRegisterBoss{
    "scaling.registerBoss",
    "4C 8B DC 48 83 EC 38 49 C7 43 E8 FE FF FF FF 0F BA A9 E4 0C 00 00 0A 49 8D 43 08", 0, 0x57D998, 0};
// Chest loot bands (src/fixes/chestbands.cpp). The item generator lookup (0x140599680): (Handle* out, const Name* id)
// -> out = the loaded ItemGeneratorTable / generator with that ID (ref counted at +8; base generators, then the
// extended_base/ItemGeneratorsEx package). Script dropLoot (0x14052342C) and every ItemGeneratorLink (0x140599570)
// resolve their generator here. Tables (ItemGeneratorTable, one vtable for nested tables too): the entry fields
// (+0x18 MinLevel, +0x1C MaxLevel, +0x28 Rarity, +0x50 Chance; constructor 0x140597498), +0x58 Type, +0x60 entry
// pointer array, +0x68 count; links: +0x58 the generator Name. Called, not hooked.
inline constexpr PatchSpec kItemGeneratorLookup{
    "chestbands.generatorLookup",
    "48 89 4C 24 08 55 53 56 57 41 54 41 55 41 57 48 8B EC 48 83 EC 50 48 C7 45 E8 FE FF FF FF 48 8B F2 48 8B D9 83 65 "
    "D0 00 48 83 21 00 41 BC 01 00 00 00 44 89 65 D0 E8",
    0, 0x599680, 0};
// ItemGeneratorTable generate (0x14059B6AC, vtable +0x68): (table, int level, int rarity, int possession, owner,
// player, attribute range, Array* out). Every roll of a table and of the tables its links and nested tables reach goes
// through it (a chest's dropLoot calls it on the chest's generator). Inline hook (cutweapons: is this a chest roll).
inline constexpr PatchSpec kItemTableGenerate{
    "cutweapons.tableGenerate",
    "48 8B C4 89 50 10 48 89 48 08 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 50 48 C7 40 C0 FE FF FF FF 48 89 58 18 41 "
    "8B C1 45 8B E0 48 8B D9 83 79 28 FF 44 0F 45 61 28 83 79 2C FF 0F 45 41 2C",
    0, 0x59B6AC, 0};
// ItemGeneratorItem generate (0x14059A300; r14 = the entry): `lea rdx, [r14+0x60]` (the entry's item class Name),
// then findClass(registry, Name*, load) (call at +0x10 from the hooked instruction) creates the class the item is
// made from; the entry's ModifierTable (+0x70) and the rest of the roll stay the entry's. Mid hook on the instruction
// after the lea: rdx can point at another class Name for this one call (cutweapons).
inline constexpr PatchSpec kItemEntryClass{
    "cutweapons.entryClass",
    "E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? 49 8D 56 60 48 89 74 24 20 41 B0 01 E8 ?? ?? ?? ?? 48 89 45 A7 48 85 C0 74 04",
    0x10, 0x59A4A8, 0};
// dropLoot's roll (0x140716620, called by the script binding 0x14052342C): `lea r8, [attribute range Name]` (the
// hooked instruction; the Name every drop passes as the generator's attribute range argument), the generator's
// generate (vtable +0x68: level, -1, -1, owner, player, &range, Array* out {Item** data, int count, int capacity}),
// and the out array's destructor (call at +0x8B: releases the items, frees the data). Not hooked (the cutweapons
// probe rolls a chest's table with these pieces).
inline constexpr PatchSpec kLootDropRoll{
    "cutweapons.dropRoll",
    "44 8B E1 4C 8D 05 ?? ?? ?? ?? 48 83 64 24 48 00 83 64 24 50 00 C7 44 24 54 00 00 00 80 49 8B 4D 00 49 8B 07 48 8B "
    "16 4C 8B 11 4C 8D 4C 24 48 4C 89 4C 24 38 4C 89 44 24 30 48 89 44 24 28 48 89 54 24 20 44 8B CF 44 8B C7 41 8B D3 "
    "41 FF 52 68 45 33 F6 44 39 74 24 50 4C 0F 4F 74 24 48 48 63 44 24 50 49 8D 04 C6 4C 3B F0 74 1D 4C 8B E8 49 8B D6 "
    "48 8D 4D 90 E8 ?? ?? ?? ?? 49 83 C6 08 4D 3B F5 75 EB 4C 8B 6C 24 40 48 8D 4C 24 48 E8 ?? ?? ?? ??",
    3, 0x7166AB, 0};
inline constexpr int kLootDropRollDtorCall = 0x8B;
// New Game Plus again (src/fixes/ngplus.cpp). Game.isNewGamePlus() (script binding, 0x1401430A4; registered at
// 0x14013DF0D): the loaded save's header +0x11 (game object 0x141EEC2C0 -> save manager -> header, 0x1400BDBF0). The
// end-game handler ui_hud/endcreditshandler (onInitTimer and the Nightmare popup's result) offers New Game Plus only
// when it is false. Also called from C++ (NG+ enemy level scale 0x1405193D8, 0x140225A23 and three more), which keep
// the real value: the fix answers "no" only while that window is the active one. Inline hook.
inline constexpr PatchSpec kIsNewGamePlus{
    "ngplus.isNewGamePlus",
    "40 53 55 56 57 41 56 48 83 EC 30 33 DB 89 5C 24 68 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 0C E8 ?? ?? ?? ?? 48 8B 0D ?? "
    "?? ?? ?? 48 8D 54 24 68 E8",
    0, 0x1430A4, 0};
// getFactionID(character) (script getFactionID, 0x14052043C): [this+0x98] unless -1 (-3 = -1), else the desc's FactionID
// (+0x18); -1 none, -2 enemy of all. The game's isEnemy (0x1407199DC) compares two of these. Called, not hooked.
inline constexpr PatchSpec kGetFactionId{
    "scaling.getFactionId",
    "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 85 C0 75 05 83 C8 FF EB 1B 8B 83 98 00 00 00 83 F8 FD 74 F0 83 F8 FF "
    "75 0B",
    0, 0x52043C, 0};
// CharacterClassDesc experienceGiven(desc, int level) (0x1406E95F0): the class table's ExperienceGiven column at the
// level. Called (log: XP before / after scaling), not hooked. Calls in it: +0x1E table registry (no args), +0x2F
// registry lookup (registry, Handle* out, const Name* tableName = desc+0x30), +0x9D FloatTable column index (table,
// const Name* column) -> int (-1 = none), +0xB3 FloatTable value (table, float row, int column) -> float.
inline constexpr PatchSpec kExperienceGiven{
    "scaling.experienceGiven",
    "40 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 48 48 89 74 24 50 8B F2 48 8B F9 E8 ?? ?? ?? ?? 48 8B C8 "
    "4C 8D 47 30 48 8D 54 24 40 E8 ?? ?? ?? ?? 48 8B 18 48 8B 4C 24 40 48 85 C9 74 17 F0 FF 49 08 75 11 C7 41 08 AD DE "
    "AD DE 48 8B 01 BA 01 00 00 00 FF 10 48 85 DB 74 62 8B 05 ?? ?? ?? ?? A8 01 75 2C 83 C8 01 89 05 ?? ?? ?? ?? 45 33 "
    "C0 48 8D 15 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 90 48 8D 15 ?? ?? "
    "?? ?? 48 8B CB E8 ?? ?? ?? ?? 85 C0 78 19 66 0F 6E CE 0F 5B C9 44 8B C0 48 8B CB E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? EB "
    "26 8B 47 5C",
    0, 0x6E95F0, 0};
inline constexpr int kExperienceGivenRegistryCall = 0x1E, kExperienceGivenLookupCall = 0x2F,
                     kExperienceGivenColumnCall = 0x9D, kExperienceGivenValueCall = 0xB3;
// In the attribute recompute (0x14053D726), for one stat table column: `call` at +0xA = attribute index of a column
// name (const Name*) -> int (-1 = no attribute). In-game check only (DS2Fix_scalingtest). Not hooked.
inline constexpr PatchSpec kStatColumnAttr{
    "scaling.statColumnAttr",
    "44 39 7B 28 7E 52 48 8D 4B 20 E8 ?? ?? ?? ?? 4C 63 F8 41 83 FF FF 74 3D 66 0F 6E CF 0F 5B C9 44 8B 43 28 48 8B CE "
    "E8",
    0, 0x53D726, 0};
inline constexpr int kStatColumnAttrCall = 0xA;

// Restart from checkpoint (src/menu/native.cpp): the native function behind script Save.loadContinueGame()
// (this = the save manager): if the active save slot (0x1402B3F84, profile +0x50) holds a save and no load is under
// way (+0x4D), it queues a load of that slot (+0x1E8 = slot, +0x1EC = 0) and returns true. Hooked only to log the call
// and see its result; it is reached through the script call, like the game's "Load Last Save" script module does.
inline constexpr PatchSpec kLoadContinueGame{
    "restart.loadContinueGame",
    "40 53 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 48 63 D0 4C 8D 04 52 4D 03 C0 42 80 7C C3 78 01", 0, 0x2B1374, 0};

// Title (src/fixes/title.cpp): the native function behind script Save.loadGame(slot) (this = the save manager), which
// the save list (StartMenu_GameData.doLoadGame) calls when a save is picked: +0x1E8 = slot, +0x1EC = 1 (the title load:
// the world loads behind the main menu). The whole function (17 bytes). Inline hook, timing only (the title timeline's
// "load asked").
inline constexpr PatchSpec kTitleLoadGame{
    "title.loadGame", "89 91 E8 01 00 00 C7 81 EC 01 00 00 01 00 00 00 C3", 0, 0x2B13B4, 0};
// Title: `mov rcx, [rip+X]` in 0x14023EB6C (a script native that reloads the active slot): X = the save manager
// singleton pointer (0x141FF7190; created lazily by 0x1402B0C84, null before). The manager: +0x4D busy, +0x78 + slot *
// 0x30 = 1 when the slot holds a save, +0x1E4 state (0 idle), +0x1E8 requested slot (< 0 none). Not hooked.
inline constexpr PatchSpec kSaveManagerRef{
    "title.saveManagerRef",
    "48 8B 0D ?? ?? ?? ?? 48 85 C9 75 2B 88 0D ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 89 4C 24 48 E8 ?? ?? ?? ?? 90 48 89 "
    "05 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 0D ?? ?? ?? ?? C6 41 46 01 E8",
    0, 0x23EB79, 0};

// Restart from checkpoint, diagnostics only: `mov rax, [rip+X]` in the save manager's update (0x1402B2070, state
// machine: +0x1E4 state 0 idle / 1 autosave / 2 reading / 3, +0x1E8 requested slot, +0x1EC load mode, +0x4D busy).
// X holds the save I/O object; a queued load starts only while its +0x18 is 0 (idle) and is finished once it is no
// longer 1. Not hooked.
inline constexpr PatchSpec kSaveIoRef{
    "restart.saveIoRef", "83 BF E8 01 00 00 FF 7E ?? 48 8B 05 ?? ?? ?? ?? 48 85 C0", 9, 0x2B29D6, 0};

// Possessed weapon sacrifice: special ability carry-over (src/fixes/sacrifice.cpp).
// Feed (0x1405A0674): (possessedItem, pendingLevels, Vector<ItemRef>* fedItems, out) -> bool. The possessed helper's
// doItemAction("sacrifice") (0x14019BA98, script parent.mPossessedHelper) and the two processFeedItem handlers call
// it with the items being sacrificed (data +0, count +8); true = "sacrificeSuccess": the items are consumed, now
// (partial level, 0x1405A1050) or after the level-up choice (chooseLevelUpAndCommit -> 0x1405A0964). Inline hook.
inline constexpr PatchSpec kFeedItems{
    "sacrifice.feedItems",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 28 FF FF FF 48 81 EC A0 01 00 00 48 C7 44 24 38 FE FF FF FF",
    0, 0x5A0674, 0};
// The possessed helper's getFeedItemDetails (0x14019B8E8): (helper, movie, path, container, index). Looks the
// highlighted sacrifice candidate up and builds its rows with the item details builder (kItemDetails); helper+0x20
// -> +0x10 is the possessed item. Inline hook (only to know which possessed weapon the rows are for).
inline constexpr PatchSpec kFeedItemDetails{
    "sacrifice.feedItemDetails",
    "48 8B C4 55 57 41 56 48 8B EC 48 81 EC 80 00 00 00 48 C7 45 D0 FE FF FF FF 48 89 58 10 48 89 70 18 49 8B C1",
    0, 0x19B8E8, 0};
// Creates a possessed weapon's new stat modifier (0x1405998D8; level-up path). Not hooked; DS2Fix copies modifiers
// with the same pieces: the allocator (call at +0x42: (size, align, 0, 0)), the ItemModifier constructor (+0x57:
// (memory) -> object; its vtable is the lea at ctor+0x10), the name handle assignment (+0x8C: (Handle* dst, const
// Handle* src)), the AttributeModifier vtable (lea at +0xD8) and the RefPtr vector push_back (+0x16A: (Vector*,
// const Ref*), adds a reference).
inline constexpr PatchSpec kModifierCreate{
    "sacrifice.modifierCreate",
    "48 8B C4 48 89 48 08 53 55 56 57 41 56 48 83 EC 40 48 C7 40 D0 FE FF FF FF 45 8B F1 49 8B F0 48 8B EA 48 8B F9",
    0, 0x5998D8, 0};
// Possessed weapon level-up (0x1405A0964): (item, levelRecord, choice). Not hooked; its calls give
// getPossessedItemComponent (+0xE7: (item) -> component or null) and the item refresh the game runs after a level-up
// (+0x3DC: (item)).
inline constexpr PatchSpec kPossessedLevelUp{
    "sacrifice.possessedLevelUp",
    "48 89 54 24 10 48 89 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 E1 48 81 EC A8 00 00 00", 0,
    0x5A0964, 0};

// The scripts' Game.possessItem (0x14059FB48): (item) -> bool. Gives an equippable item (no usable one, no legendary, not
// possessed already, description canPossess) a PossessedItemComponent (level = its level, cap = level + 5), rarity 5, and
// turns its attribute modifiers into PossessedAttributeModifiers. No game script calls it.
inline constexpr PatchSpec kPossessItem{
    "sacrifice.possessItem",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 70 48 C7 45 E8 FE FF FF FF 48 89 58 08 48 8B D9 E8", 0,
    0x59FB48, 0};
inline constexpr int kPossessItemTestCall = 0x3A;  // its call of "can this item be possessed" (0x14059F978)

// Item creation (0x14059A87C), the possession roll: `mov edx, [rbp+188h]` (the loot table's PossessionChance; ecx = the
// roll 0..100, r15 -> the item). Mid hook.
inline constexpr PatchSpec kPossessionRoll{"loot.possessionRoll", "8B 95 88 01 00 00 85 D2 7E 08 0F B6 DB 3B CA", 0, 0x59B57A, 0};
inline constexpr int kPossessionRollChance = 0x188;

// EquippableItem::getName (0x140673EE0): `test al, al` after its call of "is it possessed" (rdi = the item). Mid hook.
inline constexpr PatchSpec kPossessedName{"loot.possessedName", "48 8B CF E8 ?? ?? ?? ?? 84 C0 0F 85 C0 00 00 00 48 8B 0D", 8, 0x673F76, 0};
inline constexpr int kPossessedNameEnd = 0xDE;  // from there: `mov rax, rbx` (48 8B C3), where every way through ends (rbx = the Name)

// EquippableItem::onPickup (0x14066E54C, vtable slot of every equippable item class; also called directly from
// 0x140667377): runs Item::onPickup (0x1405C27E4: re-levels scaling items, raises the onPickup / onItemPickup script
// events), then, for a possessed weapon (getPossessedItemComponent, call at +0x30), sets the component's level
// (+0x1C) to the item level (vfunc 0x250) and its cap (+0x20) to the item level + 5. A maxed weapon that is dropped and
// picked up again therefore can level 5 more times (vanilla exploit). Inline hook: the levels gained are kept.
inline constexpr PatchSpec kPossessedPickup{
    "sacrifice.possessedPickup",
    "48 89 5C 24 08 57 48 83 EC 20 48 8B D9 E8 ?? ?? ?? ?? 80 BB 0C 03 00 00 00 74 ?? B2 01 48 8B CB E8 ?? ?? ?? ?? 48 "
    "8B CB E8 ?? ?? ?? ?? 48 8B CB E8 ?? ?? ?? ?? 48 8B F8 48 85 C0 74 ?? 48 8B 13 48 8B CB FF 92 50 02 00 00 48 8B CB "
    "89 47 1C 48 8B 13 FF 92 50 02 00 00 83 C0 05 89 47 20",
    0, 0x66E54C, 0};
inline constexpr int kPossessedPickupComponentCall = 0x30;

// Name handle -> C string (0x1400C1BFC; the same function as kItemListEntryCStrCall): its call in the possessed
// helper's getPossessedItem (0x14019AEB4), on an attribute's name. Not hooked. Resolved from here because the item
// list entry builder is inline-hooked by itemhelp before sacrifice installs, so kItemListEntry no longer matches then.
inline constexpr PatchSpec kSacrificeCStrCall{
    "sacrifice.cstrCall", "48 8B 45 90 42 8B 1C 38 89 5C 24 64 E8 ?? ?? ?? ?? 48 8B C8 8B D3 E8 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ??", 0x1E, 0x19B0BE, 0};
// Appearance (armor and weapon look override, src/fixes/appearance.cpp). Armor pieces and weapons are EquippableItems;
// equipping one streams its visual (the description's Visual name, desc+0x10) and merges the visual's meshes into
// Death's skin mesh in the slot's merge slot (desc+0x318; armor) or attaches the visual to Death (weapons).
// EquippableItem::createVisual (vtable slot 0xC0, 0x1406718C4) `(item, node)`: once the item's stream request is done
// (state [item+0x370] == 2) and it has no visual yet ([item+0xE8] == 0), creates its visual by the description's
// Visual name: getDesc(item) (call at +0x4D, 0x14051E4D4: the cached description [item+0x168]), the visual manager
// (call at +0x69, 0x1400A455C) and createVisualByName(mgr, Handle* out, int zone, Name* name) (call at +0x7C,
// 0x140832BB0; its call at +0x29 is the asset lookup 0x1409F920C (mgr, int zone, Name*, int* outZone) -> the loaded
// asset or null). Called from the item's load-complete handler (vtable slot 0x5B8), which then merges the visual into
// the owner's (Death's) visual (0x140672258). Inline hook.
inline constexpr PatchSpec kItemCreateVisual{
    "appearance.createVisual",
    "40 55 56 57 48 83 EC 40 48 C7 44 24 30 FE FF FF FF 48 89 5C 24 68 48 8B F2 48 8B F9 83 B9 70 03 00 00 02 0F 85 ?? "
    "?? ?? ?? E8 ?? ?? ?? ?? 48 8B 07 48 8B CF FF 90 F0 00 00 00 8B E8 48 83 BF E8 00 00 00 00",
    0, 0x6718C4, 0};
inline constexpr int kCreateVisualGetDescCall = 0x4D, kCreateVisualMgrCall = 0x69, kCreateVisualByNameCall = 0x7C;
inline constexpr int kVisualByNameLookupCall = 0x29;  // in createVisualByName: the asset lookup
// EquippableItem stream request builder (0x14066FFC4) `(item, Handle* request, int zone)`, called by the item's
// requestLoad (0x140670B08) for the player's gear zones (0x2716 / 0x290F): one entry per asset to stream, the first
// one the description's Visual name. Inline hook.
inline constexpr PatchSpec kItemLoadRequest{
    "appearance.loadRequest",
    "48 89 54 24 10 55 53 56 57 41 54 41 55 41 56 41 57 48 8D 6C 24 B8 48 81 EC 48 01 00 00 48 C7 45 38 FE FF FF FF "
    "41 8B D8 4C 8B F2 48 8B F1 45 33 E4",
    0, 0x66FFC4, 0};
// EquippableItem::setShowState (0x140671F14) `(item, int state)`: 0 hidden, 1 shown (in hand), 2 stowed. Returns at
// once when [item+0x36C] already is that state; otherwise stores it and, for items whose description can be stowed
// (desc+0x3C0 bit 3), moves each StowInfo entry's RootNode (desc+0x330 array, count +0x338; entry +0x10 RootNode,
// +0x18 ShowParent, +0x20 StowParent, +0x28 StowScale, all Name hashes) under the show or stow parent of the owner's
// (Death's) visual node tree, found with the node lookup at +0x119 (0x1407D69CC (rootNode, uint64 nameHash) -> node or
// null; a node's parent is at +0x18), then runs the show logic (updateShown). Not hooked.
inline constexpr PatchSpec kItemSetShowState{
    "appearance.setShowState",
    "89 54 24 10 48 89 4C 24 08 55 53 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 58 48 C7 45 D8 FE FF FF FF 0F "
    "29 74 24 40 8B FA 48 8B F1",
    0, 0x671F14, 0};
inline constexpr int kSetShowStateFindNodeCall = 0x119;
// The inventory's 3D Death is a PaperDoll (0x2C0 bytes, vtable 0x1415DB718; made by the CharacterMenu's script native
// createPaperDoll 0x14019E938, kept at menu+0x208) that draws the player's own visual in its own scene ([doll+0x78]):
// PaperDoll setup (0x14071C84C) `(doll, Visual* visual, desc)` stores the visual at doll+0x1F0 and adds it with the
// view's addVisual (call at +0xCF, 0x1407F3E18 (view, visual)): every mesh sub-visual of the visual (visual+0x28 array,
// count +0x30; classes StaticMeshVisual / SkinMeshVisual / ClothVisual, the class objects read from addVisual's
// `mov rdx, [rip+..]` at +0x48 / +0x77 / +0xA6, checked with sub->vtbl[1]() -> class, class->vtbl[4](class, other)
// isA) has its render object (sub+0xA0, scene at +0x78) moved into the doll's scene. A piece merged / attached later
// makes new sub-visuals, which stay in the world scene: the CharacterMenu's update (0x14019DB78) therefore calls the
// view's removeVisual (0x1407F3F80 (view, visual): back to the visual's world scene [[visual+0x10]+0x70]) and addVisual
// again after an item it equipped has loaded. The PaperDoll destructor body (0x14071C378, `(doll)`) removes the visual
// (call at +0x6C, removeVisual). Inline hooks on setup and destructor (to know the live dolls); add / remove are called.
inline constexpr PatchSpec kPaperDollSetup{
    "appearance.paperDollSetup",
    "40 53 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 48 48 C7 44 24 30 FE FF FF FF 49 8B E8 4C 8B F2 48 8B F9 48 89 91 "
    "F0 01 00 00 4C 89 81 E0 01 00 00",
    0, 0x71C84C, 0};
inline constexpr PatchSpec kPaperDollDtor{
    "appearance.paperDollDtor",
    "48 89 4C 24 08 53 55 56 57 41 54 41 55 41 56 41 57 48 83 EC 58 48 C7 44 24 20 FE FF FF FF 48 8B F1 48 8D 05 ?? ?? "
    "?? ?? 48 89 01 48 8B 99 E8 01 00 00",
    0, 0x71C378, 0};
inline constexpr int kPaperDollSetupAddCall = 0xCF, kPaperDollDtorRemoveCall = 0x6C;
// PaperDoll::update (0x14071D264, `(doll, float dt)`), called only by the CharacterMenu's update (0x14019DB78, call at
// 0x14019E2AD). The doll's yaw is the float at doll+0x1D4 (CharacterMenu PaperDollInitialYaw, menu+0x1E4, copied in by
// createPaperDoll), its zoom 0..1 at +0x1D8 (PaperDollInitialZoom, menu+0x1E0). If the byte at +0x1D0 (set by the
// constructor) is on, the update reads the active input map: vtable +0xC8 (pad map: right stick X; keyboard map:
// GAMEPLAY_XAXIS, the mouse look axis) times the desc's (+0x1E0, PaperDollDesc) speed +0x58 times dt is added to the
// yaw, +0xD0 (right stick Y / GAMEPLAY_YAXIS) times +0x5C changes the zoom (clamped 0..1), and +0xF8 starts a 0.25 s
// turn back to the front. Then it always puts the yaw on the visual's root node ([[doll+0x1F0]+0x20] +0x68) and the
// camera at (0, lerp(desc+0x48, +0x4C, zoom), lerp(desc+0x50, +0x54, sin(zoom * k))) looking level at (0, 0, same
// height) (doll+0x20 .. +0x38). The CharacterMenu's activation (vtable +0x28, 0x14019D52C) clears +0x1D0 when the
// platform singleton's mode (+0x38, set once at startup) is 1 = PC: on PC neither the stick nor the mouse turns Death.
// Inline hook (dollrotate.cpp): adds DS2Fix's yaw change before the update. The checked instructions: +0x536 `cmp
// [rdi+0x1D0], r13b`, +0x7CC `lea rsi, [rdi+0x1D4]`, +0x861 `mov rax, [rdi+0x1E0]`, +0x868 `mulss xmm6, [rax+0x58]`.
inline constexpr PatchSpec kPaperDollUpdate{
    "dollrotate.paperDollUpdate",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D A8 E8 FE FF FF 48 81 EC E0 01 00 00 48 C7 45 70 FE FF FF FF 48 "
    "89 58 10 0F 29 70 B8 0F 29 78 A8 44 0F 29 40 98 44 0F 29 48 88 44 0F 28 C9 48 8B F9",
    0, 0x71D264, 0};
inline constexpr int kDollUpdateFlagCmp = 0x536, kDollUpdateYawLea = 0x7CC, kDollUpdateDescLoad = 0x861,
                     kDollUpdateSpeedMul = 0x868;
// +0x916 `movss [rdi+0x24], xmm1; movss [rdi+0x28], xmm0`: the camera's eye distance / height (the doll is a View: +0x0C
// vertical FOV in radians from PaperDollDesc +0x40 (45 degrees), +0x20 eye, +0x30 target; render target 1024 x 1024).
// dollrotate's room above the head moves the eye after the update (dollrotatelogic.h Headroom).
inline constexpr int kDollUpdateEyeWrite = 0x916;
inline constexpr int kAddVisualClassLoads[3] = {0x48, 0x77, 0xA6};  // `mov rdx, [rip+disp32]` (48 8B 15)
// The scene calls inside those: Scene::add (0x1409BC1C0 (scene, renderObject, bool) -> sets [ro+0x78] = scene; called
// at addVisual +0xDE with true) and Scene::remove (0x1409BC7C8 (scene, renderObject): only if [ro+0x78] is that
// scene, then [ro+0x78] = 0; called at removeVisual +0xD3). Photo mode's "hide Death" calls them directly.
inline constexpr int kAddVisualSceneAddCall = 0xDE, kRemoveVisualSceneRemoveCall = 0xD3;
// A visual's effect set (the particle systems played on it: gear hand effects, weapon trails, item ambient effects).
// Visual::effects (0x1408DD604): returns [visual+0x80], creating it on first use; every effect is played through it
// (play 0x1409C6F48, stop by id 0x1409C71A4, stop all 0x1409C7234). Not called: DS2Fix reads [visual+0x80] and leaves
// a missing set alone. Checked so the offset stays right.
inline constexpr PatchSpec kVisualEffectsGet{
    "appearance.visualEffects", "48 89 5C 24 08 57 48 83 EC 30 48 83 B9 80 00 00 00 00 48 8B F9 0F 85", 0, 0x8DD604, 0};
// The effect set's "hide all" (0x1409C72C8 (set, bool)), what the game's own fade of an actor calls (0x14028D2B4):
// for each weak handle {block, serial} at set+0x20 (count +0x28) whose block word +8 >> 2 is the serial, the effect's
// render proxy [effect+0x140] gets byte +0x120 = the bool; the proxy's draw (0x140899904) skips it while set. Not
// called (it sets every effect alike): photo mode's "hide Death" sets the same byte per effect and puts back only
// its own. Checked so the offsets stay right.
inline constexpr PatchSpec kVisualEffectsHide{
    "appearance.visualEffectsHide",
    "48 63 41 28 44 8A D2 85 C0 7E 06 48 8B 49 20 EB 02 33 C9 48 8B D0 48 C1 E2 04 48 03 D1 EB 3B 4C 8B C9 48 83 C1 10 "
    "4D 8B 01 4D 85 C0 74 12 41 8B 40 08 C1 E8 02 41 3B 41 08 75 05 49 8B 00 EB 02 33 C0 48 85 C0 74 13 4C 8B 80 40 01 "
    "00 00 4D 85 C0 74 07 45 88 90 20 01 00 00",
    0, 0x9C72C8, 0};
// WorldObject::attachToObject (0x14095F07C, script attachToObject): (child, parent, node, ...) -> the world's ([obj+0x58])
// attachment manager, a component of the world's component map at World+0x170 (an MSVC std::map: head node at +0,
// nodes {left, parent, right, color +0x18, isnil +0x19, key +0x20, value +0x28}) under the type key read through the
// `lea r8, [rip+X]` at +0x30; then attach (0x1408FD864). The manager's own std::map at +0x10 has a node per attached
// object: key +0x20 the child, +0x30 the object it hangs on (detach 0x1408FDB2C reads the same). Photo mode's "hide
// Death" reads both maps (nothing called) to hide what hangs on Death's bodies (Soul Splitter's reaper figure).
inline constexpr PatchSpec kAttachToObject{
    "appearance.attachToObject",
    "48 85 D2 0F 84 ?? ?? ?? ?? 48 89 5C 24 08 48 89 6C 24 18 56 57 41 56 48 83 EC 40 48 8B D9 48 8B 49 58 49 8B F1 "
    "49 8B E8 48 8B FA 48 85 C9 74 ?? 4C 8D 05 ?? ?? ?? ?? 48 8D 54 24 68 48 81 C1 70 01 00 00 E8",
    0, 0x95F07C, 0};
inline constexpr int kAttachToObjectTypeLea = 0x30;  // lea r8, [rip+X]: X holds the attachment manager's type key


// The player's onHitVictim event (0x140542600 area, script event raised on the attacker with the hit info; weapon
// scripts get it through attachEventHandler): `mov rcx, r15; call getDescription` (0x14051E4D4: (object) -> its
// Description object, cached at +0x168). Not hooked; sacrificescript.cpp calls getDescription.
inline constexpr PatchSpec kSacrificeDescCall{
    "sacrifice.descCall", "49 8B CF E8 ?? ?? ?? ?? 8B 88 6C 04 00 00 C1 E9 07", 3, 0x542645, 0};

// Possessed weapon level-up preview: the passive increases (0x14059E68C, (Ref<item>*, Vector* out) -> out; only caller
// the possessed helper's sacrifice callback 0x14019C292, its "passiveAttributeIncreases"). One 16-byte entry
// {attributeId, value now, attributeId, value next level} per attribute modifier of every item modifier, also a
// special ability's label attribute (no attribute: id -2), shown as "INVALID ID -1 > -1". Inline hook: such entries
// are taken out.
inline constexpr PatchSpec kPassiveIncreases{
    "sacrifice.passiveIncreases",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 88 48 81 EC 40 01 00 00 48 C7 45 88 FE FF FF FF 48 89 58 18 "
    "0F 29 70 B8 48 8B 05 ?? ?? ?? ?? 48 33 C4 48 89 45 20 4C 8B E2 48 89 54 24 60 48 89 55 80",
    0, 0x59E68C, 0};

// ---- Carried-over abilities in combat (src/fixes/sacrificefire.cpp; logging only, the hooks call the original) ----
// Raise a script event with one argument on an object and its event handlers (0x14052D718): (object, const Name*
// event, Handle* arg) -> bool. The attacker's hit raises "onHitVictim" with the HitInfo (0x1405426E5; HitInfo byte
// +0x158 bit 0x20 = IsCritical: its property's copy function 0x14067B170 is vtable slot 9 beside the init 0x14067B060
// naming it; +0x154 bit 0x20, copy 0x14067B040, is DoesHitPause). The handler list is
// object+0x70 (node: +0 object, +8 native handler, +0x10 next, +0x18 removed); each handler is called through the
// call at +0x183: 0x1403AA7A8 (handler object, const Name* event, Handle* raiser, Handle* arg), which calls its script
// method of that name (an inline template shared by several functions, so it is reached through this call site).
inline constexpr int kEventRaiseHandlerCall = 0x183;  // the E8 of the handler call
inline constexpr PatchSpec kEventRaise{
    "sacrificefire.eventRaise",
    "48 8B C4 48 89 48 08 55 57 41 54 41 56 41 57 48 8B EC 48 83 EC 70 48 C7 45 D8 FE FF FF FF 48 89 58 10 48 89 70 18 "
    "4D 8B E0 4C 8B FA 48 8B D9 E8 ?? ?? ?? ?? 48 8B F8 BE 01 00 00 00",
    0, 0x52D718, 0};
// The Enhancement combat effect's apply (0x1406F13C4, a vfunc: no direct callers): (effect, context). The enhancement
// class to apply is the Name at effect+0x58 (looked up with findClass, created, "onQueryAllowEnhancement" asked of
// the target, then attached). Every timed effect a combat effect puts on an enemy or on Death goes through it.
inline constexpr PatchSpec kEnhancementApply{
    "sacrificefire.enhancementApply",
    "40 55 53 56 57 41 54 41 56 41 57 48 8D 6C 24 D9 48 81 EC D0 00 00 00 48 C7 45 17 FE FF FF FF 4C 8B FA 4C 8B E1 "
    "83 65 77 00 48 8B 01 FF 50 58 84 C0 0F 84",
    0, 0x6F13C4, 0};

// canFeed(item) (0x14059FF40): the item can be sacrificed to a possessed weapon: an equippable item, not of two
// excluded classes, and rarity (0x1405C389C: item+0x308 override, else its description's +0x2C0) not 4, which is
// what legendary weapons have (Rarity = 4 in scripts.obsp), so vanilla never offers them. Used by the sacrifice list
// (0x1401A2548, getFeedableItems), the sacrifice action (doItemAction 0x14019BA98), the quick menu's list and the
// list entry's canFeed flag. Inline hook: with [Sacrifice] on, a non-possessed item with a special ability that can
// carry over is checked as if it were not legendary.
inline constexpr PatchSpec kCanFeed{
    "sacrifice.canFeed", "40 53 48 83 EC 20 48 8B D9 48 85 C9 74 20 48 8B 01 FF 50 08 48 8B 15 ?? ?? ?? ?? 4C 8B 00 48 8B C8 41 FF 50 20", 0, 0x59FF40, 0};

// ---- Sound (src/fixes/audio.cpp). The game's sound engine is Audiokinetic Wwise (2013/2014 era), statically linked;
// the exe exports the AK:: API by name (AK::SoundEngine::PostEvent, ::Init, ::SetMaxNumVoicesLimit, AK::MemoryMgr::...),
// which is where the addresses below come from. Game side: the Wwise sound manager (vtable 0x1415E0240, init 0x140784164)
// posts every sound event by name through its game-object wrapper (0x14078B6CC) -> AK::SoundEngine::PostEvent(const
// char*, ...) (0x140DA6880).
//
// Wwise init (0x140784164 at 0x140784606): AkInitSettings.uDefaultPoolSize (+0x10) is read from the int behind the
// pointer at the first `mov rcx,[rip+X]` (config var Audio/WW_DEFAULT_POOL_SIZE, 0x141C0A860 = 8 MB) and
// AkPlatformInitSettings.uLEngineDefaultPoolSize (+0x2C) from the one at +0x2A (Audio/WW_LOWER_ENGINE_POOL_SIZE,
// 0x141C0A85C = 8 MB); Wwise's own defaults are 16 MB each. Not hooked: the ints are raised before the game starts.
inline constexpr PatchSpec kAudioPoolSizes{
    "audio.poolSizes",
    "48 8B 0D ?? ?? ?? ?? 8B 11 89 54 24 70 C7 44 24 68 10 00 00 00 C7 44 24 6C 80 00 00 00 89 5C 24 7C 48 8D 4D B0 E8 ?? "
    "?? ?? ?? 48 8B 05 ?? ?? ?? ?? 8B 08 89 4D DC",
    0, 0x784606, 0};
inline constexpr int kAudioLowerPoolLoad = 0x2A;  // offset of the second `mov rax,[rip+X]` in kAudioPoolSizes
// The sound manager's PostEvent wrapper (0x14078B6CC), right after its call to AK::SoundEngine::PostEvent(const char*):
// eax = playing ID (0 = the event did not start: not in a loaded bank, or Wwise out of memory), r14 = the event's Name
// handle, r15 = Wwise game object ID. Mid hook (count, log failures).
inline constexpr PatchSpec kAudioPostEventDone{
    "audio.postEventDone",
    "48 89 5C 24 20 4C 8B CD 44 8B C6 49 8B D7 E8 ?? ?? ?? ?? 8B F8 85 C0 74 5E 48 85 DB 74 59", 0x13, 0x78B797, 0};
// AK::MemoryMgr::GetPoolStats(AkMemPoolId, PoolStats*) (0x140D80CE0, exported). In this build it fills only uReserved
// (pool +0x68) and uUsed (+0x64). `cmp ecx,[rip+X]` at +6 = the pool table size (WW_MAXPOOLS, 15); `add rdi,[rip+X]`
// at +0x26 = the pool table (0x70 bytes per pool). Not called (it enters the pool's lock, which an unused pool entry
// never initialised): DS2Fix reads the two fields itself. Not hooked.
inline constexpr PatchSpec kAkGetPoolStats{
    "audio.akGetPoolStats",
    "40 56 48 83 EC 20 3B 0D ?? ?? ?? ?? 48 8B F2 7D 59 85 C9 78 55 48 63 C1 48 89 5C 24 30 48 89 7C 24 38 48 6B F8 70",
    0, 0xD80CE0, 0};
// AK::SoundEngine::SetMaxNumVoicesLimit(AkUInt16) (0x140DA95F0, exported): the global limit of playing (non-virtual)
// voices. Stored at the u16 behind `mov [rip+X],cx` at +0x1E (0x141BF40F0, 256 before Init.bnk loads) with a priority
// level behind `cmp dword [rip+X],0` at +0xB (0x141BF40D4: 3 = Wwise default, 2 = set by Init.bnk's project settings,
// 0 = set by this call; a lower level wins). The game never calls it, so the limit is the Wwise project's. Called.
inline constexpr PatchSpec kAkSetMaxVoices{
    "audio.akSetMaxVoices",
    "66 85 C9 75 06 B8 1F 00 00 00 C3 83 3D ?? ?? ?? ?? 00 7C 11 C7 05 ?? ?? ?? ?? 00 00 00 00 66 89 0D ?? ?? ?? ?? B8 01 00 "
    "00 00 C3",
    0, 0xDA95F0, 0};
inline constexpr int kAkPoolCountCmp = 0x06, kAkPoolTableLoad = 0x26, kAkPoolStride = 0x70, kAkPoolUsed = 0x64,
                     kAkPoolReserved = 0x68;
inline constexpr int kAkVoiceLimitLevelCmp = 0x0B, kAkVoiceLimitStore = 0x1E;
// Wwise's voice limiter, when a voice starts (0x140DB9110): eax = [rip+A] (+0xC, voices) - [rip+B] (+0x1F, voices
// already on their way out) + 1, compared with the limit (+0x12, movzx r15d,word [rip+X]); above it, the block at
// +0x33 stops the lowest-priority voices to make room. Mid hook at that block (counts voices culled by the limit).
inline constexpr PatchSpec kAkVoiceStartCull{
    "audio.akVoiceStartCull",
    "4C 8B DC 41 57 48 81 EC 80 00 00 00 8B 05 ?? ?? ?? ?? 44 0F B7 3D ?? ?? ?? ?? 0F 29 7C 24 50 2B 05 ?? ?? ?? ?? 0F 28 "
    "F8 FF C0 41 3B C7 0F 86 ?? ?? ?? ?? 8B 05",
    0x33, 0xDB9143, 0};
inline constexpr int kAkVoiceCountLoad = -0x27, kAkVoiceLeavingSub = -0x14;  // from kAkVoiceStartCull's hook
// The same check after a voice ended / changed priority (0x140DB7760); its culling block at +0x3D. Mid hook (counts).
inline constexpr PatchSpec kAkVoiceCheckCull{
    "audio.akVoiceCheckCull",
    "4C 8B DC 48 81 EC 88 00 00 00 8B 15 ?? ?? ?? ?? FF CA 89 15 ?? ?? ?? ?? 84 C9 0F 84 ?? ?? ?? ?? 8B 05 ?? ?? ?? ?? 4D "
    "89 7B E8 44 0F B7 3D ?? ?? ?? ?? 2B C2 41 3B C7 0F 86 ?? ?? ?? ?? 8B 05",
    0x3D, 0xDB779D, 0};
// SoundComponent::playSoundId(component, int soundId, bool) (0x1403F5DC0): plays the actor's sound desc with that ID
// (the actor's sound list, 0x1407CAD7C) -> the desc's sound node -> PostEvent; returns the playing handle or -1 (no
// sound component / no such ID). Animation SoundTriggers (vtable 0x14148BD50, fire at +0x88 = 0x1403449B4: sound ID
// trigger+0x20) end here, as do two other trigger kinds (0x140344F29, 0x140348BB0). Inline hook, roll probe only.
inline constexpr PatchSpec kSoundPlayId{
    "audio.soundPlayId",
    "40 55 56 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 58 41 8A E8 8B F2 48 8B F9 48 8B 41 18 48 85 C0 74 06 4C "
    "8B 48 18 EB 03 45 33 C9",
    0, 0x3F5DC0, 0};
// The window suspend (kFocusSuspend) calls the sound manager getter (0x140783944) at +0x54; the getter's
// `mov rax,[rip+X]` at +0xD holds the sound manager. Its four sound categories have a flags word each at
// +0xE4C + i*0x10 (bit 1 = paused; vtable +0xE0 = pause(bool) sets / clears it in all four).
inline constexpr int kFocusSuspendSoundMgrCall = 0x54, kSoundMgrGetterLoad = 0x0D, kSoundMgrCategoryFlags = 0xE4C;
// Wwise output setup (#63). AK::SoundEngine::Init (0x140DA58D0, exported) copies the game's AkInitSettings into its
// global (`movaps [rip+X],xmm0` at +0x6D, 0x141ECA8F0) and AkPlatformInitSettings into another (0x140DB2220, `movaps
// [rip+X],xmm3` at +0x14, 0x141ECA990), then starts the engine (0x140DA6B50), whose first call is the exe's import of
// QueryPerformanceFrequency (return address +0x1D below). Only after that does it open the output: 0x140DDB837 passes
// AkInitSettings.settingsMainOutput (+0x38: +4 = AkChannelConfig, 0 = the device's) to the XAudio2 sink (0x140E1C760:
// no channel mask asked -> IXAudio2::GetDeviceDetails, 7+ channels = 7.1, 4+ = 5.1, else stereo; the mastering voice
// at 48000 Hz with the device's channel count), and the sink reads AkPlatformInitSettings.uNumRefillsInVoice (+0x34,
// u16, default 4). The game leaves both at Wwise's defaults. DS2Fix hooks that import (a return-address check) and
// writes the two globals there, on the game's thread, before the output exists.
inline constexpr PatchSpec kAkInitSettingsCopy{
    "audio.akInitSettingsCopy",
    "48 85 FF 75 0E 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? EB 36 0F 10 07 0F 29 05 ?? ?? ?? ??", 0x16, 0xDA593D, 0};
inline constexpr PatchSpec kAkPlatformSettingsCopy{
    "audio.akPlatformSettingsCopy",
    "48 85 C9 75 0C 48 8D 0D ?? ?? ?? ?? E9 ?? ?? ?? ?? 0F 10 19 0F 29 1D ?? ?? ?? ??", 0x14, 0xDB2234, 0};
inline constexpr PatchSpec kAkEngineStartTimer{
    "audio.akEngineStartTimer",
    "48 89 5C 24 18 56 48 83 EC 20 48 8B F1 48 8D 4C 24 30 BB 01 00 00 00 FF 15 ?? ?? ?? ?? 48 B8 CF F7 53 E3 A5 9B C4 20",
    0x1D, 0xDA6B6D, 0};
inline constexpr int kAkMainOutputChannelConfig = 0x3C, kAkPlatformRefills = 0x34;
// Mono audio ([Audio] Mono). The XAudio2 sink's init (0x140E1C760, the function above that opens the output) keeps
// IXAudio2 at sink+0x60, the mastering voice at +0x68 (CreateMasteringVoice, IXAudio2 vtable +0x50, with the device's
// channel count) and the one source voice the whole Wwise mix plays through at +0x70 (CreateSourceVoice, +0x40; its
// channel count at sink+0x58, its AkChannelConfig at +0x10). At its end it links itself into a list of sinks whose
// head is the global behind `mov rax,[rip+X]` at the start of kAkSinkList (sink+0x50 = next; the sink's destructor
// unlinks it). Not hooked: DS2Fix reads the head and sets an output matrix on the source voice from its frame tick.
inline constexpr PatchSpec kAkSinkList{
    "audio.akSinkList",
    "48 8B 05 ?? ?? ?? ?? 48 85 C0 75 0D 48 89 1D ?? ?? ?? ?? 4C 89 73 50 EB 0B 48 89 43 50 48 89 1D ?? ?? ?? ??", 0,
    0xE1CB04, 0};
// The source voice's creation (IXAudio2::CreateSourceVoice, out pointer sink+0x70, callback sink+0x48) and its
// SetVolume(1.0) (`mov rcx,[rbx+0x70]` ... `call [rax+0x60]`): checks the +0x70 offset. Not hooked.
inline constexpr PatchSpec kAkSinkSourceVoice{
    "audio.akSinkSourceVoice",
    "4C 8B 11 48 8D 43 48 48 89 44 24 28 F3 0F 11 74 24 20 41 FF 52 40 85 C0 79 0A B8 02 00 00 00 E9 ?? ?? ?? ?? 48 8B "
    "4B 70 0F 28 CE 45 33 C0 48 8B 01 FF 50 60",
    0, 0xE1CA4B, 0};
inline constexpr int kAkSinkMaster = 0x68, kAkSinkVoice = 0x70, kAkSinkChannelConfig = 0x10, kAkSinkNext = 0x50;

// Sound captions, combat (src/fixes/captions.cpp). Monsters act through AI behaviour actions (AIBehaviorAction; data
// in the creature's desc: ComponentActions of its CombatBehavior). AIGenericAction::beginAction (0x1402F6C74; vtable
// slot 0x278 of AIGenericAction and its subclasses, the slot the script binding "beginAction" calls, 0x1402FAAFC) runs
// when a monster starts one: rcx = the action; +0x190 the monster (Monster::getCurrentTarget = +0xA40), +0x1A0
// AttackType (int; 1..4 register a melee / ranged attack with the combat manager in this function), +0xD0 ID (Name,
// AIBehaviorAction's), +0x1E0 MoveState (Name), +0x210 OnBeginEvent (sent to the monster and its target here). Offsets
// from the properties' copy functions (each follows its property's registration). Mid hook at the entry.
inline constexpr PatchSpec kCaptionActionBegin{
    "captions.actionBegin",
    "48 8B C4 56 57 41 56 48 81 EC 80 00 00 00 48 C7 40 88 FE FF FF FF 48 89 58 18 48 89 68 20 0F 29 70 D8 0F 29 78 C8 "
    "44 0F 29 40 B8 44 0F 29 48 A8",
    0, 0x2F6C74, 0};
// Monster target scan (0x14057DE94, its aggro scan; the found target is kept at +0xC00): with no target before and
// one found, it raises onTargetAcquired on the monster (`lea rdx, [rip+X]` X = that event's Name, then jmp to the send
// with r8 = +0xC00). Mid hook on that lea: rbx = the monster, rdi = &found target (MonsterDesc AlertSound plays then).
inline constexpr PatchSpec kCaptionTargetAcquired{
    "captions.targetAcquired",
    "48 8B CB E8 ?? ?? ?? ?? 84 C0 75 0F 48 83 3F 00 74 3D 48 8D 15 ?? ?? ?? ?? EB 29",
    0x12, 0x57E076, 0};
// The script functions registerMeleeAttack / registerRangedAttack (both bound to 0x1405B7910: rdx = the attacking
// actor), which scripted monsters call when they start an attack (e.g. dead_lord_champion). Mid hook at the entry.
inline constexpr PatchSpec kCaptionScriptAttack{
    "captions.scriptAttack",
    "48 85 D2 0F 84 C5 00 00 00 48 8B C4 57 48 83 EC 30 48 C7 40 E8 FE FF FF FF 48 89 58 08 48 89 70 20 48 8B F2 4C 8B "
    "C2 48 8D 50 10 E8",
    0, 0x5B7910, 0};

// isEnemy(a, b) (0x1407199DC; the script binding "isEnemy", 0x1405233C4, jumps here; the monster target scan, the
// lock-on and the AI call it too): false if either is null, the same, or dead (vtable slot 0x2A8), else compares their
// faction IDs (0x14052043C: the object's override at +0x98, else its description's FactionID at +0x18; -1 = neutral,
// never an enemy; -2 = enemy of all). The sound captions ask it for every enemy caption. Called, not hooked.
inline constexpr PatchSpec kIsEnemy{
    "captions.isEnemy",
    "40 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 40 48 89 74 24 48 48 8B FA 48 8B F1 48 85 C9 0F 84 9C 00 "
    "00 00 48 85 D2 0F 84 93 00 00 00 48 3B CA 0F 84 8A 00 00 00 48 8B 01 FF 90 A8 02 00 00",
    0, 0x7199DC, 0};

// Boss name (src/fixes/enemyinfo.cpp): inside Monster::registerBoss (0x14057D998, after its bts and the handle set-up)
// `mov rcx, [rip+X]`, X = the boss manager singleton's global (0x141EEC368; null until made). registerBoss stores the
// boss there at +0x70 (0x1401435C0, which also raises onRegisterBoss); getBoss (0x1401436B4) reads it, and the lock-on
// picks the boss reticle when its target is that boss (0x14021B4B8). Not hooked (registerBoss itself is inline-hooked
// by levelscaling; this pattern starts after the bytes such a hook rewrites).
inline constexpr PatchSpec kBossManagerRef{
    "enemyinfo.bossManagerRef",
    "49 8D 43 08 49 89 43 10 49 89 4B 08 48 85 C9 74 04 F0 FF 41 08 48 8B 0D ?? ?? ?? ?? 48 85 C9 75 2F 88 0D ?? ?? ?? "
    "?? 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 89 05 ?? ?? ?? ?? 4C 8D 05 ?? ?? ?? ?? 48 8B C8 E8 ?? ?? ?? ?? 48 8B 0D "
    "?? ?? ?? ?? 48 8D 54 24 40 E8 ?? ?? ?? ?? 48 83 C4 38 C3",
    0x15, 0x57D9C4, 0};
// The lock-on reticle (HUD control HudFocusTargetID, Hud+0x214; movie reticule_focus, whose onInit REGISTERs
// mcCharInfo.txtName / txtLevel / mcHealthbar) is a UIFlashControl subclass; its constructor (0x14020A974) after the
// base constructor: `lea rax, [rip+X]` (X = its vtable 0x141436680) at +5 from the pattern start. The HUD makes a
// subclass of it (vtable 0x141436A90, factory 0x14020A630); both have the same update (slot 0x228, 0x14020A9D8),
// which is how DS2Fix recognises the control. Fields: +0x1C8 the
// locked-on target (referenced; set at focus begin 0x14020AADC, cleared at focus end 0x14020AD44), +0x1E0 / +0x1E8 /
// +0x1F0 GFx::Value* of txtName / txtLevel / mcHealthbar. Focus begin fills the name from the target's description
// (+0x1F8, a name handle) and the level as "%i." (getLevel, vtable 0x250), only for classes whose description has bit
// 21 of +0x46C; the boss reticle (Hud+0x218, reticule_focusboss) registers nothing. Not hooked.
inline constexpr PatchSpec kFocusTargetCtor{
    "enemyinfo.focusTargetCtor",
    "E8 ?? ?? ?? ?? 48 8D 05 ?? ?? ?? ?? 48 89 03 48 8D 05 ?? ?? ?? ?? 48 89 43 10 33 C0 48 89 83 C8 01 00 00 88 83 "
    "D4 01 00 00",
    5, 0x20A982, 0};

// Dialogue line skip: in DialogVO's onButtonUp handler (0x1403DFD70), `mov rax, [rip+X]`: X = the dialog manager
// singleton pointer (0x141FF7158; created lazily by 0x1405A3F60, null before). The handler skips the line for button 1
// always and for button 0 (Jump) only while the manager's early topic wheel flag (+0x38, the `cmp [rax+0x38], 0` the
// pattern ends on) is 0. The manager: +0xB8 dialog frame stack, +0xC0 its count. Not hooked.
inline constexpr PatchSpec kDialogManagerRef{
    "dialogskip.managerRef",
    "41 83 F8 01 74 42 45 85 C0 75 41 48 8B 05 ?? ?? ?? ?? 48 85 C0 75 2B 88 05 ?? ?? ?? ?? 48 8D 0D ?? ?? ?? ?? 48 89 "
    "4C 24 58 E8 ?? ?? ?? ?? 90 48 89 05 ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 05 ?? ?? ?? ?? 80 78 38 00 75 04 C6 43 49 01",
    11, 0x3DFD8D, 0};

// The game's prompt mode (input::GameButtonPlatform, gamepromptslogic.h): in the startup function that creates the
// PlatformHelper singleton (pointer at 0x141FF7168) and calls its UpdateButtonPlatform (0x14026DD20),
// `mov rcx, [rip+X]; jmp; mov esi, 0x20; call`: X = that pointer. +0x38 = the button platform. Not hooked.
inline constexpr PatchSpec kPlatformHelperRef{
    "gameprompts.platformHelper", "48 8B 0D ?? ?? ?? ?? EB 05 BE 20 00 00 00 E8", 0, 0x119C9D, 0};

// Shops (src/fixes/shop.cpp). The merchant screens' UI control, script class MerchantMenu (natives registered at
// 0x14024B4BE..0x14024C4BA; Vulgrim's ui_vulgrim_menu/vendermenu holds one): +0x178 the merchant's script object,
// +0x180 mode (0 = the player buys), +0x190 Item** shown list, +0x198 its count (merchantIndex = position).
// MerchantMenu::commitTransaction(menu, int index, int count) (0x14024FAB0): one purchase of list entry `index`
// (count only for stacks; anything else is one item, a clone when the item's DepletesFromMerchant is off), takes the
// gilt and Boatman coins, then fires the merchant script's onItemPurchased(player, item) and onTransactionComplete(menu)
// (Vulgrim's boxes roll their loot in the first and open the "Random Item" popup in the second). No funds or room
// check of its own (canTransactionCommit is asked first). Inline hook.
inline constexpr PatchSpec kMerchantCommit{
    "shop.commitTransaction",
    "48 8B C4 55 56 57 41 54 41 55 41 56 41 57 48 8D 68 B8 48 81 EC 10 01 00 00 48 C7 45 08 FE FF FF FF", 0,
    0x24FAB0, 0};
// Script Merchant.generateItemsWithAttributeLevelTable (0x1404BC3A0): rolls items from a loot table. Merchant scripts
// use it for their stock and Vulgrim's (and the DLC merchants') boxes for what a box gives. Mid hook at the entry.
inline constexpr PatchSpec kMerchantLootRoll{
    "shop.generateItems",
    "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 50 83 64 24 40 00 49 8B D9 41 8B F8 48 8B F2 E8 ?? ?? ?? ?? 48 8B 84 24 "
    "88 00 00 00",
    0, 0x4BC3A0, 0};
// Script WindowManager.dialogResult(int) (0x140233744): (wm, ScriptValue** value; the reference is consumed). What a
// popup's buttons end in (ui_core/genericpopup returnTrue = dialogResult(1)): the overlay's setDialogResults and the
// active window's setDialogResultsEx get the value. Called, not hooked.
inline constexpr PatchSpec kDialogResult{
    "shop.dialogResult",
    "48 89 54 24 10 53 57 48 83 EC 38 48 C7 44 24 28 FE FF FF FF 48 8B FA 48 8B D9 8B 05 ?? ?? ?? ??", 0, 0x233744,
    0};
// WindowManager::popWindow (0x140232DF8; script WindowManager.popWindow): (wm). Takes the window on top of the stack
// under the active one (+0x38 array, +0x40 count; nothing when empty) and makes it the active window again through
// set-active-window (onDeactivateWindow on the one leaving). menustuck.cpp closes an invisible menu with it. Called,
// not hooked.
inline constexpr PatchSpec kWindowPop{
    "menustuck.popWindow",
    "40 53 55 56 57 41 56 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 8B E9 83 79 40 00 0F 84 E4 00 00 00 48 8D 79 38",
    0, 0x232DF8, 0};

// Shop probe: opening a merchant's shop without the conversation. The conversation's Shop option
// is a DialogShowMerchant action; its execute (0x1403E01D8) finds the merchant script object (0x1403E0288, below)
// and calls the dialog manager's showMerchant(manager, merchant, const String* camera) (0x1405A5590): manager +0x68 =
// the merchant (MerchantMenu's onInit reads it into +0x178), +0x3C = 3, the merchant camera (an empty name: "Merchant"
// on manager +0x48, the player NPCHelper.beginNPC stored, null before the first conversation), the merchant script's
// stock (0x1404BC148: genInventory) and the hud script's onShowMerchant(merchant), which opens
// ui_merchant/merchantmenu through a transition. The call to it. Called, not hooked.
inline constexpr PatchSpec kShowMerchantCall{
    "shoptest.showMerchant",
    "4C 8D 47 10 48 8B D3 E8 ?? ?? ?? ?? 48 8B 5C 24 40 48 83 C4 30 5F C3",
    7, 0x3E0277, 0};
// The merchant lookup (0x1403E0288): the game's merchant script objects are a list in the actor globals object
// (0x1402E2390 returns it, borrowed), got with 0x1401183C0(globals, List** out) (an added reference: +0x10 the
// objects, +0x18 their count); the action picks the one whose class (+0x18) is the NPC's merchant class. The call to
// the globals getter (the list getter's call follows at +13). Called, not hooked.
inline constexpr PatchSpec kMerchantList{
    "shoptest.merchantList",
    "C7 44 24 3C 0A 00 00 00 E8 ?? ?? ?? ?? 48 8B C8 48 8D 54 24 20 E8 ?? ?? ?? ?? 90 48 8B 18 48 63 43 18 85 C0 7E 06 "
    "48 8B 5B 10",
    8, 0x3E02E0, 0};

// Accessibility input (src/fixes/accessinput.cpp). The player controller's update (0x1402D3A28) has its active input
// map (rbx) build this frame's controller state into a local copy at [rbp-0x70] (map vtable +0x68: the keyboard map
// asks its commands, the pad map reads its layout's buttons), then turns each button's "down" byte into a "pressed"
// byte (down now, not down in the previous state [rsi+0x40]) and hands the state on (the player keeps it at +0xA00:
// +0xA81 / +0xA82 jump pressed / down, +0xA83 / +0xA84 interact, +0xA88 / +0xA89 primary attack, +0xA8C / +0xA8D gear,
// +0xA98 / +0xA99 focus (lock-on), +0xA9E aim pressed: aim mode is a toggle on that press). Mid hook right after the
// build call (mov rcx, [rsi+0x10]): the down bytes can still be changed.
inline constexpr PatchSpec kPlayerInputBuilt{
    "accessinput.inputBuilt",
    "48 8B 03 4C 8B 46 40 48 8D 55 90 48 8B CB FF 50 68 48 8B 4E 10 44 39 A1 88 09 00 00", 0x11, 0x2D43A3, 0};
// The pad input map's controller state build (0x14023795C, vtable slot +0x68 of the map at input owner +0x60): its
// address tells the pad map from the keyboard map in kPlayerInputBuilt. Not hooked.
inline constexpr PatchSpec kPadStateBuild{
    "accessinput.padStateBuild",
    "48 8B C4 57 48 83 EC 30 48 C7 40 E8 FE FF FF FF 48 89 58 10 48 89 68 18 48 89 70 20 49 8B F0 48 8B FA 48 8B E9 48 "
    "8B 99 88 00 00 00",
    0, 0x23795C, 0};
// PlatformButtonTextReplacementItem's text (0x140212848; rdi = item: +0x10 token "Btn_Jump", +0x18 icon name, +0x20
// GameplayAction): on a controller (and on PC for an item without an action) `<img src="img://package/icon" ...>` with the
// item's fixed icon. Right after `mov rbx, rax` (rbx = the icon's name as text). Mid hook (padbinds: the icon of the button
// the action is on).
inline constexpr PatchSpec kButtonTextIcon{
    "padbinds.textIcon",
    "48 8B D8 48 8D 4C 24 48 E8 ?? ?? ?? ?? 4C 8B C0 8B 4F 30 89 4C 24 30 8B 4F 2C 89 4C 24 28 8B 4F 28 89 4C 24 20 4C 8B "
    "CB 48 8D 15",
    3, 0x212999, 0};
// UITextureReplacementItem's texture (0x1401F1904, see kUiCancelPicture) where a controller takes the item's own one: at
// `mov rcx, rax` before the texture lookup (r8 = the texture's Name, item +0x18; rdi = item, +0x20 GameplayAction). Mid hook.
inline constexpr PatchSpec kButtonPicture{
    "padbinds.picture",
    "4C 39 67 20 75 31 E8 ?? ?? ?? ?? 4C 8B 08 4C 8D 47 18 48 8D 54 24 20 48 8B C8 41 FF 91 80 00 00 00", 0x17, 0x1F1C95, 0};
// Button mash update of the interactive move state (CharacterDoInteractive: grabs, finishers, struggles; 0x1404AF690,
// (state, float dt), called each frame while its desc has ButtonMash, +0x2A4 bit 22): decays the mash value (+0x180)
// by MashDecayArray, then a press of the desc's ButtonMashButton (+0x1E0: 0 interact, 1 jump, 2 primary attack,
// 3 gear, 5 any) read from the player's pressed bytes ([state+0x18] +0xA83 / +0xA81 / +0xA88 / +0xA8C) adds
// MashIncrement (+0x1EC). Inline hook.
inline constexpr PatchSpec kMashUpdate{
    "accessinput.mashUpdate",
    "40 57 48 83 EC 30 48 C7 44 24 20 FE FF FF FF 48 89 5C 24 48 48 89 74 24 58 0F 28 E1 48 8B D9 48 8B 79 10 48 8B 71 "
    "18 8B 97 F8 01 00 00",
    0, 0x4AF690, 0};

// Pole jump help (src/fixes/polejump.cpp): the player controller's update (0x1402D3A28), right after its input map
// built this frame's controller state at [rbp-0x70] (+0/+4 dead-zoned move stick, +8/+0xC the map's stick, +0x14 its
// length, +0x82 jump down, +0x110 the stick quadrant relative to Death's facing; 3 = behind him) and the press
// suppression counter (+0x988) ran: `mov rax, [rsi+0x10]` (0x1402D43DE; rsi = controller, [rsi+0x40] = the previous
// state; the camera basis the stick was turned with: [rbp-0x90] right, [rbp-0x80] forward). Mid hook.
inline constexpr PatchSpec kPoleInputBuilt{
    "polejump.inputBuilt", "44 88 A8 84 00 00 00 48 8B 46 10 F3 0F 10 80 8C 09 00 00 41 0F 2F C0", 7, 0x2D43DE, 0};
// Pole jump help: the pole climb update (0x140653230, the vtable entry at 0x141590448; rsi = state, rbx = character)
// right after it loaded the raw stick (xmm11 = y from +0xA04, xmm1 = x from +0xA00), before |y| > 0.5 climbs / sets the
// climb byte +0x105 and |x| > 0.9 moves around the pole (byte 4..7 for the side jumps). Mid hook on `or edi, -1`.
inline constexpr PatchSpec kPoleStick{
    "polejump.poleStick", "F3 44 0F 10 9B 04 0A 00 00 F3 0F 10 8B 00 0A 00 00 83 CF FF 0F 2F 0D", 0x11, 0x653317, 0};

// Move windows at low frame rates (src/fixes/animwindow.cpp), two mid hooks in the conditional update (0x14035F864;
// rbx = one conditional, r8 = its transition's input window or null: transition frame +0x20, start +0x24, end +0x2C,
// fire +0x30 in 30 fps frames; xmm6 = the state animation's time in seconds, xmm7 = dt):
// - kAnimWindowSample: the window check of a conditional not seen yet, `cmp [rbx+0x10], r13b` (0x14035F97C, r13 = 1);
// - kAnimWindowFire: the fire check of a seen one (+0x11 = 1, window set), `movd xmm0, [r8+0x30]` (0x14035F946),
//   before `comiss fire, time` keeps it true while the time is at most the fire frame.
inline constexpr PatchSpec kAnimWindowSample{
    "animwindow.windowCheck", "44 38 6B 10 75 49 4D 85 C0 74 44 66 41 0F 6E 40 24 0F 5B C0 F3 0F 10 0D", 0, 0x35F97C, 0};
inline constexpr PatchSpec kAnimWindowFire{
    "animwindow.fireCheck", "66 41 0F 6E 40 30 0F 5B C0 F3 0F 5E 05 ?? ?? ?? ?? 0F 2F C6 72 06", 0, 0x35F946, 0};

inline constexpr std::array kAll{kWorldMapZoom, kWorldMapCenter, kMapIconSize, kWaypointDraw, kMapTileCreate, kWaypointHud, kMinimapDraw, kMinimapIconPos, kDmgAddResult,  kDmgAttachDigit, kDmgParent,
                                 kDmgEvict,       kDmgValue,      kDmgEvictStep,   kDmgAfterEvict, kDmgSpawnCap, kDmgSpawn, kGfxGlobalHeap, kUiArenaCreate, kSysAllocStaticAdd, kDmgIndicatorVtbl,
                                 kGameTick,       kGameTime, kFocusSuspend, kFocusResume, kCursorControllerRef,   kStreamSlice,    kStreamSliceEnd, kBlockingLoad, kIdleHeartbeat, kInflateInit, kInflate, kInflateEnd, kVideoEndCheck, kVideoBeforeDraw,  kStoryboardLoad, kWorldGetFov,
                                 kAttachObjectCamClassRef, kAnimCamClassRef, kWorldGetNear,
                                 kCamPlatformMaxDist, kCamPlatformMinDist, kCamWallClimbMaxDist, kCamWallClimbMinDist,
                                 kCamAimBlend, kCamAimUpdate, kCamAimHeight, kCamShakeAdd, kCamWorldMatrix, kCamNpcUpdate,
                                 kCamAutoCenterFollow, kCamAutoCenterRotate, kCamAutoCenterWallClimb, kCamAerialUpdate, kCamStateCameraUpdated, kCamGroundContact,
                                 kBarsDrawCinematic, kBarsDrawFocus,
                                 kHudUpdate, kUiManagerRef, kHudGearUpdate, kHealthBarCtor, kHudSoulsCtor,
                                 kGfxGetVariable, kGfxInvoke,     kGfxSetVariable, kGfxSetViewport, kGfxMovieDtor, kGfxExternalCall, kGetActiveGear,
                                 kGetGearByHotKey, kSetActiveGear, kCanSetActiveGear, kGearLookup, kSetSkillHotkey, kGetSkillByHotkey,
                                 kGearFind,       kGhostHookConditional, kGearInputState, kIsCarrying, kClassIsAName,  kKeyRemapFindConflict, kKeyRemapSetBinding, kKeyBindingsSave, kPlatformVtable, kAchStatsReceived, kAchUnlock,
                                 kKeyRemapGetMoveList, kKeyRemapRequest, kKeyMoveStick, kPlayerMoveStickRead, kLookPlatform, kLookClimb, kStickTurn, kShadowSize, kShadowEntries, kStartupResolution, kSetDisplayResolution, kDisplaySetSize, kOptionsWrite, kUiControlReInit, kUiMovieReInit, kUiMovieGetter, kSetDisplayFullscreen, kUpdateVSync, kAppSetFullscreen, kCursorReadSettings, kRendererSetVSync, kRendererRecover, kSunAngles, kSunCascadeFit, kSunCascadeEye, kSunSetup, kZoneCombineStart, kZoneCombine, kZoneToView, kZoneObjectAdd, kZonePortalClip, kOccluderBuilt, kOccluderTest, kVisualFrustumTest, kZoneObjectFrustumTest, kFrameListItem, kVolumeQuad, kSunCascadeNear, kSunCascadeFitDone, kLightFade, kActorLightRelease, kTargetPoint, kCreatureSetYaw, kFocusCameraSearch, kAoeTargetsBuilt, kSplitApart, kStorePlayerData, kStoreGiltAdd, kStoreFlyList, kStringTableCtor, kStringTableGet, kStringTableRelease,
                                 kPostDofBlur, kPostClut, kPostGodRays, kPostGodRayLight, kPostDistortion, kPostDistortionClear, kPostBloom, kPostBloomDrawn, kPostChain,
                                 kPostSsaoPass, kPostSsaoAmbient,
                                 kFadeModifierRef, kVisualCullCompare, kSkinLodDistance, kSkinNearFade,
                                 kCharContactFilter, kCharContactHandler, kPlayerApplyDamage, kCharApplyDamage, kCreatureApplyDamage, kKillCredit, kRolleyballUpdate, kRolleyballBody, kBodySetPosition, kBodySetLinearVelocity, kBodySetAngularVelocity, kLeaderboardExitWait, kClimbUpdate, kClimbStuckCheck, kMoveStuckCheck, kPortalExitUpdate, kHeadingOfDir, kHookTargetPos, kLayerOverlap,
                                 kAddExperience, kAddCurrency, kSellGoldReturn, kAddSkillPoints, kAddWrath, kAddReaper,
                                 kLevelUpCheck,
                                 kAddHealth, kGetPlayer, kIsInCombat, kConsumableTake, kPlayerClassRef, kAddBoatmanCoins, kItemCreate, kInventoryAdd, kInventoryFind, kQuestLookup, kObjectiveLookup, kContainerRemove, kHorseDashStart, kHorseDashHeld, kAmmoFire, kAmmoShot, kOverheatAdd, kGunStartRecoil, kGunMoveScatter, kInputCommandDown, kInputContext, kGunShotSpread, kGunReticleScale, kAimTargetScale, kGunInteractDrop, kGunInteractFirst,
                                 kItemListEntry, kLocalize, kItemDetails, kWindowByName, kWindowActivate, kItemGetName, kNameCtor, kNameAssign, kFindObjectByName, kScriptExternalA, kScriptCallArgs, kExecuteEvent, kVisScriptCall, kGetSaveFlag, kSetSaveFlag, kLoadContinueGame, kSaveIoRef, kTitleLoadGame, kSaveManagerRef, kLevelFindObject, kSubLevelGet, kContainerFind, kScriptGetProperty, kScriptMembersWalk, kContainerByClass, kLevelByClass, kComponentByClass, kLightPushA, kLightPushB, kLightPushC,
                                 kArenaSpawnStep, kArenaMonsterClassRef, kMonsterWarp,
                                 kFeedItems, kFeedItemDetails, kModifierCreate, kPossessedLevelUp, kPossessItem, kPossessionRoll, kPossessedName, kPossessedPickup, kSacrificeCStrCall, kSacrificeDescCall, kCanFeed, kPassiveIncreases, kEventRaise, kEnhancementApply, kItemCanAddTo, kStackCanAddTo,
                                 kCineModuleInput,
                                 kCineUpdate, kCineStop, kCineSkippable, kVideoPrompt, kUiCancelPicture, kCineTrigger, kCinePlayed, kCineModuleDone, kModuleFireOutput,
                                 kCineManagerUpdate, kDelayInput, kTimerTick,
                                 kCharStateByName, kSetCharacterControl, kCharInteractiveByName, kPlayAnimationByName,
                                 kBirdFlightUpdate,
                                 kPlayerInputBuilt, kPadStateBuild, kButtonTextIcon, kButtonPicture, kMashUpdate, kPoleInputBuilt, kPoleStick, kAnimWindowSample, kAnimWindowFire,
                                 kSpawnPointSpawn, kSpawnPointTick, kPackageId, kPackageLoadUse,
                                 kScalingInitLevel, kAttributesDone, kRegisterBoss, kIsNewGamePlus, kItemGeneratorLookup, kItemTableGenerate, kItemEntryClass, kLootDropRoll, kGetFactionId, kExperienceGiven, kStatColumnAttr,
                                 kItemCreateVisual, kItemLoadRequest, kItemSetShowState, kPaperDollSetup, kPaperDollDtor, kPaperDollUpdate,
                                 kVisualEffectsGet, kVisualEffectsHide, kAttachToObject,
                                 kAudioPoolSizes, kAudioPostEventDone, kAkGetPoolStats, kAkSetMaxVoices, kAkVoiceStartCull, kAkVoiceCheckCull, kSoundPlayId,
                                 kAkInitSettingsCopy, kAkPlatformSettingsCopy, kAkEngineStartTimer, kAkSinkList, kAkSinkSourceVoice,
                                 kBossManagerRef, kFocusTargetCtor, kCaptionActionBegin, kCaptionTargetAcquired, kCaptionScriptAttack, kIsEnemy,
                                 kMerchantCommit, kMerchantLootRoll, kDialogResult, kWindowPop, kDialogManagerRef, kShowMerchantCall, kMerchantList,
                                 kPlatformHelperRef};
}  // namespace patches
