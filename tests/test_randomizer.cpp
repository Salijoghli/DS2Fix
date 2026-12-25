#include <doctest/doctest.h>

#include <set>
#include <string>
#include <vector>

#include "randomizerlogic.h"

using namespace randomizerlogic;

namespace {
Candidate C(const char* cls, const char* emerge = "", bool resident = true) { return {cls, emerge, resident}; }

Request R(const char* cls, uint64_t key, const char* emerge = "", bool named = false) {
    Request r;
    r.cls = cls;
    r.emerge = emerge;
    r.named = named;
    r.key = key;
    return r;
}
}  // namespace

TEST_CASE("Randomizer: class table") {
    std::set<std::string> seen;
    CHECK(AmountOf("Off") == 1);
    CHECK(Extras(AmountOf("2x"), Group::Humanoid, 5) == 1);
    CHECK(Extras(AmountOf("3x"), Group::Small, 5) == 2);
    CHECK(Extras(AmountOf("3x"), Group::Elite, 5) == 1);
    CHECK(Extras(AmountOf("3x"), Group::None, 5) == 0);
    CHECK(Extras(1, Group::Small, 5) == 0);
    int half = 0;
    for (uint64_t k = 0; k < 1000; ++k) half += Extras(1.5, Group::Humanoid, StableKey(1, std::to_string(k)));
    CHECK(half > 400);
    CHECK(half < 600);
    CHECK(IsTemplate("stalker_common/stalker_common"));
    CHECK_FALSE(IsTemplate("stalker/stalker"));
    int templates = 0;
    for (const ClassEntry& e : kClasses) templates += IsTemplate(e.cls);
    CHECK(templates == 3);
    for (const ClassEntry& e : kClasses) {
        std::string c = e.cls;
        CHECK(c == Lower(c));
        CHECK(c.find('/') != std::string::npos);
        CHECK(seen.insert(c).second);
        CHECK(e.group != Group::None);
        // Never a boss, NPC, quest, scripted or spawner variant.
        for (const char* bad : {"boss", "_npc", "quest", "cinematic", "stationary", "noxp", "ambient", "hive", "mound",
                                "jailer", "bone_giant", "mud_golem", "ostegoth", "maker", "dead_lord"})
            CHECK_MESSAGE(c.find(bad) == std::string::npos, c);
    }
    CHECK(GroupOf("skeleton/skeleton") == Group::Humanoid);
    CHECK(GroupOf("Skeleton/Skeleton") == Group::Humanoid);  // worlds.bin has both spellings
    CHECK(GroupOf("stinger/stinger") == Group::Flying);
    CHECK(GroupOf("construct_guardian_champion/construct_champion_boss") == Group::None);
    CHECK(GroupOf("ostegoth/ostegoth_dlc_30") == Group::None);
    CHECK(GroupOf("") == Group::None);
}

TEST_CASE("Randomizer: hash is stable and case-insensitive") {
    CHECK(Hash("Skeleton/Skeleton") == Hash("skeleton/skeleton"));
    CHECK(Hash("a") != Hash("b"));
    CHECK(StableKey(1, "Z1_SpnPnt_01") == StableKey(1, "z1_spnpnt_01"));
    CHECK(StableKey(1, "Z1_SpnPnt_01") != StableKey(2, "Z1_SpnPnt_01"));
    CHECK(StableKey(1, "Z1_SpnPnt_01") != StableKey(1, "Z1_SpnPnt_02"));
    // Fixed values: the same seed must give the same swaps in every build.
    CHECK(Hash("") == Mix(0xCBF29CE484222325ull));
    CHECK(RandomKey(5, 1) != RandomKey(5, 2));
}

TEST_CASE("Randomizer: never touches named, unlisted or lonely spawns") {
    std::vector<Candidate> c = {C("skeleton/skeleton"), C("skeleton_soldier/skeleton_soldier")};
    CHECK(Pick(R("skeleton/skeleton", 1, "", true), c).outcome == Outcome::Named);
    CHECK(Pick(R("construct_boss/construct_boss", 1), c).outcome == Outcome::NotListed);
    CHECK(Pick(R("maker_male/maker_youngin", 1), c).outcome == Outcome::NotListed);
    // Only the original itself around.
    std::vector<Candidate> alone = {C("skeleton/skeleton"), C("Skeleton/Skeleton")};
    Decision d = Pick(R("skeleton/skeleton", 1), alone);
    CHECK(d.outcome == Outcome::NoAlternative);
    CHECK(d.eligible == 1);
    CHECK(Pick(R("skeleton/skeleton", 1), {}).outcome == Outcome::NoAlternative);
}

