// Push balls (rolleyballs) that can't be used any more go back where the level places them. Always on.
//
// 1. The Drenchfort (Steam app 388410 threads 496881136920492710, 496880503079758418, 833873371400839357): at the
// Drenchfort's first puzzle the blue ball that should sit on the Atlas statue isn't there, so it can't be knocked down
// and rolled onto the pressure plate, and the way on stays shut. Restarting doesn't help (the ball's state is saved).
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
// 2. The Abyssal Forge DLC (dlc2_world). The Shadow Helm (its side dungeon DLC2_SD, map DLC60_SD_Dung), room R05
// (#42, S/154644045354433690, 6-7 reports to 2021): DLC2_SD_Rm05_rolleyball_01 sits at (11840, 6208, 768) on a ledge
// held by DLC2_SD_Rm05_spikes_01; standing on DLC2_SD_Rm05_pressureplate_01 lowers the spikes (DLC2_SD_Rm05_VSM_01; the
// first time with the scene DLC2_SD_Rm05_cinematic_01) and the ball drops onto the rotating bridge
// DLC2_SD_RM05_gratebridge_b_01 (pivot (11584, 6208, 128), turned by the crank DLC2_SD_Rm05_switch_crank_01, MaxAngle
// 180, AlwaysUnwind) over the lava. Turned, the bridge lets the ball roll west through the one-way gate
// DLC2_SD_R05_OneWay_Ball_Blocker (x 11062, closes behind it: flag DLC2_SD_R05_Ball_Exited_Bridge) onto
// DLC2_SD_Rm05_ConSwitch_01 (10816, 6208, 128), which brings up the room's chest. Reported: the ball wedges on the
// bridge, can't be grabbed or rolled, saving and restarting keep it there. The plate drops it again whenever it is
// back on the ledge, so putting it back there is a clean retry. The Abyssal Forge's other balls (#43,
// S/1500126447385703162: "the ball doesn't move", "can't even use the ball", place not named): rolleyball (DLC2_Rm02,
// the main quest's "get / place the rolleyball"), rolleyball_02 (DLC2_Rm06 stairs), DLC2_Rm09_Rolleyball and
// DLC2_SD_R03_Rolleyball. None of these puzzles has a one-way step, so a ball back on its spot can always be rolled
// again; a ball resting on one of its puzzle's pressure plates is never moved.
//
// The fix: an inline hook on the rolleyball update (after the game's own update) checks the covered balls (table
// below; getName vtable +0x58 against the table, for the DLC balls also the world's name, then getPosition) with
// balllogic::Watch: out of its area (below its room or far from it) for 3 s, or stuck (Shadow Helm bridge: resting on
// the bridge 60 s with Death in the room; other DLC balls: resting 90 s while Death stands at it trying), never while
// it is dragged / held (PhysicsDraggableActor +0x330: the object dragging it, set by the player's physics drag state
// 0x14043BD99, cleared at onEndDrag 0x14064BB80) and only in gameplay. Then setPosition to its placed position, the call
// the game uses for the Z1_LD ball, and the same for its physics body with the game's own functions (SetBodyPos): setPosition alone moves
// only the picture and the body pulls it back in the next frame. At most 5 put-backs per ball and session. Logged: "Rolleyball: ...".
#include "fixes/rolleyball.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <initializer_list>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "balllogic.h"
#include "fixes/gamestate.h"
#include "gearlist.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::rolleyball {
namespace {
using balllogic::Action;
using balllogic::Stuck;
using balllogic::Vec3;
using balllogic::Zone;

using Name = uint64_t;
using Update_t = uintptr_t(__fastcall*)(void* ball, float dt);
using GetName_t = const Name*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float* out);
using SetPos_t = void(__fastcall*)(void*, const float* pos);
using GetPlayer_t = void*(__fastcall*)(void*);

