// Which bodies Death walks through (remainslogic.h): a killed skeleton's bones, nothing else.
#include <doctest/doctest.h>

#include "remainslogic.h"

using namespace remainslogic;

TEST_CASE("remains: a killed skeleton's bones") {
    CHECK(IsRemains(2, "skeleton/skeleton", true, 0));
    CHECK(IsRemains(2, "skeleton_soldier/skeleton_soldier", true, 0));
    CHECK(IsRemains(2, "Skeleton_Ranged/Skeleton_Ranged", true, -5));  // names compare without case
    CHECK(IsRemains(2, "ice_skeleton/ice_skeleton", true, 0));
    CHECK(IsRemains(2, "iceskeleton_dlc/iceskeleton_dlc", true, 0));
}

TEST_CASE("remains: everything else still blocks") {
    CHECK_FALSE(IsRemains(2, "skeleton/skeleton", true, 1));    // alive
    CHECK_FALSE(IsRemains(2, "skeleton/skeleton", false, 0));   // no health to go by
    CHECK_FALSE(IsRemains(3, "skeleton/skeleton", true, 0));    // not a character's body
    CHECK_FALSE(IsRemains(1, "StaticObject", false, 0));        // the level
    CHECK_FALSE(IsRemains(2, "mummy/mummy", true, 0));
    CHECK_FALSE(IsRemains(2, "", true, 0));
    CHECK_FALSE(IsRemains(2, "skelet", true, 0));
}
