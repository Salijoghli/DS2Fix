#include <doctest/doctest.h>

#include "padcache.h"

using input::EmptySlotCache;

TEST_CASE("EmptySlotCache passes unknown and connected slots every call") {
    EmptySlotCache c;
    for (unsigned s = 0; s < 4; ++s) CHECK(c.ShouldCall(s, 1000));
    c.Record(0, false, 1000);
    for (uint64_t t = 1000; t < 1100; ++t) CHECK(c.ShouldCall(0, t));
    CHECK(c.ShouldCall(7, 1000));  // out-of-range slots are never cached
    CHECK_FALSE(c.Record(7, true, 1000));
    CHECK(c.ShouldCall(7, 1001));
}

TEST_CASE("EmptySlotCache answers an empty slot from the cache until the retry time") {
    EmptySlotCache c;
    CHECK(c.Record(1, true, 1000));         // newly empty
    CHECK_FALSE(c.Record(1, true, 1000));   // already known
    CHECK(c.Empty(1));
    CHECK_FALSE(c.ShouldCall(1, 1001));
    CHECK_FALSE(c.ShouldCall(1, 1000 + EmptySlotCache::kRetryMs - 1));
    CHECK(c.ShouldCall(1, 1000 + EmptySlotCache::kRetryMs));
    // A pad plugged in: the re-check succeeds and the slot passes through again.
    c.Record(1, false, 3000);
    CHECK_FALSE(c.Empty(1));
    CHECK(c.ShouldCall(1, 3001));
}

TEST_CASE("EmptySlotCache re-checks at most one empty slot per stagger interval") {
    EmptySlotCache c;
    for (unsigned s = 0; s < 4; ++s) c.Record(s, true, 0);
    // Simulate a 60 FPS game polling all four slots each frame for 10 s; count real calls per frame.
    int real = 0, maxPerFrame = 0;
    uint64_t lastRecheck = 0;
    bool first = true;
    for (uint64_t t = 0; t < 10000; t += 16) {
        int frame = 0;
        for (unsigned s = 0; s < 4; ++s)
            if (c.ShouldCall(s, t)) {
                ++frame;
                if (!first) CHECK(t - lastRecheck >= EmptySlotCache::kStaggerMs);
                first = false;
                lastRecheck = t;
                c.Record(s, true, t);
            }
        real += frame;
        if (frame > maxPerFrame) maxPerFrame = frame;
    }
    CHECK(maxPerFrame == 1);
    CHECK(real >= 4 * 3);   // every slot still re-checked roughly every 2 s
    CHECK(real <= 4 * 6);   // instead of 4 * 625 real calls
}

TEST_CASE("EmptySlotCache makes empty slots due after a device change, still staggered") {
    EmptySlotCache c;
    c.Record(0, false, 0);
    c.Record(2, true, 0);
    c.Record(3, true, 0);
    CHECK_FALSE(c.ShouldCall(2, 100));
    c.DevicesChanged();
    CHECK(c.ShouldCall(0, 101));         // connected slot unaffected
    CHECK(c.ShouldCall(2, 101));
    c.Record(2, false, 101);             // the new pad is there
    CHECK_FALSE(c.ShouldCall(3, 101));   // the other empty slot waits for its stagger turn
    CHECK(c.ShouldCall(3, 101 + EmptySlotCache::kStaggerMs));
}
