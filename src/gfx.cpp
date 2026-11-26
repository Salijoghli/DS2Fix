#include "gfx.h"

#include <windows.h>

#include <safetyhook.hpp>

#include "log.h"
#include "memory.h"
#include "patches.h"

namespace gfx {
namespace {
SafetyHookInline g_invokeHook;
SafetyHookInline g_externalHook;
InvokeFilter g_filters[8] = {};
ExternalFilter g_externalFilters[8] = {};
bool g_installed = false;
bool g_externalInstalled = false;
thread_local bool g_selfCall = false;

void** Vtbl(void* p) { return *reinterpret_cast<void***>(p); }

bool __fastcall InvokeDetour(void* root, const char* path, Value* result, const Value* args, unsigned n) {
    if (path && !g_selfCall)
        for (auto fn : g_filters)
            if (fn && fn(root, path, args, n)) return true;
    return g_invokeHook.call<bool>(root, path, result, args, n);
}

// The game's GFx::ExternalInterface::Callback(this, Movie* movie, const char* method, const Value* args, unsigned n)
// (vtable 0x14140A850 slot 1). movie is the GFx::MovieImpl; its AS2::MovieRoot (the root Invoke gets) is at +0x18.
void __fastcall ExternalDetour(void* self, void* movie, const char* method, Value* args, unsigned n) {
    void* root = movie ? *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18) : nullptr;
    if (method && root)
        for (auto fn : g_externalFilters)
            if (fn && fn(root, method, args, n)) return;
    g_externalHook.call(self, movie, method, args, n);
}
}  // namespace

const char* Value::Str() const {
    if ((type & 0x8F) != 6) return nullptr;
    if (type & 0x40) return ms ? *ms : nullptr;
    return s;
}

bool Value::Num(double& out) const {
    switch (type & 0x8F) {
        case 3: out = i; return true;
        case 4: out = static_cast<uint32_t>(i); return true;
        case 5: out = n; return true;
        default: return false;
    }
}

bool Install() {
    if (g_installed) return static_cast<bool>(g_invokeHook);
    g_installed = true;
    uintptr_t at = memory::Resolve(patches::kGfxInvoke);
    if (at) g_invokeHook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&InvokeDetour));
    if (!g_invokeHook) logger::Write("Gfx: failed to hook Invoke");
    return static_cast<bool>(g_invokeHook);
}

bool InstallExternal() {
    if (g_externalInstalled) return static_cast<bool>(g_externalHook);
    g_externalInstalled = true;
    uintptr_t at = memory::Resolve(patches::kGfxExternalCall);
    if (at)
        g_externalHook =
            safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&ExternalDetour));
    if (!g_externalHook) logger::Write("Gfx: failed to hook the ExternalInterface handler");
    return static_cast<bool>(g_externalHook);
}

void AddInvokeFilter(InvokeFilter fn) {
    for (auto& slot : g_filters)
        if (!slot) {
            slot = fn;
            return;
        }
}

void AddExternalFilter(ExternalFilter fn) {
    for (auto& slot : g_externalFilters)
        if (!slot) {
            slot = fn;
            return;
        }
}

bool Invoke(void* root, const char* path, const Value* args, unsigned n) {
    if (!g_invokeHook || !root) return false;
    Value result;
    bool outer = g_selfCall;
    g_selfCall = true;
    bool ok = g_invokeHook.call<bool>(root, path, &result, args, n);
    g_selfCall = outer;
    ReleaseValue(result);
    return ok;
}

bool GetValue(void* root, const char* path, Value& out) {
    out = Value();
    using GetVariable_t = bool(__fastcall*)(void*, Value*, const char*);  // MovieRoot vtable slot 0x128
    return reinterpret_cast<GetVariable_t>(Vtbl(root)[0x128 / 8])(root, &out, path);
}

void ReleaseValue(Value& v) {
    if ((v.type & 0x40) && v.objif) {  // managed value: release our reference (ObjectInterface slot 0x10)
        using Release_t = void(__fastcall*)(void*, Value*, void*);
        reinterpret_cast<Release_t>(Vtbl(v.objif)[0x10 / 8])(v.objif, &v, v.p);
    }
    v = Value();
}

bool GetNumber(void* root, const char* path, double& out) {
    Value v;
    if (!GetValue(root, path, v)) return false;
    bool ok = v.Num(out);
    if (!ok && (v.type & 0x8F) == 2) {
        out = v.b ? 1 : 0;
        ok = true;
    }
    ReleaseValue(v);
    return ok;
}

bool GetString(void* root, const char* path, std::string& out) {
    Value v;
    if (!GetValue(root, path, v)) return false;
    const char* s = v.Str();
    if (s) out = s;
    ReleaseValue(v);
    return s != nullptr;
}

bool SetString(void* root, const char* path, const char* value) {
    Value v = Value::String(value);  // the movie copies the string
    using SetVariable_t = bool(__fastcall*)(void*, const char*, const Value*, int);  // MovieRoot vtable slot 0x120
    return reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path, &v, 0);
}

bool SetNumber(void* root, const char* path, double value) {
    Value v = Value::Number(value);
    using SetVariable_t = bool(__fastcall*)(void*, const char*, const Value*, int);  // MovieRoot vtable slot 0x120
    return reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path, &v, 0);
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
