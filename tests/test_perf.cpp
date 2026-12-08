#include <doctest/doctest.h>

#include "perflogic.h"

using perflogic::ProbeSchedule;
using Step = ProbeSchedule::Step;

TEST_CASE("Depth probe: queued, then read once the copy is done, never in the same frame") {
    ProbeSchedule s;
    CHECK(s.Next(0.0, false, false) == Step::Issue);
    CHECK(s.pending);
    CHECK(s.Next(0.01, false, false) == Step::None);  // GPU not done: no wait, no read
    CHECK(s.Next(0.02, false, false) == Step::None);
    CHECK(s.Next(0.03, false, true) == Step::Read);   // done
    CHECK_FALSE(s.pending);
    CHECK(s.Next(0.04, false, true) == Step::None);   // the next one only after the retry time
}

TEST_CASE("Depth probe: encoding unknown every 0.5 s, known every 10 s (timed from the queueing)") {
    ProbeSchedule s;
    CHECK(s.Next(1.0, false, false) == Step::Issue);
    CHECK(s.Next(1.1, false, true) == Step::Read);
    CHECK(s.Next(1.4, false, false) == Step::None);
    CHECK(s.Next(1.5, false, false) == Step::Issue);  // 0.5 s after the last one was queued
    CHECK(s.Next(1.6, true, true) == Step::Read);     // decided
    CHECK(s.Next(2.0, true, false) == Step::Issue);   // the first refresh: still on the 0.5 s step
    CHECK(s.Next(2.1, true, true) == Step::Read);
    CHECK(s.Next(11.9, true, false) == Step::None);
    CHECK(s.Next(12.0, true, false) == Step::Issue);  // then every 10 s
}

TEST_CASE("Depth probe: a copy that never reports done is read after the frame limit") {
    ProbeSchedule s;
    CHECK(s.Next(0, true, false) == Step::Issue);
    int frames = 0;
    Step st = Step::None;
    while ((st = s.Next(0, true, false)) == Step::None && frames < 100) ++frames;
    CHECK(st == Step::Read);
    CHECK(frames == ProbeSchedule::kMaxWaitFrames - 1);
}

TEST_CASE("Depth probe: dropped and restarted") {
    ProbeSchedule s;
    CHECK(s.Next(5.0, true, false) == Step::Issue);
    s.Drop();  // could not be queued / surfaces released
    CHECK_FALSE(s.pending);
    CHECK(s.Next(5.1, true, true) == Step::None);  // waits for the schedule, no read of a dropped copy
    s.Restart();                                    // new depth texture
    CHECK(s.Next(5.2, false, false) == Step::Issue);
}

TEST_CASE("Listener names: file name without its folders") {
    CHECK(std::string(perflogic::BaseName("D:\\dev\\src\\fixes\\gearscroll.cpp")) == "gearscroll.cpp");
    CHECK(std::string(perflogic::BaseName("src/fixes/hud.cpp")) == "hud.cpp");
    CHECK(std::string(perflogic::BaseName("plain.cpp")) == "plain.cpp");
    CHECK(std::string(perflogic::BaseName("")) == "");
}

TEST_CASE("Slowest listener of a frame") {
    perflogic::Slowest s;
    CHECK(s.site == nullptr);
    s.Note("a.cpp", 1, 10);
    s.Note("b.cpp", 2, 50);
    s.Note("c.cpp", 3, 20);
    CHECK(std::string(s.site) == "b.cpp");
    CHECK(s.line == 2);
    CHECK(s.ticks == 50);
    s.Note("d.cpp", 4, 50);  // a tie keeps the first
    CHECK(s.line == 2);
}

TEST_CASE("Listener's own time leaves out the game work it started") {
    CHECK(perflogic::OwnTicks(100, 0) == 100);
    CHECK(perflogic::OwnTicks(100, 97) == 3);   // a Soul Splitter split: almost all of it is the game's
    CHECK(perflogic::OwnTicks(100, 100) == 0);
    CHECK(perflogic::OwnTicks(100, 120) == 0);  // never below 0 (QPC reads in a different order)
}