constexpr int kGetNameSlot = 0x58 / 8;
constexpr int kSetPosSlot = 0x68 / 8;
constexpr int kGetPosSlot = 0x70 / 8;
constexpr int kDragger = 0x330;     // PhysicsDraggableActor: the object dragging it (null when free)
constexpr int kWorldOffset = 0x58;  // WorldObject: World*
constexpr int kWorldName = 0x10;    // World: Name

enum Group { kDrenchfort, kShadowHelm, kAbyssalForge, kNumGroups };

struct Entry {
    Group group;
    uint64_t hash;
    balllogic::Ball ball;
};

balllogic::Ball Drenchfort(const char* name, Vec3 home, float minZ) {
    balllogic::Ball b;
    b.name = name;
    b.home = home;
    b.minZ = minZ;
    b.maxFromHome = 6000.f;
    return b;
}

// An Abyssal Forge ball: out of its area 900 under the lowest of its spot and plates or 4000 beyond the farthest
// plate; stuck while Death tries at it.
balllogic::Ball Forge(const char* name, Vec3 home, std::initializer_list<Vec3> goals) {
    balllogic::Ball b;
    b.name = name;
    b.home = home;
    b.stuck = Stuck::NearDeath;
    float low = home.z, reach = 0;
    for (const Vec3& g : goals) {
        if (b.numGoals < balllogic::kMaxGoals) b.goals[b.numGoals++] = g;
        low = std::min(low, g.z);
        reach = std::max(reach, balllogic::DistXY(home, g));
    }
    b.minZ = low - 900.f;
    b.maxFromHome = reach + 4000.f;
    return b;
}

balllogic::Ball ShadowHelmBridge() {
    balllogic::Ball b = Forge("DLC2_SD_Rm05_rolleyball_01", {11840.f, 6208.f, 768.f},
                              {{10816.f, 6208.f, 128.f}, {12736.f, 6848.f, 638.f}});
    b.stuck = Stuck::Zone;
    // The bridge's pit: the ring of DLC2_SD_Rm05_RolleyBlocker_01-12 is ~576 around the pivot; from the lava (-49)
    // to under the ledge the ball starts on (768).
    b.zone = Zone{{11584.f, 6208.f, 0.f}, 600.f, -200.f, 600.f};
    // The way out: the one-way gate and its resistance field (DLC2_SD_R05_ResistanceField (11060, 6186), 140 deep).
    b.except = Zone{{11060.f, 6186.f, 0.f}, 220.f, -200.f, 600.f};
    b.roomRadius = 3000.f;
    return b;
}

