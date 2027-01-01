// Inline hooks put in while another thread runs the hooked function (src/inlinehook.h). The detour calls the game's
// function through its hook object, as camera.cpp's matrix hook does; it must find that object filled in from the
// first call on. The 2026-12-10 startup crash: World::GetCameraMatrix got hooked while the game thread drew the title,
// the detour ran before its hook object was assigned, safetyhook's call() on the empty object returned null and the
// game read the camera matrix from address 0 (Darksiders2.exe+0x151CD8).
#include <doctest/doctest.h>

#include <windows.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "inlinehook.h"

namespace {
SafetyHookInline g_hook;
std::atomic<bool> g_stop{false};
std::atomic<long long> g_calls{0};
std::atomic<long long> g_wrong{0};

using Fn = long long (*)(long long);

// The hooked function lives in its own executable allocation, like the game's code is in another module than
// safetyhook: only then does safetyhook make the page non-executable while it writes the jump (a thread running there
// waits and is moved to the trampoline). In the test exe's own image it leaves the page executable, and a thread
// stopped between the first instructions would run the half-written jump.
// x * 2 + 1: lea rax, [rcx + rcx + 1] / ret. One instruction of exactly the jump's 5 bytes: a thread stands before or
// behind the jump, never inside it. (With shorter ones a thread paused between them went on in the middle of the jump
// once the page ran again and crashed the test: 1 to 2 of 100 runs, over half of them on a busy PC.)
Fn MakeTarget() {
    static const unsigned char kCode[] = {0x48, 0x8D, 0x44, 0x09, 0x01, 0xC3};
    void* p = VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!p) return nullptr;
    std::memcpy(p, kCode, sizeof(kCode));
    DWORD old;
    VirtualProtect(p, 0x1000, PAGE_EXECUTE_READ, &old);
    FlushInstructionCache(GetCurrentProcess(), p, sizeof(kCode));
    return reinterpret_cast<Fn>(p);
}

Fn g_target = nullptr;

// The race runs only on a developer PC, not on CI runners (GITHUB_ACTIONS / CI set): there the caller thread now and then
// crashed inside the jump, with the target of several short instructions this test had then (see MakeTarget).
bool RaceAllowed() { return !std::getenv("CI") && !std::getenv("GITHUB_ACTIONS"); }

long long Detour(long long x) { return g_hook.call<long long>(x); }

void Caller() {
    const Fn fn = g_target;
    while (!g_stop.load(std::memory_order_relaxed)) {
        const long long x = g_calls.fetch_add(1, std::memory_order_relaxed) & 0xFFFF;
        if (fn(x) != x * 2 + 1) g_wrong.fetch_add(1, std::memory_order_relaxed);
    }
}

// One round: a thread calls Target in a loop, the hook goes in (by `install`), a few more calls through it, then the
// thread stops and the hook comes out. Returns the calls that got a wrong result.
template <class Install>
long long Rounds(int rounds, Install install) {
    if (!g_target) g_target = MakeTarget();
    REQUIRE(g_target != nullptr);
    g_wrong = 0;
    for (int i = 0; i < rounds; ++i) {
        g_stop = false;
        g_calls = 0;
        std::thread t(Caller);
        while (g_calls.load() < 50) std::this_thread::yield();
        install();
        const long long at = g_calls.load();
        while (g_calls.load() < at + 50) std::this_thread::yield();
        g_stop = true;
        t.join();
        g_hook = {};
    }
    return g_wrong.load();
}
}  // namespace

TEST_CASE("inline hook: the detour never runs before its hook object is filled in") {
    if (!RaceAllowed()) { MESSAGE("skipped on CI (live patching race)"); return; }
    const long long wrong = Rounds(300, [] { REQUIRE(hooks::Inline(g_hook, g_target, &Detour)); });
    CHECK(wrong == 0);
}

TEST_CASE("inline hook: the old way (assigned after the jump went in) for comparison") {
    if (!RaceAllowed()) { MESSAGE("skipped on CI (live patching race)"); return; }
    // Not asserted (a race): shows how often the window is hit on this PC. Any count above 0 is the crash's cause.
    const long long wrong = Rounds(300, [] { g_hook = safetyhook::create_inline(g_target, &Detour); });
    MESSAGE("old create-then-assign: " << wrong << " calls in 300 rounds got the empty hook's result");
}

// Every inline hook in the DLL goes in through hooks::Inline: a module that calls safetyhook::create_inline itself
// brings the race back (shadows.cpp's three visibility diagnostics did, 2026-12-14).
TEST_CASE("inline hook: no module creates an inline hook outside hooks::Inline") {
    namespace fs = std::filesystem;
    const fs::path src = fs::path(DS2FIX_SOURCE_DIR) / "src";
    int files = 0;
    for (const auto& e : fs::recursive_directory_iterator(src)) {
        if (!e.is_regular_file()) continue;
        const auto ext = e.path().extension().string();
        if (ext != ".cpp" && ext != ".h") continue;
        if (e.path().filename() == "inlinehook.h") continue;
        std::ifstream f(e.path(), std::ios::binary);
        std::stringstream ss;
        ss << f.rdbuf();
        ++files;
        CAPTURE(e.path().string());
        CHECK(ss.str().find("safetyhook::create_inline(") == std::string::npos);
    }
    CHECK(files > 50);
}
