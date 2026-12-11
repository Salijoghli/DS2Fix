#include "gfx.h"

#include <atomic>

#include <windows.h>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "log.h"
#include "memory.h"
#include "patches.h"

namespace gfx {
namespace {
SafetyHookInline g_invokeHook;
SafetyHookInline g_externalHook;
InvokeFilter g_filters[16] = {};
ExternalFilter g_externalFilters[16] = {};
bool g_installed = false;
bool g_externalInstalled = false;
thread_local bool g_selfCall = false;
// The ExternalInterface call being filtered on this thread (for CallGame).
thread_local void* g_extSelf = nullptr;
thread_local void* g_extMovie = nullptr;
// The ExternalInterface handler object of the last call seen (one long-lived object; CallGameOn hands it on).
std::atomic<void*> g_lastExtSelf{nullptr};

void** Vtbl(void* p) { return *reinterpret_cast<void***>(p); }

// Calls the game's Invoke (unhooked) with g_selfCall set to `self` for its duration. The flag is put back in a
// __finally: a fault inside the call that a caller's __except takes (the draw listeners guard their movie work) unwinds
// past a plain restore (/EHsc runs no C++ cleanup for SEH), and a flag left set turned every Invoke filter off for the
// rest of the session. That is how the pause menu lost Mod Settings, Restart and Photo mode (2026-12-02: ItemHelp's
// clip walk faulted inside Invoke in the merchant's sell list; every pause menu after it had only the game's rows).
using Invoke_t = bool(__fastcall*)(void*, const char*, Value*, const Value*, unsigned);
bool CallInvoke(Invoke_t fn, bool self, void* root, const char* path, Value* result, const Value* args, unsigned n) {
    bool outer = g_selfCall;
    g_selfCall = self;
    bool ok = false;
    __try {
        ok = fn(root, path, result, args, n);
    } __finally {
        g_selfCall = outer;
    }
    return ok;
}

// TestOwnCallFault's stand-in for the game's Invoke: faults the way ItemHelp's call did (a non-fatal code, so the crash
// logger neither logs it nor writes a dump).
bool __fastcall FaultingInvoke(void*, const char*, Value*, const Value*, unsigned) {
    RaiseException(0xE0D52F01, 0, 0, nullptr);
    return false;
}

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
    if (self) g_lastExtSelf = self;
    if (method && root) {
        void* outerSelf = g_extSelf;
        void* outerMovie = g_extMovie;
        g_extSelf = self;
        g_extMovie = movie;
        bool drop = false;
        for (auto fn : g_externalFilters)
            if (fn && fn(root, method, args, n)) {
                drop = true;
                break;
            }
        g_extSelf = outerSelf;
        g_extMovie = outerMovie;
        if (drop) return;
    }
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
    if (at) hooks::Inline(g_invokeHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&InvokeDetour));
    if (!g_invokeHook) logger::Write("Gfx: failed to hook Invoke");
    return static_cast<bool>(g_invokeHook);
}

bool InstallExternal() {
    if (g_externalInstalled) return static_cast<bool>(g_externalHook);
    g_externalInstalled = true;
    uintptr_t at = memory::Resolve(patches::kGfxExternalCall);
    if (at)
        hooks::Inline(g_externalHook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&ExternalDetour));
    if (!g_externalHook) logger::Write("Gfx: failed to hook the ExternalInterface handler");
    return static_cast<bool>(g_externalHook);
}

bool CallGame(const char* method, Value* args, unsigned n) {
    if (!g_externalHook || !g_extSelf || !g_extMovie || !method) return false;
    g_externalHook.call(g_extSelf, g_extMovie, method, args, n);
    return true;
}

