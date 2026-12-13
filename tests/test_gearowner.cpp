#include <doctest/doctest.h>

#include "gearownerlogic.h"

using gearowner::Watch;

namespace {
int a, b;  // two objects: the old player and a new one
const void* const kOld = &a;
const void* const kNew = &b;
}  // namespace

TEST_CASE("gear owner: kept while it has a player") {
    Watch w;
    const void* owner = kOld;
    CHECK(w.NeedsPlayer(owner, false));
    CHECK_FALSE(w.Frame(owner, false, kOld));
    CHECK(owner == kOld);
    // Soul Splitter: the player is another soul for a moment; the owner stays.
    CHECK_FALSE(w.Frame(owner, false, kNew));
    CHECK(owner == kOld);
}

TEST_CASE("gear owner: dropped when the player is gone (end credits back to the title)") {
    Watch w;
    const void* owner = kOld;
    CHECK(w.Frame(owner, false, nullptr));
    CHECK(owner == nullptr);
    CHECK_FALSE(w.NeedsPlayer(owner, false));  // nothing left to check, the game isn't asked
    CHECK_FALSE(w.Frame(owner, false, nullptr));
}

TEST_CASE("gear owner: put aside during a load, taken back if the player survived it") {
    Watch w;
    const void* owner = kOld;
    CHECK_FALSE(w.NeedsPlayer(owner, true));
    CHECK_FALSE(w.Frame(owner, true, nullptr));
    CHECK(owner == nullptr);
    CHECK(w.NeedsPlayer(owner, false));
    CHECK_FALSE(w.Frame(owner, false, kOld));
    CHECK(owner == kOld);
}

TEST_CASE("gear owner: after a load with a new player the old one is dropped") {
    Watch w;
    const void* owner = kOld;
    w.Frame(owner, true, nullptr);
    CHECK(w.Frame(owner, false, kNew));
    CHECK(owner == nullptr);
    CHECK_FALSE(w.NeedsPlayer(owner, false));
}

TEST_CASE("gear owner: after a load with no player yet, dropped") {
    Watch w;
    const void* owner = kOld;
    w.Frame(owner, true, nullptr);
    CHECK(w.Frame(owner, false, nullptr));
    CHECK(owner == nullptr);
}

TEST_CASE("gear owner: one handed during the load is checked like the parked one") {
    Watch w;
    const void* owner = kOld;
    w.Frame(owner, true, nullptr);
    owner = kNew;  // the game's getActiveGear during the load
    w.Frame(owner, true, nullptr);
    CHECK(owner == nullptr);
    CHECK_FALSE(w.Frame(owner, false, kNew));
    CHECK(owner == kNew);
}

TEST_CASE("gear owner: one handed right after the load wins over the parked one") {
    Watch w;
    const void* owner = kOld;
    w.Frame(owner, true, nullptr);
    owner = kNew;  // the game's getActiveGear in the first frame after the load
    CHECK_FALSE(w.Frame(owner, false, kNew));
    CHECK(owner == kNew);
    CHECK_FALSE(w.Frame(owner, false, kNew));  // nothing parked any more
    CHECK(owner == kNew);
}

TEST_CASE("gearowner: an owner being taken apart is not read") {
    using gearowner::ComponentsIntact;
    CHECK(ComponentsIntact(0, false));    // no components: nothing to read
    CHECK(ComponentsIntact(12, true));    // a live body
    CHECK_FALSE(ComponentsIntact(12, false));  // seen in game: count kept, list gone (getComponent read address 0)
    CHECK(ComponentsIntact(-1, false));
    CHECK_FALSE(ComponentsIntact(1065353216, true));  // seen in game: list / count overwritten with 1.0f floats
    CHECK(ComponentsIntact(gearowner::kMaxComponents, true));
    CHECK_FALSE(gearowner::CountPlausible(gearowner::kMaxComponents + 1));
}

TEST_CASE("gearowner: a readable range is reused for half a second, then looked up again") {
    gearowner::LookupCache c;
    const uintptr_t owner = 0x122d50c0;
    CHECK_FALSE(c.Hit(owner, 12, 10.0));  // nothing known yet
    c.Store(owner, 12, 10.0);
    CHECK(c.Hit(owner, 12, 10.0));
    CHECK(c.Hit(owner, 12, 10.49));
    CHECK(c.Hit(owner + 4, 8, 10.2));          // inside the range
    CHECK_FALSE(c.Hit(owner + 4, 12, 10.2));   // runs past it
    CHECK_FALSE(c.Hit(owner - 8, 12, 10.2));   // starts before it
    CHECK_FALSE(c.Hit(owner, 12, 10.5));       // too old: looked up again
    CHECK_FALSE(c.Hit(owner, 12, 9.0));        // clock before the look-up (never trusted)
    c.Store(owner, 12, 10.5);                  // refreshed in place
    CHECK(c.Hit(owner, 12, 10.9));
}

TEST_CASE("gearowner: the look-up cache keeps the owner, its fields and the list apart") {
    gearowner::LookupCache c;
    c.Store(0x1000, 12, 1.0);
    c.Store(0x1040, 12, 1.0);
    c.Store(0x9000, 56, 1.0);
    CHECK(c.Hit(0x1000, 12, 1.1));
    CHECK(c.Hit(0x1040, 12, 1.1));
    CHECK(c.Hit(0x9000, 56, 1.1));
    CHECK_FALSE(c.Hit(0x9000, 64, 1.1));  // a longer list (more components) is looked up
    c.Store(0x9000, 64, 1.2);
    c.Store(0xA000, 8, 1.2);              // a fifth range pushes out the oldest slot
    CHECK_FALSE(c.Hit(0x1000, 12, 1.3));
    CHECK(c.Hit(0x9000, 64, 1.3));
    CHECK(c.Hit(0xA000, 8, 1.3));
}
