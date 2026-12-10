#include "iat.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace iat {
namespace {
ULONG_PTR* FindSlot(const char* dll, const char* function, unsigned ordinal) {
    auto base = reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr));
    auto dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;

    for (auto imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); imp->Name; ++imp) {
        if (_stricmp(reinterpret_cast<const char*>(base + imp->Name), dll) != 0) continue;
        auto names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        auto slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + imp->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) {
                if (!ordinal || IMAGE_ORDINAL(names->u1.Ordinal) != ordinal) continue;
            } else {
                auto byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
                if (std::strcmp(reinterpret_cast<const char*>(byName->Name), function) != 0) continue;
            }

            return &slots->u1.Function;
        }
    }
    return nullptr;
}
}  // namespace

void* Hook(const char* dll, const char* function, void* replacement, void** originalOut, unsigned ordinal) {
    ULONG_PTR* slot = FindSlot(dll, function, ordinal);
    if (!slot) return nullptr;
    void* original = reinterpret_cast<void*>(*slot);
    // The original first: the replacement may run on another thread as soon as the slot is written.
    *reinterpret_cast<void* volatile*>(originalOut) = original;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    DWORD old;
    VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old);
    *slot = reinterpret_cast<ULONG_PTR>(replacement);
    VirtualProtect(slot, sizeof(void*), old, &old);
    return original;
}

void* Get(const char* dll, const char* function, unsigned ordinal) {
    ULONG_PTR* slot = FindSlot(dll, function, ordinal);
    return slot ? reinterpret_cast<void*>(*slot) : nullptr;
}
}  // namespace iat
