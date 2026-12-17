#include <doctest/doctest.h>

#include "rendererlogic.h"

using namespace rendererlogic;

namespace {
Record Starting(uint64_t session, int unclear = 0) {
    Record r;
    r.state = State::Starting;
    r.pid = 42;
    r.created = 1000;
    r.session = session;
    r.setup = 7;
    r.unclear = unclear;
    return r;
}
}  // namespace

TEST_CASE("Vulkan guard: nothing on record starts on Vulkan") {
    auto d = Decide({}, {1, 7, false});
    CHECK(d.vulkan);
    CHECK(d.reason == Reason::Normal);
    CHECK(d.next.unclear == 0);
}

TEST_CASE("Vulkan guard: a start that died or crashed goes to DirectX 9 and stays there") {
    for (State s : {State::Starting, State::Crashed}) {
        Record r = Starting(1);
        r.state = s;
        auto d = Decide(r, {1, 7, false});
        CHECK_FALSE(d.vulkan);
        CHECK(d.reason == Reason::Failed);
        CHECK(d.next.state == State::Off);
        CHECK(d.next.why == (s == State::Crashed ? Why::Crashed : Why::Died));
        CHECK_FALSE(d.next.told);
        auto again = Decide(d.next, {2, 7, false});  // the next starts, in any Windows session
        CHECK_FALSE(again.vulkan);
        CHECK(again.reason == Reason::StillOff);
        CHECK(again.next.why == d.next.why);
    }
}

TEST_CASE("Vulkan guard: a recorded crash counts even if its process hangs around or Windows restarted") {
    Record r = Starting(1);
    r.state = State::Crashed;
    CHECK_FALSE(Decide(r, {1, 7, true}).vulkan);
    CHECK_FALSE(Decide(r, {2, 7, false}).vulkan);
}

TEST_CASE("Vulkan guard: the game started twice leaves the first one's record alone") {
    auto d = Decide(Starting(1), {1, 7, true});
    CHECK(d.vulkan);
    CHECK(d.reason == Reason::OtherInstance);
}

TEST_CASE("Vulkan guard: Windows shutting down during a start is not a Vulkan failure, twice in a row is") {
    auto d = Decide(Starting(1), {2, 7, false});
    CHECK(d.vulkan);
    CHECK(d.reason == Reason::SessionEnded);
    CHECK(d.next.unclear == 1);
    CHECK_FALSE(Decide(Starting(2, d.next.unclear), {3, 7, false}).vulkan);
}

TEST_CASE("Vulkan guard: another DXVK, graphics card or driver gets another try") {
    Record off;
    off.state = State::Off;
    off.why = Why::NoGpu;
    off.setup = 7;
    CHECK_FALSE(Decide(off, {1, 7, false}).vulkan);
    auto d = Decide(off, {1, 8, false});
    CHECK(d.vulkan);
    CHECK(d.reason == Reason::NewSetup);
    CHECK(Hash("card A, driver 1") != Hash("card A, driver 2"));
    CHECK(Hash("b", Hash("a")) == Hash("ab"));
}

TEST_CASE("Vulkan guard: the game got going with the menu, or after enough frames and time") {
    CHECK_FALSE(Going(0, 0, false));
    CHECK_FALSE(Going(5000, 3, false));  // uncapped loading frames: still early
    CHECK_FALSE(Going(10, 60, false));   // stuck on a black screen
    CHECK(Going(kGoingFrames, kGoingSeconds, false));
    CHECK(Going(1, 0, true));
}

TEST_CASE("Vulkan guard: DirectX 9 is saved as the setting only when the card or driver can't do Vulkan") {
    CHECK(SaveDirectX9(Why::NoGpu));
    CHECK_FALSE(SaveDirectX9(Why::Crashed));  // Vulkan may still work: "Try Vulkan again" stays
    CHECK_FALSE(SaveDirectX9(Why::Died));
    CHECK_FALSE(SaveDirectX9(Why::None));
    CHECK(std::string(SavedToast()).find("Graphics > Renderer") != std::string::npos);
}

TEST_CASE("Vulkan guard: the file reads back, and a damaged one means Vulkan") {
    Record r = Starting(0xFFFFFFFFFFFFFFFFull, 1);
    r.why = Why::None;
    r.told = true;
    Record b = Parse(Write(r));
    CHECK(b.state == State::Starting);
    CHECK(b.pid == 42);
    CHECK(b.created == 1000);
    CHECK(b.session == r.session);
    CHECK(b.setup == 7);
    CHECK(b.unclear == 1);
    CHECK(b.told);
    for (Why w : {Why::Crashed, Why::Died, Why::NoGpu}) {
        Record o;
        o.state = State::Off;
        o.why = w;
        std::string text = Write(o);
        CHECK(Parse(text).state == State::Off);
        CHECK(Parse(text).why == w);
        CHECK(text.find("Try Vulkan again") != std::string::npos);
        CHECK(Toast(w).find("Try Vulkan again") != std::string::npos);
    }
    for (const char* bad : {"", "state=", "state=what\npid=1", "garbage", "\n\n", "state"}) {
        CHECK(Parse(bad).state == State::None);
        CHECK(Decide(Parse(bad), {1, 7, false}).vulkan);
    }
    CHECK(Parse("state=starting\nunclear=99999999999").unclear == 0);
}
