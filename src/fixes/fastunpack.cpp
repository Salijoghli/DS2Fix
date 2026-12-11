// Faster unpacking in loads (F2 Testing switch "Loads: faster unpacking (zlib-ng)", on by default).
//
// The game's archives (media.upak, maps.upak, anim_streams.upak) hold zlib streams, megabytes each, unpacked by the
// zlib 1.2.5 inflate linked into Darksiders2.exe (patches kInflateInit / kInflate / kInflateEnd). The archive stream
// reader (0x1401057D4) feeds it from the file and asks for output in pieces (flush 0, or Z_SYNC_FLUSH once its input
// ran out); it runs on the loader thread, and on a loading screen about two thirds of that thread's CPU time is in
// inflate / inflate_fast (sampled 2026-12-11: 1.5-1.8 s of a 5 s travel). The files themselves come from the Windows
// file cache, so the unpacking is the loader's work.
//
// DS2Fix hooks the three entries the game calls. A stream the game opens while the switch is on is set up by zlib-ng
// (zlib-compatible build: the same z_stream layout, checked by test_fastunpack, and the same zalloc / zfree the
// game put in the stream); inflate and inflateEnd go to zlib-ng for streams whose state it made (unpacklogic::
// OwnedByNg: zlib-ng's state points back to its stream, the game's starts with two small ints) and to the game's own
// code for every other stream. So switching mid-load is safe: open streams finish with the inflate that started them.
// Offline check (2026-12-11, 246 streams / 838 MB of the game's archives, fed and drained as the reader does): the
// output is identical byte for byte, 1.7x as fast (MSVC build of zlib 1.2.5: 7.2 s, zlib-ng 2.3.3: 4.2 s).
// A self-test at install (a known stream through zlib-ng) keeps the game's inflate if zlib-ng doesn't work.
// Every inflate call is timed (two QueryPerformanceCounter reads; ~35,000 calls per GB), for loadtimes' log line.
#include "fixes/fastunpack.h"

#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstring>

#include <safetyhook.hpp>
#include <zlib.h>

#include "inlinehook.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "unpacklogic.h"

