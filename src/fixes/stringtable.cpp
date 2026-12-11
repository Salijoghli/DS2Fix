// The game's interned-string table, rebuilt with more buckets.
//
// Every name the game copies, compares or releases goes through one global hash table (0x1400FA3D4 builds it): an
// AddRef / lookup / release takes its spinlock, finds the key's bucket ((uint32)key % count, `div dword [table]`) and
// walks the chain. The bucket count is fixed at 3,001 at creation and never grows; in play it holds ~46,600 strings,
// so a lookup visits 8.8 nodes on average (chains up to 31). The Soul Splitter split spends 8.6 % of its time there
// (cloning Death's inventory copies every name in it, twice), and every other thread that copies names waits on the
// same spinlock (docs/development.md Performance, item 2).
//
// Fix: on a game-thread tick, once the table holds more strings than buckets, a bigger bucket array (a prime, at most
// one string per two buckets: 98,317 for the count in play) is allocated with the game's own allocator (its exit
// teardown frees it the same way), every chain is relinked into it under the table's own spinlock, and the old array
// is freed. The nodes, their indices and every string stay where they are; only the bucket array and the count
// change, and every reader of those (0x1400FA47C / FA510 / FA674 / FA71C / FAC54, the exit teardown 0x1400B4924)
// takes the same lock or runs at exit. stringtablelogic.h decides and relinks (tests/test_stringtable.cpp).
// F2 Dev > Testing "Interned-string table: more buckets" (on); off rebuilds the game's 3,001 buckets.

#include "fixes/stringtable.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstdint>

#include "fixes/framelimiter.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "stringtablelogic.h"

