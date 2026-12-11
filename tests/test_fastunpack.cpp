#include <doctest/doctest.h>

#include <cstddef>
#include <cstring>
#include <vector>

#include <zlib.h>

#include "loadtimeslogic.h"
#include "unpacklogic.h"

using namespace unpacklogic;

// The hooks pass the game's z_stream (zlib 1.2.5, 64-bit Windows) to zlib-ng as it is: the layouts must be the same.
TEST_CASE("fastunpack: zlib-ng's z_stream has the game's layout") {
    CHECK(sizeof(z_stream) == kStreamSize);
    CHECK(offsetof(z_stream, next_in) == kNextIn);
    CHECK(offsetof(z_stream, avail_in) == kAvailIn);
    CHECK(offsetof(z_stream, next_out) == kNextOut);
    CHECK(offsetof(z_stream, avail_out) == kAvailOut);
    CHECK(offsetof(z_stream, total_out) == kTotalOut);
    CHECK(offsetof(z_stream, state) == kState);
    CHECK(offsetof(z_stream, zalloc) == kZalloc);
    CHECK(offsetof(z_stream, zfree) == kZfree);
    CHECK(offsetof(z_stream, opaque) == kOpaque);
}

TEST_CASE("fastunpack: which inflate owns a stream") {
    CHECK_FALSE(OwnedByNg(nullptr));
    z_stream s{};
    CHECK_FALSE(OwnedByNg(&s));  // no state
    // The game's 1.2.5 state: mode (HEAD = 0 .. 30) and last, then the rest.
    alignas(8) int gameState[16] = {11, 0};
    s.state = reinterpret_cast<internal_state*>(gameState);
    CHECK_FALSE(OwnedByNg(&s));
    z_stream ng{};
    REQUIRE(inflateInit(&ng) == Z_OK);
    CHECK(OwnedByNg(&ng));
    inflateEnd(&ng);
}

namespace {
// Data like the archives': runs, repeats and noise.
std::vector<unsigned char> Sample(size_t n) {
    std::vector<unsigned char> v(n);
    uint32_t x = 12345;
    for (size_t i = 0; i < n; ++i) {
        x = x * 1103515245u + 12345u;
        if ((i / 4096) % 3 == 0) v[i] = static_cast<unsigned char>(x >> 24);           // noise
        else if ((i / 4096) % 3 == 1) v[i] = static_cast<unsigned char>(i % 17);      // short repeats
        else v[i] = i >= 3000 ? v[i - 3000] : 0;                                       // long matches
    }
    return v;
}

// As the game's archive reader (0x1401057D4) drives it: input in pieces (its refill reads 2 KB), output asked for in
// pieces, flush 0 while it has input and Z_SYNC_FLUSH once the input ran out. The stream sits inside a bigger file
// stream: at Z_STREAM_END the reader seeks back by avail_in, so inflate must stop exactly at the stream's end
// (`consumed`: the input bytes it used, with whatever followed the stream in the last piece left unread).
std::vector<unsigned char> Unpack(const std::vector<unsigned char>& packed, size_t inChunk, size_t outChunk, size_t total,
                                  size_t* consumed = nullptr) {
    std::vector<unsigned char> out(total + 64);
    z_stream s{};
    REQUIRE(inflateInit(&s) == Z_OK);
    size_t fed = 0, got = 0;
    int r = Z_OK;
    while (r != Z_STREAM_END) {
        if (s.avail_in == 0 && fed < packed.size()) {
            size_t n = std::min(inChunk, packed.size() - fed);
            s.next_in = const_cast<unsigned char*>(packed.data()) + fed;
            s.avail_in = static_cast<uInt>(n);
            fed += n;
        }
        s.next_out = out.data() + got;
        s.avail_out = static_cast<uInt>(std::min(outChunk, out.size() - got));
        r = inflate(&s, s.avail_in ? Z_NO_FLUSH : Z_SYNC_FLUSH);
        got = static_cast<size_t>(s.next_out - out.data());
        REQUIRE((r == Z_OK || r == Z_STREAM_END));
    }
    CHECK(OwnedByNg(&s));
    if (consumed) *consumed = fed - s.avail_in;
    inflateEnd(&s);
    out.resize(got);
    return out;
}
}  // namespace

