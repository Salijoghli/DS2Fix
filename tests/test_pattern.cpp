#include <doctest/doctest.h>

#include "pattern.h"

TEST_CASE("Parse accepts bytes and wildcards") {
    auto p = pattern::Parse("F3 0F ?? 18 ? aa");
    REQUIRE(p);
    REQUIRE(p->size() == 6);
    CHECK((*p)[0] == 0xF3);
    CHECK(!(*p)[2]);
    CHECK(!(*p)[4]);
    CHECK((*p)[5] == 0xAA);
}

TEST_CASE("Parse rejects malformed patterns") {
    CHECK(!pattern::Parse(""));
    CHECK(!pattern::Parse("   "));
    CHECK(!pattern::Parse("F"));
    CHECK(!pattern::Parse("GG"));
    CHECK(!pattern::Parse("F30F"));  // tokens must be separated
    CHECK(!pattern::Parse("F3 0"));
}

TEST_CASE("FindAll finds exact, wildcard and multiple matches") {
    const uint8_t data[] = {0x00, 0x48, 0x8B, 0x4D, 0x98, 0x11, 0x48, 0x8B, 0x4D, 0x00, 0x48};
    auto exact = pattern::FindAll(data, sizeof data, *pattern::Parse("48 8B 4D 98"));
    REQUIRE(exact.size() == 1);
    CHECK(exact[0] == 1);

    auto wild = pattern::FindAll(data, sizeof data, *pattern::Parse("48 8B 4D ??"));
    REQUIRE(wild.size() == 2);
    CHECK(wild[1] == 6);

    CHECK(pattern::FindAll(data, sizeof data, *pattern::Parse("48 8B 4D 98"), 1).size() == 1);
    CHECK(pattern::FindAll(data, sizeof data, *pattern::Parse("CC CC")).empty());
}

TEST_CASE("FindAll does not read past the end") {
    const uint8_t data[] = {0x48, 0x8B};
    CHECK(pattern::FindAll(data, sizeof data, *pattern::Parse("48 8B 4D")).empty());
    CHECK(pattern::FindAll(data, 0, *pattern::Parse("48")).empty());
}
