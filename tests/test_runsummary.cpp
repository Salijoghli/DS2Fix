#include <doctest/doctest.h>

#include "runsummarylogic.h"

using namespace runsummarylogic;

namespace {
void Put(uint8_t* d, int offset, int32_t v) { std::memcpy(d + offset, &v, sizeof v); }
}  // namespace

TEST_CASE("run summary: the numbers of this run, not of all runs") {
    uint8_t d[kTrackerBytes]{};
    Put(d, 0x10, 9000);  // kills of all runs
    Put(d, 0x14, 200);
    Put(d, 0x20, 1034);
    Put(d, 0x34, 9);
    Put(d, 0x38, 12);
    Put(d, 0x3C, 99);  // deaths of all runs
    Put(d, 0x7C, 1);
    Put(d, 0x88, 45296);
    Put(d, 0x90, 321);
    Put(d, 0x9C, 150);
    const Run r = Read(d);
    CHECK(r.kills == 1234);
    CHECK(r.multiKill == 9);
    CHECK(r.deaths == 12);
    CHECK(r.finished == 1);
    CHECK(r.seconds == 45296);
    CHECK(r.combo == 321);
    CHECK(r.chests == 150);
    Put(d, 0x38, -5);
    CHECK(Read(d).deaths == 0);
}

TEST_CASE("run summary: the text") {
    CHECK(Number(0) == "0");
    CHECK(Number(999) == "999");
    CHECK(Number(1000) == "1,000");
    CHECK(Number(1234567) == "1,234,567");
    CHECK(Duration(59) == "0 h 00 min");
    CHECK(Duration(45296) == "12 h 34 min");
    Run r;
    CHECK(Title(r) == "Run complete");
    r.finished = 1;
    CHECK(Title(r) == "Run 2 complete");
    r.kills = 1234;
    const auto rows = Rows(r);
    CHECK(rows.size() == 6);
    CHECK(rows[2].second == "1,234");
}