TEST_CASE("fastunpack: zlib-ng gives the data back however the reader feeds it") {
    auto data = Sample(300000);
    for (int level : {1, 6, 9}) {
        uLongf size = compressBound(static_cast<uLong>(data.size()));
        std::vector<unsigned char> packed(size);
        REQUIRE(compress2(packed.data(), &size, data.data(), static_cast<uLong>(data.size()), level) == Z_OK);
        packed.resize(size);
        CHECK(Unpack(packed, 65536, 65536, data.size()) == data);
        CHECK(Unpack(packed, 4096, 1, data.size()) == data);
        CHECK(Unpack(packed, 1, 7, data.size()) == data);
        CHECK(Unpack(packed, packed.size(), data.size() + 64, data.size()) == data);
        // Followed by other data in the same file: stops at the stream's own end.
        auto withTail = packed;
        for (int i = 0; i < 5000; ++i) withTail.push_back(static_cast<unsigned char>(i * 7));
        for (size_t in : {size_t{2048}, size_t{1}, size_t{100000}, withTail.size()}) {
            size_t used = 0;
            CHECK(Unpack(withTail, in, 4096, data.size(), &used) == data);
            CHECK(used == packed.size());
        }
    }
}

TEST_CASE("loads: fast start until the loader unpacks") {
    using namespace loadtimeslogic;
    CHECK(StartBoost(true, true, true, -1, 0.5));
    CHECK_FALSE(StartBoost(false, true, true, -1, 0.5));  // switch off
    CHECK_FALSE(StartBoost(true, false, true, -1, 0.5));  // no load
    CHECK_FALSE(StartBoost(true, true, false, -1, 0.5));  // no loading screen in front
    CHECK_FALSE(StartBoost(true, true, true, 1.6, 1.7));  // the loader unpacks: back to the loading cap
    CHECK_FALSE(StartBoost(true, true, true, -1, kBoostMax));  // never longer than kBoostMax
    CHECK(BoostCap(60) == kBoostFps);
    CHECK(BoostCap(0) == kBoostFps);
    CHECK(BoostCap(30) == 0);  // the player holds loading screens at 30: kept
    Record r;
    r.kind = "Restart from checkpoint";
    r.firstUnpack = 0.48;
    r.boostFps = 240;
    CHECK(Format(r).find("first unpack 0.48 s (start at 240 FPS)") != std::string::npos);
}

TEST_CASE("fastunpack: the load line names the inflate") {
    using namespace loadtimeslogic;
    CHECK(std::strcmp(UnpackedBy(10, 0), "the game's zlib") == 0);
    CHECK(std::strcmp(UnpackedBy(10, 10), "zlib-ng") == 0);
    CHECK(std::strcmp(UnpackedBy(10, 4), "zlib-ng and the game's zlib") == 0);
    Record r;
    r.kind = "Restart from checkpoint";
    r.wall = 3;
    r.d.unpackCalls = 100;
    r.d.unpackNgCalls = 100;
    r.d.unpack = 0.95;
    r.d.unpackOut = 400ull * 1024 * 1024;
    r.firstRead = 1.25;
    r.firstUnpack = 1.5;
    std::string s = Format(r);
    CHECK(s.find("| unpacking: 400.0 MB in 0.95 s (zlib-ng)") != std::string::npos);
    CHECK(s.find(", first read 1.25 s, first unpack 1.50 s") != std::string::npos);
    r.d.unpackCalls = 0;
    CHECK(Format(r).find("unpacking") == std::string::npos);
}
