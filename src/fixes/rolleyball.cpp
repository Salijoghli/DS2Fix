// The Drenchfort's push balls: put a ball that fell out of the level back where the level places it. Always on.
//
// The bug (Steam app 388410 threads 496881136920492710, 496880503079758418, 833873371400839357): at the Drenchfort's
// first puzzle the blue ball that should sit on the Atlas statue isn't there, so it can't be knocked down and rolled
// onto the pressure plate, and the way on stays shut. Restarting doesn't help (the ball's state is saved).
//
// How the game does it (worlds.bin, Z1_MD2): the ball is Z1_MD2_Rm01_PushStatue (class rolleyball, a physics ball)
// placed at (-6866, -23684, 15846) on Z1_Statue_Atlas; the player knocks it off (trigger region
// Z1_MD2_RolleyBall_TRG_01, save flag Z1_MD2_RolleyBall_Fall) and rolls it onto Z1_MD2_Rm01_PressPlate (floor height
// 15168; Z1_MD2_Rm01_PressPlate_VSM sets Z1_MD2_Rm01_PressPlate_Active while the ball is on it and clears it when it
// rolls off). Rooms 07 and 13 have the same puzzle with three more balls. Room 02 lies under room 01, about 1200 units
// lower: a ball that slips through the floor ends up there or falls out of the world, and its position is saved.
// The game already handles exactly this for two other balls, hard-coded in the exe:
//   - the rolleyball update (0x14064B67C, patches.h kRolleyballUpdate): if the ball's name is Z1_LD_Rm11_RolleyBall
//     and its height (getPosition, vtable +0x70) is at or below 13500, setPosition (vtable +0x68) to its placed
//     position (8525, -55415, 13823.75);
//   - the rolleyball init (0x1404BEC80): if Z1_MD3_Rm15_Rolleyball's saved position is more than 100 units from its
//     placed position, the saved position is replaced by the placed one.
// The Drenchfort balls got neither.
//
// The fix: an inline hook on the rolleyball update (after the game's own update) does the same check for the four
// Drenchfort balls (table below): getName (vtable +0x58) against the table, then getPosition; a ball below its room
// (700 units under the lower of its placed height and its plate) or more than 6000 units from its statue for 3 s of
// its updates goes back to its placed position with the game's setPosition, the same call the game uses for the
// Z1_LD ball. Where the ball should be (on its statue) is not a solved state, so a put-back never undoes a solved
// puzzle: a ball under the floor isn't on the plate. At most 5 put-backs per ball and session. Logged: "Rolleyball:
// ...". Not covered: a ball that is stuck somewhere reachable (Shadow Helm bridge, Abyssal Forge), and a ball missing
// from the world altogether (not reported so far; nothing to move then).
#include "fixes/rolleyball.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#include <safetyhook.hpp>

#include "gearlist.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::rolleyball {
namespace {

using Name = uint64_t;
using Update_t = uintptr_t(__fastcall*)(void* ball, float dt);
using GetName_t = const Name*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float* out);
using SetPos_t = void(__fastcall*)(void*, const float* pos);

constexpr int kGetNameSlot = 0x58 / 8;
constexpr int kSetPosSlot = 0x68 / 8;
constexpr int kGetPosSlot = 0x70 / 8;

struct Ball {
    const char* name;
    uint64_t hash;
    float home[3];
    float minZ;  // below this the ball is out of its room
};
// Placed positions from worlds.bin; minZ = 700 under the lower of the placed height and the room's plate (15267 in
// rooms 07 and 13, 15168 in room 01).
const Ball kBalls[] = {
    {"Z1_MD2_Rm01_PushStatue", gearlist::NameHash("Z1_MD2_Rm01_PushStatue"), {-6866.f, -23684.f, 15846.f}, 14468.f},
    {"Z1_MD2_Rm07_PushStatue", gearlist::NameHash("Z1_MD2_Rm07_PushStatue"), {785.17f, -29997.62f, 15586.36f}, 14567.f},
    {"Z1_MD2_Rm07_PushStatue_01", gearlist::NameHash("Z1_MD2_Rm07_PushStatue_01"), {-382.92f, -26479.63f, 15294.64f},
     14567.f},
    {"Z1_MD2_Rm13_PushStatue", gearlist::NameHash("Z1_MD2_Rm13_PushStatue"), {-15367.f, -31682.51f, 15008.f}, 14308.f},
};
constexpr int kNumBalls = sizeof(kBalls) / sizeof(kBalls[0]);
constexpr float kMaxFromHome = 6000.f;
constexpr int kMaxResets = 5;

SafetyHookInline g_hook;
double g_delay = 3.0;