TEST_CASE("Randomizer: same group, same emerge state, resident only") {
    std::vector<Candidate> c = {
        C("skeleton/skeleton", "spawnvertical"),
        C("stinger/stinger"),                          // flying: never for a ground enemy
        C("skeleton_general/skeleton_general"),        // elite: bigger
        C("scarab/scarab"),                            // small
        C("mummy/mummy", "", false),                   // not loaded
        C("skeleton_soldier/skeleton_soldier", "spawnvertical"),
        C("construct_boss/construct_boss"),            // not listed
    };
    // A plain skeleton (default emerge): nothing qualifies but... nothing.
    CHECK(Pick(R("skeleton/skeleton", 7), c).outcome == Outcome::NoAlternative);
    // Rising out of the ground: only the soldier seen with that state can stand in.
    int swaps = 0;
    for (uint64_t k = 0; k < 200; ++k) {
        Decision d = Pick(R("skeleton/skeleton", k, "SpawnVertical"), c);
        CHECK(d.eligible == 2);
        if (d.outcome == Outcome::Swap) {
            ++swaps;
            CHECK(c[d.index].cls == "skeleton_soldier/skeleton_soldier");
        } else {
            CHECK(d.outcome == Outcome::Kept);
            CHECK(c[d.index].cls == "skeleton/skeleton");
        }
    }
    CHECK(swaps > 50);  // about half
    CHECK(swaps < 150);
    // Flying stays flying.
    std::vector<Candidate> air = {C("stinger/stinger"), C("vengeful_spirit/vengeful_spirit"), C("skeleton/skeleton")};
    for (uint64_t k = 0; k < 50; ++k) {
        Decision d = Pick(R("stinger/stinger", k), air);
        if (d.outcome == Outcome::Swap) CHECK(air[d.index].cls == "vengeful_spirit/vengeful_spirit");
    }
}

TEST_CASE("Randomizer: draws spread over the types and are stable") {
    std::vector<Candidate> c = {C("skeleton/skeleton"), C("skeleton_soldier/skeleton_soldier"),
                                C("skeleton_ranged/skeleton_ranged"), C("mummy/mummy"),
                                C("Skeleton_Soldier/Skeleton_Soldier")};  // a duplicate counts once
    std::set<std::string> got;
    for (int i = 0; i < 100; ++i) {
        std::string point = "Z1_SpnPnt_" + std::to_string(i);
        Decision a = Pick(R("skeleton/skeleton", StableKey(3, point)), c);
        Decision b = Pick(R("skeleton/skeleton", StableKey(3, point)), c);
        CHECK(a.outcome == b.outcome);
        CHECK(a.index == b.index);
        CHECK(a.eligible == 4);
        got.insert(Lower(c[a.index].cls));
    }
    CHECK(got.size() == 4);  // the original and all three others come up

    // A type that isn't the winner can go without changing the pick (rendezvous hashing).
    for (int i = 0; i < 100; ++i) {
        uint64_t key = StableKey(3, "P" + std::to_string(i));
        Decision a = Pick(R("skeleton/skeleton", key), c);
        std::string winner = c[a.index].cls;
        std::vector<Candidate> fewer;
        for (const Candidate& x : c)
            if (Lower(x.cls) == Lower(winner) || Lower(x.cls) != "mummy/mummy") fewer.push_back(x);
        Decision b = Pick(R("skeleton/skeleton", key), fewer);
        CHECK(Lower(fewer[b.index].cls) == Lower(winner));
    }
}

TEST_CASE("Randomizer: the original takes part even when not seen") {
    std::vector<Candidate> c = {C("prowler/prowler")};
    int kept = 0;
    for (uint64_t k = 0; k < 100; ++k) {
        Decision d = Pick(R("scarab/scarab", k), c);
        CHECK(d.eligible == 2);
        if (d.outcome == Outcome::Kept) {
            ++kept;
            CHECK(d.index == -1);
        } else {
            CHECK(d.index == 0);
        }
    }
    CHECK(kept > 20);
    CHECK(kept < 80);
}

