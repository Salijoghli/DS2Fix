#pragma once
// Faster unpacking (src/fixes/fastunpack.cpp): the parts with no game or hook dependencies (unit-tested).
#include <cstddef>

namespace unpacklogic {
// The game's z_stream (zlib 1.2.5 built for 64-bit Windows, where uLong is 32 bits): the hooks hand it to zlib-ng's
// zlib-compatible API unchanged, so these offsets must match zlib-ng's z_stream (checked by the unit test).
inline constexpr size_t kStreamSize = 0x58;
inline constexpr size_t kNextIn = 0x00, kAvailIn = 0x08, kNextOut = 0x10, kAvailOut = 0x18, kTotalOut = 0x1C,
                        kState = 0x28, kZalloc = 0x30, kZfree = 0x38, kOpaque = 0x40;

// Whether a stream's state was set up by zlib-ng: its inflate_state starts with a pointer back to the stream. The
// game's 1.2.5 state starts with two small ints (mode, last), so it never matches. Null stream / state: no.
inline bool OwnedByNg(const void* strm) {
    if (!strm) return false;
    const void* state = *reinterpret_cast<const void* const*>(static_cast<const char*>(strm) + kState);
    if (!state) return false;
    return *reinterpret_cast<const void* const*>(state) == strm;
}
}  // namespace unpacklogic
