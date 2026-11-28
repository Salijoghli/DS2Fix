#include <doctest/doctest.h>

#include <initializer_list>
#include <ostream>
#include <string_view>
#include <vector>

#include "gearlist.h"

using namespace gearlist;

TEST_CASE("gearlist: Name hash matches the hashes in scripts.obsp string tables") {
    CHECK(NameHash("gear_deadlords/gear_deadlords") == 0xDEC13FA00511EB63ull);
    CHECK(NameHash("PlayerGearDeadLords") == 0x168731E0CCC18AF4ull);
    CHECK(NameHash("items/item_interdictorstone") == 0xE85133CF0A6CE078ull);
    CHECK(NameHash("") == 0);
}

namespace {
// Fake items: each one is its class chain (own class first, then the parents).
struct Items {
    std::vector<std::vector<uint64_t>> chains;
    void Add(std::initializer_list<std::string_view> chain) {
        std::vector<uint64_t> c;
        for (auto s : chain) c.push_back(NameHash(s));
        chains.push_back(c);
    }
    int Pick(int (&out)[kSlots], std::string_view* names = nullptr) const {
        return RadialPick(static_cast<int>(chains.size()),
                          [&](int i, uint64_t h) {
                              for (uint64_t c : chains[i])
                                  if (c == h) return true;
                              return false;
                          },
                          out, names);
    }
};
}  // namespace

TEST_CASE("gearlist: the story's fake Interdiction stone is not radial gear") {
    Items items;
    items.Add({"gear_ghosthook/death_ghosthook", "PlayerGearGhostHook", "PlayerGear"});
    items.Add({"items/item_interdictorstone", "PlayerGearDeadLords", "PlayerGear"});
    int out[kSlots];
    REQUIRE(items.Pick(out) == 1);
    CHECK(out[0] == 0);
}

TEST_CASE("gearlist: radial order, first entry wins inside a slot") {
    Items items;
    items.Add({"gear_voidwalker/death_voidwalker", "PlayerGearVoidwalker"});         // 0
    items.Add({"gear_splitter/playergearsplitter", "PlayerGearSplitter"});           // 1
    items.Add({"gear_ghosthook/death_ghosthook_dlc2", "gear_ghosthook/death_ghosthook"});  // 2: dlc variant derives
    items.Add({"gear_deadlords/gear_deadlords", "PlayerGearDeadLords"});             // 3
    int out[kSlots];
    std::string_view names[kSlots];
    REQUIRE(items.Pick(out, names) == 3);
    CHECK(names[0] == "gear_ghosthook/death_ghosthook");  // matched through the parent class
    CHECK(names[1] == "gear_deadlords/gear_deadlords");
    CHECK(out[0] == 2);  // Deathgrip slot
    CHECK(out[1] == 3);  // Interdiction comes before Soul Splitter in that slot
    CHECK(out[2] == 0);  // Voidwalker
}

TEST_CASE("gearlist: no gear, nothing picked") {
    Items items;
    int out[kSlots];
    CHECK(items.Pick(out) == 0);
}
