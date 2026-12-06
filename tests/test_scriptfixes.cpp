#include <doctest/doctest.h>

#include "scriptfixlogic.h"

using namespace scriptfix;

constexpr int kStuckSteps = static_cast<int>(scenestuck::kStuckAfter / 0.125);  // 0.125 s updates

namespace {
int a, b, c, d, owner, owner2;  // addresses stand in for game objects

gearswap::Snapshot Snap(const void* own, std::initializer_list<gearswap::Item> items, const void* active) {
    gearswap::Snapshot s;
    s.owner = own;
    for (const auto& it : items) s.items[s.n++] = it;
    s.active = active;
    return s;
}
}  // namespace

TEST_CASE("Gear swap: Lilith's Voidwalker -> Phasewalker is found") {
    auto before = Snap(&owner, {{&a, 0, true}, {&b, 3, true}}, &b);  // Redemption, Voidwalker (active)
    auto now = Snap(&owner, {{&a, 0, true}, {&c, 3, true}}, &b);     // Voidwalker gone, Phasewalker new
    auto s = gearswap::Detect(before, now);
    CHECK(s.found);
    CHECK(s.oldItem == &b);
    CHECK(s.newItem == &c);
    CHECK(s.slot == 3);
    CHECK(s.oldActive);
    CHECK(s.oldEquipped);
}

TEST_CASE("Gear swap: pickups, losses, other owners and other slots are no swap") {
    auto before = Snap(&owner, {{&a, 0, true}}, &a);
    CHECK_FALSE(gearswap::Detect(before, Snap(&owner, {{&a, 0, true}, {&b, 3, true}}, &a)).found);  // pickup
    CHECK_FALSE(gearswap::Detect(Snap(&owner, {{&a, 0, true}, {&b, 3, true}}, &a),
                                 Snap(&owner, {{&a, 0, true}}, &a)).found);                        // loss
    CHECK_FALSE(gearswap::Detect(before, Snap(&owner2, {{&b, 0, true}}, &b)).found);  // new player object (load)
    CHECK_FALSE(gearswap::Detect(Snap(nullptr, {}, nullptr), Snap(&owner, {{&b, 0, true}}, &b)).found);
    CHECK_FALSE(gearswap::Detect(Snap(&owner, {{&a, 1, true}}, &a), Snap(&owner, {{&b, 3, true}}, &a)).found);  // slots
    // two new candidates in the slot: ambiguous
    CHECK_FALSE(gearswap::Detect(Snap(&owner, {{&a, 3, true}}, &a),
                                 Snap(&owner, {{&b, 3, true}, {&c, 3, true}}, &a)).found);
    // an item without a radial slot leaving is no swap
    CHECK_FALSE(gearswap::Detect(Snap(&owner, {{&a, -1, true}}, &a), Snap(&owner, {{&b, -1, true}}, &a)).found);
}

TEST_CASE("Gear swap: what the refresh does") {
    auto before = Snap(&owner, {{&a, 0, true}, {&b, 3, true}}, &b);
    auto now = Snap(&owner, {{&a, 0, true}, {&c, 3, true}}, &b);
    auto s = gearswap::Detect(before, now);
    auto p = gearswap::Decide(s, now);
    CHECK(p.act);
    CHECK(p.unequipFirst);  // flagged equipped: unequip + equip, as a load
    CHECK(p.setActive);     // the active gear is the removed one
    // not equipped: equip only
    auto now2 = Snap(&owner, {{&a, 0, true}, {&c, 3, false}}, &b);
    CHECK_FALSE(gearswap::Decide(s, now2).unequipFirst);
    // the player picked Redemption meanwhile: the active gear is left alone
    auto now3 = Snap(&owner, {{&a, 0, true}, {&c, 3, true}}, &a);
    gearswap::Swap notActive = s;
    notActive.oldActive = false;
    CHECK_FALSE(gearswap::Decide(notActive, now3).setActive);
    // the game already made the new item active
    auto now4 = Snap(&owner, {{&a, 0, true}, {&c, 3, true}}, &c);
    CHECK_FALSE(gearswap::Decide(s, now4).setActive);
    // the active gear is not owned at all (stale) even though the old one wasn't active before
    auto now5 = Snap(&owner, {{&a, 0, true}, {&c, 3, true}}, &d);
    CHECK(gearswap::Decide(notActive, now5).setActive);
    // the new item is gone again: nothing
    auto now6 = Snap(&owner, {{&a, 0, true}}, &a);
    CHECK_FALSE(gearswap::Decide(s, now6).act);
}

