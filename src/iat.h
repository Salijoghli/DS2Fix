#pragma once
// Import Address Table hooking: redirects the main exe's import of `dll!function` to `replacement`.
// Unlike code hooks this needs no byte patterns, but it only catches calls made through the exe's imports.

namespace iat {
// Stores the original function pointer in `*original` BEFORE the import is redirected (another thread can call the
// import the moment it is written, and the replacement calls the original: stored after, it would be null for that
// call), then redirects it. Returns the original, or nullptr (and `*original` untouched) if the exe doesn't import it.
// `ordinal` also matches an import by number (some DLLs, e.g. XInput, are imported that way and have no name in the
// exe).
void* Hook(const char* dll, const char* function, void* replacement, void** original, unsigned ordinal = 0);
// Same, typed: `original` is the function pointer the replacement calls. True when the import was redirected.
template <class T>
bool Hook(const char* dll, const char* function, void* replacement, T& original, unsigned ordinal = 0) {
    static_assert(sizeof(T) == sizeof(void*), "original must be a function pointer");
    return Hook(dll, function, replacement, reinterpret_cast<void**>(&original), ordinal) != nullptr;
}
// The function the exe's import of `dll!function` currently calls (a hook if one is installed), nullptr if not imported.
void* Get(const char* dll, const char* function, unsigned ordinal = 0);
}