namespace fixes::fastunpack {
namespace {
namespace ul = unpacklogic;
static_assert(sizeof(z_stream) == ul::kStreamSize);
static_assert(offsetof(z_stream, state) == ul::kState);
static_assert(offsetof(z_stream, avail_out) == ul::kAvailOut);

std::atomic<bool> g_on{true};
bool g_installed = false;
// Never destroyed: at exit a loader thread may still be inside a zlib-ng stream, which the game's inflate can't read.
SafetyHookInline& g_initHook = *new SafetyHookInline;
SafetyHookInline& g_inflateHook = *new SafetyHookInline;
SafetyHookInline& g_endHook = *new SafetyHookInline;

LARGE_INTEGER g_freq{};
std::atomic<int64_t> g_ticks{0};
std::atomic<uint64_t> g_out{0}, g_calls{0}, g_ngCalls{0}, g_workerCalls{0};
std::atomic<DWORD> g_gameTid{0};

int64_t Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

int InitDetour(z_stream* strm) {
    if (strm && g_installed && g_on.load(std::memory_order_relaxed)) {
        int r = inflateInit(strm);  // zlib-ng; it keeps the zalloc / zfree / opaque the caller set
        if (r == Z_OK) return r;
    }
    return g_initHook.call<int>(strm);
}

int InflateDetour(z_stream* strm, int flush) {
    int64_t t0 = Now();
    unsigned outBefore = strm ? strm->avail_out : 0;
    bool ng = ul::OwnedByNg(strm);
    int r = ng ? inflate(strm, flush) : g_inflateHook.call<int>(strm, flush);
    g_ticks.fetch_add(Now() - t0, std::memory_order_relaxed);
    if (strm && strm->avail_out < outBefore) g_out.fetch_add(outBefore - strm->avail_out, std::memory_order_relaxed);
    g_calls.fetch_add(1, std::memory_order_relaxed);
    if (ng) g_ngCalls.fetch_add(1, std::memory_order_relaxed);
    if (GetCurrentThreadId() != g_gameTid.load(std::memory_order_relaxed))
        g_workerCalls.fetch_add(1, std::memory_order_relaxed);
    return r;
}

int EndDetour(z_stream* strm) {
    if (ul::OwnedByNg(strm)) return inflateEnd(strm);
    return g_endHook.call<int>(strm);
}

// "DS2Fix" as zlib compresses it: zlib-ng must give it back before the game's streams are handed to it.
bool SelfTest() {
    static const unsigned char kPacked[] = {0x78, 0x9c, 0x73, 0x09, 0x36, 0x72, 0xcb, 0xac, 0x00, 0x00, 0x06, 0x21, 0x01, 0xf1};
    unsigned char out[16] = {};
    z_stream s{};
    if (inflateInit(&s) != Z_OK) return false;
    s.next_in = const_cast<unsigned char*>(kPacked);
    s.avail_in = sizeof kPacked;
    s.next_out = out;
    s.avail_out = sizeof out;
    int r = inflate(&s, Z_SYNC_FLUSH);
    bool owned = ul::OwnedByNg(&s);
    inflateEnd(&s);
    return r == Z_STREAM_END && owned && s.total_out == 6 && std::memcmp(out, "DS2Fix", 6) == 0;
}
}  // namespace

bool Enabled() { return g_on.load(); }
void SetEnabled(bool on) {
    g_on = on;
    logger::Info("FastUnpack: {} for streams opened from now on", on ? "zlib-ng" : "the game's inflate");
}
bool Installed() { return g_installed; }

Totals Get() {
    Totals t;
    t.seconds = g_freq.QuadPart ? static_cast<double>(g_ticks.load()) / static_cast<double>(g_freq.QuadPart) : 0.0;
    t.bytesOut = g_out.load();
    t.calls = g_calls.load();
    t.ngCalls = g_ngCalls.load();
    t.workerCalls = g_workerCalls.load();
    return t;
}

void SetGameThread(unsigned long tid) {
    if (g_gameTid.load(std::memory_order_relaxed) != tid) g_gameTid.store(tid, std::memory_order_relaxed);
}

void Install() {
    QueryPerformanceFrequency(&g_freq);
    uintptr_t init = memory::Resolve(patches::kInflateInit), inf = memory::Resolve(patches::kInflate),
              end = memory::Resolve(patches::kInflateEnd);
    if (!init || !inf || !end) {
        logger::Info("FastUnpack: the game's inflate not found (init {:#x}, inflate {:#x}, end {:#x}); not installed",
                     init, inf, end);
        return;
    }
    bool selfTest = SelfTest();
    if (!selfTest) {
        logger::Info("FastUnpack: zlib-ng {} failed its self-test; the game's inflate stays", ZLIBNG_VERSION);
        return;
    }
    // inflate and inflateEnd first: once inflateInit hands out zlib-ng streams, both must already route them.
    bool ok = hooks::Inline(g_inflateHook, reinterpret_cast<void*>(inf), reinterpret_cast<void*>(&InflateDetour)) &&
              hooks::Inline(g_endHook, reinterpret_cast<void*>(end), reinterpret_cast<void*>(&EndDetour));
    if (ok) {
        g_installed = true;
        ok = hooks::Inline(g_initHook, reinterpret_cast<void*>(init), reinterpret_cast<void*>(&InitDetour));
        if (!ok) g_installed = false;  // inflate / inflateEnd stay hooked: they pass the game's streams through
    }
    logger::Info("FastUnpack: {} (zlib-ng {}, {})", ok ? "installed" : "hooks FAILED, the game's inflate stays",
                 ZLIBNG_VERSION, g_on.load() ? "on" : "off");
}
}  // namespace fixes::fastunpack