TEST_CASE("Gear swap: the refresh waits for a second of gameplay in a row") {
    gearswap::Pending p;
    gearswap::Swap s;
    s.found = true;
    p.Start(s);
    CHECK_FALSE(p.Step(false, 0.25));  // still in the scene
    CHECK_FALSE(p.Step(true, 0.25));
    CHECK_FALSE(p.Step(true, 0.25));
    CHECK_FALSE(p.Step(false, 0.25));  // a menu: starts over
    for (int i = 0; i < 3; ++i) CHECK_FALSE(p.Step(true, 0.25));
    CHECK(p.Step(true, 0.25));
    CHECK_FALSE(p.Step(true, 0.25));  // once
    gearswap::Pending none;
    none.Start(gearswap::Swap{});
    CHECK_FALSE(none.Step(true, 5));
}

TEST_CASE("Stuck scene: finishes after 5 s at its end with nothing up") {
    scenestuck::Watch w;
    CHECK(w.Step(&a, 5.f, 10.f, false, 0.1) == scenestuck::Watch::None);  // playing
    for (int i = 0; i < kStuckSteps - 1; ++i) CHECK(w.Step(&a, 10.f, 10.f, false, 0.125) == scenestuck::Watch::None);
    CHECK(w.Step(&a, 10.f, 10.f, false, 0.125) == scenestuck::Watch::Finish);
    CHECK(w.Step(&a, 10.f, 10.f, false, 0.125) == scenestuck::Watch::None);  // once
}

TEST_CASE("Stuck scene: a popup up resets the wait, a new scene starts over") {
    scenestuck::Watch w;
    for (int i = 0; i < 16; ++i) w.Step(&a, 10.f, 10.f, false, 0.125);
    CHECK(w.Step(&a, 10.f, 10.f, true, 0.125) == scenestuck::Watch::None);  // the weapon popup is up
    CHECK(w.blockedSeen);
    for (int i = 0; i < kStuckSteps - 1; ++i) CHECK(w.Step(&a, 10.f, 10.f, false, 0.125) == scenestuck::Watch::None);
    CHECK(w.Step(&a, 10.f, 10.f, false, 0.125) == scenestuck::Watch::Finish);
    for (int i = 0; i < kStuckSteps - 1; ++i) CHECK(w.Step(&b, 4.f, 4.f, false, 0.125) == scenestuck::Watch::None);
    CHECK(w.Step(&b, 4.f, 4.f, false, 0.125) == scenestuck::Watch::Finish);
}

TEST_CASE("Stuck scene: long frames and a scene before its end never count") {
    scenestuck::Watch w;
    CHECK(w.Step(&a, 10.f, 10.f, false, 5.0) == scenestuck::Watch::None);  // a 5 s hitch counts 0.25 s
    for (int i = 0; i < 100; ++i) CHECK(w.Step(&a, 9.5f, 10.f, false, 0.125) == scenestuck::Watch::None);
    CHECK_FALSE(scenestuck::AtEnd(9.9f, 10.f));
    CHECK(scenestuck::AtEnd(9.96f, 10.f));
    CHECK_FALSE(scenestuck::AtEnd(0.f, 0.f));
}

TEST_CASE("Hidden menu: its own exit after 1 s of an undrawn menu over the HUD, popWindow a second later") {
    hiddenmenu::Watch w;
    hiddenmenu::Inputs in{&a, 1, false, true, false, true, true};
    for (int i = 0; i < 7; ++i) CHECK(w.Step(in, 0.125) == hiddenmenu::Watch::None);
    CHECK(w.Step(in, 0.125) == hiddenmenu::Watch::Exit);
    for (int i = 0; i < 7; ++i) CHECK(w.Step(in, 0.125) == hiddenmenu::Watch::None);  // the wait starts over
    CHECK(w.Step(in, 0.125) == hiddenmenu::Watch::Pop);  // the exit didn't close it
    CHECK(w.closes == 2);
}