namespace fixes::stringtable {
namespace {
namespace st = ::stringtable;

constexpr int kCount = 0x00, kBuckets = 0x08, kNodes = 0x10, kNodeSize = 0x18, kStrings = 0x24, kLock = 0x28;
constexpr uint64_t kCheckEvery = 60;  // frames between checks

using AllocFn = void*(__fastcall*)(int heap, int flags, size_t size, int align, void* a5, int a6, const char* file,
                                   int line);
using FreeFn = void(__fastcall*)(int heap, void* p, const char* file, int line);

std::atomic<bool> g_on{true};
uintptr_t* g_tablePtr = nullptr;  // the game's global (null until the game builds the table)
AllocFn g_alloc = nullptr;
FreeFn g_free = nullptr;
uint64_t g_lastCheck = 0;
int g_rebuilds = 0, g_failed = 0;

void Lock(volatile long* l) {
    for (int spins = 0; _InterlockedCompareExchange(l, 1, 0) != 0; ++spins) {
        if (spins < 64)
            _mm_pause();
        else
            Sleep(0);
    }
}
void Unlock(volatile long* l) { _InterlockedExchange(l, 0); }

struct Result {
    bool ok = false;
    uint32_t from = 0, to = 0, strings = 0;
    int64_t moved = 0;
    double before = 0, after = 0, lockedMs = 0;
};

// Runs under the table's lock: relink into nb (nn buckets) and swap it in; the old array comes back in *old.
Result SwapIn(uintptr_t t, int32_t* nb, uint32_t nn, int32_t** old) {
    Result r;
    *old = nullptr;
    __try {
        auto* ob = *reinterpret_cast<int32_t**>(t + kBuckets);
        uint32_t on = *reinterpret_cast<uint32_t*>(t + kCount);
        auto* nodes = *reinterpret_cast<st::Node**>(t + kNodes);
        int32_t size = *reinterpret_cast<int32_t*>(t + kNodeSize);
        r.from = on;
        r.to = nn;
        r.strings = *reinterpret_cast<uint32_t*>(t + kStrings);
        if (!ob || !nodes || size <= 0 || on == 0) return r;
        if (g_rebuilds < 4) r.before = st::ProbesPerLookup(ob, on, nodes, static_cast<uint32_t>(size));
        r.moved = st::Relink(ob, on, nodes, static_cast<uint32_t>(size), nb, nn);
        if (r.moved < 0) return r;
        *reinterpret_cast<int32_t**>(t + kBuckets) = nb;
        *reinterpret_cast<uint32_t*>(t + kCount) = nn;
        *old = ob;
        r.ok = true;
        if (g_rebuilds < 4) r.after = st::ProbesPerLookup(nb, nn, nodes, static_cast<uint32_t>(size));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r.ok = false;
        *old = nullptr;
    }
    return r;
}

void Rebuild(uintptr_t t, uint32_t nn) {
    auto* nb = static_cast<int32_t*>(g_alloc(1, 0, size_t{nn} * 4, 0, nullptr, 0, nullptr, 0));
    if (!nb) {
        if (++g_failed <= 3) logger::Info("StringTable: no memory for {} buckets", nn);
        return;
    }
    auto* lock = reinterpret_cast<volatile long*>(t + kLock);
    LARGE_INTEGER q0, q1, q2, fq;
    QueryPerformanceCounter(&q0);
    Lock(lock);
    QueryPerformanceCounter(&q1);
    int32_t* old = nullptr;
    Result r = SwapIn(t, nb, nn, &old);
    Unlock(lock);
    QueryPerformanceCounter(&q2);
    QueryPerformanceFrequency(&fq);
    r.lockedMs = 1000.0 * (q2.QuadPart - q1.QuadPart) / fq.QuadPart;
    if (!r.ok) {
        g_free(1, nb, nullptr, 0);
        if (++g_failed <= 3)
            logger::Info("StringTable: rebuild {} -> {} buckets refused (a chain didn't check out); the game's table "
                         "is unchanged", r.from, nn);
        return;
    }
    if (old) g_free(1, old, nullptr, 0);
    ++g_rebuilds;
    if (g_rebuilds <= 4 || g_rebuilds % 20 == 0)
        logger::Info("StringTable: {} strings, buckets {} -> {} ({} nodes relinked in {:.2f} ms under the table's lock, "
                     "waited {:.2f} ms for it); nodes per lookup {:.1f} -> {:.1f}", r.strings, r.from, r.to, r.moved,
                     r.lockedMs, 1000.0 * (q1.QuadPart - q0.QuadPart) / fq.QuadPart, r.before, r.after);
}

void OnTick() {
    uint64_t f = framelimiter::Frame();
    if (f - g_lastCheck < kCheckEvery || g_failed >= 3) return;
    g_lastCheck = f;
    uintptr_t t = 0;
    uint32_t buckets = 0, strings = 0;
    __try {
        t = *g_tablePtr;
        if (!t) return;
        buckets = *reinterpret_cast<uint32_t*>(t + kCount);
        strings = *reinterpret_cast<uint32_t*>(t + kStrings);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    uint32_t nn = st::NewBuckets(g_on.load(std::memory_order_relaxed), buckets, strings);
    if (nn) Rebuild(t, nn);
}
}  // namespace

bool Enabled() { return g_on.load(std::memory_order_relaxed); }
void SetEnabled(bool on) {
    g_on.store(on, std::memory_order_relaxed);
    g_lastCheck = 0;
    logger::Info("StringTable: more buckets {}", on ? "on" : "off (the game's 3,001)");
}

void Install() {
    uintptr_t ctor = memory::Resolve(patches::kStringTableCtor);
    uintptr_t get = memory::Resolve(patches::kStringTableGet);
    uintptr_t rel = memory::Resolve(patches::kStringTableRelease);
    if (!ctor || !get || !rel || *reinterpret_cast<uint8_t*>(ctor) != 0xE8 ||
        *reinterpret_cast<uint8_t*>(rel) != 0xE8) {
        logger::Info("StringTable: NOT installed (the string table's code was not found)");
        return;
    }
    g_alloc = reinterpret_cast<AllocFn>(memory::RelTarget(ctor, 1, 5));
    g_free = reinterpret_cast<FreeFn>(memory::RelTarget(rel, 1, 5));
    g_tablePtr = reinterpret_cast<uintptr_t*>(memory::RelTarget(get, 3, 7));
    framelimiter::AddTickListener(OnTick);
    logger::Info("StringTable: installed (more buckets once the table outgrows the game's 3,001)");
}
}  // namespace fixes::stringtable
