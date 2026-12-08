#pragma once
// Graphics presets ([Graphics] Preset): one choice that sets a group of graphics settings at once. Pure, unit tested
// (tests/test_presets.cpp) without a game; settings.cpp applies a preset through the normal settings::Write path and
// works out which preset (or Custom) the current values match.
//
// Members are only settings that trade picture quality for speed. Taste settings (film grain, colour grading, depth
// of field, bloom strength, FOV) stay as the player set them, whatever the preset.
//
// Shadow resolution needs a game restart (shadows.cpp sizes the maps when the renderer starts); everything else
// applies live. Original is DS2Fix's defaults, so a fresh DS2Fix.ini reads as Original.

#include <cmath>
#include <cstdlib>
#include <cwchar>
#include <string>

namespace presets {

enum Level { kOriginal, kLow, kMedium, kHigh, kUltra, kUltraPlus, kCount };
constexpr int kCustom = kCount;  // the values match no preset

// Ini text of each level, then Custom (Choice values of [Graphics] Preset, in menu order).
inline constexpr const wchar_t* kNames[kCount + 1] = {L"Original", L"Low", L"Medium", L"High", L"Ultra", L"Ultra+", L"Custom"};
inline constexpr int kDefault = kOriginal;

struct Member {
    const wchar_t* section;
    const wchar_t* key;
    const wchar_t* values[kCount];  // ini text per level, Original .. Ultra+
};

// Original = the game's own rendering (DS2Fix changes nothing); Ultra+ adds DS2Fix's screen-space ambient occlusion
// (in place of the game's own SSAO, so the two don't darken the same corners twice) and 8192 shadow maps.
inline constexpr Member kMembers[] = {
    //                                              Original  Low      Medium   High     Ultra    Ultra+
    {L"Graphics", L"DrawDistance", /*        */ {L"1.0", L"0.75", L"1.0", L"1.5", L"2.0", L"3.0"}},
    {L"Lighting", L"StableLights", /*        */ {L"0", L"1", L"1", L"1", L"1", L"1"}},
    {L"Shadows", L"Resolution", /*           */ {L"Game", L"2048", L"4096", L"4096", L"4096", L"8192"}},
    {L"Graphics", L"GameSSAO", /*            */ {L"Game", L"Off", L"Game", L"On", L"On", L"Off"}},
    {L"PostFX", L"AmbientOcclusion", /*      */ {L"0", L"0", L"0", L"0", L"0", L"40"}},
    {L"PostFX", L"Sharpen", /*               */ {L"0", L"0", L"0", L"25", L"35", L"35"}},
    {L"PostFX", L"GodRays", /*               */ {L"1", L"0", L"1", L"1", L"1", L"1"}},
    {L"PostFX", L"HeatHaze", /*              */ {L"1", L"0", L"1", L"1", L"1", L"1"}},
};

inline int Index(const wchar_t* name) {
    for (int i = 0; i <= kCount; ++i)
        if (_wcsicmp(kNames[i], name) == 0) return i;
    return -1;
}

inline bool IsMember(const wchar_t* section, const wchar_t* key) {
    for (auto& m : kMembers)
        if (_wcsicmp(m.section, section) == 0 && _wcsicmp(m.key, key) == 0) return true;
    return false;
}

// Two ini values are the same setting value: equal numbers (within 0.001), else equal text ignoring case. Booleans
// are written as 0/1, so they compare as numbers.
inline bool SameValue(const std::wstring& a, const std::wstring& b) {
    wchar_t* ea = nullptr;
    wchar_t* eb = nullptr;
    double x = std::wcstod(a.c_str(), &ea), y = std::wcstod(b.c_str(), &eb);
    bool na = !a.empty() && ea && *ea == 0, nb = !b.empty() && eb && *eb == 0;
    if (na && nb) return std::fabs(x - y) <= 0.001;
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

// The preset whose every member equals the current value (read(section, key) -> current ini text), else kCustom.
template <class Read>
int Match(Read&& read) {
    for (int level = 0; level < kCount; ++level) {
        bool all = true;
        for (auto& m : kMembers)
            if (!SameValue(read(m.section, m.key), m.values[level])) {
                all = false;
                break;
            }
        if (all) return level;
    }
    return kCustom;
}

}  // namespace presets
