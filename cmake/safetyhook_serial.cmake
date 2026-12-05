# Serialises safetyhook's trap_threads across threads (applied in place to the fetched source, idempotent).
#
# Creating, enabling or disabling a hook makes the target's code page and the trampoline's page non-executable for a
# moment (VirtualProtect to read/write), writes the jump, then restores the protection it read before. safetyhook
# guards this only per hook, so two threads hooking at once (the hook thread, and the game thread installing the
# shadow hooks from CreateDevice) can each read the other's temporary protection as "old" and leave a shared
# trampoline page non-executable for good. A thread that then runs a hook on that page faults, safetyhook's
# exception handler sees a trap page and lets it retry, forever: the game thread spins and never draws a frame
# (a startup hang). One trap at a time across the process keeps every restore correct.
set(_file "${safetyhook_SOURCE_DIR}/src/os.windows.cpp")
file(READ "${_file}" _src)
string(FIND "${_src}" "DS2Fix: one trap at a time" _done)
if(_done EQUAL -1)
    set(_anchor "void trap_threads(uint8_t* from, uint8_t* to, size_t len, const std::function<void()>& run_fn) {\n")
    string(FIND "${_src}" "${_anchor}" _at)
    if(_at EQUAL -1)
        message(FATAL_ERROR "safetyhook_serial.cmake: trap_threads not found in ${_file} (safetyhook version changed?)")
    endif()
    set(_lock "${_anchor}    // DS2Fix: one trap at a time across threads (see cmake/safetyhook_serial.cmake). Timed: a thread killed\n    // while holding it (process exit) must not block a later hook destructor for good.\n    static std::timed_mutex ds2fix_trap_serial;\n    std::unique_lock<std::timed_mutex> ds2fix_trap_lock{ds2fix_trap_serial, std::chrono::seconds(5)};\n")
    string(REPLACE "${_anchor}" "${_lock}" _src "${_src}")
    string(REPLACE "#include <mutex>\n" "#include <chrono>\n#include <mutex>\n" _src "${_src}")
    file(WRITE "${_file}" "${_src}")
    message(STATUS "safetyhook: trap_threads serialised across threads (cmake/safetyhook_serial.cmake)")
endif()
