#pragma once
// The summary at the end of a run (fixes/runsummary.cpp): where the game keeps a run's numbers and how they are written. Pure,
// unit tested.
//
// The game's PlayerStatTracker (player data +0x50, saved with the game) counts them itself; the names are those of its property
// table (0x1406C1E50 and after). A New Game Plus save clears them (0x1406C6CE4) except the kills of all runs, the deaths of all
// runs and the number of finished runs, so the numbers here are those of the run just finished.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace runsummarylogic {
inline constexpr int kTracker = 0x50;  // player data -> PlayerStatTracker
inline constexpr size_t kTrackerBytes = 0xA0;
inline constexpr int kFinished = 0x7C;  // TotalCompletions

struct Run {
    int kills = 0, multiKill = 0, deaths = 0, combo = 0, chests = 0, seconds = 0;
    int finished = 0;  // runs finished before this one
};

// A copy of the tracker's first kTrackerBytes.
inline Run Read(const uint8_t* d) {
    auto at = [d](int offset) {
        int32_t v;
        std::memcpy(&v, d + offset, sizeof v);
        return v < 0 ? 0 : static_cast<int>(v);
    };
    Run r;
    r.kills = at(0x14) + at(0x20);  // riding + on foot: every kill is one of the two. NumberOfKills (+0x10) counts all runs
    r.multiKill = at(0x34);         // MostNumberOfKillsInSingleAttack
    r.deaths = at(0x38);            // NumberOfDeaths
    r.finished = at(kFinished);
    r.seconds = at(0x88);           // TotalGameTime, one a second
    r.combo = at(0x90);             // HighestComboCount
    r.chests = at(0x9C);            // NumberOfChestsOpened
    return r;
}

inline std::string Number(int n) {  // 12345 -> "12,345"
    std::string s = std::to_string(n);
    for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3) s.insert(static_cast<size_t>(i), ",");
    return s;
}

inline std::string Duration(int seconds) {
    char b[48];
    std::snprintf(b, sizeof b, "%d h %02d min", seconds / 3600, seconds / 60 % 60);
    return b;
}

inline std::string Title(const Run& r) {
    return r.finished > 0 ? "Run " + std::to_string(r.finished + 1) + " complete" : "Run complete";
}

inline std::vector<std::pair<std::string, std::string>> Rows(const Run& r) {
    return {{"Time", Duration(r.seconds)},
            {"Deaths", Number(r.deaths)},
            {"Kills", Number(r.kills)},
            {"Best combo", Number(r.combo)},
            {"Most kills with one attack", Number(r.multiKill)},
            {"Chests opened", Number(r.chests)}};
}
}  // namespace runsummarylogic
