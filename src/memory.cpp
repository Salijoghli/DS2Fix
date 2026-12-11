#include "memory.h"

#include <windows.h>

#include "buildcheck.h"
#include "diag/diag.h"
#include "log.h"
#include "patches.h"
#include "pattern.h"

namespace memory {
uintptr_t ModuleBase() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

uintptr_t FindPattern(std::string_view text) {
    auto pat = pattern::Parse(text);
    if (!pat) return 0;
    auto base = ModuleBase();
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    uintptr_t found = 0;
    for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        auto start = reinterpret_cast<const uint8_t*>(base + sec->VirtualAddress);
        auto hits = pattern::FindAll(start, sec->Misc.VirtualSize, *pat, 2);
        if (hits.size() > 1 || (found && !hits.empty())) return 0;  // ambiguous
        if (!hits.empty()) found = reinterpret_cast<uintptr_t>(start + hits[0]);
    }
    return found;
}

uintptr_t Resolve(const PatchSpec& spec) {
    uintptr_t p = FindPattern(spec.pattern);
    if (buildcheck::SimulateMissing(spec.name)) p = 0;  // test: DS2Fix_buildtest
    if (!p) {
        diag::NotePatch(spec.name, false, false);
        logger::Warn("{}: pattern not found or ambiguous", spec.name);
        return 0;
    }
    uintptr_t at = p + spec.hookOffset;
    diag::NotePatch(spec.name, true, at - ModuleBase() != spec.expectedRva);
    if (at - ModuleBase() != spec.expectedRva)
        logger::Warn("{}: found at RVA {:#x}, expected {:#x} (different game version?)", spec.name, at - ModuleBase(),
                     spec.expectedRva);
    return at;
}
uintptr_t RelTarget(uintptr_t insn, int dispOffset, int insnLength) {
    return insn + insnLength + *reinterpret_cast<const int32_t*>(insn + dispOffset);
}

namespace {
// [p, p + n) is committed, readable, no guard page; type: the region's MEM_IMAGE / MEM_PRIVATE / MEM_MAPPED.
bool Readable(const void* p, size_t n, DWORD* type) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!p || !VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    if (!(mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                         PAGE_EXECUTE_WRITECOPY)))
        return false;
    if (type) *type = mbi.Type;
    auto end = static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize;
    return static_cast<const char*>(p) + n <= end;
}
}  // namespace

bool Readable(const void* p, size_t n) { return Readable(p, n, nullptr); }

bool LooksLikeObject(const void* p) {
    auto v = reinterpret_cast<uintptr_t>(p);
    if (v < 0x10000 || v >= 0x00007FFFFFFFFFFFull || (v & 7) || !Readable(p, 8)) return false;
    const void* vtbl = *static_cast<const void* const*>(p);
    DWORD type = 0;
    return Readable(vtbl, 0x18, &type) && type == MEM_IMAGE;
}
}  // namespace memory
