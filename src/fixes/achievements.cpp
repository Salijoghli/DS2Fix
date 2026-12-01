// BFA ("unlock all the other achievements") never unlocking (known bug #54). Always on.
//
// The game's Steam achievement object (ctor 0x140D4244C) keeps its own table of 50 names (0x141C36540, index 48 is
// "BFA") and a count of unlocked ones (+0xE0). The count is rebuilt when the stats arrive (UserStatsReceived handler
// 0x140D42D68: GetAchievement for each of its 50 names) and raised by its unlock (0x140D4299C); when it reaches
// 49 (count +0x1C minus one) it unlocks BFA. So BFA depends on the game's 50 names matching what Steam has: a name
// Steam doesn't know (GetAchievement fails) or an achievement that was set some other way keeps the count short for
// good, and the check never runs again once it missed.
//
// DS2Fix runs the same check against Steam's own list after the game's two functions: every achievement Steam has
// for the app except BFA unlocked, and BFA not yet -> SetAchievement("BFA") and StoreStats, through steam_api64's
// flat exports (no vtable guessing); also once a minute on the game tick until BFA is unlocked (the stats may
// arrive before the hooks are in). Logs one line when it unlocks.

#include "fixes/achievements.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::achievements {
namespace {
using Stats_t = void*(__cdecl*)();
using Num_t = uint32_t(__cdecl*)(void*);
using Name_t = const char*(__cdecl*)(void*, uint32_t);
using Get_t = bool(__cdecl*)(void*, const char*, bool*);
using Set_t = bool(__cdecl*)(void*, const char*);
using Store_t = bool(__cdecl*)(void*);

struct Api {
    Stats_t stats;
    Num_t num;
    Name_t name;
    Get_t get;
    Set_t set;
    Store_t store;
} g_api{};

SafetyHookInline g_statsHook, g_unlockHook;

constexpr const char* kAll = "BFA";
bool g_done = false;  // BFA is unlocked: nothing left to check

void CheckAll() {
    if (g_done) return;
    __try {
        void* s = g_api.stats();
        if (!s) return;
        uint32_t n = g_api.num(s);
        if (n < 2 || n > 1000) return;
        bool found = false;
        for (uint32_t i = 0; i < n; ++i) {
            const char* name = g_api.name(s, i);
            if (!name || !*name) return;
            bool got = false;
            if (!g_api.get(s, name, &got)) return;
            if (std::strcmp(name, kAll) == 0) {
                if (got) {  // already unlocked
                    g_done = true;
                    return;
                }
                found = true;
            } else if (!got) {
                return;  // something left to do
            }
        }
        if (!found) return;
        bool ok = g_api.set(s, kAll) && g_api.store(s);
        g_done = ok;
        logger::Info("Achievements: all {} others unlocked on Steam, BFA unlocked{}", n - 1, ok ? "" : " (Steam refused)");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void __fastcall StatsDetour(void* self, void* param) {
    g_statsHook.call<void>(self, param);
    CheckAll();
}

bool __fastcall UnlockDetour(void* self, const char* name) {
    bool r = g_unlockHook.call<bool>(self, name);
    CheckAll();
    return r;
}

// Game thread, every frame: once a minute too, in case the stats arrived before the hooks were in place.
void OnTick() {
    static double next = 0;
    double now = timing::Seconds();
    if (g_done || now < next) return;
    next = now + 60.0;
    CheckAll();
}

template <class T>
bool Proc(HMODULE m, const char* name, T& out) {
    out = reinterpret_cast<T>(GetProcAddress(m, name));
    return out != nullptr;
}
}  // namespace

void Install() {
    HMODULE m = GetModuleHandleW(L"steam_api64.dll");
    if (!m || !Proc(m, "SteamUserStats", g_api.stats) ||
        !Proc(m, "SteamAPI_ISteamUserStats_GetNumAchievements", g_api.num) ||
        !Proc(m, "SteamAPI_ISteamUserStats_GetAchievementName", g_api.name) ||
        !Proc(m, "SteamAPI_ISteamUserStats_GetAchievement", g_api.get) ||
        !Proc(m, "SteamAPI_ISteamUserStats_SetAchievement", g_api.set) ||
        !Proc(m, "SteamAPI_ISteamUserStats_StoreStats", g_api.store)) {
        logger::Write("Achievements: BFA check NOT applied (steam_api64 exports missing)");
        return;
    }
    uintptr_t stats = memory::Resolve(patches::kAchStatsReceived);
    uintptr_t unlock = memory::Resolve(patches::kAchUnlock);
    if (!stats || !unlock) {
        logger::Write("Achievements: BFA check NOT applied");
        return;
    }
    g_statsHook = safetyhook::create_inline(reinterpret_cast<void*>(stats), reinterpret_cast<void*>(&StatsDetour));
    g_unlockHook = safetyhook::create_inline(reinterpret_cast<void*>(unlock), reinterpret_cast<void*>(&UnlockDetour));
    framelimiter::AddTickListener(OnTick);
    logger::Info("Achievements: BFA checked against Steam after stats load, each unlock and once a minute ({})",
                 std::string(g_statsHook && g_unlockHook ? "on" : "partly"));
}
}  // namespace fixes::achievements