struct State {
    void* ball = nullptr;
    double lostSince = -1;  // timing::Seconds() when it was first seen out of place, -1 = in place
    int resets = 0;
    bool gaveUpLogged = false;
    double lastSeen = -100;
    float pos[3] = {};
};
State g_state[kNumBalls];
int g_last = -1;  // the table entry that updated most recently

const Name* NameOf(void* obj) {
    __try {
        return reinterpret_cast<GetName_t>((*reinterpret_cast<void***>(obj))[kGetNameSlot])(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool PosOf(void* obj, float out[3]) {
    float buf[4] = {};
    __try {
        float* p = reinterpret_cast<GetPos_t>((*reinterpret_cast<void***>(obj))[kGetPosSlot])(obj, buf);
        if (!p) return false;
        out[0] = p[0], out[1] = p[1], out[2] = p[2];
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetPos(void* obj, const float pos[3]) {
    float buf[4] = {pos[0], pos[1], pos[2], 1.f};  // the game passes a 16-byte vector (w = 1)
    __try {
        reinterpret_cast<SetPos_t>((*reinterpret_cast<void***>(obj))[kSetPosSlot])(obj, buf);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int Entry(void* ball) {
    const Name* n = NameOf(ball);
    uint64_t h = 0;
    __try {
        if (n) h = *n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    for (int i = 0; i < kNumBalls; ++i)
        if (kBalls[i].hash == h) return i;
    return -1;
}

void Check(void* ball) {
    int i = Entry(ball);
    if (i < 0) return;
    const Ball& b = kBalls[i];
    State& s = g_state[i];
    double now = timing::Seconds();
    if (s.ball != ball) {  // a new level load (new object)
        s.ball = ball;
        s.lostSince = -1;
    }
    s.lastSeen = now;
    g_last = i;
    float p[3];
    if (!PosOf(ball, p)) return;
    std::memcpy(s.pos, p, sizeof p);
    float dx = p[0] - b.home[0], dy = p[1] - b.home[1];
    bool below = p[2] < b.minZ;
    bool away = std::hypot(dx, dy) > kMaxFromHome;
    if (!below && !away) {
        s.lostSince = -1;
        return;
    }
    if (s.lostSince < 0) {
        s.lostSince = now;
        return;
    }
    if (now - s.lostSince < g_delay) return;
    s.lostSince = -1;
    if (s.resets >= kMaxResets) {
        if (!s.gaveUpLogged)
            logger::Info("Rolleyball: {} is out of place again at ({:.0f}, {:.0f}, {:.0f}); left alone after {} put-backs",
                         b.name, p[0], p[1], p[2], s.resets);
        s.gaveUpLogged = true;
        return;
    }
    bool ok = SetPos(ball, b.home);
    ++s.resets;
    float q[3] = {};
    bool read = PosOf(ball, q);
    logger::Info("Rolleyball: {} was {} at ({:.0f}, {:.0f}, {:.0f}); put back on its statue at ({:.0f}, {:.0f}, {:.0f}): "
                 "{}{}",
                 b.name, below ? "below its room" : "far from its puzzle", p[0], p[1], p[2], b.home[0], b.home[1],
                 b.home[2], ok ? "done" : "setPosition FAILED",
                 read ? std::format(", now at ({:.0f}, {:.0f}, {:.0f})", q[0], q[1], q[2]) : std::string());
}

uintptr_t __fastcall UpdateDetour(void* ball, float dt) {
    uintptr_t r = g_hook.call<uintptr_t>(ball, dt);
    if (ball) {
        NoteHeld(ball);
        Check(ball);
    }
    return r;
}

}  // namespace

bool TestCurrent(Seen* out) {
    if (g_last < 0) return false;
    const State& s = g_state[g_last];
    if (!s.ball || timing::Seconds() - s.lastSeen > 1.0) return false;
    out->ball = s.ball;
    out->name = kBalls[g_last].name;
    std::memcpy(out->pos, s.pos, sizeof out->pos);
    std::memcpy(out->home, kBalls[g_last].home, sizeof out->home);
    out->resets = s.resets;
    return true;
}

bool TestMove(void* ball, const float pos[3]) { return ball && SetPos(ball, pos); }

void SetTestDelay(double seconds) { g_delay = seconds; }

void Install() {
    uintptr_t at = memory::Resolve(patches::kRolleyballUpdate);
    if (!at) {
        logger::Write("Rolleyball: put-back fix NOT installed (rolleyball update not found)");
        return;
    }
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&UpdateDetour));
    if (!g_hook) {
        logger::Info("Rolleyball: put-back fix NOT installed (hook at {:#x} failed)", at);
        return;
    }
    logger::Write("Rolleyball: put-back fix installed (Drenchfort push balls that fall out of their room)");
}
}  // namespace fixes::rolleyball
