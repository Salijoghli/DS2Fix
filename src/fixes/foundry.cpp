// The Foundry (Z1_LD): Karn never picks up the second heartstone. Always on.
//
// How the game does it (worlds.bin, the Foundry's Karn package: Youngin_Rm11_VS; Karn's script is
// maker_male/maker_youngin in media/scripts.obsp):
//   When Death's ghost hook pulls the stone (Youngin_Rm11_HeartStone) down, the stone's script fires
//   onGhostHookImpactEvent. Youngin_Rm11_VS listens: disable fast travel; align Karn to Youngin_Rm11_Wait_Move;
//   2 s delay; if the save flag HasHeartStoneRm11 isn't True: aifollowpath Youngin_Rm11_HeartStone_Move -> on
//   completion set HasHeartStoneRm11 = True and HasHeartStone = True and executeEvent(Youngin,
//   setBehaviorPickupHeartStone, Youngin_Rm11_HeartStone) (Karn lerps to the stone, attaches it, fires
//   onHeartStonePickup -> the script sets him to follow Death). Z1_LD_Rm11_Combat_VSM also listens:
//   Karn.setBehaviorAmbient + the same align. Separately the stone's onKnockdownInteractiveComplete plays
//   Z1_LD_Rm11_cinematic_01 and sets Z1_LD_Rm11_Second_Heartstone_Obtained, and onGround sets
//   Z1_LD_Rm11_HeartstoneOnGround.
//   The bug: Karn's walk is replaced before it ends (the knockdown cutscene or a follow region), so HasHeartStoneRm11
//   is never set and the pickup never runs. Nothing retries: the stone fires the event only once, from its Stuck
//   state. Reloading doesn't help. Karn wanders off without the stone and the quest can't go on.
//   Youngin_Rm06_VS later takes the stone from Karn in the central room when Z1_LD_Rm06_WaterReturned is True,
//   Z1_LD_Rm06_Heartstone_02_Placed isn't, HasHeartStoneRm11 is True and Z1_LD_DEMO_PlayerLetKarnOutCorrectly is True
//   (set by Youngin_Rm10_VS when Karn walks back through Rm10 while WaterReturned is True).
//
// The fix: once a second in gameplay, in the world that has the stone and Karn, read those flags and Karn's move
// state (foundrylogic.h). Stuck = Rm11_HeartstoneOnGround and Second_Heartstone_Obtained True, HasHeartStoneRm11 and
// Heartstone_02_Placed not True, Karn not in a heartstone move state (HS_*). After 30 s of stuck gameplay (the
// game's own sequence takes ~3-6 s) it fires onGhostHookImpactEvent on the stone through the game's
// WorldObject::executeEvent, the call the stone's script makes, so the room scripts run their own chain (align,
// wait, walk, pickup, flags, follow). Once per level load. Once Karn carries the stone, the DEMO flag is set if
// WaterReturned is True and it's missing, so the Rm06 socket takes the stone whichever way the player walks back.
// Nothing saves. Tested in game on a stuck save: Karn picked the stone up 3 s after the event.
//
// The third heartstone (Rm12, the corrupted one; #38 "Karn doesn't pick up the soul stone", S/3374780959384613509)
// works the same way from the stone's onGround: Youngin_Rm12_VS listens: aifollowpath Youngin_Rm12_HeartStone_Move
// -> on completion set HasHeartStoneRm12 = True and HasHeartStone = True and executeEvent(Youngin,
// setBehaviorPickupHeartStone, Youngin_Rm12_HeartStone); besides it the follow / wait regions are switched off and back
// on 10 s later, the respawn region Z1_LD_Rm12_Respawn_Reg off, Z1_LD_Rm12_HeartstoneOnGround set and Karn's pickup VO
// played. The other listeners of that event: Z1_LD_Rm12_GHook_Heartstone_VSM (sets Z1_LD_Rm06_FinalHeartstone, marks
// the objective obj_z1_ld_third_heartstone complete, a camera region off) and Z1_LD_Rm12_Construct Fight_VSM (pathing
// blocker on, Z1_LD_Rm06_Construct_Ridable.onDisableInteraction). All of them set a state that is already set the
// second time, so firing onGround again is a clean retry (Karn says his pickup line again). Karn taking the stone
// (onHeartStonePickup) is what starts the fight in that room, so Z1_LD_Rm12_ENC_Complete can't be True while he is stuck:
// it isn't asked for (until 2026-12 it was, and the fix never stepped in). Stuck = Rm12_HeartstoneOnGround True,
// HasHeartStoneRm12 and Z1_LD_BossConstructed not True, the stone object itself lying on Rm12's floor (Rm06 resets
// HasHeartStoneRm12 when it takes the stone, so the stone's own position tells "never picked up" from "already in the
// guardian"), Karn not in an HS_ state.
//
// The first heartstone (Rm08) also starts Karn's walk from the stone's onGround (Youngin_Rm08_VS), but that event drives the
// room's crumble and the lava (Z1_LD_Rm08_Heartstone_VSM) and a scene (Z1_LD_Rm08_Heartstone_Cine_VSM) too. The retry fires
// it so that only Youngin_Rm08_VS hears it (FireOnlyFor): Karn walks, picks the stone up and follows, the room stays as it is.
//
// Karn stuck far from Death (#37): logged only (foundrylogic::KarnWatch), see docs/development.md, known game bugs.
#include "fixes/foundry.h"

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "foundrylogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::foundry {
namespace {

using Name = uint64_t;  // the game's Name: a 64-bit hash of the string (the string lives in a global table)
using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using NameDtor_t = void(__fastcall*)(Name*);
using NameStr_t = const char*(__fastcall*)(const Name*);
using GetPlayer_t = void*(__fastcall*)(void*);
using FindObject_t = void*(__fastcall*)(void* world, const Name*);
using ExecEvent_t = bool(__fastcall*)(void* obj, const Name*);
using GetFlag_t = Name*(__fastcall*)(void*, Name* out, const Name* world, const Name* level, const Name* flag);
using SetFlag_t = void(__fastcall*)(void*, const Name* world, const Name* level, const Name* flag, const Name* value,
                                    bool ngp);
using GetPos_t = float*(__fastcall*)(void*, float*);

constexpr int kWorldOffset = 0x58;  // WorldObject: World* (script getWorld)
constexpr int kWorldName = 0x10;    // World: Name (script World.getName)
constexpr int kMoveStates = 0x3B0;  // Character: move state machine; [+0x10] = current state, its Name at +0x18
constexpr int kGetPosSlot = 0x70;   // WorldObject vtable: getPosition(this, float out[4]) -> out

constexpr const char* kLevel = "Z1_LD";
constexpr const char* kKarn = "Youngin";
constexpr const char* kWaterReturned = "Z1_LD_Rm06_WaterReturned";
constexpr const char* kDemo = "Z1_LD_DEMO_PlayerLetKarnOutCorrectly";
constexpr double kMonitorSeconds = 90;

struct Stone {
    const char* label;     // for the log
    const char* name;      // the stone object
    const char* event;     // what starts Karn's walk to it
    const char* onGround;  // foundrylogic::State fields, see foundrylogic.h
    const char* obtained;
    const char* has;
    const char* placed;
    bool checkSpot;        // the stone must lie on its room's floor (hang = where it hangs, worlds.bin)
    foundrylogic::Vec3 hang;
    bool demoFlag;         // after the pickup: the Rm06 socket's DEMO flag (second stone only)
    const char* only = nullptr;  // the event drives more than Karn's walk: only this level script hears it again
};
const Stone kStones[] = {
    {"second", "Youngin_Rm11_HeartStone", "onGhostHookImpactEvent", "Z1_LD_Rm11_HeartstoneOnGround",
     "Z1_LD_Rm11_Second_Heartstone_Obtained", "HasHeartStoneRm11", "Z1_LD_Rm06_Heartstone_02_Placed", false, {}, true},
    {"third", "Youngin_Rm12_HeartStone", "onGround", "Z1_LD_Rm12_HeartstoneOnGround", "Z1_LD_Rm12_HeartstoneOnGround",
     "HasHeartStoneRm12", "Z1_LD_BossConstructed", true, {3200.f, -53056.f, 14012.f}, false},
    {"first", "Youngin_Rm08_HeartStone", "onGround", "Z1_LD_Rm08_HeartstoneOnGround",
     "Z1_LD_Rm08_HeartstoneOnGround", "HasHeartStoneRm08", "Z1_LD_Rm06_Heartstone_01_Placed", true,
     {-6494.8f, -46523.5f, 12771.2f}, false, "Youngin_Rm08_VS"},
};
constexpr int kNumStones = sizeof(kStones) / sizeof(kStones[0]);
// Where the game's own catch-up (_Karn_CatchUp_VSM) notes Karn as trapped; logged with a stuck Karn.
constexpr const char* kTrapped[] = {"Z1_LD_Karn_Is_Trapped_At_Rm01", "Z1_LD_Karn_Is_Trapped_At_Rm02",
                                    "Z1_LD_Karn_Is_Trapped_At_Tn02", "Z1_LD_Karn_Is_Trapped_At_Tn03"};

NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
NameStr_t g_nameStr = nullptr;
GetPlayer_t g_getPlayer = nullptr;
FindObject_t g_find = nullptr;
ExecEvent_t g_exec = nullptr;
GetFlag_t g_getFlag = nullptr;
SetFlag_t g_setFlag = nullptr;

struct StoneState {
    foundrylogic::Rescue rescue;
    double firedAt = 0;  // > 0: watching for the pickup
    bool logged = false;
    int fires = 0, pickups = 0, misses = 0;  // this session (the probe reads them)
};
StoneState g_stones[kNumStones];
foundrylogic::KarnWatch g_karnWatch;
bool g_wasLoading = false;
double g_lastPoll = 0;
double g_testGrace = -1;  // probe: grace seconds, -1 = the fix's own

// ---- guarded game calls (no C++ objects in these: SEH)

void* Player() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* WorldOf(void* obj) {
    __try {
        return *reinterpret_cast<void**>(static_cast<char*>(obj) + kWorldOffset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* Find(void* world, const char* name) {
    Name n = 0;
    void* obj = nullptr;
    __try {
        g_nameCtor(&n, name, false);
        obj = g_find(world, &n);
        g_nameDtor(&n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        obj = nullptr;
    }
    return obj;
}

int Fire(void* obj, const char* event) {  // 1 / 0 = the game's result, -1 = failed
    Name n = 0;
    int r = -1;
    __try {
        g_nameCtor(&n, event, false);
        r = g_exec(obj, &n) ? 1 : 0;
        g_nameDtor(&n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = -1;
    }
    return r;
}

// An object's event listeners (executeEvent, 0x140118E70, walks them): a list at object +0x70. The listeners of a level
// script (visscriptmodulesystem) each point to a module of it: container at +0xA0, its array at +0x38, count +0x40 (as visScriptCall
// 0x14095EBD0 walks them).
struct Listener {
    void* object;
    void* native;
    Listener* next;
    uint8_t removed;
};
constexpr int kListeners = 0x70;
constexpr int kListenerModule = 0xD0;  // a level script's listener object: the module it works for
constexpr int kScriptModules = 0xA0, kModuleArray = 0x38, kModuleCount = 0x40;
constexpr int kMaxListeners = 64, kMaxModules = 4096;

// Fires an event on obj so that only the listeners of one level script hear it (and obj's own handler): the others are
// taken off the list for the call and put back in front afterwards. The game's own nodes stay in use: a listener that
// leaves or joins during the call is handled by the game as always. 1 / 0 = the game's result, -1 = failed, -2 = that script has
// no listener here (nothing fired).
int FireOnlyFor(void* obj, const char* event, void* script) {
    Name n = 0;
    int r = -1;
    __try {
        auto** head = reinterpret_cast<Listener**>(static_cast<char*>(obj) + kListeners);
        auto* box = *reinterpret_cast<char**>(static_cast<char*>(script) + kScriptModules);
        if (!box) return -2;
        void** modules = *reinterpret_cast<void***>(box + kModuleArray);
        const int count = *reinterpret_cast<int*>(box + kModuleCount);
        if (!modules || count <= 0 || count > kMaxModules) return -2;
        Listener* mine[kMaxListeners];
        Listener* rest[kMaxListeners];
        int nm = 0, nr = 0, all = 0;
        for (Listener* l = *head; l; l = l->next) {
            if (++all > kMaxListeners) return -2;
            bool own = false;
            void* module = *reinterpret_cast<void**>(static_cast<char*>(l->object) + kListenerModule);
            for (int i = 0; i < count && !own; ++i) own = module && modules[i] == module;
            if (own) mine[nm++] = l;
            else rest[nr++] = l;
        }
        if (!nm) return -2;
        for (int i = 0; i < nm; ++i) mine[i]->next = i + 1 < nm ? mine[i + 1] : nullptr;
        for (int i = 0; i + 1 < nr; ++i) rest[i]->next = rest[i + 1];
        *head = mine[0];
        g_nameCtor(&n, event, false);
        r = g_exec(obj, &n) ? 1 : 0;
        g_nameDtor(&n);
        if (nr) {
            rest[nr - 1]->next = *head;  // whatever the list is now
            *head = rest[0];
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = -1;
    }
    return r;
}

// The flag's value ("True", "False", "" = never set), "?" if the read failed.
void ReadFlag(void* world, const char* flag, char* out, size_t cap, const char* levelName = kLevel) {
    Name level = 0, f = 0, v = 0;
    __try {
        g_nameCtor(&level, levelName, false);
        g_nameCtor(&f, flag, false);
        g_getFlag(nullptr, &v, reinterpret_cast<const Name*>(static_cast<char*>(world) + kWorldName), &level, &f);
        const char* s = v ? g_nameStr(&v) : "";
        strncpy_s(out, cap, s ? s : "", _TRUNCATE);
        g_nameDtor(&v);
        g_nameDtor(&f);
        g_nameDtor(&level);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        strncpy_s(out, cap, "?", _TRUNCATE);
    }
}

bool SetFlag(void* world, const char* flag, const char* value) {
    Name level = 0, f = 0, v = 0;
    __try {
        g_nameCtor(&level, kLevel, false);
        g_nameCtor(&f, flag, false);
        g_nameCtor(&v, value, false);
        g_setFlag(nullptr, reinterpret_cast<const Name*>(static_cast<char*>(world) + kWorldName), &level, &f, &v, false);
        g_nameDtor(&v);
        g_nameDtor(&f);
        g_nameDtor(&level);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Pos(void* obj, float* out) {
    __try {
        auto fn = *reinterpret_cast<GetPos_t*>(*reinterpret_cast<char**>(obj) + kGetPosSlot);
        fn(obj, out);
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void MoveState(void* obj, char* out, size_t cap) {
    __try {
        char* sm = *reinterpret_cast<char**>(static_cast<char*>(obj) + kMoveStates);
        char* st = sm ? *reinterpret_cast<char**>(sm + 0x10) : nullptr;
        const Name* n = st ? reinterpret_cast<const Name*>(st + 0x18) : nullptr;
        const char* s = n && *n ? g_nameStr(n) : "";
        strncpy_s(out, cap, s ? s : "", _TRUNCATE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        strncpy_s(out, cap, "?", _TRUNCATE);
    }
}

// ---- game thread

bool IsTrue(const char* v) { return std::strcmp(v, "True") == 0; }
const char* Shown(const char* v) { return v[0] ? v : "(unset)"; }

std::string ObjText(const char* label, void* obj) {
    float p[4] = {};
    char st[64];
    MoveState(obj, st, sizeof st);
    char b[160];
    if (Pos(obj, p)) std::snprintf(b, sizeof b, "%s at (%.0f, %.0f, %.0f) state %s", label, p[0], p[1], p[2], st);
    else std::snprintf(b, sizeof b, "%s state %s", label, st);
    return b;
}

bool Vec(void* obj, foundrylogic::Vec3* out) {
    float p[4] = {};
    if (!obj || !Pos(obj, p)) return false;
    *out = {p[0], p[1], p[2]};
    return true;
}

void StepStone(int i, void* world, void* karn, double now, double dt) {
    const Stone& st = kStones[i];
    StoneState& ss = g_stones[i];
    if (ss.rescue.Fired() && ss.firedAt == 0) return;  // done for this level load
    void* stone = Find(world, st.name);
    foundrylogic::State s;
    s.inFoundry = stone && karn;
    if (!s.inFoundry) {
        ss.rescue.Step(s, true, dt);
        return;
    }
    char onGround[16], obtained[16], has[16], placed[16], move[64];
    ReadFlag(world, st.onGround, onGround, sizeof onGround);
    ReadFlag(world, st.obtained, obtained, sizeof obtained);
    ReadFlag(world, st.has, has, sizeof has);
    ReadFlag(world, st.placed, placed, sizeof placed);
    MoveState(karn, move, sizeof move);
    s.onGround = IsTrue(onGround);
    s.obtained = IsTrue(obtained);
    s.hasStone = IsTrue(has);
    s.placed = IsTrue(placed);
    s.karnBusy = foundrylogic::KarnBusy(move);
    if (st.checkSpot) {
        foundrylogic::Vec3 sp{};
        s.stoneAtSpot = Vec(stone, &sp) && foundrylogic::StoneDown(sp, st.hang);
    }

    if (ss.firedAt > 0) {  // watching for the pickup
        if (s.hasStone && s.karnBusy) {
            ss.firedAt = 0;
            std::string extra;
            if (st.demoFlag) {
                char water[16], demo[16];
                ReadFlag(world, kWaterReturned, water, sizeof water);
                ReadFlag(world, kDemo, demo, sizeof demo);
                if (foundrylogic::NeedDemoFlag(true, IsTrue(water), IsTrue(demo))) {
                    bool ok = SetFlag(world, kDemo, "True");
                    char now2[16];
                    ReadFlag(world, kDemo, now2, sizeof now2);
                    extra = std::string("; ") + kDemo + " " + Shown(demo) + " -> " + Shown(now2) +
                            (ok ? " (what Rm10 sets when Karn walks back, needed by the Rm06 socket)" : " (set FAILED)");
                }
            }
            ++ss.pickups;
            logger::Info("Foundry: Karn picked up the {} heartstone ({}; {}={}){}", st.label, ObjText("Karn", karn),
                         st.has, Shown(has), extra);
        } else if (now - ss.firedAt > kMonitorSeconds) {
            ss.firedAt = 0;
            ++ss.misses;
            logger::Info("Foundry: Karn did NOT pick up the {} heartstone within {:.0f} s ({}; {}={})", st.label,
                         kMonitorSeconds, ObjText("Karn", karn), st.has, Shown(has));
        }
        return;
    }

    if (!ss.logged && foundrylogic::Stuck(s)) {
        ss.logged = true;
        logger::Info("Foundry: {} heartstone on the ground but Karn doesn't have it ({}={}, {}={}, {}={}, {}={}, Karn "
                     "state {}, {}); asking him again after {:.0f} s of gameplay unless he picks it up himself",
                     st.label, st.onGround, Shown(onGround), st.obtained, Shown(obtained), st.has, Shown(has), st.placed,
                     Shown(placed), move[0] ? move : "-", ObjText("stone", stone), ss.rescue.grace);
    }
    if (!ss.rescue.Step(s, true, dt)) return;
    std::string karnBefore = ObjText("Karn", karn), stoneBefore = ObjText("stone", stone);
    void* script = st.only ? Find(world, st.only) : nullptr;
    int r = !st.only ? Fire(stone, st.event) : script ? FireOnlyFor(stone, st.event, script) : -2;
    logger::Info("Foundry: Karn never picked up the {} heartstone; asking him again ({} on {}: {}; {}; {})", st.label,
                 st.event, st.name, r == -2 ? "NOT sent, Karn's script doesn't listen" : r < 0 ? "call FAILED" : "sent", karnBefore, stoneBefore);
    if (r >= 0) ss.firedAt = now;
    ++ss.fires;
}

void StepKarn(void* world, void* karn, void* player, double dt) {
    foundrylogic::Vec3 k{}, d{};
    if (!Vec(karn, &k) || !Vec(player, &d)) return;
    if (!g_karnWatch.Step(k, d, true, dt)) return;
    std::string flags;
    for (const char* f : kTrapped) {
        char v[16];
        ReadFlag(world, f, v, sizeof v);
        if (v[0]) flags += std::string(flags.empty() ? "" : ", ") + f + "=" + v;
    }
    float dist = std::sqrt((k.x - d.x) * (k.x - d.x) + (k.y - d.y) * (k.y - d.y) + (k.z - d.z) * (k.z - d.z));
    logger::Info("Foundry: Karn hasn't moved for {:.0f} s of play, {:.0f} from Death ({}; Death at ({:.0f}, {:.0f}, "
                 "{:.0f}); {}). Logged only: if he never comes, see docs/development.md, known bug #37",
                 g_karnWatch.StillFor(), dist, ObjText("Karn", karn), d.x, d.y, d.z,
                 flags.empty() ? "no catch-up flag set" : flags);
}

bool g_testOn = true;  // game thread; dev sw=heartstone

void OnTick() {
    bool loading = framelimiter::Loading();
    if (loading && !g_wasLoading) {  // a new level / area load: one more try allowed
        for (StoneState& ss : g_stones) {
            ss.rescue.NewLevel();
            ss.firedAt = 0;
            ss.logged = false;
        }
        g_karnWatch.NewLevel();
    }
    g_wasLoading = loading;
    if (loading || !gamestate::InGameplay() || !g_testOn) return;  // cutscenes, menus, pause: nothing read, the waits are held
    double now = timing::Seconds();
    double dt = g_lastPoll > 0 ? now - g_lastPoll : 0;
    if (dt < 1.0 && g_lastPoll > 0) return;
    g_lastPoll = now;
    for (StoneState& ss : g_stones) ss.rescue.grace = g_testGrace > 0 ? g_testGrace : foundrylogic::Rescue::kGraceSeconds;

    void* player = Player();
    void* world = player ? WorldOf(player) : nullptr;
    // Only in the Foundry: one of its stones exists (Karn is also "Youngin" elsewhere in the first world).
    bool foundry = false;
    for (const Stone& st : kStones) foundry = foundry || (world && Find(world, st.name));
    void* karn = foundry ? Find(world, kKarn) : nullptr;
    if (!karn) {
        for (StoneState& ss : g_stones) ss.rescue.Step(foundrylogic::State{}, true, dt);
        return;
    }
    for (int i = 0; i < kNumStones; ++i) StepStone(i, world, karn, now, dt);
    StepKarn(world, karn, player, dt);
}

}  // namespace

void SetTestEnabled(bool on) { g_testOn = on; }
void SetTestGrace(double seconds) { g_testGrace = seconds; }

bool TestStone(const char* name, void** stone, float pos[3]) {
    void* player = Player();
    void* world = player ? WorldOf(player) : nullptr;
    void* obj = world ? Find(world, name) : nullptr;
    float p[4] = {};
    if (!obj || !Pos(obj, p)) return false;
    *stone = obj;
    pos[0] = p[0], pos[1] = p[1], pos[2] = p[2];
    return true;
}

bool TestMove(void* obj, const float pos[3]) {
    alignas(16) float buf[4] = {pos[0], pos[1], pos[2], 1.f};
    __try {
        (*reinterpret_cast<void(__fastcall***)(void*, const float*)>(obj))[0x68 / 8](obj, buf);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void TestCounts(int stone, int* fires, int* pickups, int* misses) {
    const StoneState& ss = g_stones[stone < 0 || stone >= kNumStones ? 0 : stone];
    *fires = ss.fires, *pickups = ss.pickups, *misses = ss.misses;
}

std::string SaveFlag(const char* level, const char* flag) {
    void* player = g_getFlag && g_nameCtor && g_nameDtor && g_nameStr && g_getPlayer ? Player() : nullptr;
    void* world = player ? WorldOf(player) : nullptr;
    char value[32] = "?";
    if (world) ReadFlag(world, flag, value, sizeof value, level);
    return value;
}

void Install() {
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_nameCtor = reinterpret_cast<NameCtor_t>(call(site + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(call(site + 0xB9));
    }
    if (uintptr_t site = memory::Resolve(patches::kItemListEntry))
        g_nameStr = reinterpret_cast<NameStr_t>(call(site + patches::kItemListEntryCStrCall));
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_find = reinterpret_cast<FindObject_t>(memory::Resolve(patches::kFindObjectByName));
    g_exec = reinterpret_cast<ExecEvent_t>(memory::Resolve(patches::kExecuteEvent));
    g_getFlag = reinterpret_cast<GetFlag_t>(memory::Resolve(patches::kGetSaveFlag));
    g_setFlag = reinterpret_cast<SetFlag_t>(memory::Resolve(patches::kSetSaveFlag));
    if (!g_nameCtor || !g_nameDtor || !g_nameStr || !g_getPlayer || !g_find || !g_exec || !g_getFlag || !g_setFlag) {
        logger::Info("Foundry: heartstone fix NOT installed (name {}/{}/{}, player {}, find {}, event {}, flags {}/{})",
                     g_nameCtor != nullptr, g_nameDtor != nullptr, g_nameStr != nullptr, g_getPlayer != nullptr,
                     g_find != nullptr, g_exec != nullptr, g_getFlag != nullptr, g_setFlag != nullptr);
        return;
    }
    framelimiter::AddTickListener(OnTick);
    logger::Write("Foundry: heartstone fix installed (all three heartstones; Karn watch)");
}
}  // namespace fixes::foundry
