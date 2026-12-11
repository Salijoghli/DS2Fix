#include <doctest/doctest.h>

#include "cutweaponslogic.h"

using namespace cutweaponslogic;

TEST_CASE("cut weapons: each sibling maps to its cut weapon") {
    CHECK(CutFor("weapons/weapon_axe_j01") == IndexOf("weapons/weapon_axe_l01"));
    CHECK(CutFor("weapons/weapon_axe_k01") == IndexOf("weapons/weapon_axe_l01"));
    CHECK(CutFor("WEAPONS/Weapon_Claws_K01") == IndexOf("weapons/weapon_claws_l01"));
    CHECK(CutFor("weapons/weapon_hammer_n01") == IndexOf("weapons/weapon_noss_hammer_c01"));
    CHECK(CutFor("weapons/weapon_polearm_o01") == IndexOf("weapons/weapon_noss_polearm_a01"));
    CHECK(CutFor("weapons/weapon_tonfa_m01") == IndexOf("weapons/weapon_noss_tonfa_a01"));
}

TEST_CASE("cut weapons: other items and other bands are left alone") {
    CHECK(CutFor("weapons/weapon_axe_d01") == -1);    // 1-8 band
    CHECK(CutFor("weapons/weapon_axe_m01") == -1);    // the axe's top band: axe_l01 is in 17-23
    CHECK(CutFor("weapons/weapon_hammer_l01") == -1);  // hammer 17-23: the Noss hammer is in 24-30
    CHECK(CutFor("weapons/weapon_axe_j01x") == -1);
    CHECK(CutFor("weapons/weapon_axe_l01") == -1);  // the cut weapon itself is no sibling
    CHECK(CutFor("armor/armor_body_wanderer_c01") == -1);
    CHECK(CutFor("") == -1);
    CHECK(CutFor(nullptr) == -1);
}

TEST_CASE("cut weapons: every cut weapon has siblings in one level band") {
    for (const Cut& c : kCuts) {
        CHECK(c.nSiblings >= 2);
        CHECK(c.minLevel <= c.maxLevel);
        CHECK(IndexOf(c.cls) >= 0);
        for (int k = 0; k < c.nSiblings; ++k) CHECK(c.siblings[k] != nullptr);
    }
}

TEST_CASE("cut weapons: equal share in the band") {
    int axe = IndexOf("weapons/weapon_axe_l01");      // 2 siblings: 1/3
    int noss = IndexOf("weapons/weapon_noss_tonfa_a01");  // 3 siblings: 1/4
    CHECK(Replace(axe, 0.0));
    CHECK(Replace(axe, 0.333));
    CHECK_FALSE(Replace(axe, 0.334));
    CHECK_FALSE(Replace(axe, 0.99));
    CHECK(Replace(noss, 0.249));
    CHECK_FALSE(Replace(noss, 0.25));
    // Over a fine grid of r: the share is 1 / (siblings + 1).
    int hitsA = 0, hitsN = 0, n = 12000;
    for (int i = 0; i < n; ++i) {
        double r = (i + 0.5) / n;
        hitsA += Replace(axe, r);
        hitsN += Replace(noss, r);
    }
    CHECK(hitsA == n / 3);
    CHECK(hitsN == n / 4);
    CHECK(Replace(axe, 0.99, true));  // the probe's forced mode
    CHECK_FALSE(Replace(-1, 0.0));
    CHECK_FALSE(Replace(kCount, 0.0));
}

TEST_CASE("cut weapons: only chest rolls, only with the option on") {
    CHECK(IsChestTable("Loot_ChestSmall"));
    CHECK(IsChestTable("loot_chestlarge"));
    CHECK(IsChestTable("Loot_DeathTomb_ChestMedium"));
    CHECK_FALSE(IsChestTable("Loot_Enemy_Fodder"));
    CHECK_FALSE(IsChestTable("Weapon_Axe"));
    CHECK_FALSE(IsChestTable("Vulgrim_Rare_Loot"));
    CHECK(Active(true, 1));
    CHECK(Active(true, 3));
    CHECK_FALSE(Active(true, 0));
    CHECK_FALSE(Active(false, 2));
    CHECK(Active(true, 0, true));
    CHECK_FALSE(Active(false, 0, true));
}
