// Scaleform UI memory.
//
// Every Scaleform movie has its own heap, and the game puts the UI heaps in memory arenas ("DSMemoryArena"): each
// arena is a Scaleform SysAllocStatic over one fixed block of game memory, sized by the game. When a heap needs more
// pages and its arena block is used up, the allocation fails, and Scaleform's character factory crashes on the null
// (0x140BB5B64, write 0x148). The HUD movie (hudcanvas: damage numbers, combo counter, minimap) did exactly that in
// long fights, even with the damage-number budget: two crash dumps show its heap (MovieView heap, arena 1) at about
// 3.3 MB both times, after 9 and 51 minutes. The heap's own limit is not what failed: its limit handler (GC, then a
// higher limit, 0x140BA0C68) always lets the allocation retry; only the arena's fixed block can return null.
//
// Fix: when the game creates an arena, add a block of our own to its SysAllocStatic (it takes up to 4), so the UI
// can't run out of pages before the HUD heap's own garbage collection and limit logic take over. The extra memory
// is reserved and committed up front, but Windows only backs the pages Scaleform actually touches. Always on.
//
// Telemetry (always on, cheap): about once a second during HUD updates DS2Fix reads the HUD heap's footprint and the
// total use of its arena; it logs once a minute and whenever arena use crosses a new 10% step of the game's own
// block size (over 100% = where the game would have crashed), with live/created/skipped damage-number counts.

#include "fixes/uimemory.h"

