#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <thread>

#include "xaudiogatelogic.h"

using namespace std::chrono_literals;
using xaudiogate::Gate;

namespace {
int g_engine, g_engine2;
}

TEST_CASE("xaudio gate: a mixing-thread report is skipped only while another report for its engine runs") {
    Gate g;
    CHECK(g.MixerEnter(&g_engine));  // alone: runs
    g.MixerLeave(&g_engine);
    g.OtherEnter(&g_engine);
    CHECK_FALSE(g.MixerEnter(&g_engine));  // the session's report is running: skipped
    CHECK(g.MixerEnter(&g_engine2));       // another engine isn't affected
    g.MixerLeave(&g_engine2);
    g.OtherLeave(&g_engine);
    CHECK(g.MixerEnter(&g_engine));  // over: runs again
    CHECK(g.MixerInside(&g_engine));
    g.MixerLeave(&g_engine);
    CHECK_FALSE(g.MixerInside(&g_engine));
}

TEST_CASE("xaudio gate: unbalanced leaves and many engines don't break it") {
    Gate g;
    g.OtherLeave(&g_engine);  // never entered
    g.MixerLeave(&g_engine);
    CHECK(g.MixerEnter(&g_engine));
    g.MixerLeave(&g_engine);
    int engines[12];
    for (int& e : engines) g.OtherEnter(&e);  // more than the table holds: the rest run as before the fix
    CHECK_FALSE(g.MixerEnter(&engines[0]));
    CHECK(g.MixerEnter(&engines[11]));
    g.MixerLeave(&engines[11]);
    for (int& e : engines) g.OtherLeave(&e);
    CHECK(g.MixerEnter(&engines[0]));
    g.MixerLeave(&engines[0]);
}

// A model of XAudio2 2.7's CLeapSystem::OnCriticalError: every report takes the engine lock; a report from another
// thread then waits for the mixing thread to exit while holding it (StopGraph). The session's report comes first and
// the mixing thread's failed pass reports while it waits: without the gate the mixing thread can't take the lock and
// never exits (each wait here gives up after a timeout and counts as the hang).
namespace {
struct Model {
    std::timed_mutex engineLock;
    std::promise<void> mixerExit;
    std::shared_future<void> exited = mixerExit.get_future().share();
    std::atomic<bool> sessionInside{false}, hung{false};

    void SessionOrig() {
        std::lock_guard lock(engineLock);
        sessionInside = true;
        if (exited.wait_for(300ms) != std::future_status::ready) hung = true;  // StopGraph's wait
    }
    void MixerOrig() {
        if (!engineLock.try_lock_for(300ms)) {
            hung = true;
            return;
        }
        engineLock.unlock();
    }
};

bool RunSessionFirst(bool gated) {
    Model m;
    Gate g;
    auto pause = [] { std::this_thread::sleep_for(1ms); };
    std::thread session([&] {
        if (gated) xaudiogate::Report(g, &g_engine, false, [&] { m.SessionOrig(); }, pause);
        else m.SessionOrig();
    });
    while (!m.sessionInside) std::this_thread::sleep_for(1ms);
    std::thread mixer([&] {
        if (gated) xaudiogate::Report(g, &g_engine, true, [&] { m.MixerOrig(); }, pause);
        else m.MixerOrig();
        m.mixerExit.set_value();  // the thread ends after its report
    });
    mixer.join();
    session.join();
    return m.hung;
}
}  // namespace

TEST_CASE("xaudio gate: the session report first, the mixing thread failing during it (issue #1)") {
    CHECK(RunSessionFirst(false));        // the model hangs as XAudio2 did
    CHECK_FALSE(RunSessionFirst(true));   // through the gate: no hang
}

TEST_CASE("xaudio gate: the mixing thread first, the session report waits for it") {
    Model m;
    Gate g;
    auto pause = [] { std::this_thread::sleep_for(1ms); };
    std::atomic<bool> mixerIn{false}, release{false};
    std::thread mixer([&] {
        bool ran = xaudiogate::Report(g, &g_engine, true, [&] {
            std::lock_guard lock(m.engineLock);  // its own report: lock, no wait
            mixerIn = true;
            while (!release) std::this_thread::sleep_for(1ms);
        }, pause);
        CHECK(ran);
        m.mixerExit.set_value();
    });
    while (!mixerIn) std::this_thread::sleep_for(1ms);
    std::atomic<bool> sessionDone{false};
    std::thread session([&] {
        xaudiogate::Report(g, &g_engine, false, [&] { m.SessionOrig(); }, pause);
        sessionDone = true;
    });
    std::this_thread::sleep_for(20ms);
    CHECK_FALSE(m.sessionInside);  // held at the gate, not inside the engine lock
    release = true;
    mixer.join();
    session.join();
    CHECK(sessionDone);
    CHECK_FALSE(m.hung);
}
