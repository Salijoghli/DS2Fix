#pragma once
// Decisions of the boss name / level display (src/fixes/enemyinfo.cpp), kept pure for the unit tests.
//
// The game shows no name for a boss anywhere (its health bar has none, its lock-on reticle no text). Regular enemies
// keep the game's own display (name and level on the lock-on reticle, while locked on); DS2Fix doesn't touch it.
// [HUD] BossName  Game: as the game (no boss name).
//                 Top: the name of the boss whose health bar is on screen, at the top centre of the screen.
// [HUD] BossLevel Game: the level after the name only while locked on to the boss.
//                 Looking: also while the camera looks at the boss (it's near the middle of the screen).
//                 Never: no level.
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <string>

namespace enemyinfo {

enum class NameMode { Game, Top };
enum class LevelMode { Game, Looking, Never };
inline constexpr const wchar_t* kNameChoices[] = {L"Game", L"Top"};
inline constexpr const wchar_t* kLevelChoices[] = {L"Game", L"Looking", L"Never"};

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
inline LevelMode ParseLevel(const wchar_t* s) {
    if (SameText(s, L"Looking")) return LevelMode::Looking;
    if (SameText(s, L"Never")) return LevelMode::Never;
    return LevelMode::Game;
}

// "Looking at it": the boss is within this many degrees of the middle of the screen (the camera's forward axis).
inline constexpr float kDefaultLookDegrees = 10.f;
inline constexpr float kMinLookDegrees = 2.f, kMaxLookDegrees = 45.f;

// Angle in degrees between the camera's forward axis and the line from the camera to p. 180 when degenerate.
inline float AngleFromView(const float cam[3], const float fwd[3], const float p[3]) {
    float d[3] = {p[0] - cam[0], p[1] - cam[1], p[2] - cam[2]};
    float ld = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float lf = std::sqrt(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    if (!(ld > 1e-3f) || !(lf > 1e-6f)) return 180.f;
    float c = (d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2]) / (ld * lf);
    c = c > 1.f ? 1.f : c < -1.f ? -1.f : c;
    return std::acos(c) * 57.29578f;
}
inline bool Looking(float angleDeg, float maxDeg) { return angleDeg <= maxDeg; }

// Camera position and forward axis from the camera's 4x4 world matrix. The game's: rows right, up, back, position
// (row vectors, Z up), so forward = -row 2 and the position is row 3 (m[12..14]; m[3], m[7], m[11] are 0). If the
// translation is in the last column instead (m[3], m[7], m[11] set, m[12..14] 0) the matrix is read transposed.
// False when the back axis isn't a unit vector (e.g. a zero matrix).
inline bool CameraFromMatrix(const float m[16], float pos[3], float fwd[3]) {
    auto unit = [](float x, float y, float z) {
        float l = x * x + y * y + z * z;
        return l > 0.81f && l < 1.21f;
    };
    auto zero = [](float x, float y, float z) { return std::fabs(x) + std::fabs(y) + std::fabs(z) < 1e-3f; };
    bool columns = zero(m[12], m[13], m[14]) && !zero(m[3], m[7], m[11]);
    if (!columns && unit(m[8], m[9], m[10])) {
        pos[0] = m[12], pos[1] = m[13], pos[2] = m[14];
        fwd[0] = -m[8], fwd[1] = -m[9], fwd[2] = -m[10];
        return true;
    }
    if (columns && unit(m[2], m[6], m[10])) {
        pos[0] = m[3], pos[1] = m[7], pos[2] = m[11];
        fwd[0] = -m[2], fwd[1] = -m[6], fwd[2] = -m[10];
        return true;
    }
    return false;
}

// Locked on: a lock-on reticle is on screen (visible, not faded out); the boss's reticle holds no target of its own.
inline bool ReticleOn(bool visible, float opacity) { return visible && opacity > 0.01f; }

// The level after the boss's name.
inline bool ShowLevel(LevelMode m, bool locked, bool looking) {
    switch (m) {
        case LevelMode::Game: return locked;
        case LevelMode::Looking: return locked || looking;
        case LevelMode::Never: return false;
    }
    return false;
}

// The boss name is on screen: Top, plain gameplay (no menu, dialogue, cutscene, loading), HUD not hidden (DS2Fix's
// HideAll / toggle key), a registered boss that is alive and has a name, and its health bar on screen (the bar is what
// says "this is the boss fight"; Hide boss health hides the name too).
inline bool ShowLabel(NameMode n, bool inGameplay, bool hudHidden, bool haveBoss, bool bossBarShown) {
    return n == NameMode::Top && inGameplay && !hudHidden && haveBoss && bossBarShown;
}

// Where the label goes (HUD stage units, 1280 x 720, y down): at the top (topY) unless the boss bar is up there (it
// is with a HUD layout that has the bars at the top, e.g. bottom HUD corners): then right under the bar.
inline constexpr double kLabelTop = 10, kLabelHeight = 36, kLabelGap = 4;
inline double LabelY(bool haveBar, double barTop, double barBottom, double topY = kLabelTop,
                     double height = kLabelHeight, double gap = kLabelGap) {
    if (!haveBar || barTop >= topY + height + gap || barBottom <= topY - gap) return topY;
    return barBottom + gap;
}

// What the label says: "Name" or "Name  Lv 12" (no level when it isn't known, < 1).
inline std::string LabelText(const std::string& name, int level, bool showLevel) {
    if (showLevel && level > 0) return name + "  Lv " + std::to_string(level);
    return name;
}

// Glyph check of the label's font: textWidth of "MMMMMMMM" (wide) against "iiiiiiii" (narrow) in that font. A font the
// movie has draws M about 3 times as wide as i; one it doesn't have draws the same box for both (ratio about 1).
inline bool GlyphsDrawn(double widthWide, double widthNarrow) {
    return widthNarrow > 0 && widthWide >= 1.5 * widthNarrow;
}

}  // namespace enemyinfo
