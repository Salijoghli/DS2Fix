// The Bloodless: kills that aren't Death's own are never counted. Always on.
//
// The bug (reported since 2012, Steam app 388410 threads 496881136917259332, 135513421442137889, 496881136924809355):
// the Blademaster's quest "The Bloodless" asks for the three invisible Bloodless stalkers in the Forge Lands and the
// three Bloodless scarabs in the Kingdom of the Dead. When the last hit comes from one of Death's summons (Exhume's
// ghouls, Murder's crows), the kill doesn't count and that Bloodless never respawns (its onDead autosaves at once), so
// the quest stays at 2/3 for good.
//
// How the game counts (media/scripts.obsp, decoded by hand):
//   quest_z2sq6_the_bloodless: QuestKillObjective Z2SQ6_obj1_kill_bloodless_forge_lands (MonsterType
//   stalker_bloodless/stalker_bloodless) and Z2SQ6_obj2_kill_bloodless_dead_kingdom (scarab_hulk_bloodless/
//   scarab_hulk_bloodless), then multiprereqobjective Z2SQ6_obj3_return_to_blademaster.
//   base/questkillobjective: onAttach attaches its onKilled handler to *the player*; onKilled(hitinfo, monster) checks
//   Status, monster.instanceOf(MonsterType), then Quantity += 1. So only an onKilled event sent to Death counts.
// In the exe, the creature death function (0x14057C260, (creature, DamageEvent*); reached from Creature::applyDamage,
// patches.h kCreatureApplyDamage) sends the events:
//   attacker = event+0x160. If it isA Horse (Death's mount, Despair), onKilled goes to the player (game object ->
//   getPlayer); otherwise onKilled goes to the attacker itself (0x140586F8C: (target, unused, Object** victim,
//   Handle* hit), r9 = creature+0xC0). Then onDead goes to the creature (0x1405871CC). A null attacker with damage type
//   0x20 was already replaced by the player at the function's start. So a ghoul or crow gets the onKilled, Death
//   doesn't, and the quest objective never hears of it. (The Bloodless' own onDead spawns its lurchers and autosaves.)
//
// The fix: a mid hook at the join right after the attacker's onKilled (patches.h kKillCredit, before onDead): when
// the dying creature isA stalker_bloodless/stalker_bloodless or scarab_hulk_bloodless/scarab_hulk_bloodless (subclasses
// included) and the attacker is neither Death nor his horse (or there is none), DS2Fix sends the same onKilled to Death
// with the game's own function and arguments, exactly what the horse case does. The objective then counts it as usual
// (only while its Status says active, as always), before the Bloodless' onDead autosaves. Nothing else changes: no
// other enemy, no other kill. Logged: "Bloodless: ... credited to Death".
// Saves where a Bloodless already died uncounted are not repaired (it is gone from the level for good).
#include "fixes/bloodless.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "buildcheck.h"
#include "gearlist.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "smallfixlogic.h"

