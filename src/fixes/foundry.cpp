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
// The first (Rm08) and third (Rm12) heartstones start Karn's walk from the stone's onGround event instead, which
// also drives other things in those rooms (Rm08's room crumble, Rm12's respawn region, VO), so re-firing it isn't a
// clean retry; they are left alone.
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
constexpr const char* kStone = "Youngin_Rm11_HeartStone";
constexpr const char* kKarn = "Youngin";
constexpr const char* kEvent = "onGhostHookImpactEvent";
constexpr const char* kOnGround = "Z1_LD_Rm11_HeartstoneOnGround";
constexpr const char* kObtained = "Z1_LD_Rm11_Second_Heartstone_Obtained";
constexpr const char* kHasRm11 = "HasHeartStoneRm11";
constexpr const char* kPlaced = "Z1_LD_Rm06_Heartstone_02_Placed";
constexpr const char* kWaterReturned = "Z1_LD_Rm06_WaterReturned";
constexpr const char* kDemo = "Z1_LD_DEMO_PlayerLetKarnOutCorrectly";
constexpr double kMonitorSeconds = 90;

NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
NameStr_t g_nameStr = nullptr;
GetPlayer_t g_getPlayer = nullptr;
FindObject_t g_find = nullptr;
ExecEvent_t g_exec = nullptr;
GetFlag_t g_getFlag = nullptr;
SetFlag_t g_setFlag = nullptr;

foundrylogic::Rescue g_rescue;
bool g_wasLoading = false;
double g_lastPoll = 0;
double g_firedAt = 0;  // > 0: watching for the pickup
bool g_loggedFoundry = false;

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

// The flag's value ("True", "False", "" = never set), "?" if the read failed.
void ReadFlag(void* world, const char* flag, char* out, size_t cap) {
    Name level = 0, f = 0, v = 0;
    __try {
        g_nameCtor(&level, kLevel, false);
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

void OnTick() {
    bool loading = framelimiter::Loading();
    if (loading && !g_wasLoading) {  // a new level / area load: one more try allowed
        g_rescue.NewLevel();
        g_firedAt = 0;
        g_loggedFoundry = false;
    }
    g_wasLoading = loading;
    if (loading || !gamestate::InGameplay()) return;  // cutscenes, menus, pause: nothing read, the wait is held
    double now = timing::Seconds();
    double dt = g_lastPoll > 0 ? now - g_lastPoll : 0;
    if (dt < 1.0 && g_lastPoll > 0) return;
    g_lastPoll = now;
    if (g_rescue.Fired() && g_firedAt == 0) return;  // done for this level load

    void* player = Player();
    void* world = player ? WorldOf(player) : nullptr;
    void* stone = world ? Find(world, kStone) : nullptr;
    void* karn = stone ? Find(world, kKarn) : nullptr;
    foundrylogic::State s;
    s.inFoundry = stone && karn;
    if (!s.inFoundry) {
        g_rescue.Step(s, true, dt);
        return;
    }
    char onGround[16], obtained[16], has[16], placed[16], move[64];
    ReadFlag(world, kOnGround, onGround, sizeof onGround);
    ReadFlag(world, kObtained, obtained, sizeof obtained);
    ReadFlag(world, kHasRm11, has, sizeof has);
    ReadFlag(world, kPlaced, placed, sizeof placed);
    MoveState(karn, move, sizeof move);
    s.onGround = IsTrue(onGround);
    s.obtained = IsTrue(obtained);
    s.hasStone = IsTrue(has);
    s.placed = IsTrue(placed);
    s.karnBusy = foundrylogic::KarnBusy(move);

    if (g_firedAt > 0) {  // watching for the pickup
        if (s.hasStone && s.karnBusy) {
            g_firedAt = 0;
            char water[16], demo[16];
            ReadFlag(world, kWaterReturned, water, sizeof water);
            ReadFlag(world, kDemo, demo, sizeof demo);
            std::string extra;
            if (foundrylogic::NeedDemoFlag(true, IsTrue(water), IsTrue(demo))) {
                bool ok = SetFlag(world, kDemo, "True");
                char now2[16];
                ReadFlag(world, kDemo, now2, sizeof now2);
                extra = std::string("; ") + kDemo + " " + Shown(demo) + " -> " + Shown(now2) +
                        (ok ? " (what Rm10 sets when Karn walks back, needed by the Rm06 socket)" : " (set FAILED)");
            }
            logger::Info("Foundry: Karn picked up the second heartstone ({}; {}={}){}", ObjText("Karn", karn), kHasRm11,
                         Shown(has), extra);
        } else if (now - g_firedAt > kMonitorSeconds) {
            g_firedAt = 0;
            logger::Info("Foundry: Karn did NOT pick up the second heartstone within {:.0f} s ({}; {}={})",
                         kMonitorSeconds, ObjText("Karn", karn), kHasRm11, Shown(has));
        }
        return;
    }

    if (!g_loggedFoundry && foundrylogic::Stuck(s)) {
        g_loggedFoundry = true;
        logger::Info("Foundry: second heartstone on the ground but Karn doesn't have it ({}={}, {}={}, {}={}, {}={}, "
                     "Karn state {}); asking him again after {:.0f} s of gameplay unless he picks it up himself",
                     kOnGround, Shown(onGround), kObtained, Shown(obtained), kHasRm11, Shown(has), kPlaced,
                     Shown(placed), move[0] ? move : "-", foundrylogic::Rescue::kGraceSeconds);
    }
    if (!g_rescue.Step(s, true, dt)) return;
    std::string karnBefore = ObjText("Karn", karn), stoneBefore = ObjText("stone", stone);
    int r = Fire(stone, kEvent);
    logger::Info("Foundry: Karn never picked up the second heartstone; asking him again ({} on {}: {}; {}; {})", kEvent,
                 kStone, r < 0 ? "call FAILED" : "sent", karnBefore, stoneBefore);
    if (r >= 0) g_firedAt = now;
}

}  // namespace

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
    logger::Write("Foundry: second heartstone fix installed");
}
}  // namespace fixes::foundry
