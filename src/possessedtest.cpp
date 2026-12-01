// Possessed weapon level through drop and pickup, test probe (see possessedtest.h).

#include "possessedtest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/sacrifice.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "sacrificelogic.h"
#include "timing.h"

namespace possessedtest {
namespace {
namespace sac = fixes::sacrifice;
namespace sl = sacrificelogic;

using GetPlayer_t = void*(__fastcall*)(void*);
using GetInventory_t = void**(__fastcall*)(void*, void**);
GetPlayer_t g_getPlayer = nullptr;
GetInventory_t g_getInventory = nullptr;
constexpr int kInvContainers = 0x18;  // Inventory: Container** (count +0x20)
constexpr int kContItems = 0x30;      // Container: Item** (count +0x38)
constexpr int kItemScales = 0x30C;    // Item: re-levelled to the player on pickup (Item::onPickup)

bool g_done = false;
double g_delay = 2;
timing::Sustain g_steady;

void Finish(const char* verdict, const std::string& why) {
    logger::Info("PossessedTest: RESULT {} {}", verdict, why);
    g_done = true;
}

// Every item in the player's containers (borrowed pointers; the inventory reference is released before returning).
int CollectRaw(void** out, int max) {
    int n = 0;
    __try {
        void* player = g_getPlayer(nullptr);
        if (!player) return -1;
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return -2;
        auto* b = static_cast<char*>(inv);
        int nc = *reinterpret_cast<int*>(b + kInvContainers + 8);
        void** cs = *reinterpret_cast<void***>(b + kInvContainers);
        for (int i = 0; i < nc && i < 64 && cs; ++i) {
            auto* c = static_cast<char*>(cs[i]);
            if (!c) continue;
            int ni = *reinterpret_cast<int*>(c + kContItems + 8);
            void** items = *reinterpret_cast<void***>(c + kContItems);
            for (int k = 0; k < ni && k < 1024 && items && n < max; ++k)
                if (items[k]) out[n++] = items[k];
        }
        if (_InterlockedDecrement(reinterpret_cast<volatile long*>(b + 8)) == 0) {  // release, as the game does
            *reinterpret_cast<uint32_t*>(b + 8) = 0xDEADDEAD;
            (*reinterpret_cast<void(__fastcall***)(void*, int)>(inv))[0](inv, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -3;
    }
    return n;
}

int ScalesRaw(void* item) {
    __try {
        return *reinterpret_cast<uint8_t*>(static_cast<char*>(item) + kItemScales);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void Run() {
    if (!sac::PickupHooked()) return Finish("FAIL", "pickup fix not installed (see the Possessed: install line)");
    if (!g_getPlayer || !g_getInventory) return Finish("FAIL", "player / inventory lookup not found");
    static void* items[2048];
    int n = CollectRaw(items, 2048);
    if (n < 0) return Finish("FAIL", "inventory not readable (" + std::to_string(n) + ")");
    void* p = nullptr;
    int count = 0;
    for (int i = 0; i < n; ++i) {
        int level = 0, cap = 0, xp = 0;
        if (!sac::PossessedLevel(items[i], level, cap, xp)) continue;
        ++count;
        int scales = ScalesRaw(items[i]);
        logger::Info("PossessedTest: {}: level {} of cap {} (item level {}), {} of {} levels gained{}, XP {}{}",
                     sac::ClassName(items[i]), level, cap, cap - sl::kPossessedLevels, sl::GainedLevels(level, cap),
                     sl::kPossessedLevels, level >= cap ? " (maxed)" : "", xp, scales ? ", scales on pickup" : "");
        if (!p && scales == 0) p = items[i];
    }
    if (!count) return Finish("SKIP", "no possessed weapon in the inventory");
    if (!p) return Finish("SKIP", "every possessed weapon is re-levelled on pickup (scaling item); not simulated");

    int level0 = 0, cap0 = 0, xp0 = 0;
    sac::PossessedLevel(p, level0, cap0, xp0);
    const int start = cap0 - sl::kPossessedLevels;
    std::string fails;
    auto check = [&](bool ok, const std::string& what) {
        logger::Info("PossessedTest:   {} {}", ok ? "ok  " : "FAIL", what);
        if (!ok) fails += (fails.empty() ? "" : "; ") + what;
    };
    // One pickup from `level`; the level it ends at must be `expect` and the cap unchanged.
    auto pickup = [&](const char* what, int level, bool vanilla, int expect) {
        sac::SetPossessedLevel(p, level, cap0);
        bool ran = sac::SimulatePickup(p, vanilla);
        int l = -1, c = -1, x = -1;
        sac::PossessedLevel(p, l, c, x);
        logger::Info("PossessedTest: {} ({}): level {} -> {}, cap {} -> {}", what, vanilla ? "unpatched game" : "with the fix",
                     level, l, cap0, c);
        check(ran && l == expect && c == cap0,
              std::string(what) + ": level " + std::to_string(l) + " (want " + std::to_string(expect) + "), cap " +
                  std::to_string(c) + " (want " + std::to_string(cap0) + ")");
    };
    logger::Info("PossessedTest: --- simulating drop and pickup on {} (item level {})", sac::ClassName(p), start);
    pickup("maxed weapon, vanilla", cap0, true, start);
    pickup("maxed weapon", cap0, false, cap0);
    pickup("2 levels gained", start + 2, false, start + 2);
    pickup("no levels gained", start, false, start);
    sac::SetPossessedLevel(p, level0, cap0);
    int l = -1, c = -1, x = -1;
    sac::PossessedLevel(p, l, c, x);
    check(l == level0 && c == cap0 && x == xp0, "weapon put back as it was (level " + std::to_string(l) + " of " +
                                                    std::to_string(c) + ", XP " + std::to_string(x) + ")");
    Finish(fails.empty() ? "PASS" : "FAIL", sac::ClassName(p) + (fails.empty() ? "" : ": " + fails));
}

void OnTick() {
    if (g_done) return;
    if (!g_steady.Update(fixes::gamestate::InGameplay(), timing::Seconds(), 30, g_delay)) return;
    Run();
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_possessedtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "delay=")) {
        int n = std::atoi(s + 6);
        if (n >= 0 && n <= 3600) g_delay = n;
    }
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind))
        if (*reinterpret_cast<const uint8_t*>(site + 7) == 0xE8)
            g_getInventory = reinterpret_cast<GetInventory_t>(memory::RelTarget(site + 7, 1, 5));
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("PossessedTest: probe on (player {}, inventory {}, pickup fix {}, after {:.0f} s in gameplay)",
                 g_getPlayer != nullptr, g_getInventory != nullptr, sac::PickupHooked(), g_delay);
}
}  // namespace possessedtest
