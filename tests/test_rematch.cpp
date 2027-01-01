#include <doctest/doctest.h>

#include "rematchlogic.h"

using namespace rematchlogic;

TEST_CASE("rematch: the clock") {
    CHECK(Clock(0) == "0:00.0");
    CHECK(Clock(83.46) == "1:23.4");
    CHECK(Clock(600) == "10:00.0");
    CHECK(Clock(-1) == "-");
}

TEST_CASE("rematch: a list longer than the screen follows the selected row") {
    CHECK(FirstShown(0, 5, 16, 31) == 0);
    CHECK(FirstShown(0, 15, 16, 31) == 0);
    CHECK(FirstShown(0, 16, 16, 31) == 1);   // down by one row
    CHECK(FirstShown(0, 30, 16, 31) == 15);  // up from the first row to the last
    CHECK(FirstShown(15, 20, 16, 31) == 15);
    CHECK(FirstShown(15, 14, 16, 31) == 14);
    CHECK(FirstShown(15, 0, 16, 31) == 0);
    CHECK(FirstShown(3, 2, 16, 12) == 0);  // everything fits
}

TEST_CASE("rematch: best times are kept and read back") {
    Times t;
    CHECK(t.Best("gharn") == -1);
    CHECK(t.Add("gharn", 90));
    CHECK_FALSE(t.Add("gharn", 95));
    CHECK(t.Add("gharn", 80.5));
    CHECK(t.Add("samael", 200));
    Times u;
    u.Load(t.Text() + "nonsense\n=5\nabsalom=0\n\r\n");
    CHECK(u.Best("gharn") == doctest::Approx(80.5));
    CHECK(u.Best("samael") == doctest::Approx(200));
    CHECK(u.Best("absalom") == -1);
}

TEST_CASE("rematch: from the start to the way back") {
    Seen w;
    CHECK(Next(Step::Start, w) == Step::Start);
    w.started = true;
    w.failed = true;
    CHECK(Next(Step::Start, w) == Step::Reload);
    w.failed = false;
    w.boss = w.bossAlive = true;
    CHECK(Next(Step::Start, w) == Step::Fight);
    CHECK(Next(Step::Fight, w) == Step::Fight);
    w.bossAlive = false;
    CHECK(Next(Step::Fight, w) == Step::Won);
    CHECK(Next(Step::Won, w) == Step::Won);
    w.inStep = kWonWait;
    CHECK(Next(Step::Won, w) == Step::Reload);
}

TEST_CASE("rematch: the guard only ends with a load or the title") {
    Seen w;
    w.inStep = 1000;
    CHECK(Next(Step::Reload, w) == Step::Reload);
    w.newPlayer = true;
    CHECK(Next(Step::Reload, w) == Step::Idle);
    CHECK(Next(Step::Fight, w) == Step::Idle);  // he died: the game loaded the save
    w.newPlayer = false;
    w.title = true;
    CHECK(Next(Step::Fight, w) == Step::Idle);
}
