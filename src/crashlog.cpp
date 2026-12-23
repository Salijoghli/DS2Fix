#include "crashlog.h"

#include <windows.h>
#include <dbghelp.h>
#include <psapi.h>
#include <atomic>

#include "config.h"
#include "diag/diag.h"
#include "diaglogic.h"
#include "fixes/devtools.h"
#include "fixes/renderer.h"
#include "log.h"
#include "memory.h"

namespace crashlog {
namespace {
LPTOP_LEVEL_EXCEPTION_FILTER g_prevFilter = nullptr;
std::atomic<int> g_firstChanceLogged{0};
std::atomic<bool> g_dumped{false};

std::string Describe(uintptr_t addr) {
    HMODULE mod = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(addr), &mod) && mod) {
        char name[MAX_PATH]{};
        GetModuleBaseNameA(GetCurrentProcess(), mod, name, MAX_PATH);
        return std::format("{}+{:#x}", name, addr - reinterpret_cast<uintptr_t>(mod));
    }
    return std::format("{:#x}", addr);
}

bool IsFatalCode(DWORD code) {
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_STACK_OVERFLOW:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        case EXCEPTION_IN_PAGE_ERROR:
        case STATUS_HEAP_CORRUPTION:
        case STATUS_STACK_BUFFER_OVERRUN:
            return true;
        default:
            return false;
    }
}

// A stack overflow is nearly always a call that ends up in itself: the return addresses that fill the whole stack name
// it. No big locals and no allocation besides the log lines: hardly any stack is left here.
void LogRepeatedCalls(uintptr_t rsp, uintptr_t exe) {
    struct Entry {
        uintptr_t at;
        uint32_t n;
    };
    static Entry table[4096];
    static std::atomic<bool> used{false};
    if (used.exchange(true)) return;
    HMODULE own = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&LogRepeatedCalls), &own);
    uintptr_t from[2] = {}, to[2] = {}, mod[2] = {exe, reinterpret_cast<uintptr_t>(own)};
    for (int m = 0; m < 2; ++m) {
        if (!mod[m]) continue;
        auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(mod[m] + reinterpret_cast<IMAGE_DOS_HEADER*>(mod[m])->e_lfanew);
        from[m] = mod[m] + nt->OptionalHeader.BaseOfCode;
        to[m] = from[m] + nt->OptionalHeader.SizeOfCode;
    }
    const uintptr_t base = reinterpret_cast<uintptr_t>(reinterpret_cast<NT_TIB*>(NtCurrentTeb())->StackBase);
    if (rsp >= base || base - rsp > 64u << 20) return;
    for (uintptr_t p = rsp & ~uintptr_t{7}; p + 8 <= base; p += 8) {
        uintptr_t v = *reinterpret_cast<const uintptr_t*>(p);
        if (!((v >= from[0] && v < to[0]) || (v >= from[1] && v < to[1]))) continue;
        size_t i = (v * 0x9E3779B97F4A7C15ull) >> 52;
        for (int k = 0; k < 16; ++k, i = (i + 1) & 4095)
            if (!table[i].n || table[i].at == v) {
                table[i].at = v;
                ++table[i].n;
                break;
            }
    }
    logger::Info("  stack overflow: {} KB of stack in use; the calls found most often on it:", (base - rsp) >> 10);
    for (int line = 0; line < 14; ++line) {
        Entry* top = nullptr;
        for (Entry& e : table)
            if (e.n > 2 && (!top || e.n > top->n)) top = &e;
        if (!top) break;
        logger::Info("    {} x{}", Describe(top->at), top->n);
        top->n = 0;
    }
}

void LogException(const char* kind, EXCEPTION_POINTERS* ep) {
    auto* er = ep->ExceptionRecord;
    auto* c = ep->ContextRecord;
    std::string extra;
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
        extra = std::format(" ({} {:#x})", er->ExceptionInformation[0] == 1 ? "write" : er->ExceptionInformation[0] == 8 ? "execute" : "read",
                            er->ExceptionInformation[1]);
    logger::Info("{}: code {:#010x}{} at {}", kind, er->ExceptionCode, extra, Describe(c->Rip));
    if (std::string where = fixes::devtools::WhereLine(); !where.empty()) logger::Info("  {}", where);
    logger::Info("  rax={:016x} rbx={:016x} rcx={:016x} rdx={:016x}", c->Rax, c->Rbx, c->Rcx, c->Rdx);
    logger::Info("  rsi={:016x} rdi={:016x} rbp={:016x} rsp={:016x}", c->Rsi, c->Rdi, c->Rbp, c->Rsp);
    logger::Info("  r8 ={:016x} r9 ={:016x} r10={:016x} r11={:016x}", c->R8, c->R9, c->R10, c->R11);
    // Return addresses found on the stack inside the game exe: a cheap call-stack hint.
    auto base = memory::ModuleBase();
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    uintptr_t end = base + nt->OptionalHeader.SizeOfImage;
    std::string stack;
    int found = 0;
    for (int i = 0; i < 512 && found < 12; ++i) {
        uintptr_t v;
        if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(c->Rsp + i * 8), &v, 8, nullptr)) break;
        if (v > base + 0x1000 && v < end) {
            stack += std::format(" +{:#x}", v - base);
            ++found;
        }
    }
    if (!stack.empty()) logger::Info("  stack (exe offsets):{}", stack);
    if (er->ExceptionCode == EXCEPTION_STACK_OVERFLOW) LogRepeatedCalls(c->Rsp, base);
}

