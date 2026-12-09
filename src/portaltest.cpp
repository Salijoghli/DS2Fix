// Portal flight measurement probe (see portaltest.h).
#include "portaltest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "fixes/cheats.h"
#include "fixes/climb.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace portaltest {
namespace {
using GetPos_t = float*(__fastcall*)(void*, float* out);

// PlayerPortalExit (patches.h kPortalExitUpdate)
constexpr int kStateCharacter = 0x18;
constexpr int kStateBlocked = 0x54;   // the move check blocked the state
constexpr int kStateStuck = 0xF4;     // the move check's counter (> 10 blocks)
constexpr int kStateSpeed = 0x140;    // push-out speed, units/s
constexpr int kStateHalfSize = 0x170; // half the character's size: how far past the portal plane the push goes
constexpr int kStateOut = 0x180;      // through the portal (PlayerFall from here on)
constexpr int kCharStick = 0xA14;     // the character's move stick magnitude (the move check runs while > 0)
constexpr int kGetPosSlot = 0x70 / 8;
constexpr float kGrate[2] = {29517.f, 42141.f};  // Z3_LD_Rm08 entrance grate (Z3_LD_Rm02_StatueDownGrate_Blocker_02)
constexpr float kGrateZ = 983.f;
constexpr float kNearGrate = 4000.f, kReachedGrate = 200.f;

SafetyHookInline g_hook;

bool Pos(void* obj, float out[3]) {
    if (!obj || !memory::LooksLikeObject(obj)) return false;
    float buf[4] = {};
    __try {
        float* p = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(obj))[kGetPosSlot])(obj, buf);
        if (!p) return false;
        out[0] = p[0], out[1] = p[1], out[2] = p[2];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T>
T Read(const void* base, int off, T fallback = T{}) {
    __try {
        return *reinterpret_cast<const T*>(static_cast<const uint8_t*>(base) + off);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return fallback;
    }
}
float Horiz(const float a[3], const float b[3]) { return std::hypot(a[0] - b[0], a[1] - b[1]); }
float GrateDist(const float p[3]) { return std::hypot(p[0] - kGrate[0], p[1] - kGrate[1]); }

// ---- the flight being measured (game thread: the hook and the frame tick)
enum class Phase { Idle, Push, Air, Settle };
struct Flight {
    void* state = nullptr;
    void* character = nullptr;
    bool player = false;
    double start = 0, outAt = 0, leftAt = 0, lastUpdate = 0, lastSecond = 0, still = 0;
    float startPos[3] = {}, exitPos[3] = {}, pos[3] = {}, secondPos[3] = {};
    float speed = 0, halfSize = 0, peak = 0, closest = 1e9f, stickMax = 0;
    double dtSum = 0;
    uint64_t updates = 0, airUpdates = 0, blockedUpdates = 0;
    int stuckMax = 0;
    bool nearGrate = false, reached = false;
};
Phase g_phase = Phase::Idle;
Flight g_f;
int g_count = 1, g_done = 0, g_pass = 0, g_fail = 0, g_skip = 0;
double g_wait = 1800, g_played = 0, g_lastTick = 0;
bool g_finished = false;
std::string g_failWhy, g_passWhy;

void Track(const float p[3]) {
    std::memcpy(g_f.pos, p, sizeof g_f.pos);
    float d = GrateDist(p);
    g_f.closest = std::min(g_f.closest, d);
    if (g_f.nearGrate && (d < kReachedGrate || (d < 600.f && p[2] < kGrateZ - 150.f))) g_f.reached = true;
    if (g_phase == Phase::Air || g_phase == Phase::Settle) g_f.peak = std::max(g_f.peak, p[2] - g_f.exitPos[2]);
}

void EndFlight(const char* how) {
    double now = timing::Seconds();
    double air = (g_f.leftAt > 0 ? g_f.leftAt : now) - g_f.outAt;
    float h = Horiz(g_f.pos, g_f.exitPos);
    double fps = g_f.dtSum > 0 ? g_f.updates / g_f.dtSum : 0;
    ++g_done;
    logger::Info("PortalTest: flight {} ended ({}): {:.0f} units horizontally from the exit point in {:.2f} s of air "
                 "({:.0f} u/s), height {:+.0f}, peak {:+.0f}; stopped at ({:.0f}, {:.0f}, {:.0f}); {:.0f} updates/s; "
                 "stick max {:.2f}, stuck counter max {}, blocked in {} updates; move check fix {}",
                 g_done, how, h, air, air > 0 ? h / air : 0.0, g_f.pos[2] - g_f.exitPos[2], g_f.peak, g_f.pos[0],
                 g_f.pos[1], g_f.pos[2], fps, g_f.stickMax, g_f.stuckMax, g_f.blockedUpdates,
                 fixes::climb::MoveFix() ? "on" : "off");
    char b[200];
    if (g_f.nearGrate) {
        std::snprintf(b, sizeof b, "flight %d: closest %.0f units from the grate at %.0f updates/s", g_done, g_f.closest,
                      fps);
        logger::Info("PortalTest: flight {} {} the Ivory Citadel grate (closest {:.0f} units)", g_done,
                     g_f.reached ? "reached" : "stopped short of", g_f.closest);
        std::string& why = g_f.reached ? g_passWhy : g_failWhy;
        ++(g_f.reached ? g_pass : g_fail);
        why += (why.empty() ? "" : "; ") + std::string(b);
    } else {
        ++g_skip;
    }
    g_phase = Phase::Idle;
    g_f = Flight{};
    if (g_done >= g_count && !g_finished) {
        g_finished = true;
        if (g_fail) logger::Info("PortalTest: RESULT FAIL the flight stopped short of the grate ({})", g_failWhy);
        else if (g_pass) logger::Info("PortalTest: RESULT PASS the flight reached the grate ({})", g_passWhy);
        else logger::Info("PortalTest: RESULT SKIP {} flight(s) measured, none near the Ivory Citadel grate", g_done);
        fixes::framelimiter::SetTestGameplayCap(-1);
    }
}

void __fastcall UpdateDetour(void* state, float dt) {
    bool wasOut = Read<uint8_t>(state, kStateOut) != 0;
    g_hook.call<void>(state, dt);
    if (g_finished) return;
    double now = timing::Seconds();
    bool out = Read<uint8_t>(state, kStateOut) != 0;
    void* ch = Read<void*>(state, kStateCharacter);
    float p[3];
    if (!Pos(ch, p)) return;
    if (g_phase == Phase::Settle && state == g_f.state && out) {
        g_phase = Phase::Air;  // a hitch between two updates, not the end of the flight
    } else if (g_phase == Phase::Idle || g_phase == Phase::Settle || state != g_f.state) {
        if (g_phase != Phase::Idle) EndFlight(g_phase == Phase::Settle ? "a new portal exit" : "another portal exit");
        if (g_finished || out) return;  // joined late (state already through the portal): wait for the next one
        g_f = Flight{};
        g_f.state = state, g_f.character = ch, g_f.start = now, g_f.lastUpdate = now;
        g_f.player = ch == fixes::cheats::dev::Player();
        g_f.speed = Read<float>(state, kStateSpeed);
        g_f.halfSize = Read<float>(state, kStateHalfSize);
        std::memcpy(g_f.startPos, p, sizeof p);
        g_f.nearGrate = GrateDist(p) < kNearGrate;
        g_phase = Phase::Push;
        logger::Info("PortalTest: flight {} starts: {} at ({:.0f}, {:.0f}, {:.0f}), push-out {:.0f} units/s over "
                     "{:.0f} units, dt {:.4f} s, gameplay cap {}, move check fix {}{}",
                     g_done + 1, g_f.player ? "the player character" : "another character (statue body?)", p[0], p[1],
                     p[2], g_f.speed, g_f.halfSize, dt, fixes::framelimiter::GameplayCap(),
                     fixes::climb::MoveFix() ? "on" : "off",
                     g_f.nearGrate ? "; near the Ivory Citadel grate" : "");
    }
    ++g_f.updates;
    g_f.dtSum += dt;
    g_f.lastUpdate = now;
    Track(p);
    float stick = Read<float>(ch, kCharStick);
    g_f.stickMax = std::max(g_f.stickMax, stick);
    int stuck = Read<int>(state, kStateStuck);
    g_f.stuckMax = std::max(g_f.stuckMax, stuck);
    bool blocked = Read<uint8_t>(state, kStateBlocked) != 0;
    if (blocked) ++g_f.blockedUpdates;
    if (out && !wasOut && g_phase == Phase::Push) {
        g_phase = Phase::Air;
        g_f.outAt = now, g_f.lastSecond = now;
        std::memcpy(g_f.exitPos, p, sizeof p);
        std::memcpy(g_f.secondPos, p, sizeof p);
        logger::Info("PortalTest: through the portal after {:.3f} s ({} updates, {:.0f} units pushed) at ({:.0f}, "
                     "{:.0f}, {:.0f})",
                     now - g_f.start, g_f.updates, Horiz(p, g_f.startPos), p[0], p[1], p[2]);
    }
    if (g_phase == Phase::Air) {
        ++g_f.airUpdates;
        if (now - g_f.lastSecond >= 1.0) {
            float h = Horiz(p, g_f.exitPos), step = Horiz(p, g_f.secondPos);
            logger::Info("PortalTest: +{:.1f} s: {:.0f} units from the exit ({:.0f} u/s this second), height {:+.0f}, "
                         "stick {:.2f}, stuck counter {}, blocked {}",
                         now - g_f.outAt, h, step / (now - g_f.lastSecond), p[2] - g_f.exitPos[2], stick, stuck,
                         blocked ? "yes" : "no");
            g_f.lastSecond = now;
            std::memcpy(g_f.secondPos, p, sizeof p);
        }
    }
}

// Frame tick: notices that the state stopped updating (the flight state was left) and follows the body until it stops.
void OnTick() {
    double now = timing::Seconds();
    double dt = g_lastTick > 0 ? std::min(now - g_lastTick, 0.25) : 0;
    g_lastTick = now;
    if (g_finished) return;
    bool gameplay = fixes::gamestate::InGameplay() && !fixes::framelimiter::Loading();
    if (gameplay) g_played += dt;
    if (g_phase == Phase::Idle) {
        if (g_done == 0 && g_played >= g_wait) {
            g_finished = true;
            logger::Info("PortalTest: RESULT SKIP no portal flight within {:.0f} s of gameplay", g_wait);
            fixes::framelimiter::SetTestGameplayCap(-1);
        }
        return;
    }
    if (g_phase == Phase::Push && now - g_f.lastUpdate > 1.0) {  // left the state before it got through the portal
        g_f.leftAt = now;
        std::memcpy(g_f.exitPos, g_f.pos, sizeof g_f.pos);
        g_f.outAt = g_f.start;
        return EndFlight("left the portal state inside the portal");
    }
    if (g_phase == Phase::Air && now - g_f.lastUpdate > 0.25) {
        g_phase = Phase::Settle;
        g_f.leftAt = g_f.lastUpdate;
        float h = Horiz(g_f.pos, g_f.exitPos);
        logger::Info("PortalTest: left the portal state after {:.2f} s of air, {:.0f} units from the exit point",
                     g_f.leftAt - g_f.outAt, h);
        std::memcpy(g_f.secondPos, g_f.pos, sizeof g_f.pos);
        g_f.lastSecond = now;
    }
    if (g_phase == Phase::Settle) {
        float p[3];
        if (!Pos(g_f.character, p)) return EndFlight("character gone");
        float moved = Horiz(p, g_f.secondPos) + std::fabs(p[2] - g_f.secondPos[2]);
        std::memcpy(g_f.secondPos, p, sizeof p);
        Track(p);
        g_f.still = (dt > 0 && moved / dt < 20.f) ? g_f.still + dt : 0;
        if (g_f.still >= 0.3) return EndFlight("came to rest");
        if (now - g_f.leftAt >= 3.0) return EndFlight("3 s after the state");
    }
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_portaltest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[160]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    if (const char* s = std::strstr(buf, "count=")) g_count = std::clamp(std::atoi(s + 6), 1, 20);
    if (const char* s = std::strstr(buf, "wait=")) g_wait = std::clamp(std::atof(s + 5), 30.0, 7200.0);
    double cap = -1;
    if (const char* s = std::strstr(buf, "fps=")) cap = std::max(0.0, std::atof(s + 4));
    uintptr_t upd = memory::Resolve(patches::kPortalExitUpdate);
    if (upd) hooks::Inline(g_hook, reinterpret_cast<void*>(upd), reinterpret_cast<void*>(&UpdateDetour));
    if (!g_hook) {
        logger::Info("PortalTest: RESULT SKIP the portal exit update was not found / hooked");
        return;
    }
    if (cap >= 0) fixes::framelimiter::SetTestGameplayCap(cap);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("PortalTest: probe on ({} flight(s), waits up to {:.0f} s of gameplay{})", g_count, g_wait,
                 cap < 0 ? std::string(", frame rate as set") : ", gameplay cap " + std::to_string(static_cast<int>(cap)));
}
}  // namespace portaltest
