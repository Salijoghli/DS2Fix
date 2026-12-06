// Earth: Uriel's angel barriers that stay up (also in the game alone). Always on, logged ("Barrier: ...").
//
// How the game does it (worlds.bin, Z3_Earth_03_Angel_Spawner_VSM / Z3_Earth_05_VSM; barrierlogic.h has the table):
//   Uriel's dialog calls Unlock_Angel_Barrier_2 / _3: the barrier scene (z3_Earth_Rm03 / Rm05_AngelBarrier_Cine)
//   plays; its start sends Uriel walking to the barrier, her arrival plays 'Cine - RemoveBarrier' and 1.5 s later an
//   InvokeMethodModule calls the barrier's script method deactivate (zone03_angel_barrier: setState(Deactivate):
//   collision body and obstacle off, "End" animation). The scene's finish sets Uriel ambient and the save flag
//   (Z3_Earth_Barrier2_Down / Barrier03_Down), then autosaves. When the finish came before her arrival, the walk was
//   cancelled and the barrier stayed up with the flag already saved; on the next load the level script reads the flag
//   and leaves the barrier down, which is why reloading fixed it. cutsceneskip.cpp now completes a late walk before
//   the finish; this is the last resort if the barrier is still up anyway.
//
// The call: InvokeMethodModule's input (0x1408A9AA8) finds each object by name and calls the game's "call this
//   object's script function by name" (0x140105480, obj, const Name* method; true when the function ran), then fires
//   its output. WorldObject::executeEvent (kExecuteEvent) makes the same call first (its first call, +0x1D), then
//   notifies the object's event listeners. DS2Fix calls 0x140105480 directly with "deactivate": exactly the module's
//   call, without listeners (no AttachEventModule listens for one).
// The barrier's state: its script state isn't read; a mid hook on that same function records every activate /
//   deactivate made on the two barriers (by name) since the level loaded. The level scripts activate a barrier on
//   load only while its flag isn't set; without a call seen it is down (its onInit leaves it down).
// The rescue: polled once a second in gameplay. A barrier counts as overdue while its last call was activate and its
//   flag is True (read like the SaveDataModule: its FlagWorld, level Z3_Earth) or its scene finished during this load
//   (cutsceneskip's walk-scene listener). After 10 s of overdue gameplay with Death within 3,000 units of it, DS2Fix
//   calls deactivate, logged with the state before and after. Once per barrier and level load.
// Saves: a save with the flag set loads with the barrier down (the level script), so there is nothing to do; one with
//   the barrier up is only rescued once its flag is True. A "scene done but flag missing" save can't be told apart
//   from one before the scene (the flag is set by the finish itself, before the autosave), so it is left alone.
#include "fixes/barrier.h"

#include <windows.h>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include <safetyhook.hpp>

