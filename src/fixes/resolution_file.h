#pragma once
// Reads the Video Resolution from the game's options file (options.dopt). Pure (unit tested).
//
// Layout (written by 0x14077F380, read by 0x14077EA94): "DOPT", a byte (stream byte order flag, 0 here), the version
// (uint32, 13 in the Deathinitive Edition), then one byte per option from offset 9 (volumes, toggles; Fullscreen at 0x17,
// VSync at 0x18), then uint32s: gamma at 0x21, height at 0x25, width at 0x29, then a float at 0x2D. Little-endian.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace fixes::resolution {
struct FileResolution {
    bool ok = false;
    int width = 0, height = 0;
    bool fullscreen = false;
    bool vsync = false;
    int version = 0;
};

inline uint32_t ReadU32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

inline FileResolution ParseOptions(const uint8_t* data, size_t size) {
    FileResolution r;
    if (!data || size < 0x2D || std::memcmp(data, "DOPT", 4) != 0 || data[4] != 0) return r;
    r.version = static_cast<int>(ReadU32(data + 5));
    if (r.version < 0xB || r.version > 0x40) return r;  // the reader refuses below 11
    int h = static_cast<int>(ReadU32(data + 0x25));
    int w = static_cast<int>(ReadU32(data + 0x29));
    if (w < 640 || h < 480 || w > 16384 || h > 16384) return r;
    r.width = w;
    r.height = h;
    r.fullscreen = data[0x17] != 0;
    r.vsync = data[0x18] != 0;
    r.ok = true;
    return r;
}
}  // namespace fixes::resolution
