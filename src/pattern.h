#pragma once
// Byte-pattern parsing and scanning over a memory buffer. Pure code (no Windows APIs) so it is shared by the
// DLL, the offline patch checker and the unit tests.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace pattern {
using Bytes = std::vector<std::optional<uint8_t>>;  // nullopt = wildcard

// IDA-style: "F3 0F 10 ?? 18", "?" and "??" are wildcards. Returns nullopt on malformed input.
std::optional<Bytes> Parse(std::string_view text);

// All match offsets of `pat` in [data, data + size), up to `maxMatches`.
std::vector<size_t> FindAll(const uint8_t* data, size_t size, const Bytes& pat, size_t maxMatches = 16);
}  // namespace pattern
