#include "memory.h"

#include <windows.h>
#include <optional>
#include <string>
#include <vector>

namespace memory {
uintptr_t ModuleBase() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

static std::vector<std::optional<uint8_t>> Parse(std::string_view p) {
    std::vector<std::optional<uint8_t>> out;
    for (size_t i = 0; i < p.size();) {
        if (p[i] == ' ') { ++i; continue; }
        if (p[i] == '?') {
            out.emplace_back(std::nullopt);
            i += (i + 1 < p.size() && p[i + 1] == '?') ? 2 : 1;
            continue;
        }
        out.emplace_back(static_cast<uint8_t>(std::stoul(std::string(p.substr(i, 2)), nullptr, 16)));
        i += 2;
    }
    return out;
}

uintptr_t FindPattern(std::string_view pattern) {
    auto bytes = Parse(pattern);
    auto base = ModuleBase();
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    uintptr_t found = 0;
    for (WORD s = 0; s < nt->FileHeader.NumberOfSections; ++s, ++sec) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        auto start = reinterpret_cast<const uint8_t*>(base + sec->VirtualAddress);
        size_t size = sec->Misc.VirtualSize;
        for (size_t i = 0; i + bytes.size() <= size; ++i) {
            bool ok = true;
            for (size_t j = 0; j < bytes.size(); ++j) {
                if (bytes[j] && start[i + j] != *bytes[j]) { ok = false; break; }
            }
            if (ok) {
                if (found) return 0;  // ambiguous
                found = reinterpret_cast<uintptr_t>(start + i);
            }
        }
    }
    return found;
}
}  // namespace memory
