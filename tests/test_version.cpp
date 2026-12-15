#include <doctest/doctest.h>

#include "versionlogic.h"

using versionlogic::Display;

TEST_CASE("Version: a release build shows its tag without the v") {
    CHECK(Display("v0.7.4") == "0.7.4");
    CHECK(Display("v0.7.4", "v0.7.4") == "0.7.4");
    CHECK(Display("v1.0.0", "v0.9.9") == "1.0.0");
}

TEST_CASE("Version: a build after a release shows the newest release, dev and the commit") {
    CHECK(Display("v0.7.4-3-g8f3f433a", "v0.7.4") == "0.7.4 dev 8f3f433a");
    CHECK(Display("v0.7.4-3-g8f3f433a") == "0.7.4 dev 8f3f433a");
    // A branch without the release tags (releases are tagged on main): the newest release is the base.
    CHECK(Display("v0.6.1-312-g8f3f433a", "v0.7.4") == "0.7.4 dev 8f3f433a");
    // Version order, not text order (0.10 is newer than 0.9).
    CHECK(Display("v0.10.0-1-gabc", "v0.9.0") == "0.10.0 dev abc");
    CHECK(Display("v0.9.0-1-gabc", "v0.10.0") == "0.10.0 dev abc");
    CHECK(Display("v0.7.4-3-g8f3f433a", "nonsense") == "0.7.4 dev 8f3f433a");
}

TEST_CASE("Version: changed working tree, no tag, unknown") {
    CHECK(Display("v0.7.4-dirty") == "0.7.4 modified");
    CHECK(Display("v0.7.4-3-g8f3f433a-dirty", "v0.7.4") == "0.7.4 dev 8f3f433a modified");
    CHECK(Display("8f3f433a") == "dev 8f3f433a");
    CHECK(Display("12345678") == "dev 12345678");
    CHECK(Display("8f3f433a-dirty") == "dev 8f3f433a modified");
    CHECK(Display("unknown") == "unknown");
    CHECK(Display("") == "unknown");
}
