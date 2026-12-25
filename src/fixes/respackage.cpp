#include "fixes/respackage.h"

#include <windows.h>
#include <cstdint>

#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::respackage {
namespace {
using Name = uint64_t;
struct IdArray {  // the engine's array: data, count, capacity (top bit = not owned, so it never frees ours)
    const int* data;
    int count;
    uint32_t cap;
};
using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using PackageId_t = int(__fastcall*)(void* manager, const Name*);
using LoadPackages_t = void**(__fastcall*)(void* manager, void** request, const IdArray* ids);
NameCtor_t g_nameCtor = nullptr;
PackageId_t g_id = nullptr;
LoadPackages_t g_load = nullptr;
void** g_manager = nullptr;

bool Resolve() {
    static const bool ok = [] {
        g_nameCtor = reinterpret_cast<NameCtor_t>(memory::Resolve(patches::kNameCtor));
        g_id = reinterpret_cast<PackageId_t>(memory::Resolve(patches::kPackageId));
        if (uintptr_t use = memory::Resolve(patches::kPackageLoadUse)) {
            g_manager = reinterpret_cast<void**>(memory::RelTarget(use + patches::kPackageManagerLoad, 3, 7));
            g_load = reinterpret_cast<LoadPackages_t>(memory::RelTarget(use + patches::kPackageLoadCall, 1, 5));
        }
        bool all = g_nameCtor && g_id && g_load && g_manager;
        logger::Info("Packages: {}", all ? "the game's package loader found" : "NOT found: no enemies from other areas");
        return all;
    }();
    return ok;
}

int IdGuarded(const char* text) {
    Name n = 0;
    __try {
        void* m = *g_manager;
        if (!m) return -1;
        g_nameCtor(&n, text, false);  // the reference is kept: a few dozen interned names
        return g_id(m, &n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

std::vector<void*> g_requests;  // kept on purpose: they hold the packages

bool LoadGuarded(const IdArray* ids, void** out) {
    void*& request = *out;
    __try {
        void* m = *g_manager;
        if (!m) return false;
        g_load(m, &request, ids);
        return request != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

bool Done(void* request) {
    constexpr int kDone = 0x30;  // request object: 1 once all its packages are in (0.3 to 0.5 s for a few)
    __try {
        return request && static_cast<const uint8_t*>(request)[kDone] == 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool Available() { return Resolve(); }
void* LastRequest() { return g_requests.empty() ? nullptr : g_requests.back(); }
int Id(const std::string& name) { return Resolve() ? IdGuarded(name.c_str()) : -1; }

bool Load(const std::vector<int>& ids) {
    if (ids.empty() || !Resolve()) return false;
    IdArray a{ids.data(), static_cast<int>(ids.size()), static_cast<uint32_t>(ids.size()) | 0x80000000u};
    void* request = nullptr;
    if (!LoadGuarded(&a, &request)) return false;
    g_requests.push_back(request);
    return true;
}
}  // namespace fixes::respackage