TEST_CASE("Randomizer: hard variants only swap with hard variants") {
    // The region table gives *_hard types (and ice_skeleton) their own high level in early areas.
    CHECK(TierOf("construct_guardian_melee_hard/construct_melee_hard") == Tier::Hard);
    CHECK(TierOf("prowler_hard/prowler_ice") == Tier::Hard);
    CHECK(TierOf("stalker_hard/stalker_ice") == Tier::Hard);
    CHECK(TierOf("ice_skeleton/ice_skeleton") == Tier::Hard);
    CHECK(TierOf("skeleton/skeleton_hard") == Tier::Hard);
    CHECK(TierOf("construct_guardian_melee_med/construct_melee_medium") == Tier::Normal);
    CHECK(TierOf("skeleton/skeleton") == Tier::Normal);
    // Every entry named *_hard is in the hard tier.
    for (const ClassEntry& e : kClasses)
        if (std::string(e.cls).find("_hard") != std::string::npos) CHECK_MESSAGE(e.tier == Tier::Hard, e.cls);

    CHECK(Compatible("skeleton/skeleton", "skeleton_soldier/skeleton_soldier"));
    CHECK_FALSE(Compatible("skeleton/skeleton", "skeleton/skeleton_hard"));
    CHECK_FALSE(Compatible("prowler/prowler", "prowler_hard/prowler_hard"));
    CHECK(Compatible("prowler_hard/prowler_hard", "prowler_hard/prowler_ice"));
    CHECK_FALSE(Compatible("skeleton/skeleton", "stinger/stinger"));
    CHECK_FALSE(Compatible("skeleton/skeleton", "boss/boss"));

    // Forge Lands: constructs, stalkers, prowlers at level 2-4 and their hard variants at 17-18 in the same area.
    std::vector<Candidate> c = {C("construct_guardian_melee/construct_melee"),
                                C("construct_guardian_melee_hard/construct_melee_hard"),
                                C("stalker/stalker"), C("stalker_hard/stalker_hard"),
                                C("prowler/prowler"), C("prowler_hard/prowler_hard")};
    for (uint64_t k = 0; k < 300; ++k) {
        Decision d = Pick(R("construct_guardian_melee/construct_melee", k), c);
        if (d.index >= 0) CHECK(TierOf(c[d.index].cls) == Tier::Normal);
        Decision h = Pick(R("stalker_hard/stalker_hard", k), c);
        if (h.index >= 0) CHECK(TierOf(c[h.index].cls) == Tier::Hard);
        Decision p = Pick(R("prowler/prowler", k), c);
        CHECK(p.outcome == Outcome::NoAlternative);  // the only other small type here is hard
    }
}

TEST_CASE("Randomizer: every pick is a legal stand-in") {
    // All listed types around, every emerge state the same: whatever is picked keeps group, tier and emerge state,
    // is resident and listed.
    std::vector<Candidate> all;
    for (const ClassEntry& e : kClasses) all.push_back(C(e.cls, "", true));
    all.push_back(C("construct_boss/construct_boss"));       // never listed
    all.push_back(C("mummy/mummy", "spawnvertical"));        // other emerge state
    for (const ClassEntry& e : kClasses)
        for (uint64_t k = 0; k < 20; ++k) {
            Decision d = Pick(R(e.cls, StableKey(static_cast<uint32_t>(k), e.cls)), all);
            REQUIRE(d.index >= 0);
            const Candidate& p = all[d.index];
            CHECK(GroupOf(p.cls) == e.group);
            CHECK(TierOf(p.cls) == e.tier);
            CHECK(p.emerge.empty());
            CHECK(p.resident);
            CHECK((d.outcome == Outcome::Swap) == !SameText(p.cls, e.cls));
        }
}

TEST_CASE("Randomizer: unloaded types are never picked") {
    std::vector<Candidate> c = {C("skeleton_soldier/skeleton_soldier", "", false), C("mummy/mummy", "", false)};
    for (uint64_t k = 0; k < 50; ++k) CHECK(Pick(R("skeleton/skeleton", k), c).outcome == Outcome::NoAlternative);
}

TEST_CASE("Randomizer: emerge states must match, case aside") {
    std::vector<Candidate> c = {C("skeleton_soldier/skeleton_soldier", "SpawnFromAir"),
                                C("mummy/mummy", "spawnvertical")};
    for (uint64_t k = 0; k < 100; ++k) {
        Decision d = Pick(R("skeleton/skeleton", k, "spawnfromair"), c);
        if (d.outcome == Outcome::Swap) CHECK(c[d.index].cls == "skeleton_soldier/skeleton_soldier");
        CHECK(d.eligible == 2);
        // A default-emerge spawn never gets a type only seen rising or dropping.
        CHECK(Pick(R("skeleton/skeleton", k), c).outcome == Outcome::NoAlternative);
    }
}

