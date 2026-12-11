// Short presses at low frame rates (src/inputlatchlogic.h).
#include <doctest/doctest.h>
#include "inputlatchlogic.h"

using namespace inputlatch;

TEST_CASE("inputlatch: a release in the press's frame is held back, a later one passes") {
    RawKey k;
    CHECK(OnRaw(k, true, 10) == RawAct::Pass);
    CHECK(OnRaw(k, false, 10) == RawAct::Defer);  // down and up between two game reads
    CHECK(OnRaw(k, true, 11) == RawAct::Pass);
    CHECK(OnRaw(k, false, 12) == RawAct::Pass);  // the game saw it down in frame 11
}

TEST_CASE("inputlatch: auto-repeat keeps the first press's frame") {
    RawKey k;
    OnRaw(k, true, 5);
    OnRaw(k, true, 6);
    OnRaw(k, true, 7);
    CHECK(OnRaw(k, false, 7) == RawAct::Pass);  // held since frame 5
}

TEST_CASE("inputlatch: a release without a press passes") {
    RawKey k;
    CHECK(OnRaw(k, false, 3) == RawAct::Pass);
    CHECK_FALSE(k.down);
}

TEST_CASE("inputlatch: mouse release bits") {
    for (uint16_t up : kMouseUps) CHECK((up >> 1) != 0);
    CHECK(kMouseUps[2] == 0x0020);  // RI_MOUSE_MIDDLE_BUTTON_UP
}

TEST_CASE("inputlatch: a tap between two pad reads is reported once") {
    PadLatch p;
    p.OnGameRead({});
    p.OnPoll({0x1000, 0, 0});  // A down
    p.OnPoll({0, 0, 0});       // and up again before the game reads
    PadState g = p.OnGameRead({});
    CHECK(g.buttons == 0x1000);
    CHECK(p.OnGameRead({}).buttons == 0);  // then released
}

TEST_CASE("inputlatch: a trigger pull between two reads is reported once with its peak") {
    PadLatch p;
    p.OnGameRead({});
    p.OnPoll({0, 0, 200});
    p.OnPoll({0, 0, 255});
    p.OnPoll({0, 0, 0});
    CHECK(p.OnGameRead({}).rt == 255);
    CHECK(p.OnGameRead({}).rt == 0);
    p.OnPoll({0, 0, 20});  // under the threshold: not a press
    CHECK(p.OnGameRead({}).rt == 0);
}

TEST_CASE("inputlatch: held buttons and releases keep their timing") {
    PadLatch p;
    CHECK(p.OnGameRead({0x1000, 0, 255}).buttons == 0x1000);  // held, seen
    p.OnPoll({0x1000, 0, 255});
    p.OnPoll({0, 0, 0});  // released after the game saw it
    PadState g = p.OnGameRead({});
    CHECK(g.buttons == 0);  // the release is not delayed
    CHECK(g.rt == 0);
    p.OnPoll({0x2000, 0, 0});  // B pressed and still held at the read
    CHECK(p.OnGameRead({0x2000, 0, 0}).buttons == 0x2000);
}

TEST_CASE("inputlatch: at 60 fps an ordinary press is unchanged") {
    // 120 ms press, polls every 4 ms, game reads every 17 ms: the game sees it in exactly the frames it was down.
    PadLatch p;
    int latched = 0, real = 0;
    for (int t = 0; t < 300; ++t) {
        bool down = t >= 50 && t < 170;
        PadState now{static_cast<uint16_t>(down ? 0x1000 : 0), 0, 0};
        if (t % 4 == 0) p.OnPoll(now);
        if (t % 17 == 0) {
            latched += p.OnGameRead(now).buttons ? 1 : 0;
            real += down ? 1 : 0;
        }
    }
    CHECK(real == 7);
    CHECK(latched == real);
}

TEST_CASE("inputlatch: at 20 fps a 30 ms tap between two reads is kept") {
    PadLatch p;
    int latched = 0, real = 0;
    for (int t = 0; t < 300; ++t) {
        bool down = t >= 110 && t < 140;  // between the reads at 100 and 150
        PadState now{0, 0, static_cast<uint8_t>(down ? 255 : 0)};
        if (t % 4 == 0) p.OnPoll(now);
        if (t % 50 == 0) {
            latched += p.OnGameRead(now).rt > kTrigger ? 1 : 0;
            real += down ? 1 : 0;
        }
    }
    CHECK(real == 0);
    CHECK(latched == 1);
}
