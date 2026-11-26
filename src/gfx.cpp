#include "gfx.h"

#include <windows.h>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "patches.h"

namespace gfx {
namespace {
SafetyHookInline g_invokeHook;
InvokeFilter g_filters[8] = {};
bool g_installed = false;
thread_local bool g_selfCall = false;

bool __fastcall InvokeDetour(void* root, const char* path, Value* result, const Value* args, unsigned n) {
    if (path && !g_selfCall)
        for (auto fn : g_filters)
            if (fn && fn(root, path, args, n)) return true;
    return g_invokeHook.call<bool>(root, path, result, args, n);
}
}  // namespace

const char* Value::Str() const {
    if ((type & 0x8F) != 6) return nullptr;
    if (type & 0x40) return ms ? *ms : nullptr;
    return s;
}

bool Install() {
    if (g_installed) return static_cast<bool>(g_invokeHook);
    g_installed = true;
    uintptr_t at = memory::Resolve(patches::kGfxInvoke);
    if (at) g_invokeHook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&InvokeDetour));
    if (!g_invokeHook) logger::Write("Gfx: failed to hook Invoke");
    return static_cast<bool>(g_invokeHook);
}

void AddInvokeFilter(InvokeFilter fn) {
    for (auto& slot : g_filters)
        if (!slot) {
            slot = fn;
            return;
        }
}

bool Invoke(void* root, const char* path, const Value* args, unsigned n) {
    if (!g_invokeHook || !root) return false;
    Value result;
    g_selfCall = true;
    bool ok = g_invokeHook.call<bool>(root, path, &result, args, n);
    g_selfCall = false;
    return ok;
}

bool GetNumber(void* root, const char* path, double& out) {
    Value v;
    using GetVariable_t = bool(__fastcall*)(void*, Value*, const char*);  // MovieRoot vtable slot 0x128
    auto get = reinterpret_cast<GetVariable_t>((*reinterpret_cast<void***>(root))[0x128 / 8]);
    if (!get(root, &v, path)) return false;
    uint32_t t = v.type & 0x8F;
    if (t == 5) out = v.n;
    else if (t == 3) out = v.i;
    else if (t == 4) out = static_cast<uint32_t>(v.i);
    else if (t == 2) out = v.b ? 1 : 0;
    else return false;
    return true;
}

bool GetString(void* root, const char* path, std::string& out) {
    Value v;
    using GetVariable_t = bool(__fastcall*)(void*, Value*, const char*);  // MovieRoot vtable slot 0x128
    auto get = reinterpret_cast<GetVariable_t>((*reinterpret_cast<void***>(root))[0x128 / 8]);
    if (!get(root, &v, path)) return false;
    const char* s = v.Str();
    if (s) out = s;
    if ((v.type & 0x40) && v.objif) {  // managed value: release our reference (ObjectInterface slot 0x10)
        using Release_t = void(__fastcall*)(void*, Value*, void*);
        reinterpret_cast<Release_t>((*reinterpret_cast<void***>(v.objif))[0x10 / 8])(v.objif, &v, v.ms);
    }
    return s != nullptr;
}

bool SetString(void* root, const char* path, const char* value) {
    Value v = Value::String(value);  // the movie copies the string
    using SetVariable_t = bool(__fastcall*)(void*, const char*, const Value*, int);  // MovieRoot vtable slot 0x120
    auto set = reinterpret_cast<SetVariable_t>((*reinterpret_cast<void***>(root))[0x120 / 8]);
    return set(root, path, &v, 0);
}
}  // namespace gfx