void WriteDump(EXCEPTION_POINTERS* ep) {
    fixes::renderer::NoteCrash();
    if (g_dumped.exchange(true)) return;
    logger::Commit();  // the lines above are on disk before anything else can go wrong
    static wchar_t path[MAX_PATH];
    if (!diag::NewDumpPath(L"crash", path, MAX_PATH)) return;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        logger::Plain("Crash dump could not be created ({})", GetLastError());
        logger::Commit();
        return;
    }
    MINIDUMP_EXCEPTION_INFORMATION mei{GetCurrentThreadId(), ep, FALSE};
    BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                                static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpWithThreadInfo),
                                &mei, nullptr, nullptr);
    CloseHandle(f);
    const wchar_t* name = wcsrchr(path, L'\\') ? wcsrchr(path, L'\\') + 1 : path;
    char narrow[MAX_PATH]{};
    WideCharToMultiByte(CP_UTF8, 0, name, -1, narrow, MAX_PATH, nullptr, nullptr);
    if (ok)
        logger::Plain("Crash dump written: {} (next to the game; F2 > General > Saves and reports > Export problem report "
                      "packs it)", narrow);
    else
        logger::Plain("Crash dump failed ({})", GetLastError());
    for (auto& l : logger::SummaryLines()) logger::Plain("{}", l);
    logger::Commit();
    diag::PruneDumps(L"crash");
}

bool InGameExe(uintptr_t addr) {
    auto base = memory::ModuleBase();
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    return addr >= base && addr < base + nt->OptionalHeader.SizeOfImage;
}

// The return address at rsp (where an execute fault's call came from) lies inside DS2Fix's own module.
bool ReturnInSelf(uintptr_t rsp) {
    uintptr_t ret = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(rsp), &ret, sizeof ret, nullptr)) return false;
    HMODULE self = nullptr, mod = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&ReturnInSelf), &self);
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(ret), &mod);
    return self && mod == self;
}

// First-chance: the game might handle some exceptions itself, so log (a few) and continue the search. The game
// replaces or bypasses our unhandled filter (the real crashes only ever reached this handler), so also dump on
// the first fatal exception inside the exe; those don't happen in normal play.
thread_local int t_expected = 0;
LONG CALLBACK Vectored(EXCEPTION_POINTERS* ep) {
    if (!IsFatalCode(ep->ExceptionRecord->ExceptionCode)) return EXCEPTION_CONTINUE_SEARCH;
    // Inside a DS2Fix call guarded by its own handler (crashlog::ExpectedFault): that handler takes it.
    if (crashlog::InExpectedFault()) return EXCEPTION_CONTINUE_SEARCH;
    fixes::renderer::NoteCrash();  // the game may have replaced Unhandled; one that is survived is cleared later
    if (g_firstChanceLogged.fetch_add(1) < 5) LogException("Exception (first chance)", ep);
    auto* er = ep->ExceptionRecord;
    const bool execute = er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2 &&
                         er->ExceptionInformation[0] == 8;
    if (diaglogic::FirstChanceDump(InGameExe(ep->ContextRecord->Rip), execute,
                                   execute && ReturnInSelf(ep->ContextRecord->Rsp)))
        WriteDump(ep);
    return EXCEPTION_CONTINUE_SEARCH;
}

// Unhandled: the process is about to crash.
LONG WINAPI Unhandled(EXCEPTION_POINTERS* ep) {
    LogException("CRASH", ep);
    WriteDump(ep);
    return g_prevFilter ? g_prevFilter(ep) : EXCEPTION_CONTINUE_SEARCH;
}
}  // namespace

void Install(const std::wstring&) {
    if (!config::GetBool(L"CrashLog", L"Enabled", true)) return;
    AddVectoredExceptionHandler(1, Vectored);
    g_prevFilter = SetUnhandledExceptionFilter(Unhandled);
    logger::Info("Crash logger installed");
}
}  // namespace crashlog

namespace crashlog {
ExpectedFault::ExpectedFault() { ++t_expected; }
ExpectedFault::~ExpectedFault() { --t_expected; }
bool InExpectedFault() { return t_expected > 0; }
}  // namespace crashlog
