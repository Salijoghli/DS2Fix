#pragma once
// Which gear the Tab radial menu shows, as pure code (unit tested in tests/test_gearlist.cpp without a game).
//
// The radial's gear options are built in code (RadialSelectionMenu setup, 0x14018ABD0): options 6, 7, 9 and 10 are
// gear (UIRadialOption isGear, +0x24), each with a fixed list of UIRadialClassEntry class names, below. When the menu
// opens, the gear lookup (0x140189A24) takes the entries of a slot in order and asks the player for the first item
// in its "Gear" container whose class is (or derives from) that class (0x1404A2C2C -> 0x1406002E8, an isA on the
// class chain); the first entry that finds one fills the slot, nothing found leaves the slot empty. Selecting a slot
// calls canSetActiveGear and setActiveGear (0x14018AEE8), the same calls the wheel makes.
//
// Class names compare by the game's Name hash (Name ctor 0x1400C183C): a reflected CRC-64 with the table at
// 0x14137BA40 (polynomial 0xD0AB0F0002C00600, start and final xor all ones). It is the same hash scripts.obsp keeps
// in its string tables.
//
// Items that are gear but not in these lists are never in the radial. items/item_interdictorstone (the "FakeStone"
// the story hands out after the Kingdom of the Dead cutscene) is one: it borrows Interdiction's name and icon and is a
// PlayerGearDeadLords, but it is not gear_deadlords/gear_deadlords, has no targets and only opens dead-lord doors.

#include <array>
#include <cstdint>
#include <string_view>

namespace gearlist {

namespace detail {
constexpr std::array<uint64_t, 256> MakeTable() {
    std::array<uint64_t, 256> t{};
    for (uint64_t i = 0; i < 256; ++i) {
        uint64_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? (c >> 1) ^ 0xD0AB0F0002C00600ull : c >> 1;
        t[i] = c;
    }
    return t;
}
inline constexpr std::array<uint64_t, 256> kTable = MakeTable();
}  // namespace detail

// The game's Name hash of a string (the first 8 bytes of a Name object).
constexpr uint64_t NameHash(std::string_view s) {
    uint64_t c = ~0ull;
    for (char ch : s) c = detail::kTable[(c ^ static_cast<unsigned char>(ch)) & 0xFF] ^ (c >> 8);
    return ~c;
}

constexpr int kSlots = 4;          // radial options 6, 7, 9, 10
constexpr int kEntriesPerSlot = 4;
// The radial's gear entries in radial order, each slot's entries in the order the game tries them.
inline constexpr std::string_view kRadialGear[kSlots][kEntriesPerSlot] = {
    {"gear_gun/gear_gun", "gear_gun/gear_gun_dlc1", "gear_gun/gear_gun_dlc2", "gear_gun/gear_gun_dlc3"},  // Redemption
    {"gear_ghosthook/death_ghosthook", "gear_ghosthook/death_ghosthook_dlc1", "gear_ghosthook/death_ghosthook_dlc2",
     "gear_ghosthook/death_ghosthook_dlc3"},  // Deathgrip
    {"gear_deadlords/gear_deadlords", "gear_splitter/playergearsplitter", "gear_splitter/playergearsplitter_dlc2",
     {}},  // Interdiction, later Soul Splitter
    {"gear_voidwalker/gear_phasewalker", "gear_voidwalker/death_voidwalker", "gear_voidwalker/death_voidwalker_dlc1",
     {}},  // Voidwalker
};

// The radial's pick: for each slot, the first entry with a matching item, and the first such item (inventory order).
// isA(item, nameHash) answers whether item index `item` (0..count-1) is of that class or derives from it.
// Writes the picked item indexes in radial order to out (and the matching class names to names, if given) and returns
// how many slots are filled.
template <class IsA>
int RadialPick(int count, IsA&& isA, int (&out)[kSlots], std::string_view* names = nullptr) {
    int n = 0;
    for (const auto& slot : kRadialGear) {
        int found = -1;
        std::string_view matched;
        for (std::string_view name : slot) {
            if (name.empty()) break;
            uint64_t h = NameHash(name);
            for (int i = 0; i < count && found < 0; ++i)
                if (isA(i, h)) found = i;
            if (found >= 0) {
                matched = name;
                break;
            }
        }
        if (found >= 0) {
            if (names) names[n] = matched;
            out[n++] = found;
        }
    }
    return n;
}

}  // namespace gearlist
