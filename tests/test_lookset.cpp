#include <doctest/doctest.h>

#include <cwchar>

#include "looksetlogic.h"

using namespace lookset;

namespace {
int L(const wchar_t* label) { return al::LookByLabel(label); }
Looks Armor(const wchar_t* label) {
    const int i = L(label);
    return {i, i, i, i, -1, -1};
}
}  // namespace

TEST_CASE("look sets: the ini line") {
    for (auto& l : al::kLooks) CHECK(std::wcschr(l.label, L'|') == nullptr);
    Looks a = Armor(L"Abyssal");
    a[al::kPrimary] = L(L"Scythes A01");
    REQUIRE(a[al::kPrimary] >= 0);
    CHECK(Text(a) == L"Abyssal | Abyssal | Abyssal | Abyssal | Scythes A01 | Default");
    CHECK(Parse(Text(a)) == a);
    CHECK(Parse(Text(kOwn)) == kOwn);
    CHECK(Parse(L"abyssal|Default|Crow|default|Default|Default") == Looks{L(L"Abyssal"), -1, L(L"Crow"), -1, -1, -1});
    CHECK(Parse(L"No such set | Scythes A01 | Crow | Crow | Crow | Default") == Looks{-1, -1, L(L"Crow"), L(L"Crow"), -1, -1});
    for (const wchar_t* bad : {L"", L"Abyssal", L"Crow | Crow | Crow | Crow | Default", L"a | b | c | d | e | f | g", L"Crow | | Crow | Crow | Crow | Crow"})
        CHECK_FALSE(Parse(bad).has_value());
}

TEST_CASE("look sets: what Death shows is saved") {
    const int crow = L(L"Crow"), ghoul = L(L"Ghoul"), sa = L(L"Scythes A01"), sb = L(L"Lifebane"), hammer = L(L"Hammer G01"), axe = L(L"Axe DA01");
    REQUIRE((sa >= 0 && sb >= 0 && hammer >= 0 && axe >= 0));
    CHECK(Shown({crow, -1, -1, -1, sb, hammer}, {ghoul, ghoul, -1, ghoul, sa, axe}) ==
          Looks{crow, ghoul, -1, ghoul, sb, axe});  // a hammer's look on an axe isn't shown
}

TEST_CASE("look sets: saving and deleting") {
    State s;
    const Looks a = Armor(L"Abyssal"), b = Armor(L"Crow");
    CHECK(s.Step(kOwn, 1) == -1);
    CHECK(s.Step(a, -1) == -1);
    CHECK(s.Save(a) == 1);
    CHECK(s.chosen == 1);
    CHECK(s.Save(b) == 2);
    CHECK(s.Save(a) == 1);  // it is there already
    CHECK(s.Free() == 3);
    CHECK_FALSE(s.Choose(3).has_value());
    CHECK(s.chosen == 1);
    CHECK(s.Delete(1));
    CHECK(s.chosen == kDefaultLook);
    CHECK_FALSE(s.Delete(1));
    CHECK_FALSE(s.Delete(kDefaultLook));
    CHECK(s.Of(2) == b);
    CHECK(s.Save(Armor(L"Ghoul")) == 1);
    const wchar_t* more[] = {L"Slayer A01", L"Slayer A02", L"Slayer A03"};
    for (auto* m : more) CHECK(s.Save(Armor(m)) >= 3);
    CHECK(s.Free() == 0);
    CHECK(s.Save(a) == 0);
    CHECK(s.Save(b) == 2);
}

TEST_CASE("look sets: going round the own looks and the saved sets") {
    State s;
    const Looks a = Armor(L"Abyssal"), b = Armor(L"Crow");
    s.set[0] = a, s.set[3] = b;
    for (int dir : {1, -1}) {
        s.chosen = kDefaultLook;
        Looks want = kOwn;
        int seen[4];
        for (int& c : seen) {
            c = s.Step(want, dir);
            want = *s.Choose(c);
        }
        CHECK(seen[0] == (dir > 0 ? 1 : 4));
        CHECK(seen[1] == (dir > 0 ? 4 : 1));
        CHECK(seen[2] == kDefaultLook);
        CHECK(seen[3] == seen[0]);
    }
    s.set[1] = a;  // two sets alike: never a press that changes nothing
    s.chosen = 1;
    CHECK(s.Step(a, 1) == 4);
    CHECK(s.Matching(a) == 1);
    s.chosen = 2;
    CHECK(s.Matching(a) == 2);
}

TEST_CASE("look sets: only a save makes a set") {
    State s;
    const Looks a = Armor(L"Abyssal"), b = Armor(L"Crow"), mine = Armor(L"Ghoul");
    s.set[0] = a, s.set[1] = b;
    CHECK(s.Matching(mine) == -1);
    CHECK(s.Step(mine, 1) == 1);
    CHECK(s.Choose(1) == a);
    for (int c = 3; c < kChoices; ++c) CHECK_FALSE(s.Of(c).has_value());
    // A set changed by hand is none any more; the next one comes after it, a save makes a new set and leaves the old one alone.
    Looks tweaked = a;
    tweaked[al::kBoots] = L(L"Ghoul");
    CHECK(s.Matching(tweaked) == -1);
    CHECK(s.Step(tweaked, 1) == 2);
    CHECK(s.Save(tweaked) == 3);
    CHECK(s.Matching(tweaked) == 3);
    CHECK(s.Of(1) == a);
    // A deleted set that is still on counts as picked by hand: it can be saved again.
    CHECK(s.Delete(3));
    CHECK(s.Matching(tweaked) == -1);
    CHECK(s.Save(tweaked) == 3);
}
