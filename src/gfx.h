#pragma once
// Shared access to the game's Scaleform movies: one hook on AS2 MovieRoot::Invoke (the game calling ActionScript
// functions), with filters other modules can register, plus helpers to call into a movie ourselves.
#include <cstdint>
#include <string>

namespace gfx {
struct Value {  // Scaleform GFx::Value (32 bytes)
    void* objif = nullptr;
    uint32_t type = 0;  // & 0x8F: 0 undefined, 2 bool, 3 int, 4 uint, 5 number, 6 string
    uint32_t pad = 0;
    union {
        double n = 0;
        bool b;
        int32_t i;
        const char* s;    // type 6, unmanaged
        const char** ms;  // type 6 with 0x40 (managed)
    };
    uintptr_t aux = 0;

    static Value Number(double v) { Value x; x.type = 5; x.n = v; return x; }
    static Value Bool(bool v) { Value x; x.type = 2; x.b = v; return x; }
    static Value String(const char* v) { Value x; x.type = 6; x.s = v; return x; }
    const char* Str() const;  // string contents or nullptr
};

// Return true to drop the call (the movie never sees it). Called on the game thread, for calls made by the game
// (not for our own Invoke).
using InvokeFilter = bool (*)(void* root, const char* path, const Value* args, unsigned n);

bool Install();  // hooks Invoke; safe to call more than once
void AddInvokeFilter(InvokeFilter fn);
bool Invoke(void* root, const char* path, const Value* args, unsigned n);  // calls ActionScript; game thread only
// Same, returning the result when it is a string (copied; the movie's value is released).
bool InvokeString(void* root, const char* path, const Value* args, unsigned n, std::string& out);
// Same, keeping the result; the caller must Release() it.
bool InvokeValue(void* root, const char* path, const Value* args, unsigned n, Value& out);
void Release(Value& v);  // drops the movie's reference held by a managed value
bool GetNumber(void* root, const char* path, double& out);                // reads a number/bool variable
}  // namespace gfx
