#pragma once
// Decisions of the boss name display (src/fixes/enemyinfo.cpp), kept pure for the unit tests.
//
// The game shows no name for a boss anywhere (its health bar has none, its lock-on reticle no text). Regular enemies
// keep the game's own display (name and level on the lock-on reticle, while locked on); DS2Fix doesn't touch it.
// [HUD] BossName  Game: as the game (no boss name).
//                 Top: the name of the boss whose health bar is on screen, at the top centre of the screen, in the
//                 lock-on reticle's name style.
#include <cwchar>

namespace enemyinfo {

enum class NameMode { Game, Top };
inline constexpr const wchar_t* kNameChoices[] = {L"Game", L"Top"};

inline bool SameText(const wchar_t* a, const wchar_t* b) {
    if (!a || !b) return false;
    for (; *a && *b; ++a, ++b) {
        wchar_t x = *a >= L'A' && *a <= L'Z' ? *a + 32 : *a, y = *b >= L'A' && *b <= L'Z' ? *b + 32 : *b;
        if (x != y) return false;
    }
    return *a == *b;
}
// Unknown text = Game (the game's own behaviour).
inline NameMode ParseName(const wchar_t* s) { return SameText(s, L"Top") ? NameMode::Top : NameMode::Game; }

// The lock-on reticle's name text (reticule_focus.swf txtName, DefineEditText 15): font $MenuFontMedium, 30 px,
// #FF0000, centred, no filters, the name as the game has it. In the reticle movie mcCharInfo is scaled 2x and the
// movie is drawn small: "The Swarm" covers about 92 HUD stage units on screen (run28 screenshot, 2560x1440), which is
// $MenuFontMedium at about 21 in the HUD movie (1280 x 720 stage).
inline constexpr const char* kReticleFont = "$MenuFontMedium";
inline constexpr double kReticleNameColor = 0xFF0000;
inline constexpr double kNameSize = 21;

// Locked on: a lock-on reticle is on screen (visible, not faded out); it can keep a target while hidden.
inline bool ReticleOn(bool visible, float opacity) { return visible && opacity > 0.01f; }

// The boss name is on screen: Top, plain gameplay (no menu, dialogue, cutscene, loading), HUD not hidden (DS2Fix's
// HideAll / toggle key), a registered boss that is alive and has a name, and its health bar on screen (the bar is what
// says "this is the boss fight"; Hide boss health hides the name too).
inline bool ShowLabel(NameMode n, bool inGameplay, bool hudHidden, bool haveBoss, bool bossBarShown) {
    return n == NameMode::Top && inGameplay && !hudHidden && haveBoss && bossBarShown;
}

// Where the label goes (HUD stage units, 1280 x 720, y down): at the top (topY) unless the boss bar is up there (it
// is with a HUD layout that has the bars at the top, e.g. bottom HUD corners): then right under the bar.
inline constexpr double kLabelTop = 10, kLabelHeight = 30, kLabelGap = 4;
inline double LabelY(bool haveBar, double barTop, double barBottom, double topY = kLabelTop,
                     double height = kLabelHeight, double gap = kLabelGap) {
    if (!haveBar || barTop >= topY + height + gap || barBottom <= topY - gap) return topY;
    return barBottom + gap;
}

// Glyph check of the label's font: textWidth of "MMMMMMMM" (wide) against "iiiiiiii" (narrow) in that font. A font the
// movie has draws M about 3 times as wide as i; one it doesn't have draws the same box for both (ratio about 1).
inline bool GlyphsDrawn(double widthWide, double widthNarrow) {
    return widthNarrow > 0 && widthWide >= 1.5 * widthNarrow;
}

}  // namespace enemyinfo
