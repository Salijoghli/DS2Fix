// Cheats (all off by default, [Cheats] in DS2Fix.ini / "Cheats" tab in the F2 menu).
//
// Everything goes through the game's own functions where one exists, so the HUD, the save and the game's own
// clamping stay consistent:
//   God mode          Player::applyDamage sees damage 0 (Death's own applyDamage calls it). As a backstop (damage
//                     that bypasses that function), health is topped up with the game's addHealth each frame.
//   Infinite wrath    the game's addWrath tops wrath up to the maximum (attribute 0x1F) each frame.
//   Infinite potions  Consumable::use subtracts 1 from the stack (`add [quantity], ebx`, ebx = -1); a mid hook makes
//                     it subtract 0. Covers every consumable (health and wrath potions, ...).
//   One-hit kills     Character / Creature applyDamage: when the attacker in the damage event (+0x160 / +0x168) is a
//                     Player (the same check the game makes there), the damage is raised above the victim's health.
//                     Bosses (registered with the game's registerBoss, flag bit 10 of [creature+0xCE4]) only with the
//                     separate boss toggle.
//   XP / gold         Player::addExperience and Player::addCurrency scale positive amounts. The merchant's sell path
//                     (a direct call, recognised by its return address) is not scaled.
//   Buttons           addCurrency (no gold bonus), addBonusSkillPoints, and addExperience with exactly the XP the
//                     current level needs (the game's own required-XP lookup), so the game levels up normally
//                     (skill point, level-up effect, HUD). They run on the game thread at the start of the next frame.
//
// The player is the game's getPlayer (what scripts and the HUD use). "Is a player" is the game's own class check
// (object->getClass()->isA(Player class)); vtable slot checks don't work because Death's class overrides
// applyDamage. Gold and skill points live in the player data object ([[game+0x1D0]+0x20]+0x10), which the logs read
// to show the before / after values. Anything not found disables only the cheats that need it.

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
constexpr int kAttackerOffset = 0x160;   // DamageEvent: attacker (the game checks it against the Player class)
constexpr int kAttacker2Offset = 0x168;
constexpr int kBossFlagsOffset = 0xCE4;  // Creature: bit 10 set by registerBoss
constexpr int kMaxWrathAttr = 0x1F;
constexpr int kAddExpSlot = 0x5F8;       // Player::addExperience in every player-class vtable (fallback class check)
constexpr int kGameDataOffset = 0x1D0;   // game object -> player data holder (+0x20) -> player data (+0x10)
constexpr int kGoldOffset = 0x30;        // player data: gold (addCurrency adds here)
constexpr int kSkillOffset = 0x44;       // player data: skill points (level up and addBonusSkillPoints add here)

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
using GetClass_t = void*(__fastcall*)(void*);
using IsA_t = bool(__fastcall*)(void*, void*);

SafetyHookInline g_playerDmgHook, g_charDmgHook, g_creatureDmgHook, g_addExpHook, g_addGoldHook;
SafetyHookMid g_takeHook;

void** g_playerClass = nullptr;  // the game's global holding the Player class (set at startup)
void** g_game = nullptr;         // the game's global holding the game object
uintptr_t g_addExpFn = 0;
uintptr_t g_sellReturn = 0;
AddInt_t g_addSkill = nullptr;
AddStat_t g_addWrath = nullptr, g_addHealth = nullptr;
GetPlayer_t g_getPlayer = nullptr;
GetMaxHealth_t g_getMaxHealth = nullptr;
DescGet_t g_descGet = nullptr;
RequiredXp_t g_requiredXp = nullptr;

// What is available (resolved and hooked).
bool g_haveGod = false, g_haveWrath = false, g_havePotions = false, g_haveOneHit = false, g_haveXp = false,
     g_haveGold = false, g_haveSkill = false, g_haveLevel = false;

// Settings.
std::atomic<bool> g_god{false}, g_infWrath{false}, g_infPotions{false}, g_oneHit{false}, g_oneHitBoss{false};
std::atomic<float> g_xpMult{1.f}, g_goldMult{1.f};

