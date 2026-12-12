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
