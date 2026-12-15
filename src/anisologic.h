#pragma once
// Anisotropic filtering ([Graphics] Anisotropy, d3d9hook.cpp). Pure, unit tested (tests/test_aniso.cpp).
//
// The game samples its world textures with trilinear filtering (MINFILTER LINEAR); floors and walls seen at a shallow
// angle go blurry a few metres out. DS2Fix's d3d9 hook watches SetTexture / SetSamplerState and, while the option is
// on, turns MINFILTER LINEAR into ANISOTROPIC (with D3DSAMP_MAXANISOTROPY = the level) on the samplers that have a
// world texture bound: a plain 2D texture with a mip chain that is not a render target, depth surface or dynamic
// texture. Everything else keeps the game's filter: shadow maps, the depth buffer, the post chain's screen buffers and
// DS2Fix's own passes are render targets; Scaleform UI, fonts, lookup and noise textures have one mip level; colour
// grading tables are volume textures and reflections cube maps. A sampler the game sets to POINT stays POINT.
// Direct3D 9 and DXVK (Vulkan) take the same calls, so one hook covers both renderers.

#include <cstdint>
#include <cwchar>

namespace anisologic {
// The setting's choices; 0 = Game (the game's own filtering, nothing changed).
constexpr int kLevels[] = {0, 2, 4, 8, 16};
constexpr const wchar_t* kNames[] = {L"Game", L"2", L"4", L"8", L"16"};
constexpr int kCount = 5;

// The level from the setting's text ("Game", "2", "4", "8", "16", also "16x"); anything else = 0 (Game).
inline int Parse(const wchar_t* s) {
    if (!s) return 0;
    for (int i = 1; i < kCount; ++i) {
        size_t n = std::wcslen(kNames[i]);
        if (std::wcsncmp(s, kNames[i], n) == 0 && (s[n] == 0 || ((s[n] == L'x' || s[n] == L'X') && s[n + 1] == 0)))
            return kLevels[i];
    }
    return 0;
}

// The level the device can do: at most its MaxAnisotropy; 0 when it has no anisotropic minification at all.
inline int Clamp(int level, unsigned capsMax, bool capsMinAniso) {
    if (level < 2 || !capsMinAniso || capsMax < 2) return 0;
    return level > static_cast<int>(capsMax) ? static_cast<int>(capsMax) : level;
}

// D3D9 values used here (d3d9.h), so the logic builds without the SDK headers.
constexpr unsigned kTexfPoint = 1, kTexfLinear = 2, kTexfAnisotropic = 3;
constexpr int kRtypeTexture = 3;
constexpr unsigned long kUsageRenderTarget = 0x1, kUsageDepthStencil = 0x2, kUsageDynamic = 0x200;

// Why a texture is or isn't filtered (counted for the log and the graphics self-test).
enum Class : uint8_t { kWorld = 1, kNotTexture2D, kRenderTarget, kOneLevel, kDynamic, kClassCount };
inline Class Classify(int resourceType, unsigned levels, unsigned long usage) {
    if (resourceType != kRtypeTexture) return kNotTexture2D;
    if (usage & (kUsageRenderTarget | kUsageDepthStencil)) return kRenderTarget;
    if (usage & kUsageDynamic) return kDynamic;
    if (levels < 2) return kOneLevel;
    return kWorld;
}

// What goes on the device for one sampler: the game's min filter and max anisotropy, unless the stage has a world
// texture, the game asked for LINEAR and a level is set.
struct Want {
    unsigned minFilter, maxAniso;
};
inline Want For(unsigned gameMin, unsigned gameMaxAniso, bool world, int level) {
    if (level >= 2 && world && gameMin == kTexfLinear) return {kTexfAnisotropic, static_cast<unsigned>(level)};
    return {gameMin, gameMaxAniso};
}
}  // namespace anisologic
