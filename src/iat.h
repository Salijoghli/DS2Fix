#pragma once
// Import Address Table hooking: redirects the main exe's import of `dll!function` to `replacement`.
// Unlike code hooks this needs no byte patterns, but it only catches calls made through the exe's imports.

namespace iat {
// Returns the original function pointer, or nullptr if the exe doesn't import it. `ordinal` also matches an
// import by number (some DLLs, e.g. XInput, are imported that way and have no name in the exe).
void* Hook(const char* dll, const char* function, void* replacement, unsigned ordinal = 0);
// The function the exe's import of `dll!function` currently calls (a hook if one is installed), nullptr if not imported.
void* Get(const char* dll, const char* function, unsigned ordinal = 0);
}
