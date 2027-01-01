#pragma once
// New Game Plus again after an NG+ run (src/fixes/ngplus.cpp): when to answer "not NG+" to the end-game handler, and
// how to read the save header the NG+ save writes. Pure, unit tested.
//
// The end-game handler (ui_hud/endcreditshandler, opened by the epilogue's "Show New Game Plus Prompt" module) offers
// New Game Plus only when Game.isNewGamePlus() is false. The game's own NG+ save (Save.saveNewGamePlus, writer
// 0x1402C3C08) handles a save that is already NG+ (it sets the header's +0x12 flag and counts the run), so answering
// "no" there is all it takes.
#include <cstddef>
#include <cstdint>

namespace ngpluslogic {
inline constexpr const char* kEndGameWindow = "ui_hud/endcreditshandler";

inline bool EqualNoCase(const char* a, const char* b) {
    if (!a || !b) return false;
    for (; *a && *b; ++a, ++b) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = static_cast<char>(y - 'A' + 'a');
        if (x != y) return false;
    }
    return *a == *b;
}

inline bool IsEndGameWindow(const char* activeWindow) { return EqualNoCase(activeWindow, kEndGameWindow); }

// What Game.isNewGamePlus() returns. Only the end-game handler (the active window) is told "no" on an NG+ save;
// everything else (enemy scaling, the title, other scripts) sees the real value.
inline bool Answer(bool enabled, bool realNgp, const char* activeWindow) {
    return realNgp && !(enabled && IsEndGameWindow(activeWindow));
}

// The save header (dssaveN.dsav; writer 0x1403C6978): "DSAV", u8 byte order, u32 version, then u8 6, the difficulty
// (0-3, 4 = Nightmare), NG+ (+0x11), NG+ from an NG+ or Nightmare run (+0x12), played since the NG+ start (+0x13:
// 0 right after the NG+ save, 1 after any other save), u8 0; Death's level at 0x23.
struct Header {
    bool ok = false;
    int difficulty = -1;
    bool ngp = false, ngpAgain = false, played = false;
    int level = 0;
};
inline Header ParseHeader(const uint8_t* d, size_t n) {
    Header h;
    if (!d || n < 0x27 || d[0] != 'D' || d[1] != 'S' || d[2] != 'A' || d[3] != 'V' || d[4] != 0 || d[9] != 6)
        return h;
    h.ok = true;
    h.difficulty = d[10];
    h.ngp = d[11] != 0;
    h.ngpAgain = d[12] != 0;
    h.played = d[13] != 0;
    h.level = static_cast<int>(d[0x23] | (d[0x24] << 8) | (d[0x25] << 16) | (static_cast<uint32_t>(d[0x26]) << 24));
    return h;
}

// A save the game wrote with saveNewGamePlus: an NG+ start that hasn't been played yet (the title offers
// Continue Game+ and the NG+ difficulty choice on it).
inline bool FreshNgpStart(const Header& h) { return h.ok && h.ngp && !h.played; }

// Harder runs: the first and second run are the game's own; from the third on, enemies get more health and damage each run, up to
// the seventh. Levels and items stay the game's own, XP and gilt go up a little too.
inline constexpr int kFirstHarderRun = 3, kLastHarderRun = 7;
// `finished` = the runs finished before this one, as the game counts them.
inline int Step(bool ngp, int finished) {
    if (!ngp || finished < 0) return 0;
    if (finished >= kLastHarderRun) finished = kLastHarderRun - 1;
    const int step = finished + 1 - kFirstHarderRun + 1;
    return step > 0 ? step : 0;
}
inline float Health(int step) { return 1.f + 0.25f * static_cast<float>(step); }
inline float Damage(int step) { return 1.f + 0.15f * static_cast<float>(step); }
inline float Reward(int step) { return 1.f + 0.10f * static_cast<float>(step); }
}  // namespace ngpluslogic