// Placed positions and plates from worlds.bin; Drenchfort minZ = 700 under the lower of the placed height and the
// room's plate (15267 in rooms 07 and 13, 15168 in room 01).
const Entry kBalls[] = {
    {kDrenchfort, gearlist::NameHash("Z1_MD2_Rm01_PushStatue"),
     Drenchfort("Z1_MD2_Rm01_PushStatue", {-6866.f, -23684.f, 15846.f}, 14468.f)},
    {kDrenchfort, gearlist::NameHash("Z1_MD2_Rm07_PushStatue"),
     Drenchfort("Z1_MD2_Rm07_PushStatue", {785.17f, -29997.62f, 15586.36f}, 14567.f)},
    {kDrenchfort, gearlist::NameHash("Z1_MD2_Rm07_PushStatue_01"),
     Drenchfort("Z1_MD2_Rm07_PushStatue_01", {-382.92f, -26479.63f, 15294.64f}, 14567.f)},
    {kDrenchfort, gearlist::NameHash("Z1_MD2_Rm13_PushStatue"),
     Drenchfort("Z1_MD2_Rm13_PushStatue", {-15367.f, -31682.51f, 15008.f}, 14308.f)},
    {kShadowHelm, gearlist::NameHash("DLC2_SD_Rm05_rolleyball_01"), ShadowHelmBridge()},
    // DLC2_Rm02_PresPlat, _PresPlat_01, DLC2_Rm02_ConSwitch
    {kAbyssalForge, gearlist::NameHash("rolleyball"),
     Forge("rolleyball", {10944.f, -6144.f, 128.f},
           {{10944.f, -4608.f, -2.f}, {10944.f, -3968.f, 382.f}, {10176.f, -4608.f, 0.f}})},
    // DLC2_Rm03_PresPlat_06, _08 (hold the Rm06 gate blockers open), DLC2_Rm03_ConSwitch_02
    {kAbyssalForge, gearlist::NameHash("rolleyball_02"),
     Forge("rolleyball_02", {7021.f, -12782.f, -128.f},
           {{6976.f, -12032.f, -253.f}, {6976.f, -14848.f, 254.f}, {6208.f, -15360.f, 256.f}})},
    // DLC2_Rm09_PresPlat, _PresPlat_01, DLC2_Rm09_ConSwitch
    {kAbyssalForge, gearlist::NameHash("DLC2_Rm09_Rolleyball"),
     Forge("DLC2_Rm09_Rolleyball", {5219.f, -1744.f, -576.f},
           {{5504.f, -1664.f, 192.f}, {5504.f, -1664.f, -192.f}, {6144.f, -1664.f, 196.f}})},
    // DLC2_SD_R03_PresPlat, DLC2_SD_R01_ConSwitch (1136 lower)
    {kAbyssalForge, gearlist::NameHash("DLC2_SD_R03_Rolleyball"),
     Forge("DLC2_SD_R03_Rolleyball", {15106.f, 7498.f, 1147.f}, {{15104.f, 8000.f, 1152.f}, {15104.f, 6208.f, 11.f}})},
};
constexpr int kNumBalls = sizeof(kBalls) / sizeof(kBalls[0]);
constexpr int kMaxResets = 5;
// The DLC balls only count in the DLC's world (a ball named plain "rolleyball" elsewhere is not this one). Either
// spelling: the level data writes DLC2_World, the save names the world file dlc2_world.
const uint64_t kDlcWorlds[] = {gearlist::NameHash("DLC2_World"), gearlist::NameHash("dlc2_world")};

SafetyHookInline g_hook;

// The ball's physics body. The object's setPosition only moves the picture: the next frame a resting ball is back where its body
// is, so a put-back must move the body too.
using Body_t = void*(__fastcall*)(void* ball);
using BodySetPos_t = void(__fastcall*)(void* body, const float* pos, const float* rotation);
using BodySetVel_t = void(__fastcall*)(void* wrapper, const float* velocity);
Body_t g_body = nullptr;
BodySetPos_t g_bodySetPos = nullptr;
BodySetVel_t g_bodySetLinVel = nullptr, g_bodySetAngVel = nullptr;
constexpr int kWrapperBody = 0x78;            // RigidBody wrapper: hkpRigidBody*
constexpr int kWrapperMotion = 0xE4;          // 1 = dynamic
constexpr int kBodyPos = 0x1A0, kBodyRotation = 0x1E0;  // hkpRigidBody: position (Havok units), quaternion (read by 0x140976C88)
constexpr float kToHavok = 0.03048f;          // game units -> Havok units (the game's constant, 0x1416B4F90)

struct PendingMove {  // game thread: a test move, made inside the ball's own update as the fix's put-back is
    void* ball = nullptr;
    float pos[3] = {};
};
PendingMove g_move;
GetPlayer_t g_getPlayer = nullptr;
bool g_groupOn[kNumGroups] = {true, true, true};
double g_testOut = -1, g_testStuck = -1;  // probe overrides (seconds), -1 = the fix's own