// Queued button actions (game thread drains them).
std::atomic<int> g_goldQueued{0}, g_skillQueued{0}, g_levelQueued{0};

std::atomic<void*> g_player{nullptr};  // last player seen by the game thread
// Log limits (per session), so the next test shows what happened without flooding the log.
std::atomic<int> g_oneHitLogged{0}, g_oneHitSkipLogged{0};
int g_wrathLogged = 0, g_healthLogged = 0, g_noPlayerLogged = 0;

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}

uintptr_t Rva(const void* p) { return p ? reinterpret_cast<uintptr_t>(p) - memory::ModuleBase() : 0; }

void Release(void* p) {  // the game's intrusive ref-counted handle (refcount at +8)
    if (!p) return;
    auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
    if (_InterlockedDecrement(rc) == 0) {
        *rc = static_cast<long>(0xdeaddead);
        (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
    }
}

// ---- guarded reads (no C++ objects in these: they use SEH)

// The game's own "is this a Player" (what Character / Creature applyDamage ask about the attacker). Falls back to
// the player-class vtable slot if the Player class wasn't found.
bool IsPlayerClass(void* obj) {
    if (!obj) return false;
    __try {
        void* playerClass = g_playerClass ? *g_playerClass : nullptr;
        if (playerClass) {
            void* cls = VFunc<GetClass_t>(obj, 8)(obj);
            return cls && VFunc<IsA_t>(cls, 0x20)(cls, playerClass);
        }
        return g_addExpFn && reinterpret_cast<uintptr_t>(VFunc<void*>(obj, kAddExpSlot)) == g_addExpFn;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* CallGetPlayer() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* VTableOf(void* obj) {
    __try {
        return *reinterpret_cast<void**>(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Player data (gold, skill points), or null with no save loaded.
char* PlayerData() {
    if (!g_game) return nullptr;
    __try {
        auto* game = static_cast<char*>(*g_game);
        if (!game) return nullptr;
        auto* holder = *reinterpret_cast<char**>(game + kGameDataOffset);
        if (!holder) return nullptr;
        auto* user = *reinterpret_cast<char**>(holder + 0x20);
        if (!user) return nullptr;
        return *reinterpret_cast<char**>(user + 0x10);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

long long ReadDataInt(int offset) {  // -1 = unknown
    char* pd = PlayerData();
    if (!pd) return -1;
    __try {
        return *reinterpret_cast<int*>(pd + offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int ReadLevel(void* p) {  // -1 = unknown
    __try {
        return VFunc<VInt_t>(p, 0x250)(p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

float ReadHealth(void* character) {
    __try {
        return **reinterpret_cast<float**>(static_cast<char*>(character) + kStatsOffset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.f;
    }
}

void* ReadAttacker(void* event, int offset) {
    __try {
        return *reinterpret_cast<void**>(static_cast<char*>(event) + offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool FromPlayer(void* event) {
    void* a = ReadAttacker(event, kAttackerOffset);
    void* b = ReadAttacker(event, kAttacker2Offset);
    void* player = g_player;
    return (a && (a == player || IsPlayerClass(a))) || (b && (b == player || IsPlayerClass(b)));
}

bool IsBoss(void* creature) {
    __try {
        return (*reinterpret_cast<uint32_t*>(static_cast<char*>(creature) + kBossFlagsOffset) & 0x400) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The player character, or null (no save loaded, menus between levels). Logs why when it isn't found.
void* FindPlayer(bool explain) {
    void* p = CallGetPlayer();
    if (p && IsPlayerClass(p)) return p;
    if (explain && g_noPlayerLogged < 5) {
        ++g_noPlayerLogged;
        if (!p) logger::Write("Cheats: the game's getPlayer returned no player");
        else
            logger::Info("Cheats: the game's getPlayer returned an object that isn't a Player (vtable RVA {:#x})",
                         Rva(VTableOf(p)));
    }
    return nullptr;
}

// ---- damage

uintptr_t __fastcall PlayerDamageDetour(void* self, void* event) {
    if (g_god && event) *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) = 0.f;
    return g_playerDmgHook.call<uintptr_t>(self, event);
}

// Raises the damage above the victim's health when the player hits a non-player character. Returns the value it
// wrote (0 = untouched) so the caller can restore the event afterwards.
float OneHit(void* self, void* event, bool boss, float* healthBefore) {
    if (!g_oneHit || !event || (boss && !g_oneHitBoss)) return 0.f;
    float& damage = *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset);
    if (!(damage > 0.f) || self == g_player || IsPlayerClass(self)) return 0.f;
    if (!FromPlayer(event)) {
        if (g_oneHitSkipLogged++ < 3) {
            void* a = ReadAttacker(event, kAttackerOffset);
            logger::Info("Cheats: one-hit kills: a hit not from the player was left alone (attacker vtable RVA {:#x})",
                         Rva(a ? VTableOf(a) : nullptr));
        }
        return 0.f;
    }
    float health = ReadHealth(self);
    if (health <= 0.f) return 0.f;
    *healthBefore = health;
    float kill = std::min(std::max(damage, health * 4.f + 1000.f), 1e9f);
    damage = kill;
    return kill;
}

void Restore(void* self, void* event, float wrote, float original, float healthBefore, bool boss) {
    if (wrote == 0.f) return;
    float& damage = *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset);
    if (damage == wrote) damage = original;  // unless the game changed it itself
    if (g_oneHitLogged++ < 5)
        logger::Info("Cheats: one-hit kill: {}enemy health {:.0f} -> {:.0f} (hit {:.0f} raised to {:.0f})",
                     boss ? "boss, " : "", healthBefore, ReadHealth(self), original, wrote);
}

uintptr_t __fastcall CharDamageDetour(void* self, void* event) {
    float original = event ? *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) : 0.f;
    float healthBefore = 0.f;
    float wrote = OneHit(self, event, false, &healthBefore);
    uintptr_t r = g_charDmgHook.call<uintptr_t>(self, event);
    Restore(self, event, wrote, original, healthBefore, false);
    return r;
}

uintptr_t __fastcall CreatureDamageDetour(void* self, void* event) {
    float original = event ? *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) : 0.f;
    bool boss = g_oneHit && IsBoss(self);
    float healthBefore = 0.f;
    float wrote = OneHit(self, event, boss, &healthBefore);
    uintptr_t r = g_creatureDmgHook.call<uintptr_t>(self, event);
    Restore(self, event, wrote, original, healthBefore, boss);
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

// ---- potions

void OnConsumableTake(safetyhook::Context& ctx) {
    if (g_infPotions) ctx.rbx = 0;  // quantity += 0 instead of -1
}

// ---- game-thread work (SEH-guarded; a failure disables that cheat)

struct TopUpResult {
    bool ok = true;
    float healthFrom = -1.f, healthTo = -1.f, wrathFrom = -1.f, wrathTo = -1.f;
    int wrathMax = 0;
};

TopUpResult TopUp(void* p, bool health, bool wrath) {
    TopUpResult r;
    __try {
        float* stats = *reinterpret_cast<float**>(static_cast<char*>(p) + kStatsOffset);
        if (health && stats[0] > 0.f) {
            int max = g_getMaxHealth(p);
            if (max > 0 && stats[0] < static_cast<float>(max)) {
                r.healthFrom = stats[0];
                g_addHealth(p, static_cast<float>(max), false);
                r.healthTo = stats[0];
            }
        }
        if (wrath) {
            int* max = VFunc<GetAttr_t>(p, 0x478)(p, kMaxWrathAttr);
            if (max && *max > 0 && stats[1] < static_cast<float>(*max)) {
                r.wrathFrom = stats[1];
                r.wrathMax = *max;
                g_addWrath(p, static_cast<float>(*max), false);
                r.wrathTo = stats[1];
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r.ok = false;
    }
    return r;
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

// XP the current level needs (0 if unknown), and whether the player is at the maximum level.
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
    // The game levels up while the XP into the level reaches the requirement and subtracts it each time, so one
    // full level's worth crosses the threshold once and keeps the progress made towards the next one.
    long long skillBefore = ReadDataInt(kSkillOffset);
    if (!CallAddXp(p, static_cast<int>(req))) {
        logger::Write("Cheats: level up failed, button disabled");
        g_haveLevel = false;
        return;
    }
    logger::Info("Cheats: level up: level {} -> {} (+{} XP), skill points {} -> {}", level, ReadLevel(p), req,
                 skillBefore, ReadDataInt(kSkillOffset));
}

void OnTick() {
    int gold = g_goldQueued.exchange(0), skill = g_skillQueued.exchange(0), levels = g_levelQueued.exchange(0);
    bool god = g_god && g_haveGod && g_addHealth && g_getMaxHealth, wrath = g_infWrath && g_haveWrath;
    bool oneHit = g_oneHit && g_haveOneHit;  // only to know the player
    if (!god && !wrath && !oneHit && !gold && !skill && !levels) return;

    // Gold and skill points go to the player data; the functions don't need the player object.
    if (gold || skill) {
        if (!PlayerData()) {
            logger::Write("Cheats: no player data right now (load a save first); add gold / skill points ignored");
        } else {
            if (gold) {
                long long before = ReadDataInt(kGoldOffset);
                if (CallAddGold(g_player, gold))
                    logger::Info("Cheats: added {} gold (was {}, now {})", gold, before, ReadDataInt(kGoldOffset));
                else { logger::Write("Cheats: add gold failed, button disabled"); g_haveGold = false; }
            }
            if (skill) {
                long long before = ReadDataInt(kSkillOffset);
                if (CallAddSkill(g_player, skill))
                    logger::Info("Cheats: added {} skill point(s) (was {}, now {})", skill, before,
                                 ReadDataInt(kSkillOffset));
                else { logger::Write("Cheats: add skill points failed, button disabled"); g_haveSkill = false; }
            }
        }
    }
    if (!god && !wrath && !oneHit && !levels) return;

    void* p = FindPlayer(levels > 0);
    void* prev = g_player.exchange(p);
    if (p != prev && p) logger::Info("Cheats: player found (level {})", ReadLevel(p));
    if (!p) {
        if (levels) logger::Write("Cheats: no player right now (load a save first); level up ignored");
        return;
    }
    if (god || wrath) {
        TopUpResult r = TopUp(p, god, wrath);
        if (!r.ok) {
            logger::Write("Cheats: health/wrath top-up failed; infinite wrath and the god mode top-up are disabled "
                          "(god mode still blocks damage)");
            g_haveWrath = false;
            g_getMaxHealth = nullptr;
        }
        if (r.wrathFrom >= 0.f && g_wrathLogged < 3) {
            ++g_wrathLogged;
            logger::Info("Cheats: infinite wrath: wrath {:.0f} -> {:.0f} (max {})", r.wrathFrom, r.wrathTo, r.wrathMax);
        }
        if (r.healthFrom >= 0.f && g_healthLogged < 3) {
            ++g_healthLogged;
            logger::Info("Cheats: god mode: health topped up {:.0f} -> {:.0f}", r.healthFrom, r.healthTo);
        }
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
         oneHit = config::GetBool(kSection, L"OneHitKills", false),
         oneHitBoss = config::GetBool(kSection, L"OneHitKillsBosses", false);
    float xp = mult(L"XpMultiplier"), gold = mult(L"GoldMultiplier");
    bool changed = god != g_god || wrath != g_infWrath || potions != g_infPotions || oneHit != g_oneHit ||
                   oneHitBoss != g_oneHitBoss || xp != g_xpMult || gold != g_goldMult;
    g_god = god;
    g_infWrath = wrath;
    g_infPotions = potions;
    g_oneHit = oneHit;
    g_oneHitBoss = oneHitBoss;
    g_xpMult = xp;
    g_goldMult = gold;
    if (changed)
        logger::Info("Cheats: god mode {}, infinite wrath {}, infinite potions {}, one-hit kills {} (bosses {}), "
                     "XP x{:.2f}, gold x{:.2f}",
                     OnOff(god), OnOff(wrath), OnOff(potions), OnOff(oneHit), OnOff(oneHitBoss), xp, gold);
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
    auto movRip = [](uintptr_t insn, uint8_t modrm) -> void** {  // `mov reg, [rip+X]` (48 8B modrm) -> &X
        auto* b = reinterpret_cast<const uint8_t*>(insn);
        return insn && b[0] == 0x48 && b[1] == 0x8B && b[2] == modrm ? reinterpret_cast<void**>(memory::RelTarget(insn, 3, 7))
                                                                      : nullptr;
    };

    uintptr_t getPlayer = memory::Resolve(patches::kGetPlayer);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(getPlayer);
    g_game = movRip(getPlayer ? getPlayer + 6 : 0, 0x0D);  // mov rcx, [game]
    g_playerClass = movRip(memory::Resolve(patches::kPlayerClassRef), 0x15);  // mov rdx, [Player class]
    if (!g_playerClass) logger::Write("Cheats: Player class not found; using the vtable check instead");
    if (!g_game) logger::Write("Cheats: game object not found; gold / skill point buttons disabled");

    // Before hooking addExperience (its address is the fallback class check).
    uintptr_t addExp = inl(g_addExpHook, patches::kAddExperience, reinterpret_cast<void*>(&AddExperienceDetour));
    g_addExpFn = addExp;
    g_haveXp = addExp != 0;
    bool player = g_getPlayer && (g_playerClass || g_addExpFn);  // needed to find and recognise the player

    g_haveGod = inl(g_playerDmgHook, patches::kPlayerApplyDamage, reinterpret_cast<void*>(&PlayerDamageDetour)) != 0;
    uintptr_t addHealth = memory::Resolve(patches::kAddHealth);
    if (addHealth) {
        g_addHealth = reinterpret_cast<AddStat_t>(addHealth);
        g_getMaxHealth = reinterpret_cast<GetMaxHealth_t>(call(addHealth + 0x9D));
    }
    if (!g_getMaxHealth || !player) g_addHealth = nullptr;  // god mode still works through the damage hook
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

    if (addExp) {
        g_descGet = reinterpret_cast<DescGet_t>(call(addExp + 0x3CA));
        g_requiredXp = reinterpret_cast<RequiredXp_t>(call(addExp + 0x3E4));
    }
    g_haveLevel = player && g_haveXp && g_descGet && g_requiredXp;

    g_sellReturn = memory::Resolve(patches::kSellGoldReturn);  // 0 = selling is scaled too (only if it isn't found)
    g_haveGold = inl(g_addGoldHook, patches::kAddCurrency, reinterpret_cast<void*>(&AddCurrencyDetour)) != 0;
    if (!g_sellReturn) logger::Write("Cheats: merchant sell path not found; the gold multiplier also scales selling");
    g_addSkill = reinterpret_cast<AddInt_t>(memory::Resolve(patches::kAddSkillPoints));
    g_haveSkill = g_addSkill && g_game;
    bool goldMult = g_haveGold;
    g_haveGold = g_haveGold && g_game;  // the button needs the player data; the multiplier hook works regardless

    framelimiter::AddTickListener(OnTick);
    auto ok = [](bool b) { return b ? "ok" : "NOT available"; };
    logger::Info("Cheats: installed: god mode {}, infinite wrath {}, infinite potions {}, one-hit kills {}, "
                 "XP multiplier {}, gold multiplier {}, add gold {}, skill points {}, level up {} (player check: {})",
                 ok(g_haveGod), ok(g_haveWrath), ok(g_havePotions), ok(g_haveOneHit), ok(g_haveXp), ok(goldMult),
                 ok(g_haveGold), ok(g_haveSkill), ok(g_haveLevel),
                 g_playerClass ? "game class" : (g_addExpFn ? "vtable" : "none"));
}
}  // namespace fixes::cheats