TEST_CASE("Hidden menu: a window without an exit is popped at once, only back to a loaded HUD") {
    hiddenmenu::Watch w;
    hiddenmenu::Inputs in{&a, 1, false, true, false, true, true};
    for (int i = 0; i < 7; ++i) w.Step(in, 0.125);
    REQUIRE(w.Step(in, 0.125) == hiddenmenu::Watch::Exit);
    CHECK(w.NoExit(in) == hiddenmenu::Watch::Pop);

    // The probe's crash (session 2026-12-06-2): the character menu over a HUD whose UI category was unloaded.
    hiddenmenu::Watch w2;
    hiddenmenu::Inputs unloaded = in;
    unloaded.underLoaded = false;
    for (int i = 0; i < 7; ++i) w2.Step(unloaded, 0.125);
    REQUIRE(w2.Step(unloaded, 0.125) == hiddenmenu::Watch::Exit);
    CHECK(w2.NoExit(unloaded) == hiddenmenu::Watch::Leave);
    for (int i = 0; i < 40; ++i) CHECK(w2.Step(unloaded, 0.125) == hiddenmenu::Watch::None);  // left, logged once
    CHECK(w2.closes == 1);
}

TEST_CASE("Hidden menu: normal menus, scenes and windows without movies are left alone") {
    hiddenmenu::Watch w;
    hiddenmenu::Inputs drawn{&a, 1, true, true, false, true, true};  // a menu that draws (any normal menu)
    hiddenmenu::Inputs noHud{&a, 1, false, false, false, true, true};  // nothing drawn, no HUD (loading, title)
    hiddenmenu::Inputs scene{&a, 1, false, true, true, true, true};
    hiddenmenu::Inputs noMovie{&a, 0, false, true, false, true, true};
    hiddenmenu::Inputs hud{nullptr, 0, false, true, false, true, true};  // the HUD is the active window
    for (int i = 0; i < 50; ++i) {
        CHECK(w.Step(drawn, 0.125) == hiddenmenu::Watch::None);
        CHECK(w.Step(noHud, 0.125) == hiddenmenu::Watch::None);
        CHECK(w.Step(scene, 0.125) == hiddenmenu::Watch::None);
        CHECK(w.Step(noMovie, 0.125) == hiddenmenu::Watch::None);
        CHECK(w.Step(hud, 0.125) == hiddenmenu::Watch::None);
    }
    CHECK(w.closes == 0);
}

TEST_CASE("Hidden menu: a draw in between resets; another window starts over; not over the HUD = exit only") {
    hiddenmenu::Watch w;
    hiddenmenu::Inputs in{&a, 1, false, true, false, true, true};
    for (int i = 0; i < 6; ++i) w.Step(in, 0.125);
    hiddenmenu::Inputs drew = in;
    drew.drawn = true;
    w.Step(drew, 0.125);
    for (int i = 0; i < 7; ++i) CHECK(w.Step(in, 0.125) == hiddenmenu::Watch::None);
    hiddenmenu::Inputs other = in;
    other.window = &b;
    CHECK(w.Step(other, 0.125) == hiddenmenu::Watch::None);
    hiddenmenu::Inputs notHud = other;
    notHud.underIsHud = false;
    for (int i = 0; i < 6; ++i) CHECK(w.Step(notHud, 0.125) == hiddenmenu::Watch::None);
    CHECK(w.Step(notHud, 0.125) == hiddenmenu::Watch::Exit);  // its own exit doesn't depend on what is under it
    for (int i = 0; i < 7; ++i) CHECK(w.Step(notHud, 0.125) == hiddenmenu::Watch::None);
    CHECK(w.Step(notHud, 0.125) == hiddenmenu::Watch::Leave);  // never popWindow onto something that isn't the HUD
    for (int i = 0; i < 30; ++i) CHECK(w.Step(notHud, 0.125) == hiddenmenu::Watch::None);
    CHECK(w.Step(in, 0.125) == hiddenmenu::Watch::None);  // back to the first window: its wait starts over
}

TEST_CASE("Hidden menu: at most 10 closes a session") {
    hiddenmenu::Watch w;
    int closes = 0;
    const void* windows[2] = {&a, &b};
    for (int i = 0; i < 1000; ++i) {
        hiddenmenu::Inputs in{windows[(i / 40) % 2], 1, false, true, false, true, true};
        auto act = w.Step(in, 0.125);
        closes += act == hiddenmenu::Watch::Exit || act == hiddenmenu::Watch::Pop;
    }
    CHECK(closes == hiddenmenu::kMaxCloses);
    CHECK(w.closes == hiddenmenu::kMaxCloses);
}