bool SetExternalResult(void* root, const Value& v) {
    // Only for the movie whose call is being filtered (its MovieRoot is the root the filters get).
    if (!root || !g_extMovie || *reinterpret_cast<void**>(static_cast<char*>(g_extMovie) + 0x18) != root) return false;
    using SetRetVal_t = void(__fastcall*)(void*, const Value*);
    __try {
        reinterpret_cast<SetRetVal_t>(Vtbl(root)[0xE0 / 8])(root, &v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallGameOn(void* movie, const char* method, Value* args, unsigned n) {
    void* self = g_lastExtSelf.load();
    if (!g_externalHook || !self || !movie || !method) return false;
    g_externalHook.call(self, movie, method, args, n);
    return true;
}

void AddInvokeFilter(InvokeFilter fn) {
    for (auto& slot : g_filters)
        if (!slot) {
            slot = fn;
            return;
        }
    logger::Write("Gfx: Invoke filter list full, a filter was NOT added");
}

void AddExternalFilter(ExternalFilter fn) {
    for (auto& slot : g_externalFilters)
        if (!slot) {
            slot = fn;
            return;
        }
    logger::Write("Gfx: ExternalInterface filter list full, a filter was NOT added");
}

bool InvokeResult(void* root, const char* path, const Value* args, unsigned n, Value& result) {
    result = Value();
    if (!g_invokeHook || !root) return false;
    return CallInvoke(g_invokeHook.original<Invoke_t>(), true, root, path, &result, args, n);
}

bool ForwardInvoke(void* root, const char* path, const Value* args, unsigned n) {
    if (!g_invokeHook || !root) return false;
    Value result;
    bool ok = CallInvoke(g_invokeHook.original<Invoke_t>(), false, root, path, &result, args, n);
    ReleaseValue(result);
    return ok;
}

bool FiltersOn() { return !g_selfCall; }

bool TestOwnCallFault() {
    __try {
        Value result;
        CallInvoke(&FaultingInvoke, true, nullptr, "", &result, nullptr, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return !g_selfCall;
}

void TestFiltersOff(bool off) { g_selfCall = off; }

bool Invoke(void* root, const char* path, const Value* args, unsigned n) {
    Value result;
    bool ok = InvokeResult(root, path, args, n, result);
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

bool SetValue(void* root, const char* path, const Value& value) {
    using SetVariable_t = bool(__fastcall*)(void*, const char*, const Value*, int);  // MovieRoot vtable slot 0x120
    return reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path, &value, 0);
}

bool SetBool(void* root, const char* path, bool value) { return SetValue(root, path, Value::Bool(value)); }

bool SetNull(void* root, const char* path) {
    Value v;
    v.type = 1;  // null
    return SetValue(root, path, v);
}

bool Call(void* root, const std::string& path, std::initializer_list<Value> args) {
    return Invoke(root, path.c_str(), args.size() ? args.begin() : nullptr, static_cast<unsigned>(args.size()));
}

bool SendKeyUp(void* root, double code) {
    Value fn;
    bool has = GetValue(root, "_root.handleInput", fn) && (fn.type & 0x8F) != 0;
    ReleaseValue(fn);
    if (!has) return false;
    constexpr const char* kName = "ds2fixKeyEvent";
    Call(root, "_root.createEmptyMovieClip", {Value::String(kName), Value::Number(16300)});
    Value ev;
    bool ok = GetValue(root, "_root.ds2fixKeyEvent", ev) && (ev.type & 0x8F) == 10 &&
              SetString(root, "_root.ds2fixKeyEvent.value", "keyUp") && SetNumber(root, "_root.ds2fixKeyEvent.code", code);
    if (ok) ok = Invoke(root, "_root.handleInput", &ev, 1);
    ReleaseValue(ev);
    Call(root, "_root.ds2fixKeyEvent.removeMovieClip");
    return ok;
}

int EnsureListRows(void* root, const std::string& parent, const char* prefix, const std::string& list, int want,
                   int max) {
    if (want > max) want = max;
    auto rowPath = [&](int i) { return parent + "." + prefix + std::to_string(i); };
    int have = 0;
    double y = 0, yLast = 0, yPrev = 0;
    while (have < max && GetNumber(root, (rowPath(have + 1) + "._y").c_str(), y)) {
        yPrev = yLast;
        yLast = y;
        ++have;
    }
    if (have >= want) return 0;
    double step = yLast - yPrev;
    if (have < 2 || step <= 0) return -1;
    int added = 0;
    for (int i = have + 1; i <= want; ++i) {
        std::string name = prefix + std::to_string(i);
        Call(root, rowPath(have) + ".duplicateMovieClip", {Value::String(name.c_str()), Value::Number(100 + i)});
        SetNumber(root, (rowPath(i) + "._y").c_str(), yLast + step * (i - have));
        SetBool(root, (rowPath(i) + "._visible").c_str(), true);
        Value clip;
        bool ok = GetValue(root, rowPath(i).c_str(), clip) && (clip.type & 0x8F) == 10;
        if (ok) {
            Invoke(root, (list + ".setUpRenderer").c_str(), &clip, 1);
            Invoke(root, (list + ".renderers.push").c_str(), &clip, 1);
            ++added;
        }
        ReleaseValue(clip);
        if (!ok) break;
    }
    Call(root, list + ".invalidate");
    Call(root, list + ".validateNow");
    return added;
}

bool SetNumber(void* root, const char* path, double value) {
    Value v = Value::Number(value);
    using SetVariable_t = bool(__fastcall*)(void*, const char*, const Value*, int);  // MovieRoot vtable slot 0x120
    return reinterpret_cast<SetVariable_t>(Vtbl(root)[0x120 / 8])(root, path, &v, 0);
}

}  // namespace gfx