#include "barrierlogic.h"
#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "gearlist.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::barrier {
namespace {
namespace bl = barrierlogic;

using Name = uint64_t;
using NameCtor_t = void*(__fastcall*)(Name*, const char*, bool);
using NameDtor_t = void(__fastcall*)(Name*);
using NameStr_t = const char*(__fastcall*)(const Name*);
using GetPlayer_t = void*(__fastcall*)(void*);
using FindObject_t = void*(__fastcall*)(void* world, const Name*);
using CallScript_t = bool(__fastcall*)(void* obj, const Name* function);
using GetFlag_t = Name*(__fastcall*)(void*, Name* out, const Name* world, const Name* level, const Name* flag);
using GetName_t = const Name*(__fastcall*)(void*);
using GetPos_t = float*(__fastcall*)(void*, float*);

constexpr int kWorldOffset = 0x58;  // WorldObject: World*
constexpr int kWorldName = 0x10;    // World: Name
constexpr int kGetNameSlot = 0x58;  // WorldObject vtable: const Name* getName()
constexpr int kGetPosSlot = 0x70;   // WorldObject vtable: getPosition(this, float out[4])
constexpr int kFlags = 0xB8;        // WorldObject flags; bit 13 set / cleared by setObstacleEnabled (logged only)
constexpr int kExecCallOffset = 0x1D;  // kExecuteEvent: E8 call of the script-function call

constexpr uint64_t kActivate = gearlist::NameHash("activate");
constexpr uint64_t kDeactivate = gearlist::NameHash("deactivate");
constexpr size_t kCount = std::size(bl::kBarriers);
constexpr double kTestGrace = 3.0;

NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
NameStr_t g_nameStr = nullptr;
GetPlayer_t g_getPlayer = nullptr;
FindObject_t g_find = nullptr;
CallScript_t g_call = nullptr;
GetFlag_t g_getFlag = nullptr;
SafetyHookMid g_callHook;
uint64_t g_hash[kCount] = {};
bool g_test = false;
bool g_rescuing = false;  // DS2Fix's own deactivate is running

struct State {
    bl::Last last = bl::Last::None;  // what its script was last told (hook)
    void* obj = nullptr;             // the object that call went to
    double lastAt = 0;
    bool sceneDone = false;  // its scene finished during this load
    bool loggedOverdue = false;
    bl::Rescue rescue;
    double checkAt = 0;  // > 0: log the state again then (after the rescue)
};
State g_state[kCount];
bool g_wasLoading = false;
double g_lastPoll = 0;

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

int Call(void* obj, const char* function) {  // 1 / 0 = the game's result, -1 = failed
    Name n = 0;
    int r = -1;
    __try {
        g_nameCtor(&n, function, false);
        r = g_call(obj, &n) ? 1 : 0;
        g_nameDtor(&n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = -1;
    }
    return r;
}

// The flag's value ("True", "False", "" = never set), "?" if the read failed. world: "" = the object's world.
void ReadFlag(void* worldObj, const char* world, const char* level, const char* flag, char* out, size_t cap) {
    Name w = 0, l = 0, f = 0, v = 0;
    __try {
        const Name* wn = reinterpret_cast<const Name*>(static_cast<char*>(worldObj) + kWorldName);
        if (world[0]) {
            g_nameCtor(&w, world, false);
            wn = &w;
        }
        g_nameCtor(&l, level, false);
        g_nameCtor(&f, flag, false);
        g_getFlag(nullptr, &v, wn, &l, &f);
        const char* s = v ? g_nameStr(&v) : "";
        strncpy_s(out, cap, s ? s : "", _TRUNCATE);
        g_nameDtor(&v);
        g_nameDtor(&f);
        g_nameDtor(&l);
        if (world[0]) g_nameDtor(&w);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        strncpy_s(out, cap, "?", _TRUNCATE);
    }
}

bool Pos(void* obj, float* out) {
    __try {
        (*reinterpret_cast<GetPos_t**>(obj))[kGetPosSlot / 8](obj, out);
        return std::isfinite(out[0]) && std::isfinite(out[1]) && std::isfinite(out[2]);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ObstacleBit(void* obj) {  // -1 = unreadable
    __try {
        return (*reinterpret_cast<uint32_t*>(static_cast<char*>(obj) + kFlags) >> 13) & 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

uint64_t NameOf(void* obj) {
    __try {
        const Name* n = reinterpret_cast<GetName_t>((*reinterpret_cast<void***>(obj))[kGetNameSlot / 8])(obj);
        return n ? *n : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

uint64_t ReadHash(const Name* n) {
    __try {
        return n ? *n : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// ---- game thread

const char* LastText(bl::Last l) {
    return l == bl::Last::Activate ? "up (activated)" : l == bl::Last::Deactivate ? "down (deactivated)" : "down (no call)";
}

ScriptCallListener g_listener = nullptr;  // set once at startup, before gameplay

// Entry of the script-function call (rcx = object, rdx = const Name* function).
void OnCallScript(safetyhook::Context& ctx) {
    if (ScriptCallListener l = g_listener) l(reinterpret_cast<void*>(ctx.rcx), reinterpret_cast<const void*>(ctx.rdx));
    uint64_t f = ReadHash(reinterpret_cast<const Name*>(ctx.rdx));
    if (f != kActivate && f != kDeactivate) return;
    void* obj = reinterpret_cast<void*>(ctx.rcx);
    if (!obj) return;
    uint64_t n = NameOf(obj);
    for (size_t i = 0; i < kCount; ++i) {
        if (n != g_hash[i]) continue;
        auto& s = g_state[i];
        s.last = f == kActivate ? bl::Last::Activate : bl::Last::Deactivate;
        s.obj = obj;
        s.lastAt = timing::Seconds();
        logger::Info("Barrier: {} {} by {}", bl::kBarriers[i].name, f == kActivate ? "activated" : "deactivated",
                     g_rescuing ? "DS2Fix" : "its script");
        return;
    }
}

void OnSceneDone(const char* scene) {
    for (size_t i = 0; i < kCount; ++i)
        if (bl::kBarriers[i].scene == scene && !g_state[i].sceneDone) {
            g_state[i].sceneDone = true;
            logger::Info("Barrier: {} finished; {} should go down now", scene, bl::kBarriers[i].name);
        }
}

std::string Where(void* obj) {
    float p[4] = {};
    char b[96];
    if (Pos(obj, p)) std::snprintf(b, sizeof b, "(%.0f, %.0f, %.0f)", p[0], p[1], p[2]);
    else std::snprintf(b, sizeof b, "(?)");
    return b;
}

void Poll(size_t i, void* world, void* player, double now, double dt) {
    const auto& b = bl::kBarriers[i];
    auto& s = g_state[i];
    char name[64];
    strncpy_s(name, b.name.data(), _TRUNCATE);
    void* obj = Find(world, name);
    if (!obj) return;  // not in the loaded world / region
    if (s.obj && s.obj != obj) {  // a call seen for an older object (previous load)
        s.last = bl::Last::None;
        s.obj = nullptr;
    }
    if (s.checkAt > 0 && now >= s.checkAt) {
        s.checkAt = 0;
        int bit = ObstacleBit(obj);
        logger::Info("Barrier: {} 2 s after DS2Fix's deactivate: {}, obstacle flag {}", b.name, LastText(s.last),
                     bit < 0 ? "?" : bit ? "on" : "off");
        if (g_test)
            logger::Info("BarrierTest: RESULT {} ({} {})", s.last == bl::Last::Deactivate ? "PASS" : "FAIL", b.name,
                         LastText(s.last));
    }
    bool up = bl::Up(s.last);
    char flag[16] = "";
    char fw[32], fl[32], ff[64];
    strncpy_s(fw, b.flagWorld.data(), _TRUNCATE);
    strncpy_s(fl, b.flagLevel.data(), _TRUNCATE);
    strncpy_s(ff, b.flag.data(), _TRUNCATE);
    if (up) ReadFlag(world, fw, fl, ff, flag, sizeof flag);
    bool flagSet = std::strcmp(flag, "True") == 0;
    bool due = flagSet || s.sceneDone || g_test;
    float pp[4] = {}, bp[4] = {};
    bool inRoom = Pos(player, pp) && Pos(obj, bp) &&
                std::hypot(pp[0] - bp[0], pp[1] - bp[1], pp[2] - bp[2]) <= bl::kRoomRadius;
    if (up && due && !s.loggedOverdue && !s.rescue.Fired()) {
        s.loggedOverdue = true;
        logger::Info("Barrier: {} is up while it should be down ({} = {}{}{}); taking it down after {:.0f} s of gameplay "
                     "with Death in its room unless the script does",
                     b.name, b.flag, flag[0] ? flag : "(unset)", s.sceneDone ? ", its scene finished" : "",
                     g_test ? ", TEST" : "", g_test ? kTestGrace : bl::Rescue::kGraceSeconds);
    }
    if (!s.rescue.Step(due, up, inRoom, gamestate::InGameplay(), dt, g_test ? kTestGrace : bl::Rescue::kGraceSeconds))
        return;
    int bitBefore = ObstacleBit(obj);
    std::string where = Where(obj), death = Where(player);
    g_rescuing = true;
    int r = Call(obj, "deactivate");
    g_rescuing = false;
    int bitAfter = ObstacleBit(obj);
    logger::Info("Barrier: {} still up {:.0f} s after it should have gone down ({} = {}{}); deactivated by DS2Fix, the "
                 "call the level script makes: {}; before: {}, obstacle flag {}; after: {}, obstacle flag {} (barrier at "
                 "{}, Death at {})",
                 b.name, s.rescue.Overdue(), b.flag, flag[0] ? flag : "(unset)", s.sceneDone ? ", its scene finished" : "",
                 r < 0 ? "call FAILED" : r ? "ran" : "function NOT found", "up (activated)",
                 bitBefore < 0 ? "?" : bitBefore ? "on" : "off", LastText(s.last),
                 bitAfter < 0 ? "?" : bitAfter ? "on" : "off", where, death);
    s.checkAt = now + 2.0;
}

void OnTick() {
    bool loading = framelimiter::Loading();
    if (loading && !g_wasLoading)  // a new level / area load
        for (auto& s : g_state) {
            s.last = bl::Last::None;
            s.obj = nullptr;
            s.sceneDone = false;
            s.loggedOverdue = false;
            s.rescue.NewLevel();
            s.checkAt = 0;
        }
    g_wasLoading = loading;
    if (loading) return;
    double now = timing::Seconds();
    if (g_lastPoll > 0 && now - g_lastPoll < 1.0) return;
    double dt = g_lastPoll > 0 ? now - g_lastPoll : 0;
    g_lastPoll = now;
    bool any = false;  // only when a barrier's script has been called this load (Earth)
    for (auto& s : g_state) any |= s.obj != nullptr || s.sceneDone;
    if (!any && !g_test) return;
    void* player = Player();
    void* world = player ? WorldOf(player) : nullptr;
    if (!world) return;
    for (size_t i = 0; i < kCount; ++i) Poll(i, world, player, now, dt);
}

}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring testFlag = gameDir + L"DS2Fix_barriertest";
    if (GetFileAttributesW(testFlag.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileW(testFlag.c_str());
        g_test = true;
    }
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
    if (uintptr_t exec = memory::Resolve(patches::kExecuteEvent))
        g_call = reinterpret_cast<CallScript_t>(call(exec + kExecCallOffset));
    g_getFlag = reinterpret_cast<GetFlag_t>(memory::Resolve(patches::kGetSaveFlag));
    if (!g_nameCtor || !g_nameDtor || !g_nameStr || !g_getPlayer || !g_find || !g_call || !g_getFlag) {
        logger::Info("Barrier: angel barrier rescue NOT installed (name {}/{}/{}, player {}, find {}, script call {}, "
                     "flag {})",
                     g_nameCtor != nullptr, g_nameDtor != nullptr, g_nameStr != nullptr, g_getPlayer != nullptr,
                     g_find != nullptr, g_call != nullptr, g_getFlag != nullptr);
        return;
    }
    for (size_t i = 0; i < kCount; ++i) g_hash[i] = gearlist::NameHash(bl::kBarriers[i].name);
    g_callHook = safetyhook::create_mid(reinterpret_cast<void*>(g_call), &OnCallScript);
    if (!g_callHook) {
        logger::Info("Barrier: angel barrier rescue NOT installed (hook on the script call {:#x} failed)",
                     reinterpret_cast<uintptr_t>(g_call));
        return;
    }
    cutsceneskip::SetWalkSceneDoneListener(&OnSceneDone);
    framelimiter::AddTickListener(&OnTick);
    logger::Info("Barrier: angel barrier rescue installed{}",
                 g_test ? " (TEST: DS2Fix_barriertest, acts without the flag after 3 s near a barrier that is up)" : "");
}

bool SetScriptCallListener(ScriptCallListener fn) {
    if (!g_callHook) return false;
    g_listener = fn;
    return true;
}
}  // namespace fixes::barrier
