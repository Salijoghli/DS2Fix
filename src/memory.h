#pragma once
#include <cstdint>
#include <string_view>

namespace memory {
// IDA-style pattern, e.g. "F3 0F 10 70 ?? F3 0F 59". Scans the main module's image. Returns 0 if not found
// or if the pattern matches more than once.
uintptr_t FindPattern(std::string_view pattern);
uintptr_t ModuleBase();
}  // namespace memory
