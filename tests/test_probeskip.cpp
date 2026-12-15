#include <doctest/doctest.h>

#include "probeskiplogic.h"

using probeskip::MissCache;

namespace {
int a, b;
// Draws `root` once a frame from `from` for `n` frames with result `hit`; how many reads were made.
int Run(MissCache& c, const void* root, uint64_t from, int n, bool hit) {
    int reads = 0;
    for (int i = 0; i < n; ++i)
        if (c.Probe(root, from + i)) {
            ++reads;
            c.Result(root, hit);
        }
    return reads;
}
}  // namespace

TEST_CASE("Probe skip: a root missing for a second is read only every 16th draw") {
    MissCache c;
    CHECK(Run(c, &a, 1, 60, false) == 60);  // every draw while it settles
    CHECK(Run(c, &a, 61, 160, false) == 10);
}

TEST_CASE("Probe skip: a hit is read every draw, and resets a settled root") {
    MissCache c;
    CHECK(Run(c, &b, 1, 200, true) == 200);
    Run(c, &a, 1, 100, false);
    // settled: the variable shows up; seen within 16 draws, then read every draw again
    int first = -1;
    for (int i = 0; i < 16 && first < 0; ++i)
        if (c.Probe(&a, 101 + i)) {
            c.Result(&a, true);
            first = i;
        }
    CHECK(first >= 0);
    CHECK(Run(c, &a, 200, 30, true) == 30);
}

TEST_CASE("Probe skip: a root not drawn for a few frames starts over (another movie at the same address)") {
    MissCache c;
    Run(c, &a, 1, 100, false);
    CHECK_FALSE(c.Probe(&a, 101));
    CHECK(c.Probe(&a, 110));  // gap: read at once
    c.Result(&a, true);
    CHECK(c.Probe(&a, 111));
}

TEST_CASE("Probe skip: with more roots than slots, a root that hits is still read on every draw") {
    MissCache c;
    int roots[20];
    int hitReads = 0;
    for (uint64_t f = 1; f <= 200; ++f)
        for (int i = 0; i < 20; ++i)
            if (c.Probe(&roots[i], f)) {
                if (i == 17) ++hitReads;
                c.Result(&roots[i], i == 17);
            }
    CHECK(hitReads == 200);
}
