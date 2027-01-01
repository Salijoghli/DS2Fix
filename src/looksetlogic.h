#pragma once
// Look sets (src/fixes/lookset.cpp): up to five saved looks for all six slots, and which one comes next. Pure logic, unit tested in
// tests/test_lookset.cpp. A look is an index into appearancelist::kLooks, -1 the item's own.
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "appearancelist.h"

namespace lookset {
namespace al = appearancelist;
constexpr int kSets = 5;
constexpr int kDefaultLook = 0, kUnsaved = kSets + 1, kChoices = kSets + 2;  // the choices: own looks, Set 1..5, the unsaved look
using Looks = std::array<int, al::kSlotCount>;
constexpr Looks kOwn = {-1, -1, -1, -1, -1, -1};

// The line in DS2Fix.ini: "Abyssal | Default | ...", in the order of the slots.
inline std::wstring Text(const Looks& l) {
    std::wstring out;
    for (int s = 0; s < al::kSlotCount; ++s) {
        if (s) out += L" | ";
        out += l[s] >= 0 && l[s] < al::kLookCount ? al::kLooks[l[s]].label : al::kDefault;
    }
    return out;
}
// Nothing when the line is empty or has another number of parts. A name that is no look of its slot counts as Default.
inline std::optional<Looks> Parse(std::wstring_view text) {
    Looks l = kOwn;
    int s = 0;
    for (;; ++s) {
        const size_t bar = text.find(L'|');
        std::wstring_view part = text.substr(0, bar);
        while (!part.empty() && part.front() == L' ') part.remove_prefix(1);
        while (!part.empty() && part.back() == L' ') part.remove_suffix(1);
        if (part.empty() || s >= al::kSlotCount) return std::nullopt;
        const int look = al::LookByLabel(part);
        l[s] = look >= 0 && al::kLooks[look].visual[s] ? look : -1;
        if (bar == std::wstring_view::npos) break;
        text.remove_prefix(bar + 1);
    }
    return s == al::kSlotCount - 1 ? std::optional(l) : std::nullopt;
}

// What Death shows: the look set for the slot where it fits the item, else the item's own (-1: nothing equipped).
inline Looks Shown(const Looks& want, const Looks& own) {
    Looks l;
    for (int s = 0; s < al::kSlotCount; ++s) l[s] = al::Fits(want[s], s, own[s]) ? want[s] : own[s];
    return l;
}

struct State {
    int chosen = kDefaultLook;  // the last choice (of two alike, the one that is on)
    std::array<std::optional<Looks>, kSets> set;
    std::optional<Looks> unsaved;  // picked by hand and not in any set, kept when another choice replaced it

    static bool IsSet(int choice) { return choice >= 1 && choice <= kSets; }
    std::optional<Looks> Of(int choice) const {
        return choice == kDefaultLook ? std::optional(kOwn)
               : IsSet(choice)        ? set[static_cast<size_t>(choice - 1)]
               : choice == kUnsaved   ? unsaved
                                      : std::nullopt;
    }
    // The choice whose looks are `want` (the chosen one first), -1: none, picked by hand.
    int Matching(const Looks& want) const {
        if (Of(chosen) == want) return chosen;
        for (int c = 0; c < kChoices; ++c)
            if (Of(c) == want) return c;
        return -1;
    }
    bool Any() const {
        return std::any_of(set.begin(), set.end(), [](auto& s) { return s.has_value(); });
    }

    // Chooses c: the looks to put on, or nothing (no such set). `want`, the looks now, isn't lost when no choice has them.
    std::optional<Looks> Choose(int c, const Looks& want) {
        const auto to = Of(c);
        if (!to) return std::nullopt;
        if (Matching(want) < 0) unsaved = want;
        chosen = c;
        return to;
    }
    // The next one for the key: own looks, the saved sets in their order, the unsaved look. -1: nothing saved yet.
    int Next(const Looks& want) const {
        if (!Any()) return -1;
        const int m = Matching(want), from = m >= 0 ? m : chosen;
        for (int k = 1; k <= kChoices; ++k) {
            const int c = (from + k) % kChoices;
            if (Of(c) && Of(c) != want) return c;
        }
        return -1;
    }
    // The set a save goes to: the first empty one, 0: all five are used.
    int Free() const {
        for (int c = 1; c <= kSets; ++c)
            if (!Of(c)) return c;
        return 0;
    }
    // The set that holds `shown` now (one that has it already, else a new one), 0: all five are used.
    int Save(const Looks& shown) {
        int c = 0;
        for (int k = 1; k <= kSets && !c; ++k)
            if (Of(k) == shown) c = k;
        if (!c) c = Free();
        if (!c) return 0;
        set[static_cast<size_t>(c - 1)] = shown;
        if (unsaved == shown) unsaved.reset();
        return chosen = c;
    }
    // Takes a set (or the unsaved look) away. What Death wears stays on.
    bool Delete(int c) {
        if (c == kDefaultLook || !Of(c)) return false;
        if (c == kUnsaved) unsaved.reset();
        else set[static_cast<size_t>(c - 1)].reset();
        if (chosen == c) chosen = kDefaultLook;
        return true;
    }
};

inline std::string Name(int choice) {
    return choice == kDefaultLook ? "Default looks" : choice == kUnsaved ? "Unsaved look" : "Set " + std::to_string(choice);
}
}  // namespace lookset
