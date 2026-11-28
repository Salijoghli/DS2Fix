// Background-running test probe (see bgtest.h).
//
// Read on the game thread at the start of Game::Tick (framelimiter tick listener), i.e. the state the previous frame
// left:
//   game+0x188  pause count (pause menu, inventory, and before the fix the focus-loss suspend)
//   game+0x50   Game::Tick's "world updates this frame" (0 while paused or loading; set in 0x1409E6997)
//   game+0x40   frame dt (float s); summed over frames that updated the world = simulated time
// The player's position is the player character's vtbl +0x70 (Actor position getter, returns its Vec3 out; the
// TargetCameraState focus point 0x1401C3418 reads it the same way), on the game's getPlayer.

#include "bgtest.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>

#include "d3d9hook.h"
#include "fixes/background.h"
#include "fixes/framelimiter.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace bgtest {
namespace {
using GetPlayer_t = void*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float*);

void** g_game = nullptr;
GetPlayer_t g_getPlayer = nullptr;
std::atomic<uint64_t> g_presents{0};
std::atomic<uint32_t> g_resets{0};

LARGE_INTEGER g_freq;
int64_t g_start = 0, g_nextSample = 0;
uint64_t g_worldFrames = 0;
double g_simTime = 0;

int64_t Now() {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return t.QuadPart;
}

struct GameState {
    bool ok = false;
    int pause = 0;
    bool world = false;
    float dt = 0;
};

GameState ReadGame() {
    GameState s;
    __try {
        auto* game = g_game ? static_cast<const char*>(*g_game) : nullptr;
        if (!game) return s;
        s.pause = *reinterpret_cast<const int*>(game + 0x188);
        s.world = *reinterpret_cast<const uint8_t*>(game + 0x50) != 0;
        s.dt = *reinterpret_cast<const float*>(game + 0x40);
        s.ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return s;
}

bool PlayerPos(float out[3]) {
    __try {
        void* p = g_getPlayer ? g_getPlayer(nullptr) : nullptr;
        if (!p) return false;
        auto fn = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(p))[0x70 / 8]);
        float buf[4]{};
        const float* r = fn(p, buf);
        if (!r) return false;
        std::memcpy(out, r, 3 * sizeof(float));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnTick() {
    GameState s = ReadGame();
    if (s.ok && s.world) {
        ++g_worldFrames;
        g_simTime += s.dt;
    }
    int64_t now = Now();
    if (now < g_nextSample) return;
    g_nextSample = now + g_freq.QuadPart / 4;
    float pos[3]{};
    bool havePos = PlayerPos(pos);
    char line[320];
    std::snprintf(line, sizeof line,
                  "BgTest: t=%.2f active=%d pause=%d world=%llu sim=%.3f frames=%llu presents=%llu resets=%u "
                  "suspends=%u pos=%s%.2f,%.2f,%.2f",
                  static_cast<double>(now - g_start) / g_freq.QuadPart, input::IsGameActive() ? 1 : 0, s.pause,
                  static_cast<unsigned long long>(g_worldFrames), g_simTime,
                  static_cast<unsigned long long>(fixes::framelimiter::Frame()),
                  static_cast<unsigned long long>(g_presents.load()), g_resets.load(),
                  fixes::background::SuspendsSkipped(), havePos ? "" : "none:", pos[0], pos[1], pos[2]);
    logger::Write(line);
}

void OnPresent(IDirect3DDevice9*) { g_presents.fetch_add(1, std::memory_order_relaxed); }
void OnBeforeReset() { g_resets.fetch_add(1, std::memory_order_relaxed); }
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_bgtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[32]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    bool baseline = std::strstr(buf, "baseline") != nullptr;
    fixes::background::SetTestLetGamePause(baseline);

    uintptr_t getPlayer = memory::Resolve(patches::kGetPlayer);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(getPlayer);
    auto* b = reinterpret_cast<const uint8_t*>(getPlayer + 6);  // mov rcx, [rip+X]: X = the game object global
    if (getPlayer && b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D)
        g_game = reinterpret_cast<void**>(memory::RelTarget(getPlayer + 6, 3, 7));

    QueryPerformanceFrequency(&g_freq);
    g_start = Now();
    d3d9hook::AddListener(&OnPresent, &OnBeforeReset);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("BgTest: probe on{}, game object {}", baseline ? " (baseline: the game suspends on focus loss)" : "",
                 g_game ? "found" : "NOT found");
}
}  // namespace bgtest
