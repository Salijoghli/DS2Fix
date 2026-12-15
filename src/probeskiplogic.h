#pragma once
// Draw listeners that find "their" Scaleform movie by reading a variable path on every movie drawn (subtitles,
// dialogexit): a path that isn't there costs ~5 us per read (GetVariable's miss), and 6 movies are drawn per gameplay
// frame (CPU probe parts profile, 2026-12-15: 0.03 ms per frame each for the two listeners). A movie root that has
// missed on every draw for a whole second (kSettle draws in a row) is read again only every kEvery-th draw. A root not
// drawn for more than kGap frames starts over (a movie freed and another made at the same address), and a hit resets
// it, so a movie that is new, or that gets the variable, is seen at once or within kEvery draws. Pure, unit tested.
#include <cstdint>

namespace probeskip {

struct MissCache {
    static constexpr int kSlots = 16;
    static constexpr uint32_t kSettle = 60, kEvery = 16;
    static constexpr uint64_t kGap = 2;
    struct Entry {
        const void* root = nullptr;
        uint64_t frame = 0;   // last draw seen
        uint32_t misses = 0;  // misses in a row
        uint32_t draws = 0;   // draws since it settled
    };
    Entry e[kSlots];

    // Before the read, at each draw of `root` in frame `frame`: false = skip the read (known miss, not its turn).
    bool Probe(const void* root, uint64_t frame) {
        Entry* slot = &e[0];
        for (Entry& x : e) {
            if (x.root == root) {
                slot = &x;
                break;
            }
            if (x.frame < slot->frame) slot = &x;
        }
        if (slot->root != root || frame - slot->frame > kGap || frame < slot->frame) *slot = Entry{root, frame, 0, 0};
        slot->frame = frame;
        if (slot->misses < kSettle) return true;
        return ++slot->draws % kEvery == 0;
    }
    // The read's result (only after Probe said true).
    void Result(const void* root, bool hit) {
        for (Entry& x : e)
            if (x.root == root) {
                if (hit) x.misses = 0, x.draws = 0;
                else if (x.misses < kSettle) ++x.misses;
                return;
            }
    }
};
}  // namespace probeskip
