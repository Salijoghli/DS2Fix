#pragma once
// HUD parts (fixes/hud.cpp, the [HUD] rows in settings.cpp): one setting per part, Auto / Always / Hidden, read from
// the older Hide* / AlwaysShow* keys while the new key is missing; and which hudcanvas clips DS2Fix keeps hidden.
// Pure logic, unit tested (tests/test_hudhide.cpp).
//
// The whole-HUD hide (HideAll / toggle key, and the game's own cutscene hide) is the UIManager hide-UI flag. The
// FlashMovieRoot controls (boss bar, potion slots, wrath quick menu, ...) set their clip's _visible = !flag only when the
// flag changes, and the clips next to the gear icon (ammo pips, overheat meter, Soul Splitter prompt) belong to no
// control at all. So the movie's own code brought them back while the flag was on: the boss bar's fade-in sets
// _root.bosshealth._visible = true, and a gear change shows the pips again. These clips are kept hidden every HUD
// update while one of their reasons holds.
#include <cwchar>
#include <string>

namespace hudhide {
// ---- the part settings ----
enum Mode { kAuto, kAlways, kHidden };
constexpr const wchar_t* kModeNames[] = {L"Auto", L"Always", L"Hidden"};

enum Part {
    kHealthBars, kPotions, kGilt, kGearIcon, kMinimap, kButtonPrompts, kBossHealth, kComboCounter, kReticle,
    kSplitterPrompt, kWrathMenu, kPartCount
};
struct PartDef {
    const wchar_t* key;       // [HUD] key
    bool canAlways;           // Always offered (the parts the game fades out on a timer)
    const wchar_t* oldHide;   // older key: Hide<part> = 1 (nullptr: none)
    const wchar_t* oldAlways; // older key: AlwaysShow<part> = 1 (nullptr: none)
    Mode def = kAuto;         // the default (no key, no older key)
};
constexpr PartDef kParts[kPartCount] = {
    {L"HealthBars", true, nullptr, L"AlwaysShowHealth"},
    {L"Potions", true, nullptr, L"AlwaysShowPotions"},
    {L"Gilt", true, L"HideSouls", L"AlwaysShowGilt"},
    {L"GearIcon", false, nullptr, nullptr},
    {L"Minimap", false, L"HideMinimap", nullptr},
    {L"ButtonPrompts", false, L"HideButtonPrompts", nullptr},
    {L"BossHealth", false, L"HideBossHealth", nullptr},
    {L"ComboCounter", false, L"HideComboCounter", nullptr},
    {L"Reticle", false, L"HideReticle", nullptr},
    {L"SplitterPrompt", false, L"HideSplitterPrompt", nullptr},  // Auto since 0.7.1: new players see the hint
    {L"WrathMenu", false, nullptr, nullptr, kHidden},
};

// The part with this [HUD] key, or -1.
inline int PartIndex(const wchar_t* key) {
    for (int i = 0; i < kPartCount; ++i)
        if (key && _wcsicmp(kParts[i].key, key) == 0) return i;
    return -1;
}

// An ini value: Auto / Always / Hidden (any case); Always only where offered. -1 = not one of them.
inline int ParseMode(const std::wstring& v, bool canAlways) {
    for (int m = 0; m < 3; ++m)
        if (_wcsicmp(v.c_str(), kModeNames[m]) == 0) return m == kAlways && !canAlways ? -1 : m;
    return -1;
}

// An older bool value as config::GetBool reads it (1/0, true/false, on/off, yes/no); anything else is off.
inline bool OldOn(const std::wstring& v) {
    return v == L"1" || _wcsicmp(v.c_str(), L"true") == 0 || _wcsicmp(v.c_str(), L"on") == 0 || _wcsicmp(v.c_str(), L"yes") == 0;
}

// The part's mode from the ini text of its key and of its older keys ("" = missing): the new key when it holds a valid
// value; otherwise the older keys (Hidden wins over Always; an older key set to off = Auto); otherwise the part's default.
inline Mode ResolveMode(const PartDef& p, const std::wstring& value, const std::wstring& oldHide, const std::wstring& oldAlways) {
    if (int m = ParseMode(value, p.canAlways); m >= 0) return static_cast<Mode>(m);
    if (p.oldHide && OldOn(oldHide)) return kHidden;
    if (p.oldAlways && p.canAlways && OldOn(oldAlways)) return kAlways;
    if ((p.oldHide && !oldHide.empty()) || (p.oldAlways && p.canAlways && !oldAlways.empty())) return kAuto;
    return p.def;
}

// ---- which clips are hidden this frame ----
struct State {
    bool hudHidden = false;     // the hide-UI flag is on (HideAll, the toggle key, the camera editor or a cutscene)
    bool hideGearIcon = false;  // GearIcon = Hidden
    bool hideSplitter = false;  // SplitterPrompt = Hidden
    bool hideBoss = false;      // BossHealth = Hidden
    bool hideWrath = false;     // WrathMenu = Hidden
    bool hidePotions = false;   // Potions = Hidden
    bool hideHealth = false;    // HealthBars = Hidden
    bool splitterInIcon = false;  // the gear icon shows Soul Splitter (not aiming): Redemption's pips / heat hidden
};

// Ammo pips and the overheat meter, forced hidden every update (whatever shows them).
inline bool ForceGearFollowers(const State& s) { return s.hudHidden || s.hideGearIcon || s.splitterInIcon; }
// ... and hidden at all. The Soul Splitter case is forced too since Redemption is the gear under it (2026-12-20): the
// game plays the pips' fade-on after a load and a gear change.
inline bool HideGearFollowers(const State& s) { return ForceGearFollowers(s); }
// The Soul Splitter prompt sits under the gear icon: hidden with it.
inline bool HideSplitterPrompt(const State& s) { return s.hudHidden || s.hideGearIcon || s.hideSplitter; }
inline bool HideBossBar(const State& s) { return s.hudHidden || s.hideBoss; }
inline bool HideWrathMenu(const State& s) { return s.hudHidden || s.hideWrath; }
inline bool HidePotions(const State& s) { return s.hudHidden || s.hidePotions; }
// The health movie (own SWF): the hide-UI flag already keeps its control from drawing; only the setting forces it.
inline bool HideHealth(const State& s) { return s.hideHealth; }

// _visible to give a faded clip back (boss bar, potion slots) when it stops being forced: shown unless the movie's
// state for it is INVISIBLE (DSConst 0: not up, or faded out), and not while the hide-UI flag is still on.
inline bool FadedVisibleAfter(const State& s, int currentState) { return !s.hudHidden && currentState != 0; }
// The wrath menu shows and hides with its timeline ("on" / "off"); its _visible is normally on.
inline bool WrathMenuVisibleAfter(const State& s) { return !s.hudHidden; }
}  // namespace hudhide