#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "fixes/damagenumbers.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::uimemory {
namespace {

constexpr size_t kExtraBytes = 64u << 20;  // per arena; the HUD heap reached ~3.3 MB when its arena ran out
constexpr int kMaxArenas = 16;

struct Arena {
    int id = -1;
    size_t gameBytes = 0;  // the game's own block
    void* extra = nullptr;  // our block, reused when the game recreates the arena
    size_t extraBytes = 0;
    bool live = false;
};

std::mutex g_arenaMutex;
Arena g_arenas[kMaxArenas];
SafetyHookMid g_arenaHook;
using AddMemSegment_t = void(__fastcall*)(void* sysAlloc, void* mem, size_t size);
AddMemSegment_t g_addMemSegment = nullptr;

Arena* FindArena(int id, bool create) {
    for (auto& a : g_arenas)
        if (a.id == id) return &a;
    if (create)
        for (auto& a : g_arenas)
            if (a.id < 0) {
                a.id = id;
                return &a;
            }
    return nullptr;
}

void OnArenaCreate(safetyhook::Context& ctx) {
    void* sysAlloc = reinterpret_cast<void*>(ctx.rbx);
    if (!sysAlloc) return;  // the game failed to build it; CreateArena gets null either way
    int id = *reinterpret_cast<const int32_t*>(ctx.rdi + 0x10);
    size_t gameBytes = static_cast<uint32_t>(ctx.rbp);
    bool noFix = damagenumbers::TestNoFix();
    std::lock_guard lock(g_arenaMutex);
    Arena* a = FindArena(id, true);
    if (!a) return;
    a->gameBytes = gameBytes;
    a->live = true;
    if (noFix || !g_addMemSegment) {
        logger::Info("UIMemory: UI arena {} created ({:.1f} MB), not extended{}", id, gameBytes / 1048576.0,
                     noFix ? " (test nofix)" : "");
        return;
    }
    if (!a->extra) {
        a->extra = VirtualAlloc(nullptr, kExtraBytes, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        a->extraBytes = a->extra ? kExtraBytes : 0;
    }
    if (!a->extra) {
        logger::Info("UIMemory: UI arena {} created ({:.1f} MB), could not allocate the extension", id,
                     gameBytes / 1048576.0);
        return;
    }
    // Same call the SysAllocStatic constructor makes for each block it is given, before any heap uses the arena.
    g_addMemSegment(sysAlloc, a->extra, a->extraBytes);
    logger::Info("UIMemory: UI arena {} created ({:.1f} MB of game memory), extended by {} MB", id,
                 gameBytes / 1048576.0, a->extraBytes >> 20);
}

// Telemetry. HUD thread only (runs from the HUD update).
uintptr_t g_globalHeapAddr = 0;  // &Memory::pGlobalHeap
void* g_indicatorVtbl = nullptr;
unsigned g_updates = 0;
int g_lastStep = 0;
size_t g_hudPeak = 0, g_arenaPeak = 0;
std::chrono::steady_clock::time_point g_lastLog{};
bool g_failed = false;

struct Stats {
    size_t hudFootprint, hudLimit, arenaUsed;
    int arena;
    int liveNumbers;  // -1 = indicator not found
};

using GetAllocHeap_t = void*(__fastcall*)(void*, const void*);
using Size_t = size_t(__fastcall*)(void*);
using FindById_t = void*(__fastcall*)(void*, int);

uintptr_t Q(uintptr_t a) { return *reinterpret_cast<const uintptr_t*>(a); }
void** Vtbl(uintptr_t obj) { return *reinterpret_cast<void***>(obj); }

// Sum of the total footprints of pGlobalHeap's child heaps in this arena, under the global heap's lock (the same
// walk and lock order as Scaleform's own GetTotalFootprint).
size_t ArenaUsed(uintptr_t global, int arena) {
    size_t sum = 0;
    auto* cs = reinterpret_cast<CRITICAL_SECTION*>(global + 0x98);
    EnterCriticalSection(cs);
    __try {
        uintptr_t end = global + 0x80;
        uintptr_t c = Q(global + 0x90);
        for (int n = 0; c && c != end && n < 1024; ++n, c = Q(c + 0x10))
            if (static_cast<int>(Q(c + 0x70)) == arena) sum += reinterpret_cast<Size_t>(Vtbl(c)[0xA8 / 8])(reinterpret_cast<void*>(c));
    } __finally {
        LeaveCriticalSection(cs);
    }
    return sum;
}

bool ReadStats(void* hud, void* movie, Stats& out) {
    __try {
        uintptr_t global = Q(g_globalHeapAddr);
        if (!global) return false;
        auto heap = reinterpret_cast<uintptr_t>(
            reinterpret_cast<GetAllocHeap_t>(Vtbl(global)[0x78 / 8])(reinterpret_cast<void*>(global), movie));
        if (!heap) return false;
        out.hudFootprint = reinterpret_cast<Size_t>(Vtbl(heap)[0xA0 / 8])(reinterpret_cast<void*>(heap));
        out.hudLimit = Q(heap + 0x60);
        out.arena = static_cast<int>(Q(heap + 0x70));
        out.arenaUsed = out.arena ? ArenaUsed(global, out.arena) : out.hudFootprint;
        out.liveNumbers = -1;
        auto h = reinterpret_cast<uintptr_t>(hud);
        int id = *reinterpret_cast<const int32_t*>(h + 0x1E4);
        if (void* ind = reinterpret_cast<FindById_t>(Vtbl(h)[0x238 / 8])(hud, id))
            if (g_indicatorVtbl && *reinterpret_cast<void**>(ind) == g_indicatorVtbl)
                out.liveNumbers = *reinterpret_cast<const int32_t*>(reinterpret_cast<uintptr_t>(ind) + 0x200);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_failed = true;
        return false;
    }
}

void OnHudUpdate(void* hud, void* movie) {
    if (!movie || g_failed || ++g_updates % 60) return;
    Stats s;
    if (!ReadStats(hud, movie, s)) {
        if (g_failed) logger::Info("UIMemory: reading the HUD heap failed, telemetry off");
        return;
    }
    g_hudPeak = (std::max)(g_hudPeak, s.hudFootprint);
    g_arenaPeak = (std::max)(g_arenaPeak, s.arenaUsed);
    size_t gameBytes = 0, extraBytes = 0;
    {
        std::lock_guard lock(g_arenaMutex);
        if (Arena* a = FindArena(s.arena, false)) gameBytes = a->gameBytes, extraBytes = a->extraBytes;
    }
    int step = gameBytes ? static_cast<int>(s.arenaUsed * 10 / gameBytes) : 0;
    auto now = std::chrono::steady_clock::now();
    bool minute = now - g_lastLog >= std::chrono::minutes(1);
    if (step <= g_lastStep && !minute) return;
    g_lastStep = (std::max)(g_lastStep, step);
    g_lastLog = now;
    double created = -1;
    void* root = *reinterpret_cast<void**>(reinterpret_cast<uintptr_t>(movie) + 0x18);
    if (!root || !gfx::GetNumber(root, "_root.damageNumberID", created)) created = -1;
    constexpr double MB = 1048576.0;
    std::string arena = gameBytes ? std::format("{:.1f} MB of the game's {:.1f} MB ({}%{}), peak {:.1f} MB",
                                                s.arenaUsed / MB, gameBytes / MB, s.arenaUsed * 100 / gameBytes,
                                                extraBytes ? std::format(", +{} MB added", extraBytes >> 20) : "",
                                                g_arenaPeak / MB)
                                  : std::format("{:.1f} MB (size unknown: created before DS2Fix hooked it)",
                                                s.arenaUsed / MB);
    logger::Info("UIMemory: HUD heap {:.2f} MB (peak {:.2f}, limit {:.2f}); UI arena {}: {}; damage numbers live {}, "
                 "created {}, skipped {}",
                 s.hudFootprint / MB, g_hudPeak / MB, s.hudLimit / MB, s.arena, arena, s.liveNumbers,
                 static_cast<long long>(created), damagenumbers::Skipped());
}
}  // namespace

void Install() {
    if (uintptr_t f = memory::Resolve(patches::kSysAllocStaticAdd)) g_addMemSegment = reinterpret_cast<AddMemSegment_t>(f);
    if (uintptr_t at = memory::Resolve(patches::kUiArenaCreate)) {
        g_arenaHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnArenaCreate);
        logger::Info("UIMemory: {} UI arena creation at {:#x}", g_arenaHook ? "hooked" : "failed to hook", at);
    }
    if (uintptr_t at = memory::Resolve(patches::kGfxGlobalHeap)) g_globalHeapAddr = memory::RelTarget(at, 3, 7);
    if (uintptr_t at = memory::Resolve(patches::kDmgIndicatorVtbl))
        g_indicatorVtbl = reinterpret_cast<void*>(memory::RelTarget(at, 3, 7));
    if (g_globalHeapAddr) hud::AddUpdateListener(OnHudUpdate);
}
}  // namespace fixes::uimemory