namespace fixes::bloodless {
namespace {

using Name = uint64_t;
using IsAName_t = bool(__fastcall*)(void* cls, const uint64_t* nameHash);
using GetClass_t = void*(__fastcall*)(void*);
using ClassName_t = const Name*(__fastcall*)(void*);
using NameStr_t = const char*(__fastcall*)(const Name*);
using GetPlayer_t = void*(__fastcall*)(void*);
using SendKilled_t = void(__fastcall*)(void* target, void* unused, void** victim, void* hit);

constexpr int kAttacker = 0x160;  // DamageEvent: attacker (Object*)
constexpr int kHitHandle = 0xC0;  // creature: the handle the game passes with onKilled (r15 = creature + 0xC0)

constexpr uint64_t kBloodless[] = {gearlist::NameHash("stalker_bloodless/stalker_bloodless"),
                                   gearlist::NameHash("scarab_hulk_bloodless/scarab_hulk_bloodless")};
constexpr uint64_t kHorseHash = gearlist::NameHash("Horse");

IsAName_t g_isAName = nullptr;
NameStr_t g_nameStr = nullptr;
GetPlayer_t g_getPlayer = nullptr;
SendKilled_t g_sendKilled = nullptr;
SafetyHookMid g_hook;

std::atomic<bool> g_testAll{false}, g_testOn{true};
void (*g_listener)(const Death&) = nullptr;
int g_credited = 0;

// ---- guarded reads (no C++ objects in these: SEH)

void* ClassOf(void* obj) {
    if (!obj) return nullptr;
    __try {
        return reinterpret_cast<GetClass_t>((*reinterpret_cast<void***>(obj))[1])(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool IsA(void* obj, uint64_t hash) {
    void* cls = ClassOf(obj);
    if (!cls) return false;
    __try {
        return g_isAName(cls, &hash);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

const char* ClassNameRaw(void* obj) {
    void* cls = ClassOf(obj);
    if (!cls || !g_nameStr) return nullptr;
    __try {
        const Name* n = reinterpret_cast<ClassName_t>((*reinterpret_cast<void***>(cls))[2])(cls);
        return n ? g_nameStr(n) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* Player() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* Attacker(void* event) {
    __try {
        return *reinterpret_cast<void**>(static_cast<uint8_t*>(event) + kAttacker);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool Send(void* player, void* victim, void* hit) {
    void* v = victim;  // the game passes a pointer to a local holding the raw creature pointer
    __try {
        g_sendKilled(player, nullptr, &v, hit);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string ClassName(void* obj) {
    if (!obj) return "";
    const char* s = ClassNameRaw(obj);
    return s ? s : "?";
}

// rbx = dying creature, rdi = DamageEvent, r15 = creature + 0xC0 (the onKilled handle argument).
void OnKillSent(safetyhook::Context& ctx) {
    void* victim = reinterpret_cast<void*>(ctx.rbx);
    void* event = reinterpret_cast<void*>(ctx.rdi);
    void* hit = reinterpret_cast<void*>(ctx.r15);
    if (!victim || !event) return;
    bool testAll = g_testAll.load(std::memory_order_relaxed);
    bool bloodless = IsA(victim, kBloodless[0]) || IsA(victim, kBloodless[1]);
    if (!bloodless && !testAll && !g_listener) return;  // the common case: one class check per creature death

    void* attacker = Attacker(event);
    void* player = Player();
    bool credited = false, ok = false;
    // Death's own kills and his horse's already reach him; anything else (summons, other enemies, no attacker) doesn't.
    bool shapeOk = ctx.r15 == ctx.rbx + kHitHandle;  // the function's own layout; never call with anything else
    if (g_testOn.load(std::memory_order_relaxed) &&
        smallfix::CreditToDeath(bloodless, testAll, player != nullptr, attacker && attacker == player,
                                attacker && attacker != player && IsA(attacker, kHorseHash), shapeOk)) {
        ok = Send(player, victim, hit);
        credited = true;
        ++g_credited;
        logger::Info("Bloodless: {} killed by {} (not Death): kill {} to Death{}{}", ClassName(victim),
                     attacker ? ClassName(attacker) : std::string("nothing"), ok ? "credited" : "credit FAILED",
                     bloodless ? " for the Bloodless quest" : " (test: any creature)",
                     ok ? "" : " (the game's onKilled call faulted)");
    } else if (bloodless) {
        logger::Info("Bloodless: {} killed by {}{}", ClassName(victim),
                     attacker ? ClassName(attacker) : std::string("nothing"),
                     !player     ? " (player not found: nothing done)"
                     : !shapeOk  ? " (unexpected registers: nothing done)"
                                 : " (Death's own kill: the game counts it)");
    }
    if (g_listener) {
        Death d;
        d.victim = ClassName(victim);
        d.attacker = attacker ? ClassName(attacker) : "";
        d.credited = credited;
        d.callOk = ok;
        g_listener(d);
    }
}

}  // namespace

void SetTestAllCreatures(bool on) { g_testAll = on; }
void SetTestEnabled(bool on) { g_testOn = on; }
void SetDeathListener(void (*fn)(const Death&)) { g_listener = fn; }

void Install() {
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    g_isAName = reinterpret_cast<IsAName_t>(memory::Resolve(patches::kClassIsAName));
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kItemListEntry))  // before itemhelp hooks that function
        g_nameStr = reinterpret_cast<NameStr_t>(call(site + patches::kItemListEntryCStrCall));
    uintptr_t at = memory::Resolve(patches::kKillCredit);
    if (at) g_sendKilled = reinterpret_cast<SendKilled_t>(call(at + patches::kKillCreditSendCall));
    if (!g_isAName || !g_getPlayer || !at || !g_sendKilled) {
        logger::Info("Bloodless: kill credit fix NOT installed (class check {}, player {}, death site {}, onKilled {})",
                     g_isAName != nullptr, g_getPlayer != nullptr, at != 0, g_sendKilled != nullptr);
        buildcheck::MarkOff(buildcheck::Feature::Bloodless);
        return;
    }
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(at), &OnKillSent);
    if (!g_hook) {
        logger::Info("Bloodless: kill credit fix NOT installed (hook at {:#x} failed)", at);
        buildcheck::MarkOff(buildcheck::Feature::Bloodless);
        return;
    }
    logger::Write("Bloodless: kill credit fix installed (kills of the Bloodless by summons count for Death)");
}
}  // namespace fixes::bloodless
