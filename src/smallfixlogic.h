#pragma once
// The decisions of a few small always-on fixes, pulled out of their hooks so the regression suite can test them
// offline (tests/test_smallfixes.cpp, docs/regression.md). Pure logic; the fixes call these with what they read.
#include <cstdint>
#include <string_view>

namespace smallfix {

// ---- many-core CPUs (fixes/workers.cpp, known bug #72): the job system sees at most this many processors ----
constexpr uint32_t kMaxProcessors = 8;
// cap: the measurement probe's lower cap (DS2Fix_workerstest, 2..8); anything else means the normal cap.
inline uint32_t CappedProcessors(uint32_t n, uint32_t cap = kMaxProcessors) {
    if (cap < 2 || cap > kMaxProcessors) cap = kMaxProcessors;
    return n <= cap ? n : cap;
}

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

// ---- Actor light released twice (fixes/actorlight.cpp): the exit crash at Darksiders2.exe+0x524B1F ----
// The game's "remove the actor's omni light" releases the light twice (two decrements of its reference count) though
// the actor holds one reference: the first frees the light, the second writes into the freed memory. DS2Fix skips
// the first one when the count it reads is a live one (the actor's reference, maybe others), so the second release,
// which also clears the actor's pointer, is the only one. A count that is no live count (0 or less, the game's
// 0xDEADDEAD "destroyed" mark, garbage) is left to the game.
constexpr int32_t kMaxLiveRefs = 0x100000;
inline bool SkipFirstLightRelease(bool haveLight, int32_t refs) { return haveLight && refs >= 1 && refs < kMaxLiveRefs; }

// ---- Soul Splitter split: Death's data stored after the split, not inside it (fixes/splitstore.cpp) ----
// Each split builds two souls; binding each soul to the world calls the body's "store player data", which a soul
// forwards to Death: Death's Inventory, QuestComponent and GiftComponent are deep-copied into the game's player record
// (~8 ms each time). The game stores the same, unchanged Death again right after the split in the same frame (a third
// store, through the record's own vtable), and only the save writer and the map-load paths read the copies. So:
//   deferAll (what fixes/splitstore.cpp uses): no store inside the split; if no store of the game's came by the frame
//     after the split, one catch-up store runs then.
//   once (the earlier mode, kept for the tests): the first store inside the split runs, further ones of the same body are skipped.
// Every skipped store's one side effect that is not a copy, gilt of pickups still flying to Death added to the player's
// gilt (0x1404A1D95), is replayed when the store is skipped; the catch-up store's own add is held back (it was
// replayed already), so gilt changes exactly as in the game.
struct SplitStoreDefer {
    int depth = 0;                  // inside the game's splitApart (nested calls counted)
    const void* stored = nullptr;   // once: the body whose data was stored in this split
    const void* pending = nullptr;  // deferAll: the body to store after the split (nullptr: nothing owed)
    uint64_t leftFrame = 0;         // frame the split ended in
    void Enter() {
        if (depth++ == 0) stored = nullptr;
    }
    void Leave(uint64_t frame) {
        if (depth > 0 && --depth == 0) {
            stored = nullptr;
            leftFrame = frame;
        }
    }
    // A store of `body` is about to run. true: skip it (the caller replays its gilt add).
    bool Skip(const void* body, bool deferAll, bool once) {
        if (!body) return false;
        if (depth == 0) return false;
        if (deferAll) {
            pending = body;
            return true;
        }
        if (once && stored == body) return true;
        stored = body;
        return false;
    }
    // Any store of the game's ran (a store body executed outside a split, ours included): nothing owed any more.
    void StoreRan() {
        if (depth == 0) pending = nullptr;
    }
    // The body to store now (once per split), or nullptr: from the frame after the split, if no store came meanwhile.
    const void* CatchUp(uint64_t frame) {
        if (depth != 0 || !pending || frame <= leftFrame) return nullptr;
        const void* b = pending;
        pending = nullptr;
        return b;
    }
};

// The gilt a store adds for pickups in flight (0x1404A1A9D..0x1404A1ADD): each pickup's value (float, truncated) summed
// per category (+0x108); category 0 is gilt. Other categories go to health / wrath, which the store only copies.
inline int32_t FlyingGilt(const int32_t* categories, const float* values, int count) {
    int32_t sum = 0;
    for (int i = 0; i < count; ++i)
        if (categories[i] == 0) sum += static_cast<int32_t>(values[i]);
    return sum;
}

// The size (both sides) of the game's own square pictures: Death in the inventory and the two portal views. The game
// takes the largest power of two up to 2048 that isn't higher than the screen (0x1401193C0), once, at its start: after a
// live change to a lower resolution they didn't fit the screen's depth buffer any more and nothing was drawn.
inline int PictureSize(int screenH) {
    int n = 2048;
    while (n > screenH && n > 1) n >>= 1;
    return n;
}
}  // namespace smallfix
