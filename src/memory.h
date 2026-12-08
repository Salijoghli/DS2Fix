#pragma once
#include <cstdint>
#include <string_view>

struct PatchSpec;

namespace memory {
uintptr_t ModuleBase();

// IDA-style pattern scanned over the main module's executable sections. Returns 0 if not found or if the
// pattern matches more than once.
uintptr_t FindPattern(std::string_view pattern);

// Resolves a PatchSpec to the hooked instruction's address (0 on failure) and logs a warning if it differs
// from the expected address.
uintptr_t Resolve(const PatchSpec& spec);
// Target of a rip-relative instruction at `insn` (call rel32, lea/mov [rip+disp32]): disp32 at insn+dispOffset.
uintptr_t RelTarget(uintptr_t insn, int dispOffset, int insnLength);
// The game object at p looks real: p is readable committed memory and its first 8 bytes (the vtable) point into a
// loaded module image. For pointers read out of game structures whose layout is a guess (test probes): a value that
// is not an object is refused here instead of faulting (and logging a first-chance exception) inside a guarded call.
bool LooksLikeObject(const void* p);
// [p, p + n) is committed readable memory (no guard page): reading it doesn't fault. For game objects DS2Fix keeps a
// pointer to between frames (freed with their world): checked before the read instead of faulting inside a guard.
bool Readable(const void* p, size_t n);
}  // namespace memory
