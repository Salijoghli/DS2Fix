#pragma once
// The game's interned-string table (fixes/stringtable.cpp): the decisions and the relink, pulled out of the fix so
// they can be tested offline (tests/test_stringtable.cpp). Pure logic over plain arrays.
//
// The table (0x1400FA3D4 builds it, one global): +0x00 bucket count (3,001, fixed at creation), +0x08 the buckets
// (int32 node index, -1 = empty), +0x10 the node array (32-byte nodes: +0x00 int32 next index, +0x08 uint64 key,
// +0x10 the string, +0x18 reference count), +0x18 its size, +0x20 the free list, +0x24 the string count, +0x28 its
// spinlock. A key's bucket is (uint32)key % bucket count (`div dword [table]` in every lookup).
#include <cstddef>
#include <cstdint>

namespace stringtable {

constexpr uint32_t kGameBuckets = 3001;  // the game's own size (0x1400FA3F5)
constexpr int32_t kEnd = -1;             // empty bucket / end of a chain
constexpr uint32_t kMaxBuckets = 1572869;

// Hash table primes, each about twice the one before.
constexpr uint32_t kPrimes[] = {3001, 6151, 12289, 24593, 49157, 98317, 196613, 393241, 786433, kMaxBuckets};

// The bucket count for `count` strings: the smallest listed prime with at most one string per two buckets.
inline uint32_t TargetBuckets(uint32_t count) {
    for (uint32_t p : kPrimes)
        if (p >= 2ull * count) return p;
    return kMaxBuckets;
}

// When to rebuild. On: grow once there are more strings than buckets (to TargetBuckets: load at most 0.5 after);
// off: back to the game's size. 0 = leave it.
inline uint32_t NewBuckets(bool on, uint32_t buckets, uint32_t count) {
    if (!on) return buckets == kGameBuckets ? 0 : kGameBuckets;
    if (count <= buckets) return 0;
    uint32_t t = TargetBuckets(count);
    return t > buckets ? t : 0;
}

struct Node {  // the game's node layout (32 bytes)
    int32_t next;
    int32_t pad;
    uint64_t key;
    void* str;
    uint32_t refs;
    uint32_t pad2;
};
static_assert(sizeof(Node) == 32);

inline uint32_t Bucket(uint64_t key, uint32_t buckets) { return static_cast<uint32_t>(key) % buckets; }

// Moves every node in the old buckets' chains into `nb` (nn buckets, filled here). nodes / size: the node array.
// Nothing is changed when a chain is broken (an index out of range, or more nodes than the array holds): returns -1;
// else the number of nodes moved. The nodes' `next` fields are rewritten only after the whole old table was checked.
inline int64_t Relink(const int32_t* ob, uint32_t on, Node* nodes, uint32_t size, int32_t* nb, uint32_t nn) {
    if (!ob || !nodes || !nb || on == 0 || nn == 0) return -1;
    uint64_t seen = 0;
    for (uint32_t b = 0; b < on; ++b) {
        for (int32_t i = ob[b]; i != kEnd; i = nodes[i].next) {
            if (i < 0 || static_cast<uint32_t>(i) >= size || ++seen > size) return -1;
        }
    }
    for (uint32_t b = 0; b < nn; ++b) nb[b] = kEnd;
    for (uint32_t b = 0; b < on; ++b) {
        int32_t i = ob[b];
        while (i != kEnd) {
            int32_t next = nodes[i].next;
            uint32_t to = Bucket(nodes[i].key, nn);
            nodes[i].next = nb[to];
            nb[to] = i;
            i = next;
        }
    }
    return static_cast<int64_t>(seen);
}

// Average nodes visited by a successful lookup (each string looked up once): for the log. -1: a broken chain.
inline double ProbesPerLookup(const int32_t* b, uint32_t n, const Node* nodes, uint32_t size) {
    uint64_t strings = 0, probes = 0;
    for (uint32_t k = 0; k < n; ++k) {
        uint64_t depth = 0;
        for (int32_t i = b[k]; i != kEnd; i = nodes[i].next) {
            if (i < 0 || static_cast<uint32_t>(i) >= size || strings + depth >= size) return -1.0;
            probes += ++depth;
        }
        strings += depth;
    }
    return strings ? static_cast<double>(probes) / static_cast<double>(strings) : 0.0;
}

}  // namespace stringtable
