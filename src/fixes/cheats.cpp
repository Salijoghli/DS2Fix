// Cheats (all off by default, [Cheats] in DS2Fix.ini / "Cheats" tab in the F2 menu).
//
// Everything goes through the game's own functions where one exists, so the HUD, the save and the game's own
// clamping stay consistent:
//   God mode          Player::applyDamage (vtable slot 0x2D8 of the player classes) sees damage 0. As a backstop
//                     (damage that bypasses that function), health is topped up with the game's addHealth each frame.
//   Infinite wrath    the game's addWrath tops wrath up to the maximum (attribute 0x1F) each frame.
//   Infinite potions  Consumable::use subtracts 1 from the stack (`add [quantity], ebx`, ebx = -1); a mid hook makes
//                     it subtract 0. Covers every consumable (health and wrath potions, ...).
//   No cooldowns      the consumable cooldown check (the only cooldown the game has: wrath abilities cost wrath
//                     instead) always answers "ready".
//   One-hit kills     Character / Creature applyDamage: when the attacker in the damage event (+0x160 / +0x168) is the
//                     player, the damage is raised above the victim's health. Bosses (registered with the game's
//                     registerBoss, flag bit 10 of [creature+0xCE4]) only with the separate boss toggle.
//   XP / gold         Player::addExperience and Player::addCurrency scale positive amounts. The merchant's sell path
//                     (a direct call, recognised by its return address) is not scaled.
//   Buttons           addCurrency (no gold bonus), addBonusSkillPoints, and addExperience with exactly the XP the
//                     current level needs (the game's own required-XP lookup), so the game levels up normally
//                     (skill point, level-up effect, HUD). They run on the game thread at the start of the next frame.
//
// The player is the game's getPlayer (what scripts get), checked to be a player class (its vtable slot 0x2D8 is
// Player::applyDamage) before anything touches it. Anything not found disables only the cheats that need it.

#include "fixes/cheats.h"

#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::cheats {
namespace {
constexpr const wchar_t* kSection = L"Cheats";

constexpr int kStatsOffset = 0x3D0;      // Character: float* stats (+0 health, +4 wrath)
constexpr int kDamageOffset = 0x28;      // DamageEvent: float damage
constexpr int kAttackerOffset = 0x160;   // DamageEvent: attacker (player for the player's own hits)
constexpr int kAttacker2Offset = 0x168;
constexpr int kBossFlagsOffset = 0xCE4;  // Creature: bit 10 set by registerBoss
constexpr int kMaxWrathAttr = 0x1F;

using ApplyDamage_t = uintptr_t(__fastcall*)(void*, void*);
using AddInt_t = uintptr_t(__fastcall*)(void*, int);
using AddCurrency_t = uintptr_t(__fastcall*)(void*, int, bool);
using AddStat_t = uintptr_t(__fastcall*)(void*, float, bool);
using GetPlayer_t = void*(__fastcall*)(void*);
using GetMaxHealth_t = int(__fastcall*)(void*);
using DescGet_t = void**(__fastcall*)(void*, void**);  // (this, Handle* out) -> out
using RequiredXp_t = unsigned(__fastcall*)(void*, int);
using VBool_t = bool(__fastcall*)(void*);
using VInt_t = int(__fastcall*)(void*);
using GetAttr_t = int*(__fastcall*)(void*, int);

SafetyHookInline g_playerDmgHook, g_charDmgHook, g_creatureDmgHook, g_addExpHook, g_addGoldHook, g_cooldownHook;
SafetyHookMid g_takeHook;

uintptr_t g_playerDmgFn = 0;  // Player::applyDamage: identifies player-class objects by their vtable
uintptr_t g_sellReturn = 0;
AddInt_t g_addSkill = nullptr;
AddStat_t g_addWrath = nullptr, g_addHealth = nullptr;
GetPlayer_t g_getPlayer = nullptr;
GetMaxHealth_t g_getMaxHealth = nullptr;
DescGet_t g_descGet = nullptr;
RequiredXp_t g_requiredXp = nullptr;

// What is available (resolved and hooked).
bool g_haveGod = false, g_haveWrath = false, g_havePotions = false, g_haveCooldown = false, g_haveOneHit = false,
     g_haveXp = false, g_haveGold = false, g_haveSkill = false, g_haveLevel = false;

// Settings.
std::atomic<bool> g_god{false}, g_infWrath{false}, g_infPotions{false}, g_noCooldown{false}, g_oneHit{false},
    g_oneHitBoss{false};
std::atomic<float> g_xpMult{1.f}, g_goldMult{1.f};

// Queued button actions (game thread drains them).
std::atomic<int> g_goldQueued{0}, g_skillQueued{0}, g_levelQueued{0};

std::atomic<void*> g_player{nullptr};  // last player seen by the game thread
std::atomic<int> g_oneHitLogged{0}, g_oneHitSkipLogged{0};

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}