struct State {
    void* ball = nullptr;
    bool foreign = false;  // same name, other world: never touched
    balllogic::Watch watch;
    int resets = 0;
    bool gaveUpLogged = false, worldLogged = false;
    double lastSeen = -100;
    float pos[3] = {};
    Action last = Action::None;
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

uint64_t WorldNameOf(void* obj) {  // 0 = unreadable
    __try {
        char* world = *reinterpret_cast<char**>(static_cast<char*>(obj) + kWorldOffset);
        return world ? *reinterpret_cast<uint64_t*>(world + kWorldName) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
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

// Only from the ball's own update (UpdateDetour): the game changes the body there too (impulses). 1 = the body moved, 0 = the ball has
// no free body, -1 = failed.
int SetBodyPos(void* ball, const float pos[3]) {
    if (!g_body || !g_bodySetPos || !g_bodySetLinVel || !g_bodySetAngVel) return -1;
    alignas(16) float to[4] = {pos[0] * kToHavok, pos[1] * kToHavok, pos[2] * kToHavok, 0.f};
    alignas(16) float still[4] = {};
    __try {
        char* wrapper = static_cast<char*>(g_body(ball));
        if (!wrapper || wrapper[kWrapperMotion] != 1) return 0;
        void* body = *reinterpret_cast<void**>(wrapper + kWrapperBody);
        if (!body) return 0;
        alignas(16) float turn[4];
        std::memcpy(turn, static_cast<char*>(body) + kBodyRotation, sizeof turn);
        g_bodySetPos(body, to, turn);
        g_bodySetLinVel(wrapper, still);  // both wake it, so it drops onto the floor as usual
        g_bodySetAngVel(wrapper, still);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

struct BodyInfo {  // probe: the physics body as it is
    void *wrapper = nullptr, *body = nullptr;
    int motion = -1;
    float pos[3] = {};  // game units
};
BodyInfo ReadBody(void* ball) {
    BodyInfo i;
    __try {
        i.wrapper = g_body ? g_body(ball) : nullptr;
        if (!i.wrapper) return i;
        i.motion = static_cast<uint8_t*>(i.wrapper)[kWrapperMotion];
        i.body = *reinterpret_cast<void**>(static_cast<char*>(i.wrapper) + kWrapperBody);
        if (!i.body) return i;
        const float* p = reinterpret_cast<const float*>(static_cast<char*>(i.body) + kBodyPos);
        for (int k = 0; k < 3; ++k) i.pos[k] = p[k] / kToHavok;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return i;
}

int Dragged(void* ball) {  // 1 / 0, -1 = unreadable
    __try {
        return *reinterpret_cast<void**>(static_cast<char*>(ball) + kDragger) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void* Player() {
    if (!g_getPlayer) return nullptr;
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int Index(void* ball) {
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

std::string Text(const float p[3]) { return std::format("({:.0f}, {:.0f}, {:.0f})", p[0], p[1], p[2]); }

void Check(void* ball) {
    int i = Index(ball);
    if (i < 0) return;
    const Entry& e = kBalls[i];
    const balllogic::Ball& b = e.ball;
    State& s = g_state[i];
    double now = timing::Seconds();
    if (s.ball != ball) {  // a new level load (new object)
        s.ball = ball;
        s.watch.Reset();
        s.lastSeen = now;
        s.foreign = false;
        if (e.group != kDrenchfort) {
            uint64_t w = WorldNameOf(ball);
            s.foreign = w != kDlcWorlds[0] && w != kDlcWorlds[1];
            if (s.foreign && !s.worldLogged) {
                s.worldLogged = true;
                logger::Info("Rolleyball: a ball named {} in another world (world name hash {:#x}); left alone", b.name, w);
            }
        }
    }
    if (s.foreign) return;
    double dt = now - s.lastSeen;
    s.lastSeen = now;
    g_last = i;
    float p[3];
    if (!PosOf(ball, p)) return;
    std::memcpy(s.pos, p, sizeof p);
    if (!g_groupOn[e.group]) {
        s.watch.Reset();
        return;
    }

    balllogic::Sample smp;
    smp.ball = {p[0], p[1], p[2]};
    float d[3];
    if (void* pl = Player(); pl && PosOf(pl, d)) {
        smp.death = {d[0], d[1], d[2]};
        smp.haveDeath = true;
    }
    int dragged = Dragged(ball);
    // Held overhead: right at Death and above his head counts as carried too (whatever the drag field says).
    bool held = smp.haveDeath && balllogic::DistXY(smp.ball, smp.death) < 120.f && smp.ball.z > smp.death.z + 170.f;
    smp.carried = dragged == 1 || held;
    smp.gameplay = gamestate::InGameplay();
    s.watch.outSeconds = g_testOut > 0 ? g_testOut : balllogic::Watch::kOutSeconds;
    s.watch.zoneSeconds = g_testStuck > 0 ? g_testStuck : balllogic::Watch::kZoneSeconds;
    s.watch.trySeconds = g_testStuck > 0 ? g_testStuck : balllogic::Watch::kTrySeconds;
    Action a = s.watch.Step(b, smp, dt);
    if (a == Action::None) return;

    if (s.resets >= kMaxResets) {
        if (!s.gaveUpLogged)
            logger::Info("Rolleyball: {} is {} again at {}; left alone after {} put-backs", b.name,
                         balllogic::ActionText(a), Text(p), s.resets);
        s.gaveUpLogged = true;
        return;
    }
    const float home[3] = {b.home.x, b.home.y, b.home.z};
    bool ok = SetPos(ball, home);
    int body = SetBodyPos(ball, home);
    ++s.resets;
    s.last = a;
    float q[3] = {};
    bool read = PosOf(ball, q);
    std::string why = a == Action::OutOfArea ? (smp.ball.z < b.minZ ? "below its room" : "far from its puzzle")
                                             : std::string(balllogic::ActionText(a));
    logger::Info("Rolleyball: {} was {} at {} (Death {}, {}); put back on its spot {}: {}{}", b.name, why, Text(p),
                 smp.haveDeath ? std::format("{:.0f} from it", balllogic::Dist(smp.ball, smp.death)) : "unknown",
                 a == Action::Stuck ? std::format("resting {:.0f} s", b.stuck == Stuck::Zone ? s.watch.zoneSeconds
                                                                                          : s.watch.trySeconds)
                                    : "3 s",
                 Text(home), !ok ? "setPosition FAILED" : body == 1 ? "done" : body == 0 ? "done (no free physics body)" : "physics body NOT moved",
                 read ? ", now at " + Text(q) : std::string());
}

std::atomic<double> g_heldT{-10};  // timing::Seconds when a ball was last seen held / dragged by Death

// Any rolleyball (covered or not) Death holds: dragged (+0x330 set: the physics drag / carry state) or right at him
// and above his head. For the gear wheel (Soul Splitter must not take the throw's gear button).
void NoteHeld(void* ball) {
    bool held = Dragged(ball) == 1;
    if (!held) {
        float b[3], d[3];
        void* pl = Player();
        held = pl && PosOf(ball, b) && PosOf(pl, d) && std::hypot(b[0] - d[0], b[1] - d[1]) < 120.f && b[2] > d[2] + 170.f;
    }
    if (held) g_heldT.store(timing::Seconds(), std::memory_order_relaxed);
}

uintptr_t __fastcall UpdateDetour(void* ball, float dt) {
    uintptr_t r = g_hook.call<uintptr_t>(ball, dt);
    if (ball) {
        if (g_move.ball == ball) {
            SetPos(ball, g_move.pos);
            BodyInfo before = ReadBody(ball);
            int moved = SetBodyPos(ball, g_move.pos);
            BodyInfo after = ReadBody(ball);
            static float logged[3] = {};  // a test that holds the ball moves it every frame: one line for each place
            if (std::memcmp(logged, g_move.pos, sizeof logged) != 0)
                logger::Info("Rolleyball: test move to {}: body result {}, wrapper {}, motion {}, body {} at {} -> {}", Text(g_move.pos),
                             moved, before.wrapper != nullptr, before.motion, before.body != nullptr, Text(before.pos), Text(after.pos));
            std::memcpy(logged, g_move.pos, sizeof logged);
            g_move.ball = nullptr;
        }
        NoteHeld(ball);
        Check(ball);
    }
    return r;
}

}  // namespace

bool PlayerHoldsBall() { return timing::Seconds() - g_heldT.load(std::memory_order_relaxed) < 0.5; }

void SetDrenchfortFix(bool on) { g_groupOn[kDrenchfort] = on; }
bool ShadowHelmFix() { return g_groupOn[kShadowHelm]; }
void SetShadowHelmFix(bool on) {
    g_groupOn[kShadowHelm] = on;
    logger::Info("Rolleyball: Shadow Helm bridge ball put-back {} (test switch)", on ? "on" : "OFF");
}
bool AbyssalForgeFix() { return g_groupOn[kAbyssalForge]; }
void SetAbyssalForgeFix(bool on) {
    g_groupOn[kAbyssalForge] = on;
    logger::Info("Rolleyball: Abyssal Forge ball put-back {} (test switch)", on ? "on" : "OFF");
}

namespace {
bool Fill(int i, Seen* out) {
    const State& s = g_state[i];
    if (!s.ball || s.foreign || timing::Seconds() - s.lastSeen > 1.0) return false;
    const balllogic::Ball& b = kBalls[i].ball;
    out->ball = s.ball;
    out->name = b.name;
    std::memcpy(out->pos, s.pos, sizeof out->pos);
    out->home[0] = b.home.x, out->home[1] = b.home.y, out->home[2] = b.home.z;
    out->resets = s.resets;
    out->stuckRule = b.stuck == Stuck::Zone ? 1 : b.stuck == Stuck::NearDeath ? 2 : 0;
    if (b.stuck == Stuck::Zone) {
        // A resting place in the trap: on the bridge's east half (or in the lava under it when the bridge is turned).
        out->trap[0] = b.zone.center.x + 250.f, out->trap[1] = b.zone.center.y, out->trap[2] = 200.f;
    }
    out->lastStuck = s.last == Action::Stuck;
    out->onPlate = balllogic::Watch::OnGoal(b, balllogic::Vec3{s.pos[0], s.pos[1], s.pos[2]});
    return true;
}
}  // namespace

bool TestCurrent(Seen* out) { return g_last >= 0 && Fill(g_last, out); }

int TestAll(Seen* out, int max) {
    int n = 0;
    for (int i = 0; i < kNumBalls && n < max; ++i)
        if (Fill(i, &out[n])) ++n;
    return n;
}

bool TestBall(void* ball, Seen* out) {
    for (int i = 0; i < kNumBalls; ++i)
        if (ball && g_state[i].ball == ball) return Fill(i, out);
    return false;
}

bool TestMove(void* ball, const float pos[3]) {
    if (!ball) return false;
    std::memcpy(g_move.pos, pos, sizeof g_move.pos);
    g_move.ball = ball;
    return true;
}

bool TestPlayer(float out[3]) {
    void* pl = Player();
    return pl && PosOf(pl, out);
}

void SetTestDelay(double seconds) { g_testOut = seconds; }
void SetTestStuckDelay(double seconds) { g_testStuck = seconds; }

void Install() {
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    uintptr_t at = memory::Resolve(patches::kRolleyballUpdate);
    g_body = reinterpret_cast<Body_t>(memory::Resolve(patches::kRolleyballBody));
    g_bodySetPos = reinterpret_cast<BodySetPos_t>(memory::Resolve(patches::kBodySetPosition));
    g_bodySetLinVel = reinterpret_cast<BodySetVel_t>(memory::Resolve(patches::kBodySetLinearVelocity));
    g_bodySetAngVel = reinterpret_cast<BodySetVel_t>(memory::Resolve(patches::kBodySetAngularVelocity));
    if (!at) {
        logger::Write("Rolleyball: put-back fix NOT installed (rolleyball update not found)");
        return;
    }
    hooks::Inline(g_hook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&UpdateDetour));
    if (!g_hook) {
        logger::Info("Rolleyball: put-back fix NOT installed (hook at {:#x} failed)", at);
        return;
    }
    logger::Info("Rolleyball: put-back fix installed ({} balls: Drenchfort push balls out of their room; Abyssal Forge "
                 "balls stuck or out of their room{})",
                 kNumBalls, g_getPlayer ? "" : "; player position unknown, stuck rules off");
}
}  // namespace fixes::rolleyball
