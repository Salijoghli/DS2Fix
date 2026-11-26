#pragma once
// Import Address Table hooking: redirects the main exe's import of `dll!function` to `replacement`.
// Unlike code hooks this needs no byte patterns, but it only catches calls made through the exe's imports.

namespace iat {
// Returns the original function pointer, or nullptr if the exe doesn't import it.
void* Hook(const char* dll, const char* function, void* replacement);
}
