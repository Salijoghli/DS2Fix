// Sanity checks on the patch table that don't need the game exe (those are in tools/patchcheck).
#include <doctest/doctest.h>

#include <set>
#include <string>

#include "patches.h"
#include "pattern.h"

TEST_CASE("every patch spec is well formed") {
    std::set<std::string> names;
    std::set<uint32_t> rvas;
    for (auto& p : patches::kAll) {
        CAPTURE(p.name);
        auto pat = pattern::Parse(p.pattern);
        REQUIRE(pat);
        CHECK(pat->size() >= 8);  // short patterns are likely to become ambiguous
        CHECK(p.hookOffset >= 0);
        CHECK(p.hookOffset < static_cast<int>(pat->size()));
        CHECK(p.expectedRva > 0x1000);
        CHECK(p.skipOffset >= 0);
        CHECK(names.insert(p.name).second);     // unique names
        CHECK(rvas.insert(p.expectedRva).second);  // no two hooks on the same instruction
    }
}

TEST_CASE("hooks are at least 5 bytes apart") {
    // A mid hook writes a 5-byte jump; overlapping hooks would corrupt each other.
    for (auto& a : patches::kAll)
        for (auto& b : patches::kAll) {
            if (&a == &b) continue;
            CAPTURE(a.name);
            CAPTURE(b.name);
            uint32_t lo = a.expectedRva < b.expectedRva ? a.expectedRva : b.expectedRva;
            uint32_t hi = a.expectedRva < b.expectedRva ? b.expectedRva : a.expectedRva;
            CHECK(hi - lo >= 5);
        }
}