TEST_CASE("Randomizer: seed determinism") {
    std::vector<Candidate> c = {C("skeleton/skeleton"), C("skeleton_soldier/skeleton_soldier"),
                                C("skeleton_ranged/skeleton_ranged"), C("mummy/mummy")};
    // Same seed and spawn point: same pick, also with the candidates in another order (the pool is a hash map).
    std::vector<Candidate> rev(c.rbegin(), c.rend());
    int differs = 0;
    for (int i = 0; i < 200; ++i) {
        std::string point = "Z2_SpnPnt_" + std::to_string(i);
        Decision a = Pick(R("skeleton/skeleton", StableKey(7, point)), c);
        Decision b = Pick(R("skeleton/skeleton", StableKey(7, point)), rev);
        CHECK(Lower(c[a.index].cls) == Lower(rev[b.index].cls));
        Decision other = Pick(R("skeleton/skeleton", StableKey(8, point)), c);
        differs += other.index != a.index;
    }
    CHECK(differs > 50);  // another seed gives other swaps
    // Fixed values: the same seed must give the same swaps in every build (FNV-1a + the final mix).
    CHECK(Hash("a") == Mix((0xCBF29CE484222325ull ^ 'a') * 0x100000001B3ull));
    CHECK(StableKey(0, "x") == Hash("x", Mix(1)));
}

TEST_CASE("Randomizer: an encounter's own types count whatever order it spawns in") {
    // Seen in game (Z2MD2_Rm06_CombatRtn, mummies and skeleton soldiers): the step spawns its points in another order
    // on every load, and a type counted only once the first of its kind had loaded it, so the first spawns kept their
    // type on one load and swapped on the next. The encounter's own types now count from its first spawn.
    const std::vector<std::string> points = {"Spwnr_01", "Spwnr_02", "Spwnr_03", "Spwnr_04", "Spwnr_05"};
    auto run = [&](std::vector<int> order) {
        std::vector<int> picks(points.size());
        bool soldierLoaded = false, mummyLoaded = false;
        for (int i : order) {
            Candidate m = C("mummy/mummy", "", mummyLoaded);
            Candidate s = C("skeleton_soldier/skeleton_soldier", "", soldierLoaded);
            m.encounter = s.encounter = true;
            std::vector<Candidate> c = {m, s};
            Decision d = Pick(R("mummy/mummy", StableKey(1, points[i])), c);
            REQUIRE(d.index >= 0);
            picks[i] = d.index;
            (d.index == 0 ? mummyLoaded : soldierLoaded) = true;
        }
        return picks;
    };
    auto a = run({0, 1, 2, 3, 4}), b = run({4, 2, 0, 3, 1});
    CHECK(a == b);
    // Not the encounter's and not loaded: still never picked.
    std::vector<Candidate> c = {C("skeleton_soldier/skeleton_soldier", "", false)};
    for (uint64_t k = 0; k < 50; ++k) CHECK(Pick(R("mummy/mummy", k), c).outcome == Outcome::NoAlternative);
}

TEST_CASE("randomizer: now and then a boss") {
    int out = 0, in = 0, big = 0;
    for (uint64_t k = 0; k < 8000; ++k) {
        const uint64_t key = StableKey(1, std::to_string(k));
        out += PickBoss(Group::Humanoid, "Z1_OS_01_Spn_1", 0, key) != nullptr;
        in += PickBoss(Group::Humanoid, "Z2_MD3_Rm07_Spn_1", 0, key) != nullptr;
        big += PickBoss(Group::Elite, "Z2_MD3_Rm07_Spn_1", 0, key) != nullptr;
        CHECK(PickBoss(Group::Flying, "Z1_OS_01_Spn_1", 0, key) == nullptr);
        CHECK(PickBoss(Group::Elite, "Z1_OS_01_Spn_1", 1, key) == nullptr);  // an extra one
        CHECK(PickBoss(Group::None, "Z1_OS_01_Spn_1", 0, key) == nullptr);
    }
    CHECK(in == 0);
    CHECK(out > 140);
    CHECK(out < 260);
    CHECK(big > 850);
    CHECK(big < 1150);
    for (const char* b : kBosses) CHECK(Find(b) == nullptr);  // never drawn as a regular enemy, never swapped away
}
