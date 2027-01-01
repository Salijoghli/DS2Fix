// The game's script VM from C++ (see scriptvm.h).
#include "scriptvm.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>

#include "fixes/itemhelp.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace scriptvm {
namespace {
struct NameBuf {
    uint64_t a[2] = {};
};
using NameCtor_t = void*(__fastcall*)(NameBuf*, const char*, bool);
using NameDtor_t = void(__fastcall*)(NameBuf*);
using FindFn_t = void*(__fastcall*)(void* obj, const NameBuf*);
using Alloc_t = void*(__fastcall*)(size_t, size_t, void*, int, void*);
using StackCtor_t = void*(__fastcall*)(void*);
using Push_t = void(__fastcall*)(void* stack, void** handle);
using Pop_t = void**(__fastcall*)(void* stack, void** out);
using StackDtor_t = void(__fastcall*)(void*);
using Free_t = void(__fastcall*)(void*);
using ConvTyped_t = void**(__fastcall*)(void** out, const gfx::Value*, int type, void* movie);

NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
FindFn_t g_findFn = nullptr;
Alloc_t g_alloc = nullptr;
StackCtor_t g_stackCtor = nullptr;
Push_t g_push = nullptr;
Pop_t g_pop = nullptr;
StackDtor_t g_stackDtor = nullptr;
Free_t g_free = nullptr;
ConvTyped_t g_convTyped = nullptr;
std::atomic<int> g_state{0};  // 0 not tried, 1 ready, -1 failed
std::mutex g_initMx;

template <class F>
F V(void* o, int off) {
    return reinterpret_cast<F>((*reinterpret_cast<void***>(o))[off / 8]);
}

const char* NameStr(const void* name) {
    if (!name) return nullptr;
    __try {
        return *static_cast<const uint64_t*>(name) ? fixes::itemhelp::NameString(name) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool MakeName(NameBuf* n, const char* s) {
    __try {
        g_nameCtor(n, s, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void FreeName(NameBuf* n) {
    __try {
        g_nameDtor(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void* ClassOf(void* obj) {
    if (!obj) return nullptr;
    __try {
        return V<void*(__fastcall*)(void*)>(obj, 8)(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const char* ClassNameOf(void* cls) {
    if (!cls) return nullptr;
    const void* n = nullptr;
    __try {
        n = V<const void*(__fastcall*)(void*)>(cls, 0x10)(cls);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    return NameStr(n);
}

void* FindMemberRaw(void* cls, const NameBuf* n) {
    __try {
        void* owner = nullptr;
        return V<void*(__fastcall*)(void*, const NameBuf*, void**)>(cls, 0x40)(cls, n, &owner);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* MemberGet(void* m, void* obj) {
    void* v = nullptr;
    __try {
        V<void**(__fastcall*)(void*, void**, void*)>(m, 0x60)(m, &v, obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    return v;
}

int ValueType(void* v) {
    if (!v) return -1;
    __try {
        return V<int(__fastcall*)(void*)>(v, 8)(v);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void* ValueObject(void* v) {
    void* o = nullptr;
    __try {
        V<void**(__fastcall*)(void*, void**)>(v, 0x88)(v, &o);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    return o;
}

struct MsvcString {
    union {
        char buf[16];
        char* ptr;
    };
    size_t size;
    size_t cap;
};
bool ValueToString(void* v, char* out, size_t cap) {
    out[0] = 0;
    __try {
        MsvcString s;
        std::memset(&s, 0, sizeof s);
        V<void*(__fastcall*)(void*, MsvcString*)>(v, 0x70)(v, &s);
        const char* p = s.cap >= 16 ? s.ptr : s.buf;
        size_t n = s.size < cap - 1 ? s.size : cap - 1;
        std::memcpy(out, p, n);
        out[n] = 0;
        if (s.cap >= 16) g_free(s.ptr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 0 ran (*result owned or nullptr), 1 no function, 2 takes arguments, 3 refused, -1 exception.
int CallRaw(void* obj, const NameBuf* name, void** result, void* arg = nullptr) {  // arg: a value, its reference is used up
    *result = nullptr;
    void* f = nullptr;
    __try {
        f = g_findFn(obj, name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    if (!f) return 1;
    AddRef(f);
    int rc = -1;
    __try {
        int count = V<int(__fastcall*)(void*)>(f, 8)(f);
        bool untyped = V<bool(__fastcall*)(void*)>(f, 0x30)(f);
        if (!untyped && count != (arg ? 1 : 0)) {
            rc = 2;
        } else {
            void* stack = g_stackCtor(g_alloc(0x10, 8, nullptr, 0, nullptr));
            gfx::Value zero = gfx::Value::Number(arg ? 1 : 0);
            if (arg) g_push(stack, &arg);
            void* c = nullptr;
            g_convTyped(&c, &zero, 2, nullptr);  // the argument count
            g_push(stack, &c);
            int r = V<int(__fastcall*)(void*, void*, void*, int)>(f, 0x38)(f, obj, stack, 0);
            rc = r == 0 ? 0 : 3;
            if (r == 0 && *static_cast<int*>(stack) >= 1) {
                void* out = nullptr;
                g_pop(stack, &out);
                *result = out;
            }
            g_stackDtor(stack);
            g_free(stack);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        rc = -1;
    }
    Release(f);
    return rc;
}

uintptr_t CallTarget(uintptr_t insn) {
    return *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
}
}  // namespace

bool Init() {
    std::lock_guard lk(g_initMx);
    if (g_state.load()) return g_state.load() > 0;
    uintptr_t a = memory::Resolve(patches::kScriptExternalA);
    uintptr_t c = memory::Resolve(patches::kScriptCallArgs);
    if (a && c) {
        g_nameCtor = reinterpret_cast<NameCtor_t>(CallTarget(a + 0xA2));
        g_findFn = reinterpret_cast<FindFn_t>(CallTarget(a + 0xAF));
        g_nameDtor = reinterpret_cast<NameDtor_t>(CallTarget(a + 0xCC));
        g_alloc = reinterpret_cast<Alloc_t>(CallTarget(c + 0x73));
        g_stackCtor = reinterpret_cast<StackCtor_t>(CallTarget(c + 0x85));
        g_push = reinterpret_cast<Push_t>(CallTarget(c + 0xDF));
        g_convTyped = reinterpret_cast<ConvTyped_t>(CallTarget(c + 0x19C));
        g_pop = reinterpret_cast<Pop_t>(CallTarget(c + 0x298));
        g_stackDtor = reinterpret_cast<StackDtor_t>(CallTarget(c + 0x502));
        g_free = reinterpret_cast<Free_t>(CallTarget(c + 0x50A));
    }
    bool ok = g_nameCtor && g_findFn && g_nameDtor && g_alloc && g_stackCtor && g_push && g_convTyped && g_pop &&
              g_stackDtor && g_free;
    g_state = ok ? 1 : -1;
    return ok;
}

bool Ready() { return g_state.load() > 0; }

std::string ClassName(void* obj) {
    const char* n = ClassNameOf(ClassOf(obj));
    return n ? n : "";
}

void* MemberObject(void* obj, const char* name, bool* hasMember, bool* isNull) {
    *hasMember = false;
    *isNull = true;
    if (!Ready() || !obj) return nullptr;
    void* cls = ClassOf(obj);
    if (!cls) return nullptr;
    NameBuf n;
    if (!MakeName(&n, name)) return nullptr;
    void* m = FindMemberRaw(cls, &n);
    FreeName(&n);
    if (!m) return nullptr;
    *hasMember = true;
    void* v = MemberGet(m, obj);
    void* o = ValueType(v) == 7 ? ValueObject(v) : nullptr;
    Release(v);
    *isNull = o == nullptr;
    return o;
}

namespace {
void* FindMemberOf(void* obj, const char* name) {
    if (!Ready() || !obj) return nullptr;
    void* cls = ClassOf(obj);
    if (!cls) return nullptr;
    NameBuf n;
    if (!MakeName(&n, name)) return nullptr;
    void* m = FindMemberRaw(cls, &n);
    FreeName(&n);
    return m;
}
}  // namespace

void* MemberValue(void* obj, const char* name) {
    void* m = FindMemberOf(obj, name);
    return m ? MemberGet(m, obj) : nullptr;
}

bool SetMemberValue(void* obj, const char* name, void* value) {
    void* m = FindMemberOf(obj, name);
    if (m) {
        __try {
            if (!V<bool(__fastcall*)(void*)>(m, 0x28)(m)) {  // not read-only
                void* h = value;
                V<void(__fastcall*)(void*, void*, void**)>(m, 0x58)(m, obj, &h);  // consumes the value
                return true;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
    Release(value);
    return false;
}

std::string MemberText(void* obj, const char* name) {
    void* v = Init() && obj ? MemberValue(obj, name) : nullptr;
    if (!v) return "";
    char buf[128];
    std::string r = ValueToString(v, buf, sizeof buf) ? buf : "";
    Release(v);
    return r;
}

int Call0(void* obj, const char* function, std::string* result) {
    if (result) result->clear();
    if (!Ready() || !obj) return -1;
    NameBuf n;
    if (!MakeName(&n, function)) return -1;
    void* r = nullptr;
    int rc = CallRaw(obj, &n, &r);
    FreeName(&n);
    if (r) {
        if (result) {
            char buf[256];
            if (ValueToString(r, buf, sizeof buf)) *result = buf;
        }
        Release(r);
    }
    return rc;
}

int CallWith(void* obj, const char* function, void* target, const char* getter) {
    NameBuf get, fn;
    if (!Ready() || !obj || !target || !MakeName(&get, getter)) return -1;
    void *arg = nullptr, *r = nullptr;
    int rc = CallRaw(target, &get, &arg);
    FreeName(&get);
    if (rc != 0 || !arg) return rc ? rc : -1;
    if (!MakeName(&fn, function)) return -1;
    rc = CallRaw(obj, &fn, &r, arg);
    FreeName(&fn);
    if (r) Release(r);
    return rc;
}

void AddRef(void* p) {
    if (!p) return;
    __try {
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void Release(void* p) {
    if (!p) return;
    __try {
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *reinterpret_cast<uint32_t*>(static_cast<char*>(p) + 8) = 0xDEADDEAD;
            (*reinterpret_cast<void(__fastcall***)(void*, int)>(p))[0](p, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
}  // namespace scriptvm
