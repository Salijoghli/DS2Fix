#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "loadtimeslogic.h"

using namespace loadtimeslogic;

namespace {
Record Make(double wall, double limiterWait, double waitStreaming, double mainSleep, double ioBusy) {
    Record r;
    r.kind = "Restart from checkpoint";
    r.wall = wall;
    r.frames = 300;
    r.maxFrameMs = 40;
    r.d.limiterWait = limiterWait;
    r.d.waitStreaming = waitStreaming;
    r.d.mainSleep = mainSleep;
    r.d.ioBusy = ioBusy;
    return r;
}
}  // namespace

TEST_CASE("loadtimes: counters subtract") {
    Counters a, b;
    a.limiterWait = 3;
    a.reads = 10;
    a.bytes = 1000;
    b.limiterWait = 1;
    b.reads = 4;
    b.bytes = 400;
    a.otherWait = 5;
    b.otherWait = 1.5;
    a.loaderCpu = 2;
    b.loaderCpu = 0.5;
    Counters d = a - b;
    CHECK(d.otherWait == doctest::Approx(3.5));
    CHECK(d.loaderCpu == doctest::Approx(1.5));
    CHECK(d.limiterWait == doctest::Approx(2));
    CHECK(d.reads == 6);
    CHECK(d.bytes == 600);
}

TEST_CASE("loadtimes: what a load was bound by") {
    // Main thread busy nearly all the time.
    CHECK(Bound(Make(5, 0.2, 0, 0.1, 1)).rfind("CPU-bound", 0) == 0);
    // Disk busy most of the time, main thread idle.
    CHECK(Bound(Make(5, 2.0, 0, 0.5, 4)).rfind("I/O-bound", 0) == 0);
    // Main thread idle in the limiter, disk mostly idle: waiting for frames.
    CHECK(Bound(Make(5, 2.5, 0, 0, 1)).rfind("frame-paced", 0) == 0);
    // Streaming done in the limiter's wait is work, not idle time.
    CHECK(Bound(Make(5, 2.5, 2.3, 0, 1)).rfind("CPU-bound", 0) == 0);
    CHECK(Bound(Make(5, 1.2, 0, 0, 1)).rfind("mixed", 0) == 0);
    CHECK(Bound(Make(0, 0, 0, 0, 0)) == "too short to tell");
    // Idle never counts above the wall time.
    CHECK(MainIdle(Make(2, 5, 0, 1, 0)) == doctest::Approx(2));
}

TEST_CASE("loadtimes: log line") {
    Record r = Make(5.25, 1, 0.5, 0.1, 2);
    r.d.slice = 1.0;
    r.d.reads = 100;
    r.d.bytes = 50ull * 1024 * 1024;
    r.d.ioReadTime = 0.5;
    r.screenFrom = 0;
    r.screenTo = 5.2;
    r.queueBusyTo = 4.9;
    r.d.workerSleep = 0.04;
    r.d.loaderCpu = 3.1;
    r.d.otherWait = 7.25;
    std::string s = Format(r);
    CHECK(s.find("loader threads: Sleep 0.04 s, CPU 3.10 s; other threads waited 7.25 s") != std::string::npos);
    CHECK(s.find("Restart from checkpoint 5.25 s, 300 frames (longest 40 ms)") == 0);
    CHECK(s.find("streaming 1.50 s (in the frame limiter's wait 0.50 s)") != std::string::npos);
    CHECK(s.find("100 reads, 50.0 MB, busy 2.00 s (avg read 5.0 ms)") != std::string::npos);
    CHECK(s.find("map loader -, loading screen 0.00-5.20 s, streaming queue empty from 4.90 s") != std::string::npos);
    r.variant = "speed-ups off";
    r.cutOff = true;
    s = Format(r);
    CHECK(s.find("Restart from checkpoint [speed-ups off] 5.25 s (cut off)") == 0);
}

TEST_CASE("loadtimes: streaming every ms in the wait only during a load with the streaming on") {
    CHECK(WaitPollUs(true, true, true, kWaitPollUs) == 250);
    CHECK(WaitPollUs(false, true, true, kWaitPollUs) == 0);  // no load: the timer sleeps to the slot
    CHECK(WaitPollUs(true, false, true, kWaitPollUs) == 0);  // the streaming in the wait off (loadtest "off")
    CHECK(WaitPollUs(true, true, false, kWaitPollUs) == 0);  // the switch off
    CHECK(WaitPollUs(true, true, true, 0) == 0);
    Record r = Make(2.0, 1, 0.5, 0.1, 2);
    r.pollUs = 1000;
    CHECK(Format(r).find(", streaming every 1 ms in the wait") != std::string::npos);
    r.pollUs = 250;
    CHECK(Format(r).find(", streaming every 0.25 ms in the wait") != std::string::npos);
    r.pollUs = 0;
    CHECK(Format(r).find("streaming every") == std::string::npos);
}

TEST_CASE("loadtimes: files, averages, names") {
    std::vector<FileShare> f = {{"a.upak", 10}, {"b.upak", 0}, {"c.bin", 30}, {"d", 20}};
    auto top = TopFiles(f, 2);
    REQUIRE(top.size() == 2);
    CHECK(top[0].name == "c.bin");
    CHECK(top[1].name == "d");
    CHECK(FormatFiles({{"media.upak", 3 * 1024 * 1024}}) == "media.upak 3.0 MB");
    CHECK(Average({}) == 0);
    CHECK(Average({1, 2, 3}) == doctest::Approx(2));
    CHECK(Change(4, 3) == -25);
    CHECK(Change(4, 5) == 25);
    CHECK(Change(0, 5) == 0);
    CHECK(BaseName("D:\\g\\media\\maps.upak") == "maps.upak");
    CHECK(BaseName("worlds.bin") == "worlds.bin");
    CHECK(IsLoadingScreen("ui_core/loadingscreen"));
    CHECK(IsLoadingScreen("ui_core/loadingscreenmainmenu"));
    CHECK_FALSE(IsLoadingScreen("ui_hud/hud"));
    CHECK(IsTitleScreen("ui_shell/startmenu_gamedata"));
    CHECK(IsTitleScreen("ui_shell/mainmenu"));
    CHECK_FALSE(IsTitleScreen("ui_core/loadingscreen"));
}

TEST_CASE("loadtimes: title loads") {
    CHECK(IsTitleLoadKind("save load at the title (behind the main menu)"));
    CHECK(IsTitleLoadKind("Continue (title to game)"));
    CHECK_FALSE(IsTitleLoadKind("Restart from checkpoint"));
    CHECK_FALSE(IsTitleLoadKind("level load (fast travel / area change)"));
}

TEST_CASE("loadtimes: the game's Sleep / wait calls are timed only during loads, the startup or the CPU probe") {
    CHECK_FALSE(TimeCalls(false, false, false));  // gameplay: the hooks pass straight through
    CHECK(TimeCalls(true, false, false));         // a load
    CHECK(TimeCalls(false, true, false));         // the startup
    CHECK(TimeCalls(false, false, true));         // cputest lists the call sites
}
