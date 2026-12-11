#include <doctest/doctest.h>

#include <vector>

#include "stringtablelogic.h"

using namespace stringtable;

namespace {
// A table as the game builds it: nodes pushed at the head of their bucket.
struct Table {
    std::vector<int32_t> buckets;
    std::vector<Node> nodes;
    explicit Table(uint32_t n) : buckets(n, kEnd) {}
    void Add(uint64_t key) {
        Node nd{};
        uint32_t b = Bucket(key, static_cast<uint32_t>(buckets.size()));
        nd.next = buckets[b];
        nd.key = key;
        nodes.push_back(nd);
        buckets[b] = static_cast<int32_t>(nodes.size() - 1);
    }
    // The game's lookup (0x1400FA674): the node index of key, or kEnd.
    int32_t Find(uint64_t key) const {
        for (int32_t i = buckets[Bucket(key, static_cast<uint32_t>(buckets.size()))]; i != kEnd; i = nodes[i].next)
            if (nodes[i].key == key) return i;
        return kEnd;
    }
};
uint64_t KeyOf(uint32_t i) { return 0x9E3779B97F4A7C15ull * (i + 1) ^ (uint64_t{i} << 40); }
}  // namespace

TEST_CASE("stringtable: bucket count for the string count") {
    CHECK(TargetBuckets(0) == 3001);
    CHECK(TargetBuckets(1500) == 3001);
    CHECK(TargetBuckets(1501) == 6151);
    CHECK(TargetBuckets(46570) == 98317);  // the count measured in play: load 0.47
    CHECK(TargetBuckets(5000000) == kMaxBuckets);
}

TEST_CASE("stringtable: when to rebuild") {
    CHECK(NewBuckets(true, kGameBuckets, 46570) == 98317);  // the game's table in play: grow
    CHECK(NewBuckets(true, 98317, 46570) == 0);             // already grown
    CHECK(NewBuckets(true, 98317, 98317) == 0);             // load 1: still fine
    CHECK(NewBuckets(true, 98317, 98318) == 393241);        // more strings than buckets: grow again
    CHECK(NewBuckets(true, kGameBuckets, 2000) == 0);       // a small table: leave the game's
    CHECK(NewBuckets(true, kMaxBuckets, 5000000) == 0);     // nothing bigger
    CHECK(NewBuckets(false, 98317, 46570) == kGameBuckets);  // off: back to the game's size
    CHECK(NewBuckets(false, kGameBuckets, 46570) == 0);
}

TEST_CASE("stringtable: relink keeps every string findable") {
    Table t(kGameBuckets);
    const uint32_t n = 20000;
    for (uint32_t i = 0; i < n; ++i) t.Add(KeyOf(i));
    double before = ProbesPerLookup(t.buckets.data(), kGameBuckets, t.nodes.data(), n);
    CHECK(before > 3.0);

    std::vector<int32_t> nb(TargetBuckets(n));
    CHECK(Relink(t.buckets.data(), kGameBuckets, t.nodes.data(), n, nb.data(), static_cast<uint32_t>(nb.size())) == n);
    t.buckets = nb;
    for (uint32_t i = 0; i < n; ++i) REQUIRE(t.Find(KeyOf(i)) == static_cast<int32_t>(i));
    CHECK(t.Find(KeyOf(n + 7)) == kEnd);
    double after = ProbesPerLookup(t.buckets.data(), static_cast<uint32_t>(nb.size()), t.nodes.data(), n);
    CHECK(after < 1.5);

    // and back to the game's size
    std::vector<int32_t> back(kGameBuckets);
    CHECK(Relink(t.buckets.data(), static_cast<uint32_t>(t.buckets.size()), t.nodes.data(), n, back.data(),
                 kGameBuckets) == n);
    t.buckets = back;
    for (uint32_t i = 0; i < n; ++i) REQUIRE(t.Find(KeyOf(i)) == static_cast<int32_t>(i));
}

TEST_CASE("stringtable: free nodes (not in a bucket) are left alone") {
    Table t(7);
    for (uint32_t i = 0; i < 10; ++i) t.Add(KeyOf(i));
    // node 3 taken out of its chain and put on a free list, as the release (0x1400FA71C) does
    uint32_t b = Bucket(KeyOf(3), 7);
    int32_t* link = &t.buckets[b];
    while (*link != 3) link = &t.nodes[*link].next;
    *link = t.nodes[3].next;
    t.nodes[3].next = 1234;  // the free list's own link: must not be followed or changed
    std::vector<int32_t> nb(13);
    CHECK(Relink(t.buckets.data(), 7, t.nodes.data(), 10, nb.data(), 13) == 9);
    CHECK(t.nodes[3].next == 1234);
}

TEST_CASE("stringtable: a broken chain changes nothing") {
    Table t(5);
    for (uint32_t i = 0; i < 8; ++i) t.Add(KeyOf(i));
    auto nodes = t.nodes;
    std::vector<int32_t> nb(11, 77);
    SUBCASE("index out of range") {
        t.nodes[t.buckets[Bucket(KeyOf(7), 5)]].next = 99;
        nodes = t.nodes;
        CHECK(Relink(t.buckets.data(), 5, t.nodes.data(), 8, nb.data(), 11) == -1);
    }
    SUBCASE("a loop") {
        int32_t head = t.buckets[Bucket(KeyOf(7), 5)];
        t.nodes[head].next = head;
        nodes = t.nodes;
        CHECK(Relink(t.buckets.data(), 5, t.nodes.data(), 8, nb.data(), 11) == -1);
        CHECK(ProbesPerLookup(t.buckets.data(), 5, t.nodes.data(), 8) < 0);
    }
    for (size_t i = 0; i < nodes.size(); ++i) CHECK(t.nodes[i].next == nodes[i].next);
    for (int32_t v : nb) CHECK(v == 77);
    CHECK(Relink(nullptr, 5, t.nodes.data(), 8, nb.data(), 11) == -1);
}
