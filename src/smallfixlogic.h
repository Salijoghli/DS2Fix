#pragma once
// The decisions of a few small always-on fixes, pulled out of their hooks so the regression suite can test them
// offline (tests/test_smallfixes.cpp, docs/regression.md). Pure logic; the fixes call these with what they read.
#include <cstdint>
#include <string_view>

namespace smallfix {

// ---- many-core CPUs (fixes/workers.cpp, known bug #72): the job system sees at most this many processors ----
constexpr uint32_t kMaxProcessors = 8;
inline uint32_t CappedProcessors(uint32_t n) { return n <= kMaxProcessors ? n : kMaxProcessors; }

// ---- BFA (fixes/achievements.cpp, #54): unlock "BFA" once every other achievement on Steam is unlocked ----
enum class Bfa { kWait, kDone, kUnlock };  // something left / BFA already unlocked (stop checking) / unlock it now
constexpr std::string_view kBfaName = "BFA";
// `entry(i, name, got)` reads achievement i (false: Steam didn't answer: wait). n outside 2..1000: wait.
template <class F>
Bfa BfaVerdict(uint32_t n, F&& entry) {
    if (n < 2 || n > 1000) return Bfa::kWait;
    bool found = false;
    for (uint32_t i = 0; i < n; ++i) {
        const char* name = nullptr;
        bool got = false;
        if (!entry(i, name, got) || !name || !*name) return Bfa::kWait;
        if (kBfaName == name) {
            if (got) return Bfa::kDone;
            found = true;
        } else if (!got) {
            return Bfa::kWait;
        }
    }
    return found ? Bfa::kUnlock : Bfa::kWait;
}

// ---- The Bloodless (fixes/bloodless.cpp, #46): which creature deaths get their kill sent to Death too ----
// Death's own kills and his horse's already reach him; a Bloodless (or any creature in the probe's test mode) killed
// by anything else (a summon, another enemy, nothing) is credited, only with the hook's expected register layout.
inline bool CreditToDeath(bool bloodless, bool testAll, bool havePlayer, bool attackerIsPlayer, bool attackerIsHorse,
                          bool shapeOk) {
    bool notDeath = havePlayer && !attackerIsPlayer && !attackerIsHorse;
    return (bloodless || testAll) && notDeath && shapeOk;
}

// ---- Stuck cutscene videos (fixes/introvideos.cpp, #64): a video that keeps answering BinkWait "wait" ----
constexpr double kVideoStuckSeconds = 2.5, kVideoCallGap = 0.5;
struct VideoWatch {
    const void* bink = nullptr;
    unsigned open = 0;
    double lastDue = 0;   // BinkWait last said a frame is due (or the video was paused / just opened)
    double lastCall = 0;  // a gap in the calls (game paused, alt-tab) restarts the count
    bool soundOff = false, reported = false;
};
enum class Video { kNone, kPlaysNow, kTurnSoundOff };  // nothing / log "plays now without its sound" / stuck
// Every BinkWait call: `wait` is its answer (non-zero = no frame due), `paused` the game paused this video.
inline Video VideoStep(VideoWatch& w, const void* bink, unsigned open, double now, bool wait, bool paused) {
    if (w.bink != bink || w.open != open) w = VideoWatch{bink, open, now, now};
    if (now - w.lastCall > kVideoCallGap) w.lastDue = now;
    w.lastCall = now;
    if (!wait || paused) {
        Video r = Video::kNone;
        if (!wait && w.soundOff && !w.reported) {
            w.reported = true;
            r = Video::kPlaysNow;
        }
        w.lastDue = now;
        return r;
    }
    if (w.soundOff || now - w.lastDue < kVideoStuckSeconds) return Video::kNone;
    w.soundOff = true;
    w.lastDue = now;
    return Video::kTurnSoundOff;
}

}  // namespace smallfix
