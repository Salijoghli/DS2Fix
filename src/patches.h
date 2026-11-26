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

// Frame limiter: Game::Tick(Game*) entry, called once per frame by the main loop (0x1409E4142). Inline hook.
inline constexpr PatchSpec kGameTick{
    "framelimiter.GameTick",
    "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8B EC 48 83 EC 58 48 C7 45 E0 FE FF FF FF 48 8B D9 45 33 E4 EB 0B",
    0, 0x9E5A5C, 0};

// Intro videos: per-frame end check in the Bink video player, `if (bink->FrameNum >= bink->Frames) finish()`.
// Hook at the load of the Bink handle; skip = the finish call (same path as a video ending by itself).
inline constexpr PatchSpec kVideoEndCheck{
    "introvideos.endCheck", "48 8B 8B 90 00 00 00 8B 41 08 39 41 0C 72 09 48 8B 03 48 8B CB FF 50 30", 0, 0x74391D,
    0x0F};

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

// Scaleform AS2::MovieRoot methods (vtable 0x141695D28 slots 0x128 / 0x160 / 0x120).
inline constexpr PatchSpec kGfxGetVariable{
    "gfx.GetVariable", "48 8B C4 57 48 83 EC 70 48 C7 40 C8 FE FF FF FF 48 89 58 08 48 89 68 10", 0, 0xB9D92C, 0};
inline constexpr PatchSpec kGfxInvoke{
    "gfx.Invoke", "48 89 5C 24 08 48 89 74 24 10 57 48 83 EC 30 4C 8B 11", 0, 0xB9F088, 0};
inline constexpr PatchSpec kGfxSetVariable{
    "gfx.SetVariable", "48 8B C4 55 48 8B EC 48 83 EC 70 48 C7 45 D8 FE FF FF FF", 0, 0xB9DA40, 0};

inline constexpr std::array kAll{kWorldMapZoom,   kDmgAddResult,  kDmgAttachDigit, kDmgParent,
                                 kDmgEvict,       kDmgValue,      kDmgEvictStep,   kDmgAfterEvict,
                                 kGameTick,       kVideoEndCheck,  kWorldGetFov,
                                 kAttachObjectCamClassRef, kAnimCamClassRef, kHudUpdate, kUiManagerRef,
                                 kGfxGetVariable, kGfxInvoke,     kGfxSetVariable};
}  // namespace patches