void Release(void* p) {  // the game's intrusive ref-counted handle (refcount at +8)
    if (!p) return;
    auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
    if (_InterlockedDecrement(rc) == 0) {
        *rc = static_cast<long>(0xdeaddead);
        (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
    }
}

// ---- guarded reads (no C++ objects in these: they use SEH)

bool IsPlayerClass(void* obj) {
    if (!obj) return false;
    __try {
        return reinterpret_cast<uintptr_t>(VFunc<void*>(obj, 0x2D8)) == g_playerDmgFn;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* FindPlayer() {
    __try {
        void* p = g_getPlayer(nullptr);
        return IsPlayerClass(p) ? p : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

float ReadHealth(void* character) {
    __try {
        return **reinterpret_cast<float**>(static_cast<char*>(character) + kStatsOffset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.f;
    }
}

bool FromPlayer(void* event) {
    __try {
        auto* e = static_cast<char*>(event);
        void* a = *reinterpret_cast<void**>(e + kAttackerOffset);
        void* b = *reinterpret_cast<void**>(e + kAttacker2Offset);
        void* player = g_player;
        return (a && (a == player || IsPlayerClass(a))) || (b && (b == player || IsPlayerClass(b)));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- damage

uintptr_t __fastcall PlayerDamageDetour(void* self, void* event) {
    if (g_god && event) *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) = 0.f;
    return g_playerDmgHook.call<uintptr_t>(self, event);
}

// Raises the damage above the victim's health when the player hits a non-player character. Returns the value it
// wrote (0 = untouched) so the caller can restore the event afterwards.
float OneHit(void* self, void* event, bool boss) {
    if (!g_oneHit || !event || (boss && !g_oneHitBoss)) return 0.f;
    float& damage = *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset);
    if (!(damage > 0.f) || IsPlayerClass(self) || self == g_player) return 0.f;
    if (!FromPlayer(event)) {
        if (g_oneHitSkipLogged++ < 3) logger::Write("Cheats: one-hit kills: a hit not from the player was left alone");
        return 0.f;
    }
    float health = ReadHealth(self);
    if (health <= 0.f) return 0.f;
    float kill = std::min(std::max(damage, health * 4.f + 1000.f), 1e9f);
    damage = kill;
    if (g_oneHitLogged++ < 5) logger::Info("Cheats: one-hit kill ({}health {:.0f})", boss ? "boss, " : "", health);
    return kill;
}

void Restore(void* event, float wrote, float original) {
    if (wrote == 0.f) return;
    float& damage = *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset);
    if (damage == wrote) damage = original;  // unless the game changed it itself
}

uintptr_t __fastcall CharDamageDetour(void* self, void* event) {
    float original = event ? *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) : 0.f;
    float wrote = OneHit(self, event, false);
    uintptr_t r = g_charDmgHook.call<uintptr_t>(self, event);
    Restore(event, wrote, original);
    return r;
}

uintptr_t __fastcall CreatureDamageDetour(void* self, void* event) {
    float original = event ? *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) : 0.f;
    bool boss = g_oneHit && (*reinterpret_cast<uint32_t*>(static_cast<char*>(self) + kBossFlagsOffset) & 0x400) != 0;
    float wrote = OneHit(self, event, boss);
    uintptr_t r = g_creatureDmgHook.call<uintptr_t>(self, event);
    Restore(event, wrote, original);
    return r;
}

// ---- XP / gold

int Scale(int amount, float mult) {
    if (amount <= 0 || mult == 1.f) return amount;
    double v = std::round(static_cast<double>(amount) * mult);
    return static_cast<int>(std::clamp(v, 1.0, 100000000.0));
}

uintptr_t __fastcall AddExperienceDetour(void* self, int xp) {
    return g_addExpHook.call<uintptr_t>(self, Scale(xp, g_xpMult));
}

uintptr_t __fastcall AddCurrencyDetour(void* self, int gold, bool bonus) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != g_sellReturn) gold = Scale(gold, g_goldMult);
    return g_addGoldHook.call<uintptr_t>(self, gold, bonus);
}

// ---- potions / cooldowns

void OnConsumableTake(safetyhook::Context& ctx) {
    if (g_infPotions) ctx.rbx = 0;  // quantity += 0 instead of -1
}

bool __fastcall CooldownDetour(void* self) {
    if (g_noCooldown) return false;
    return g_cooldownHook.call<bool>(self);
}

// ---- game-thread work (SEH-guarded; a failure disables that cheat)

bool TopUp(void* p, bool health, bool wrath) {
    __try {
        float* stats = *reinterpret_cast<float**>(static_cast<char*>(p) + kStatsOffset);
        if (health && stats[0] > 0.f) {
            int max = g_getMaxHealth(p);
            if (max > 0 && stats[0] < static_cast<float>(max)) g_addHealth(p, static_cast<float>(max), false);
        }
        if (wrath) {
            int* max = VFunc<GetAttr_t>(p, 0x478)(p, kMaxWrathAttr);
            if (max && *max > 0 && stats[1] < static_cast<float>(*max)) g_addWrath(p, static_cast<float>(*max), false);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallAddGold(void* p, int gold) {
    __try {
        g_addGoldHook.call<uintptr_t>(p, gold, false);  // original: not scaled by the gold multiplier
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallAddSkill(void* p, int n) {
    __try {
        g_addSkill(p, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// XP the current level needs in total (0 if unknown), and whether the player is at the maximum level.
unsigned RequiredXp(void* p, bool* atMax, int* level) {
    __try {
        *atMax = VFunc<VBool_t>(p, 0x600)(p);
        *level = VFunc<VInt_t>(p, 0x250)(p);
        void* desc = nullptr;
        g_descGet(p, &desc);
        if (!desc) return 0;
        unsigned req = g_requiredXp(desc, *level);
        Release(desc);
        return req;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool CallAddXp(void* p, int xp) {
    __try {
        g_addExpHook.call<uintptr_t>(p, xp);  // original: not scaled by the XP multiplier
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void DoLevelUp(void* p) {
    bool atMax = false;
    int level = 0;
    unsigned req = RequiredXp(p, &atMax, &level);
    if (atMax) {
        logger::Info("Cheats: level up: already at the maximum level ({})", level);
        return;
    }
    if (req == 0 || req > 100000000) {
        logger::Info("Cheats: level up: required XP not found (level {}, {}), button disabled", level, req);
        g_haveLevel = false;
        return;
    }
    // A full level's worth always crosses the threshold once and keeps the progress made towards the next one.
    if (!CallAddXp(p, static_cast<int>(req))) {
        logger::Write("Cheats: level up failed, button disabled");
        g_haveLevel = false;
        return;
    }
    logger::Info("Cheats: level up from {} (+{} XP)", level, req);
}

void OnTick() {
    int gold = g_goldQueued.exchange(0), skill = g_skillQueued.exchange(0), levels = g_levelQueued.exchange(0);
    bool god = g_god && g_haveGod && g_addHealth && g_getMaxHealth, wrath = g_infWrath && g_haveWrath;
    bool oneHit = g_oneHit && g_haveOneHit;  // only to know the player
    if (!god && !wrath && !oneHit && !gold && !skill && !levels) return;
    void* p = FindPlayer();
    g_player = p;
    if (!p) {
        if (gold || skill || levels) logger::Write("Cheats: no player right now (load a save first); action ignored");
        return;
    }
    if ((god || wrath) && !TopUp(p, god, wrath)) {
        logger::Write("Cheats: health/wrath top-up failed; infinite wrath and the god mode top-up are disabled "
                      "(god mode still blocks damage)");
        g_haveWrath = false;
        g_getMaxHealth = nullptr;
    }
    if (gold) {
        if (CallAddGold(p, gold)) logger::Info("Cheats: added {} gold", gold);
        else { logger::Write("Cheats: add gold failed, button disabled"); g_haveGold = false; }
    }
    if (skill) {
        if (CallAddSkill(p, skill)) logger::Info("Cheats: added {} skill point(s)", skill);
        else { logger::Write("Cheats: add skill points failed, button disabled"); g_haveSkill = false; }
    }
    for (; levels > 0 && g_haveLevel; --levels) DoLevelUp(p);
}

void Queue(std::atomic<int>& q, int n, bool available, const char* what) {
    if (!available) {
        logger::Info("Cheats: {} is not available (see the install line above)", what);
        return;
    }
    q += n;
}

const char* OnOff(bool b) { return b ? "on" : "off"; }
}  // namespace

void AddGold10k() { Queue(g_goldQueued, 10000, g_haveGold, "add gold"); }
void AddGold100k() { Queue(g_goldQueued, 100000, g_haveGold, "add gold"); }
void AddSkillPoint() { Queue(g_skillQueued, 1, g_haveSkill, "add skill points"); }
void AddSkillPoints5() { Queue(g_skillQueued, 5, g_haveSkill, "add skill points"); }
void LevelUp() { Queue(g_levelQueued, 1, g_haveLevel, "level up"); }

void Reload() {
    auto mult = [](const wchar_t* key) {
        float v = config::GetFloat(kSection, key, 1.f);
        return std::isfinite(v) ? std::clamp(v, 0.1f, 10.f) : 1.f;
    };
    bool god = config::GetBool(kSection, L"GodMode", false), wrath = config::GetBool(kSection, L"InfiniteWrath", false),
         potions = config::GetBool(kSection, L"InfinitePotions", false),
         cooldown = config::GetBool(kSection, L"NoCooldowns", false), oneHit = config::GetBool(kSection, L"OneHitKills", false),
         oneHitBoss = config::GetBool(kSection, L"OneHitKillsBosses", false);
    float xp = mult(L"XpMultiplier"), gold = mult(L"GoldMultiplier");
    bool changed = god != g_god || wrath != g_infWrath || potions != g_infPotions || cooldown != g_noCooldown ||
                   oneHit != g_oneHit || oneHitBoss != g_oneHitBoss || xp != g_xpMult || gold != g_goldMult;
    g_god = god;
    g_infWrath = wrath;
    g_infPotions = potions;
    g_noCooldown = cooldown;
    g_oneHit = oneHit;
    g_oneHitBoss = oneHitBoss;
    g_xpMult = xp;
    g_goldMult = gold;
    if (changed)
        logger::Info("Cheats: god mode {}, infinite wrath {}, infinite potions {}, no cooldowns {}, one-hit kills {} "
                     "(bosses {}), XP x{:.2f}, gold x{:.2f}",
                     OnOff(god), OnOff(wrath), OnOff(potions), OnOff(cooldown), OnOff(oneHit), OnOff(oneHitBoss), xp, gold);
}

void Install() {
    Reload();
    auto inl = [](SafetyHookInline& hook, const PatchSpec& spec, void* detour) -> uintptr_t {
        uintptr_t addr = memory::Resolve(spec);
        if (!addr) return 0;
        hook = safetyhook::create_inline(reinterpret_cast<void*>(addr), detour);
        if (!hook) {
            logger::Info("Cheats: failed to hook {} at {:#x}", spec.name, addr);
            return 0;
        }
        return addr;
    };
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };

    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_playerDmgFn = memory::Resolve(patches::kPlayerApplyDamage);
    bool player = g_getPlayer && g_playerDmgFn;  // needed to find and recognise the player

    if (player) g_haveGod = inl(g_playerDmgHook, patches::kPlayerApplyDamage, reinterpret_cast<void*>(&PlayerDamageDetour)) != 0;
    uintptr_t addHealth = memory::Resolve(patches::kAddHealth);
    if (addHealth) {
        g_addHealth = reinterpret_cast<AddStat_t>(addHealth);
        g_getMaxHealth = reinterpret_cast<GetMaxHealth_t>(call(addHealth + 0x9D));
    }
    if (!g_getMaxHealth) g_addHealth = nullptr;  // god mode still works through the damage hook
    g_addWrath = reinterpret_cast<AddStat_t>(memory::Resolve(patches::kAddWrath));
    g_haveWrath = player && g_addWrath;

    if (player) {
        bool c = inl(g_charDmgHook, patches::kCharApplyDamage, reinterpret_cast<void*>(&CharDamageDetour)) != 0;
        bool m = inl(g_creatureDmgHook, patches::kCreatureApplyDamage, reinterpret_cast<void*>(&CreatureDamageDetour)) != 0;
        g_haveOneHit = c || m;
        if (c != m) logger::Write("Cheats: one-hit kills only partly installed (some enemy types won't be affected)");
    }

    if (uintptr_t take = memory::Resolve(patches::kConsumableTake)) {
        g_takeHook = safetyhook::create_mid(reinterpret_cast<void*>(take), &OnConsumableTake);
        g_havePotions = static_cast<bool>(g_takeHook);
    }
    g_haveCooldown = inl(g_cooldownHook, patches::kConsumableCooldown, reinterpret_cast<void*>(&CooldownDetour)) != 0;

    uintptr_t addExp = inl(g_addExpHook, patches::kAddExperience, reinterpret_cast<void*>(&AddExperienceDetour));
    g_haveXp = addExp != 0;
    if (addExp) {
        g_descGet = reinterpret_cast<DescGet_t>(call(addExp + 0x3CA));
        g_requiredXp = reinterpret_cast<RequiredXp_t>(call(addExp + 0x3E4));
    }
    g_haveLevel = player && g_haveXp && g_descGet && g_requiredXp;

    g_sellReturn = memory::Resolve(patches::kSellGoldReturn);  // 0 = selling is scaled too (only if it isn't found)
    g_haveGold = inl(g_addGoldHook, patches::kAddCurrency, reinterpret_cast<void*>(&AddCurrencyDetour)) != 0;
    if (!g_sellReturn) logger::Write("Cheats: merchant sell path not found; the gold multiplier also scales selling");
    g_addSkill = reinterpret_cast<AddInt_t>(memory::Resolve(patches::kAddSkillPoints));
    g_haveSkill = player && g_addSkill;
    g_haveGold = g_haveGold && player;  // the button needs the player; the multiplier hook works regardless

    framelimiter::AddTickListener(OnTick);
    logger::Info("Cheats: installed: god mode {}, infinite wrath {}, infinite potions {}, no cooldowns {}, one-hit kills {}, "
                 "XP multiplier {}, gold {}, skill points {}, level up {}",
                 g_haveGod ? "ok" : "NOT available", g_haveWrath ? "ok" : "NOT available",
                 g_havePotions ? "ok" : "NOT available", g_haveCooldown ? "ok" : "NOT available",
                 g_haveOneHit ? "ok" : "NOT available", g_haveXp ? "ok" : "NOT available",
                 g_haveGold ? "ok" : "NOT available", g_haveSkill ? "ok" : "NOT available",
                 g_haveLevel ? "ok" : "NOT available");
}
}  // namespace fixes::cheats
