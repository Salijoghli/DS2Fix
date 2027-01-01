// Cheats (all off by default, [Cheats] in DS2Fix.ini / "Cheats" tab in the F2 menu).
//
// Everything goes through the game's own functions where one exists, so the HUD, the save and the game's own
// clamping stay consistent:
//   God mode          Player::applyDamage sees damage 0 (Death's own applyDamage calls it). As a backstop (damage
//                     that bypasses that function), health is topped up with the game's addHealth each frame.
//   Infinite wrath    the game's addWrath tops wrath up to the maximum (attribute 0x1F) each frame.
//   Infinite Reaper energy  the same with addReaperEnergy (stats +8, maximum attribute 0x20): Reaper Form is always ready and has no end.
//   Infinite potions  Consumable::use subtracts 1 from the stack (`add [quantity], ebx`, ebx = -1); a mid hook makes
//                     it subtract 0. Covers every consumable (health and wrath potions, ...).
//   One-hit kills     Character / Creature applyDamage: when the attacker in the damage event (+0x160 / +0x168) is a
//                     Player (the same check the game makes there), the damage is raised above the victim's health.
//                     If the victim still has health afterwards (a script or resistance changed the hit), its health
//                     is set to 0 and the game's own death handler (vtable slot 0x2E8, what applyDamage calls when
//                     health reaches 0) runs with that hit (not when the game deliberately kept it at exactly 1
//                     health, its rule for scripted fights). Bosses (registered with the game's registerBoss, flag
//                     bit 10 of [creature+0xCE4]) only with the separate boss toggle, and never forced: see below.
//                     Hits from other creatures (enemies hitting each other, summons) are left alone.
//
//                     Bosses. Creature::applyDamage asks the creature's script for the final damage
//                     (onQueryDamage(hit), called at 0x14057BBCE; its int result replaces [event+0x28]) before it
//                     subtracts it. Boss scripts use that for their fight: a phase gate ("if health - damage <
//                     80% of max: damage = health - 80% of max; start the next phase", likewise at 60/50/40/30/20%
//                     depending on the boss: the Arbiter's waves, the ice dragon's take-offs, the Mad Smith's
//                     stages) and, at the end, "damage >= health: damage = health - 1; setState("Kill")": the boss
//                     stays at 1 health and its Kill state plays the execution / death scene. The game itself has
//                     no per-hit cap; a huge hit is simply cut to whatever is left of the current phase (one test
//                     hit of 168256 became 1 damage: the boss was about 1 health above its phase threshold). So for
//                     bosses the raised hit is passed through the script and its result is kept: each hit takes
//                     the boss to the end of its current phase (the script starts the phase change itself), and
//                     the hit after the last phase leaves it at 1 health with its death scene running. The death
//                     handler is never called for a boss: doing that (as before) killed it in the middle of a phase
//                     change and skipped its Kill state, so the execution scene never played.
//   Horse stamina     Despair's dash meter (Horse+0xE4C, MaxDashPips pips) loses a pip in the mounted dash state, at the
//                     dash start and for every few seconds the dash is held, with `dec eax` before the store. A mid
//                     hook on each `dec eax` adds 1 first, so the store writes the same count: the meter never goes
//                     down (the game's own HUD update right after still runs). The recharge is untouched.
//   Unlimited ammo    the player's guns (Redemption and the pickup guns: the only weapons whose RangedWeaponDesc sets
//                     UseAmmo) lose ammo (RangedWeapon+0x3F0) in two native shot paths, `dec [weapon+0x3F0]` and
//                     `sub [weapon+0x3F0], ecx`. Mid hooks there: the count is first raised to MaxAmmo (+1 before the
//                     dec, ecx = 0 for the sub), so a shot leaves the gun full and the gun scripts show full pips.
//   No gun overheat   the pickup guns (ProjectileWeapon, e.g. Salvation on Earth; Redemption has no heat) add heat
//                     per shot: the shot's `addss xmm0, [weapon+0x590]` (overheated at 1, then the gun can't fire for
//                     the fire description's OverheatDuration while it cools). For UseAmmo guns xmm0 is set to 0
//                     there, so the heat never builds up and the gun never has to cool down (heat it already had
//                     still cools as usual). The shot cooldown (the fire rate: 0.1 s, 1 s for a charged shot) stays.
//   XP / gilt         Player::addExperience and Player::addCurrency scale positive amounts. The merchant's sell path
//                     (a direct call, recognised by its return address) is not scaled.
//   Buttons           addCurrency (no gilt bonus), addBonusSkillPoints, and addExperience with exactly the XP the
//                     current level needs (the game's own required-XP lookup), so the game levels up normally.
//                     Max level repeats that until the game's own isMaxLevel says yes (the cap comes from the game's
//                     config: 22, higher in New Game Plus).
//                     (skill point, level-up effect, HUD). They run on the game thread at the start of the next frame.
//                     Boatman Coins: Death's addBoatmanCurrency (vtable slot 0x708, called only when the player's
//                     slot holds that function, i.e. Death himself and not a Soul Splitter body).
//
// Collectibles  each button gives every collectible of one type the player doesn't hold yet, one item at a time
//               through the game's own Inventory::addItem (what the game's own scripts call, including the
//               developers' "add all ..." test items this list is taken from), so the item's own add scripts run.
//               The player then turns them in as usual (Ostegoth, Blackroot, Vulgrim, the mailbox, the maze).
//               "Held" counts what is in the inventory. Lost Relics and Stonebites also read their quest: each
//               type's "find" objective counts every piece picked up (the item's add script, e.g. relicRareUpdate,
//               adds to its Quantity while the objective is active), and turning pieces in (selling them to
//               Ostegoth / Blackroot) only removes them, so turned in = found - held and the button gives only
//               what was never found (none once an objective is complete). Without the quest started it falls back
//               to the held count. The menu shows the state next to the button. Gnome statues and maze scrolls
//               have no such count; turned-in pieces of those are given again.
//
// Master switch: [Cheats] Enabled. While off, every toggle reads as off and multipliers as x1 (the saved values stay
// as they are) and the buttons do nothing. [Cheats] ShowTab = 0 (ini only, read at start) keeps it off and takes the
// Cheats tab out of Mod Settings; the hooks other features use stay installed.
//
// The player is the game's getPlayer (what scripts and the HUD use). "Is a player" is the game's own class check
// (object->getClass()->isA(Player class)); vtable slot checks don't work because Death's class overrides
// applyDamage. Gilt and skill points live in the player data object ([[game+0x1D0]+0x20]+0x10), which the logs read
// to show the before / after values. Anything not found disables only the cheats that need it.

#include "fixes/cheats.h"
#include "buildcheck.h"

#include <windows.h>
#include <intrin.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <string>
#include <string_view>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/itemhelp.h"
#include "fixes/leveldefer.h"
#include "fixes/ngplus.h"
#include "log.h"
#include "memory.h"
#include "ngpluslogic.h"
#include "patches.h"
#include "scriptvm.h"
#include "settings.h"
#include "timing.h"

namespace fixes::cheats {
namespace {
constexpr const wchar_t* kSection = L"Cheats";

constexpr int kStatsOffset = 0x3D0;      // Character: float* stats (+0 health, +4 wrath)
constexpr int kDamageOffset = 0x28;      // DamageEvent: float damage
constexpr int kAttackerOffset = 0x160;   // DamageEvent: attacker (the game checks it against the Player class)
constexpr int kAttacker2Offset = 0x168;
constexpr int kBossFlagsOffset = 0xCE4;  // Creature: bit 10 set by registerBoss
constexpr int kMaxWrathAttr = 0x1F;
constexpr int kMaxReaperAttr = 0x20;
constexpr int kDieSlot = 0x2E8;          // Character / Creature: death handler (this, DamageEvent*)
constexpr int kDeadFlag = 0xA48;         // Creature: byte, set once its death was handled
constexpr int kAddExpSlot = 0x5F8;       // Player::addExperience in every player-class vtable (fallback class check)
constexpr int kGameDataOffset = 0x1D0;   // game object -> player data holder (+0x20) -> player data (+0x10)
constexpr int kGiltOffset = 0x30;        // player data: gilt (addCurrency adds here)
constexpr int kSkillOffset = 0x44;       // player data: skill points (level up and addBonusSkillPoints add here)
constexpr int kBoatmanSlot = 0x708;      // Death::addBoatmanCurrency
constexpr int kBoatmanHolder = 0xE18;    // Death: -> coin holder; +0x30 = Boatman Coins
constexpr int kBoatmanCount = 0x30;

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
using Die_t = void(__fastcall*)(void*, void*);

SafetyHookInline g_playerDmgHook, g_charDmgHook, g_creatureDmgHook, g_addExpHook, g_addGiltHook;
SafetyHookMid g_takeHook, g_dashStartHook, g_dashHeldHook, g_ammoFireHook, g_ammoShotHook, g_overheatHook;

void** g_playerClass = nullptr;  // the game's global holding the Player class (set at startup)
void** g_game = nullptr;         // the game's global holding the game object
uintptr_t g_addExpFn = 0;
uintptr_t g_sellReturn = 0;
AddInt_t g_addSkill = nullptr;
uintptr_t g_addBoatmanFn = 0;
AddStat_t g_addWrath = nullptr, g_addReaper = nullptr, g_addHealth = nullptr;
GetPlayer_t g_getPlayer = nullptr;
GetMaxHealth_t g_getMaxHealth = nullptr;
DescGet_t g_descGet = nullptr;
RequiredXp_t g_requiredXp = nullptr;

// What is available (resolved and hooked).
bool g_haveGod = false, g_haveWrath = false, g_haveReaper = false, g_havePotions = false, g_haveOneHit = false, g_haveXp = false,
     g_haveGilt = false, g_haveSkill = false, g_haveLevel = false, g_haveBoatman = false, g_haveHorse = false,
     g_haveAmmo = false;

// Settings.
std::atomic<bool> g_enabled{false};
std::atomic<bool> g_god{false}, g_infWrath{false}, g_infReaper{false}, g_infPotions{false}, g_oneHit{false}, g_oneHitBoss{false};
std::atomic<float> g_xpMult{1.f}, g_giltMult{1.f};
std::atomic<bool> g_horseStamina{false}, g_infAmmo{false}, g_noOverheat{false};
std::atomic<bool> g_testAmmo{false};
std::atomic<bool> g_testHorse{false};  // in-game test: on regardless of the ini

// Horse dash meter, as the dash hooks saw it (game thread writes, the test reads).
std::atomic<void*> g_lastHorse{nullptr};
std::atomic<int> g_dashPipsBefore{-1}, g_dashTaken{0}, g_dashKept{0}, g_dashLogged{0};

// Gun shots, as the ammo hooks saw them.
std::atomic<void*> g_lastGun{nullptr};
std::atomic<int> g_ammoBefore{-1}, g_shots{0}, g_shotsKept{0}, g_heatAdds{0}, g_heatKept{0}, g_ammoLogged{0};

// Queued button actions (game thread drains them).
std::atomic<int> g_giltQueued{0}, g_skillQueued{0}, g_levelQueued{0}, g_boatmanQueued{0};

std::atomic<void*> g_player{nullptr};  // last player seen by the game thread
// Log limits (per session), so the next test shows what happened without flooding the log.
std::atomic<int> g_oneHitLogged{0}, g_oneHitSkipLogged{0}, g_oneHitBackLogged{0}, g_bossHitLogged{0};
std::atomic<bool> g_maxLevelQueued{false};
std::atomic<bool> g_devGod{false};  // dev toolkit (devtools.cpp): god mode regardless of the ini and the master switch
// Victims the cheat brought to 0 health (game thread only), to log it if one comes back with health.
void* g_killed[16] = {};
int g_killedNext = 0;

// ---- collectibles

struct CollectPart {
    const char* path;  // item class (package) name
    int total;
    bool stacks;       // consumable: one item with a quantity; otherwise one item each (counted as held or not)
};
struct Collectible {
    const char* name;
    CollectPart parts[20];
};
// Totals from the game's quest data (RequiredQuantity) and the developers' "add all" test items.
const Collectible kCollectibles[] = {
    {"Book of the Dead chapters",
     {{"book_of_the_dead/item_bookofthedead_chapter", 1, false},
      {"book_of_the_dead/item_bookofthedead_chapter02", 1, false},
      {"book_of_the_dead/item_bookofthedead_chapter03", 1, false},
      {"book_of_the_dead/item_bookofthedead_chapter04", 1, false}}},
    {"Lost Relics",
     {{"items/item_z2_sq3_ostegoth_relic_scarce", 15, true},
      {"items/item_z2_sq3_ostegoth_relic_rare", 10, true},
      {"items/item_z2_sq3_ostegoth_relic_extremely_rare", 5, true}}},
    {"Stonebite stones",
     {{"items/item_z1_sq11_enchantment_stone_blue", 35, true},
      {"items/item_z1_sq11_enchantment_stone_red", 25, true},
      {"items/item_z1_sq11_enchantment_stone_gold", 10, true}}},
    {"gnome statues", {{"gbl_statue_gn/item_gbl_statue_gn", 4, true}}},
    {"Soul Arbiter's Maze scrolls",
     {{"items/item_arbiter_maze_scroll_level_01", 1, false}, {"items/item_arbiter_maze_scroll_level_01_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_02", 1, false}, {"items/item_arbiter_maze_scroll_level_02_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_03", 1, false}, {"items/item_arbiter_maze_scroll_level_03_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_04", 1, false}, {"items/item_arbiter_maze_scroll_level_04_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_05", 1, false}, {"items/item_arbiter_maze_scroll_level_05_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_06", 1, false}, {"items/item_arbiter_maze_scroll_level_06_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_07", 1, false}, {"items/item_arbiter_maze_scroll_level_07_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_08", 1, false}, {"items/item_arbiter_maze_scroll_level_08_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_09", 1, false}, {"items/item_arbiter_maze_scroll_level_09_special", 1, false},
      {"items/item_arbiter_maze_scroll_level_10", 1, false}, {"items/item_arbiter_maze_scroll_level_10_special", 1, false}}},
};
enum { kCollectBotD, kCollectRelics, kCollectStones, kCollectGnomes, kCollectScrolls, kCollectCount };

// Quests that count the pieces found (quest data in media/scripts.obsp: quest_z2sq3_lost_relics, quest_sq11_crunch_time).
// Objective i counts kCollectibles[which].parts[i]; `last` unlocks once all are complete (the turn-in talk option /
// return to the NPC). The NPCs' merchant scripts (onItemSold) take the pieces and pay for them.
struct TurnInQuest {
    int which;
    const char* npc;
    const char* quest;
    const char* objectives[3];
    const char* last;
};
const TurnInQuest kTurnInQuests[] = {
    {kCollectRelics, "Ostegoth", "quest_z2sq3_lost_relics",
     {"Z2SQ3_obj1_find_minor_relics", "Z2SQ3_obj2_find_medium_relics", "Z2SQ3_obj3_find_major_relics"},
     "Z2SQ3_obj4_speak_to_ostegoth"},
    {kCollectStones, "Blackroot", "quest_sq11_crunch_time",
     {"Z1SQ11_obj1_find_stonebites", "Z1SQ11_obj1_find_red_stonebites", "Z1SQ11_obj1_find_gold_stonebites"},
     "Z1SQ11_obj2_return_to_blackroot"},
};
const TurnInQuest* TurnInQuestFor(int which) {
    for (auto& q : kTurnInQuests)
        if (q.which == which) return &q;
    return nullptr;
}
std::atomic<unsigned> g_collectQueued{0};
bool g_haveCollect = false;

constexpr int kQuantityOffset = 0x3F0;  // Consumable: int* quantity (Consumable::use subtracts from it)

using NameCtor_t = void*(__fastcall*)(void*, const char*, bool);
using NameDtor_t = void(__fastcall*)(void*);
using FindClass_t = void*(__fastcall*)(void*, void*, bool);
using CreateInstance_t = void**(__fastcall*)(void*, void**, void*);
using CastItem_t = void**(__fastcall*)(void**, void**);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using FindByName_t = void**(__fastcall*)(void*, void**, void*);
using InvAdd_t = void(__fastcall*)(void*, void**);
void** g_classRegistry = nullptr;
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
FindClass_t g_findClass = nullptr;
CastItem_t g_castItem = nullptr;
HandleOut_t g_getInventory = nullptr;
FindByName_t g_findItem = nullptr;
InvAdd_t g_invAdd = nullptr;
HandleOut_t g_getQuestComponent = nullptr;
FindByName_t g_findInContainer = nullptr;
InvAdd_t g_containerRemove = nullptr;  // same shape as addItem: (container, Handle* item), reference consumed
constexpr int kInvContainers = 0x18;   // Inventory: Container** (count int at +0x20)
constexpr int kObjRequired = 0x28;     // QuestObjective: RequiredQuantity
using SetInt_t = void(__fastcall*)(void*, int);
FindByName_t g_getQuest = nullptr, g_getObjective = nullptr;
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

// Player data (gilt, skill points), or null with no save loaded.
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

bool IsDeath(void* p) {  // the player class that has addBoatmanCurrency
    __try {
        return reinterpret_cast<uintptr_t>(VFunc<void*>(p, kBoatmanSlot)) == g_addBoatmanFn;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

long long ReadBoatmanCoins(void* p) {  // -1 = unknown
    __try {
        auto* holder = *reinterpret_cast<char**>(static_cast<char*>(p) + kBoatmanHolder);
        return holder ? *reinterpret_cast<int*>(holder + kBoatmanCount) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool CallAddBoatman(void* p, int n) {
    __try {
        VFunc<AddInt_t>(p, kBoatmanSlot)(p, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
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
    if ((g_god || g_devGod) && event) *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) = 0.f;
    return g_playerDmgHook.call<uintptr_t>(self, event);
}

// Raises the damage above the victim's health when the player hits a non-player character. Returns the value it
// wrote (0 = untouched) so the caller can restore the event afterwards.
float OneHit(void* self, void* event, bool boss, float* healthBefore) {
    // Two independent toggles (review in game: the boss toggle alone did nothing while it depended on the main one).
    if (!event || !(boss ? g_oneHitBoss : g_oneHit)) return 0.f;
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
    for (void*& k : g_killed)
        if (k == self) {
            k = nullptr;
            if (g_oneHitBackLogged++ < 5)
                logger::Info("Cheats: one-hit kills: an enemy the cheat brought to 0 health is back at {:.0f} "
                             "(vtable RVA {:#x})", health, Rva(VTableOf(self)));
        }
    float kill = std::min(std::max(damage, health * 4.f + 1000.f), 1e9f);
    damage = kill;
    return kill;
}

int ReadDeadFlag(void* creature) {  // -1 = unknown
    __try {
        return *reinterpret_cast<uint8_t*>(static_cast<char*>(creature) + kDeadFlag);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The game's own death path: what applyDamage does when health reaches 0.
bool ForceKill(void* self, void* event) {
    __try {
        **reinterpret_cast<float**>(static_cast<char*>(self) + kStatsOffset) = 0.f;
        VFunc<Die_t>(self, kDieSlot)(self, event);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int MaxHealth(void* character) {  // 0 = unknown
    if (!g_getMaxHealth) return 0;
    __try {
        return g_getMaxHealth(character);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

// Bosses: the hit went through the boss script's onQueryDamage (see the header); whatever it left is the game's own
// decision and is kept. Only logs what happened.
void BossResult(void* self, float wrote, float original, float healthBefore, float after) {
    const char* how;
    if (after <= 0.f) how = "killed by the hit (the game's own death)";
    else if (after == healthBefore)
        how = "no damage taken (invulnerable or waiting for its phase change; hit again once it fights back)";
    else if (after == 1.f)
        how = "held at 1 health by the boss script: its death / execution scene should start now";
    else
        how = "the boss script cut the hit at the end of the current phase (the next phase starts now; hit again "
              "once it is over)";
    if (g_bossHitLogged++ >= 100) return;
    int max = MaxHealth(self);
    float pct = max > 0 ? after * 100.f / static_cast<float>(max) : -1.f;
    logger::Info("Cheats: one-hit kills, boss (vtable RVA {:#x}): health {:.0f} -> {:.0f} of {} ({:.1f}%), damage "
                 "taken {:.0f} (hit {:.0f} raised to {:.0f}), {}{}",
                 Rva(VTableOf(self)), healthBefore, after, max, pct, healthBefore - std::max(after, 0.f), original,
                 wrote, how, after <= 0.f ? (ReadDeadFlag(self) > 0 ? ", death handled" : ", death NOT handled yet")
                                          : "");
}

void Restore(void* self, void* event, float wrote, float original, float healthBefore, bool boss, bool creature) {
    if (wrote == 0.f) return;
    float after = ReadHealth(self);
    if (boss) {
        float& damage = *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset);
        if (damage == wrote) damage = original;
        BossResult(self, wrote, original, healthBefore, after);
        return;
    }
    const char* how = "killed by the raised hit";
    // Exactly 1 health is the game's own "can't die from damage here" (e.g. the Samael fight): left alone.
    if (after == 1.f) how = "kept at 1 health by the game (scripted), left alone";
    else if (after > 0.f)
        how = ForceKill(self, event) ? "hit didn't kill: forced death" : "hit didn't kill: forced death FAILED";
    float& damage = *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset);
    if (damage == wrote) damage = original;  // unless the game changed it itself
    if (ReadHealth(self) <= 0.f) {
        g_killed[g_killedNext] = self;
        g_killedNext = (g_killedNext + 1) % 16;
    }
    if (g_oneHitLogged++ < 20)
        logger::Info("Cheats: one-hit kill: {}{} (vtable RVA {:#x}) health {:.0f} -> {:.0f}, {} (hit {:.0f} raised to "
                     "{:.0f}){}",
                     boss ? "boss, " : "", creature ? "creature" : "character", Rva(VTableOf(self)), healthBefore,
                     after, how, original, wrote,
                     creature ? (ReadDeadFlag(self) > 0 ? ", death handled" : ", death NOT handled yet") : "");
}

uintptr_t __fastcall CharDamageDetour(void* self, void* event) {
    float original = event ? *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) : 0.f;
    float healthBefore = 0.f;
    float wrote = OneHit(self, event, false, &healthBefore);
    uintptr_t r = g_charDmgHook.call<uintptr_t>(self, event);
    Restore(self, event, wrote, original, healthBefore, false, false);
    return r;
}

void* g_untouchable = nullptr;

uintptr_t __fastcall CreatureDamageDetour(void* self, void* event) {
    if (self == g_untouchable) return 0;
    float original = event ? *reinterpret_cast<float*>(static_cast<char*>(event) + kDamageOffset) : 0.f;
    bool boss = (g_oneHit || g_oneHitBoss) && IsBoss(self);
    float healthBefore = 0.f;
    float wrote = OneHit(self, event, boss, &healthBefore);
    uintptr_t r = g_creatureDmgHook.call<uintptr_t>(self, event);
    Restore(self, event, wrote, original, healthBefore, boss, true);
    return r;
}

// ---- XP / gilt

int Scale(int amount, float mult) {
    if (amount <= 0 || mult == 1.f) return amount;
    double v = std::round(static_cast<double>(amount) * mult);
    return static_cast<int>(std::clamp(v, 1.0, 100000000.0));
}

uintptr_t __fastcall AddExperienceDetour(void* self, int xp) {
    return g_addExpHook.call<uintptr_t>(self, Scale(xp, g_xpMult * ngpluslogic::Reward(ngplus::Step())));
}

uintptr_t __fastcall AddCurrencyDetour(void* self, int gilt, bool bonus) {
    if (reinterpret_cast<uintptr_t>(_ReturnAddress()) != g_sellReturn) gilt = Scale(gilt, g_giltMult * ngpluslogic::Reward(ngplus::Step()));
    return g_addGiltHook.call<uintptr_t>(self, gilt, bonus);
}

// ---- potions

void OnConsumableTake(safetyhook::Context& ctx) {
    if (g_infPotions) ctx.rbx = 0;  // quantity += 0 instead of -1
}

// ---- ammo / overheat

constexpr int kAmmoOffset = 0x3F0;     // RangedWeapon: ammo
constexpr int kUseAmmoOffset = 0x424;  // RangedWeaponDesc: UseAmmo (byte)
constexpr int kMaxAmmoOffset = 0x428;  // RangedWeaponDesc: MaxAmmo

bool AmmoOn() { return g_infAmmo || g_testAmmo; }
bool NoOverheatOn() { return g_noOverheat || g_testAmmo; }

int ReadInt(const void* base, int offset) {  // -1 = unreadable
    if (!base) return -1;
    __try {
        return *reinterpret_cast<const int*>(static_cast<const char*>(base) + offset);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool UsesAmmo(const void* desc) {
    if (!desc) return false;
    __try {
        return *(static_cast<const uint8_t*>(desc) + kUseAmmoOffset) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Raises the gun's ammo to MaxAmmo (+extra), never lowers it. Returns the count before.
int TopUpAmmo(void* gun, const void* desc, int extra) {
    __try {
        int& ammo = *reinterpret_cast<int*>(static_cast<char*>(gun) + kAmmoOffset);
        int before = ammo;
        int max = *reinterpret_cast<const int*>(static_cast<const char*>(desc) + kMaxAmmoOffset);
        ammo = (before > max ? before : max) + extra;
        return before;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void NoteShot(void* gun, int before, bool kept) {
    g_lastGun = gun;
    g_ammoBefore = before;
    ++g_shots;
    if (kept) ++g_shotsKept;
    if (g_ammoLogged++ < 5)
        logger::Info("Cheats: gun shot: ammo {}{}", before, kept ? " (unlimited ammo: kept full)" : "");
}

// At `dec dword [rbx+0x3F0]` in ProjectileWeapon's shot (rbx = gun, r14 = its description; UseAmmo already checked).
void OnAmmoFire(safetyhook::Context& ctx) {
    void* gun = reinterpret_cast<void*>(ctx.rbx);
    bool on = AmmoOn();
    int before = on ? TopUpAmmo(gun, reinterpret_cast<void*>(ctx.r14), 1) : ReadInt(gun, kAmmoOffset);
    NoteShot(gun, before, on);
}

// At `sub [rdi+0x3F0], ecx` in the other gun class's shot (rdi = gun, rbx = its description, ecx = ammo per shot).
void OnAmmoShot(safetyhook::Context& ctx) {
    void* gun = reinterpret_cast<void*>(ctx.rdi);
    bool on = AmmoOn();
    int before = ReadInt(gun, kAmmoOffset);
    if (on) {
        TopUpAmmo(gun, reinterpret_cast<void*>(ctx.rbx), 0);
        ctx.rcx = 0;
    }
    NoteShot(gun, before, on);
}

// At `addss xmm0, [rsi]` adding a shot's heat (xmm0) to the overheat amount (r14 = the gun's description).
void OnOverheatAdd(safetyhook::Context& ctx) {
    if (!(ctx.xmm0.f32[0] > 0.f) || !UsesAmmo(reinterpret_cast<void*>(ctx.r14))) return;
    ++g_heatAdds;
    if (NoOverheatOn()) {
        ctx.xmm0.f32[0] = 0.f;
        ++g_heatKept;
    }
}

// ---- horse stamina

// At `dec eax` (eax = Despair's dash pips before the dash takes one, rcx = the horse).
void OnHorseDash(safetyhook::Context& ctx) {
    int pips = static_cast<int>(static_cast<uint32_t>(ctx.rax));
    bool keep = g_horseStamina || g_testHorse;
    g_lastHorse = reinterpret_cast<void*>(ctx.rcx);
    g_dashPipsBefore = pips;
    ++g_dashTaken;
    if (keep) {
        ctx.rax = static_cast<uint32_t>(pips + 1);  // dec eax -> the same count is stored
        ++g_dashKept;
    }
    if (g_dashLogged++ < 5)
        logger::Info("Cheats: horse dash: pips {} -> {}{}", pips, keep ? pips : pips - 1,
                     keep ? " (unlimited horse stamina)" : "");
}

// ---- game-thread work (SEH-guarded; a failure disables that cheat)

struct TopUpResult {
    bool ok = true;
    float healthFrom = -1.f, healthTo = -1.f, wrathFrom = -1.f, wrathTo = -1.f, reaperFrom = -1.f, reaperTo = -1.f;
    int wrathMax = 0, reaperMax = 0;
};

TopUpResult TopUp(void* p, bool health, bool wrath, bool reaper = false) {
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
        if (reaper) {
            int* max = VFunc<GetAttr_t>(p, 0x478)(p, kMaxReaperAttr);
            if (max && *max > 0 && stats[2] < static_cast<float>(*max)) {
                r.reaperFrom = stats[2];
                r.reaperMax = *max;
                g_addReaper(p, static_cast<float>(*max), false);
                if (stats[2] > static_cast<float>(*max)) stats[2] = static_cast<float>(*max);
                r.reaperTo = stats[2];
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r.ok = false;
    }
    return r;
}

bool CallAddGilt(void* p, int gilt) {
    __try {
        g_addGiltHook.call<uintptr_t>(p, gilt, false);  // original: not scaled by the gilt multiplier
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

// One level up through addExperience. Returns false at the cap or on failure (logged).
bool DoLevelUp(void* p, bool log) {
    leveldefer::Bypass bypass;  // asked for: never held back for a scene (leveldefer.cpp)
    bool atMax = false;
    int level = 0;
    unsigned req = RequiredXp(p, &atMax, &level);
    if (atMax) {
        if (log)
            logger::Info("Cheats: level up: already at the level cap for this playthrough ({}; higher caps need "
                         "New Game Plus)", level);
        return false;
    }
    if (req == 0 || req > 100000000) {
        logger::Info("Cheats: level up: required XP not found (level {}, {}), buttons disabled", level, req);
        g_haveLevel = false;
        return false;
    }
    // The game levels up while the XP into the level reaches the requirement and subtracts it each time, so one
    // full level's worth crosses the threshold once and keeps the progress made towards the next one.
    long long skillBefore = ReadDataInt(kSkillOffset);
    if (!CallAddXp(p, static_cast<int>(req))) {
        logger::Write("Cheats: level up failed, buttons disabled");
        g_haveLevel = false;
        return false;
    }
    int now = ReadLevel(p);
    if (now <= level) {
        logger::Info("Cheats: level up: level stayed at {} after +{} XP, buttons disabled", level, req);
        g_haveLevel = false;
        return false;
    }
    if (log)
        logger::Info("Cheats: level up: level {} -> {} (+{} XP), skill points {} -> {}", level, now, req, skillBefore,
                     ReadDataInt(kSkillOffset));
    return true;
}

// Levels up until the game's own isMaxLevel says the cap is reached.
void DoMaxLevel(void* p) {
    int from = ReadLevel(p);
    long long skillBefore = ReadDataInt(kSkillOffset);
    int n = 0;
    while (n < 200 && g_haveLevel && DoLevelUp(p, false)) ++n;
    bool atMax = false;
    int level = 0;
    RequiredXp(p, &atMax, &level);
    if (n == 0 && atMax)
        logger::Info("Cheats: max level: already at the level cap for this playthrough ({}; higher caps need New Game "
                     "Plus)", from);
    else
        logger::Info("Cheats: max level: level {} -> {} ({}), skill points {} -> {}", from, ReadLevel(p),
                     atMax ? "the cap for this playthrough" : "cap NOT reached", skillBefore,
                     ReadDataInt(kSkillOffset));
}

// ---- collectibles (game thread)

// How many of `part` the player holds (-1 = unknown).
int CountHeld(void* inventory, const CollectPart& part) {
    void* name[2] = {};
    int n = -1;
    __try {
        g_nameCtor(name, part.path, false);
        void* item = nullptr;
        g_findItem(inventory, &item, name);
        if (!item) n = 0;
        else {
            n = 1;
            if (part.stacks) {
                int* q = *reinterpret_cast<int**>(static_cast<char*>(item) + kQuantityOffset);
                n = q ? *q : 1;
            }
            Release(item);
        }
        g_nameDtor(name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = -1;
    }
    return n;
}

// Creates one item of class `path` and gives it to the inventory. false if the class isn't an item or failed.
bool GiveOne(void* inventory, const char* path) {
    void* name[2] = {};
    bool ok = false;
    __try {
        g_nameCtor(name, path, false);
        void* cls = g_findClass(*g_classRegistry, name, true);
        g_nameDtor(name);
        if (!cls) return false;
        void* created = nullptr;
        VFunc<CreateInstance_t>(cls, 0x30)(cls, &created, nullptr);
        void* item = nullptr;
        g_castItem(&item, &created);
        Release(created);
        if (!item) return false;
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));  // consumed by addItem
        void* arg = item;
        g_invAdd(inventory, &arg);
        Release(item);
        ok = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    return ok;
}

void* GetInventory(void* p) {
    __try {
        void* inv = nullptr;
        g_getInventory(p, &inv);
        return inv;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Status of a quest objective (-1 = quest or objective not found / unreadable; 2 = completed).
int ObjectiveStatus(void* questComponent, const char* questId, const char* objectiveId) {
    void* qn[2] = {};
    void* on[2] = {};
    int status = -1;
    __try {
        g_nameCtor(qn, questId, false);
        g_nameCtor(on, objectiveId, false);
        void* quest = nullptr;
        g_getQuest(questComponent, &quest, qn);
        if (quest) {
            void* obj = nullptr;
            g_getObjective(quest, &obj, on);
            if (obj) {
                status = VFunc<VInt_t>(obj, 0x80)(obj);
                Release(obj);
            }
            Release(quest);
        }
        g_nameDtor(on);
        g_nameDtor(qn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = -1;
    }
    return status;
}

void* GetQuestComponent(void* p) {
    if (!g_getQuestComponent || !g_getQuest || !g_getObjective) return nullptr;
    __try {
        void* c = nullptr;
        g_getQuestComponent(p, &c);
        return c;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Status, Quantity and RequiredQuantity of a quest objective (status -1 = quest or objective not found).
struct ObjectiveState {
    int status = -1, quantity = -1, required = -1;
};
ObjectiveState ReadObjective(void* questComponent, const char* questId, const char* objectiveId) {
    void* qn[2] = {};
    void* on[2] = {};
    ObjectiveState st;
    __try {
        g_nameCtor(qn, questId, false);
        g_nameCtor(on, objectiveId, false);
        void* quest = nullptr;
        g_getQuest(questComponent, &quest, qn);
        if (quest) {
            void* obj = nullptr;
            g_getObjective(quest, &obj, on);
            if (obj) {
                st.status = VFunc<VInt_t>(obj, 0x80)(obj);
                st.quantity = VFunc<VInt_t>(obj, 0x90)(obj);
                st.required = *reinterpret_cast<int*>(static_cast<char*>(obj) + kObjRequired);
                Release(obj);
            }
            Release(quest);
        }
        g_nameDtor(on);
        g_nameDtor(qn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = {};
    }
    return st;
}

// Removes every item of class `path` from all of the inventory's containers. Returns the count (-1 = failed).
int RemoveAll(void* inventory, const char* path) {
    if (!g_findInContainer || !g_containerRemove) return -1;
    void* name[2] = {};
    int removed = 0;
    __try {
        g_nameCtor(name, path, false);
        auto* inv = static_cast<char*>(inventory);
        int n = *reinterpret_cast<int*>(inv + kInvContainers + 8);
        void** containers = n > 0 ? *reinterpret_cast<void***>(inv + kInvContainers) : nullptr;
        for (int i = 0; i < n && i < 64; ++i) {
            void* container = containers[i];
            if (!container) continue;
            for (int guard = 0; guard < 128; ++guard) {
                void* item = nullptr;
                g_findInContainer(container, &item, name);
                if (!item) break;
                _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));  // consumed
                void* arg = item;
                g_containerRemove(container, &arg);
                Release(item);
                ++removed;
            }
        }
        g_nameDtor(name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        removed = -1;
    }
    return removed;
}

// Completes a quest objective the way quest scripts do: an active objective's Quantity set to its RequiredQuantity
// (setQuantity then completes it, unlocks the next objectives and updates the quest log). A locked objective is made
// active first. Returns the status afterwards (-1 = not found / failed).
int CompleteObjective(void* questComponent, const char* questId, const char* objectiveId) {
    void* qn[2] = {};
    void* on[2] = {};
    int status = -1;
    __try {
        g_nameCtor(qn, questId, false);
        g_nameCtor(on, objectiveId, false);
        void* quest = nullptr;
        g_getQuest(questComponent, &quest, qn);
        if (quest) {
            void* obj = nullptr;
            g_getObjective(quest, &obj, on);
            if (obj) {
                status = VFunc<VInt_t>(obj, 0x80)(obj);
                if (status == 0) VFunc<SetInt_t>(obj, 0x78)(obj, 1);
                if (status != 2) {
                    int req = *reinterpret_cast<int*>(static_cast<char*>(obj) + kObjRequired);
                    VFunc<SetInt_t>(obj, 0x88)(obj, req > 0 ? req : 1);
                    if (VFunc<VInt_t>(obj, 0x80)(obj) != 2) VFunc<SetInt_t>(obj, 0x78)(obj, 2);  // no quantity: status
                }
                status = VFunc<VInt_t>(obj, 0x80)(obj);
                Release(obj);
            }
            Release(quest);
        }
        g_nameDtor(on);
        g_nameDtor(qn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = -1;
    }
    return status;
}

// Makes a locked quest objective active (status 0 -> 1) with the objective's own setStatus, which is what the quest
// scripts' unlock step does. Other statuses are left alone. Returns the status afterwards (-1 = not found / failed).
int ActivateObjective(void* questComponent, const char* questId, const char* objectiveId) {
    void* qn[2] = {};
    void* on[2] = {};
    int status = -1;
    __try {
        g_nameCtor(qn, questId, false);
        g_nameCtor(on, objectiveId, false);
        void* quest = nullptr;
        g_getQuest(questComponent, &quest, qn);
        if (quest) {
            void* obj = nullptr;
            g_getObjective(quest, &obj, on);
            if (obj) {
                if (VFunc<VInt_t>(obj, 0x80)(obj) == 0) VFunc<SetInt_t>(obj, 0x78)(obj, 1);
                status = VFunc<VInt_t>(obj, 0x80)(obj);
                Release(obj);
            }
            Release(quest);
        }
        g_nameDtor(on);
        g_nameDtor(qn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = -1;
    }
    return status;
}

// quest_sq14_book_of_the_dead (media/scripts.obsp, decoded by hand): five VisibleQuestObjectives, all but the first
// starting locked (Status 0). obj1..obj4 "find chapter N pages" (RequiredQuantity 10) each have
// UnlockObjectives = [the next one]; obj4 unlocks obj5 "return to Vulgrim" (RequiredQuantity 1, no unlocks). The
// unlock is script, not engine code: LocationQuestObjective::onObjectiveStatusChange sees its Status become 2 and
// subscribes onUnlockObjectives to the world timer, which on a later tick sets Status = 1 on each listed objective
// (a save made before that tick keeps obj5 locked for good: nothing unlocks it again).
// Vulgrim's talk option DLG_VULGRIM_SQ14_TURN_IN ($UI.TalkOption.Z1SQ14.01) has one filter, HasQuestFilter{Quest =
// quest_sq14_book_of_the_dead, Completed = false, ObjectiveFilters = [QuestObjectiveState{Id = obj5, ObjState = 1}]}:
// it is offered only while the quest isn't completed and obj5 is active. It plays vo_botd_pages_enough_vulgrim_01,
// runs dialogcompletequestobjective(quest, obj5) - the last open objective, so the quest completes - and opens the
// shop. No other script completes obj5, so this option is the quest's only ending.
constexpr const char* kBotDQuest = "quest_sq14_book_of_the_dead";
constexpr const char* kBotDObjectives[5] = {"Z1SQ14_obj1_find_chapter1_pages", "Z1SQ14_obj2_find_chapter2_pages",
                                            "Z1SQ14_obj3_find_chapter3_pages", "Z1SQ14_obj4_find_chapter4_pages",
                                            "Z1SQ14_obj5_return_to_vulgrim"};
constexpr int kBotDReturn = 4;  // index of obj5 "return to Vulgrim"
constexpr const char* kBotDPage = "book_of_the_dead/item_bookofthedead_page";

void ReadBotDObjectives(void* qc, char (&out)[6]) {
    for (int i = 0; i < 5; ++i) {
        int s = qc ? ObjectiveStatus(qc, kBotDQuest, kBotDObjectives[i]) : -1;
        out[i] = s < 0 ? '?' : static_cast<char>('0' + std::min(s, 9));
    }
    out[5] = 0;
}

// Book of the Dead: in the game, the 10th page of a chapter completes the quest objective "find chapter N pages"
// (its Quantity counts the pages), the 10 pages become that chapter's item, and the chapters are turned in to Vulgrim
// for bone keys. For every chapter whose objective isn't completed this does the same: completes the objective
// through the game's setQuantity, takes the loose pages (they belonged to the chapter in progress) and gives the
// chapter item if it isn't held. Completed chapters (held or already turned in) are left alone.
// Once all four chapter objectives are completed, "return to Vulgrim" is made active right away instead of waiting
// for the script's timer-deferred unlock (see above), so Vulgrim offers the turn-in. That step alone also repairs a
// save where the chapters are done but obj5 stayed locked; it gives nothing.
void DoCollectBookOfTheDead(void* p, const Collectible& c) {
    void* inv = GetInventory(p);
    if (!inv) {
        logger::Write("Cheats: Book of the Dead: no inventory found");
        return;
    }
    int pagesHeld = CountHeld(inv, CollectPart{kBotDPage, 0, true});
    void* qc = GetQuestComponent(p);
    char before[6], after[6];
    ReadBotDObjectives(qc, before);
    bool readable = before[0] != '?';
    int held = 0, turnedIn = 0, given = 0, completed = 0, pagesTaken = 0;
    bool failed = false, pagesDone = false;
    for (int i = 0; i < 4; ++i) {
        const CollectPart& part = c.parts[i];
        bool have = CountHeld(inv, part) > 0;
        bool formed = before[i] == '2';
        held += have;
        if (formed && !have) ++turnedIn;
        if (formed) continue;
        if (readable) {
            if (CompleteObjective(qc, kBotDQuest, kBotDObjectives[i]) == 2) ++completed;
            else logger::Info("Cheats: Book of the Dead: objective {} did not complete", kBotDObjectives[i]);
            if (!pagesDone) {  // the loose pages were counting towards this chapter
                pagesDone = true;
                int n = RemoveAll(inv, kBotDPage);
                if (n > 0) pagesTaken = pagesHeld;
            }
        }
        if (have) continue;
        if (!GiveOne(inv, part.path)) {
            logger::Info("Cheats: Book of the Dead: giving {} failed", part.path);
            failed = true;
            break;
        }
        ++given;
    }
    // Only when all four chapter objectives read completed now, and only a locked obj5: active is already right,
    // completed means the quest is finished.
    bool returnActivated = false;
    char mid[6];
    ReadBotDObjectives(qc, mid);
    if (readable && std::string_view(mid, 5) == "22220")
        returnActivated = ActivateObjective(qc, kBotDQuest, kBotDObjectives[kBotDReturn]) == 1;
    ReadBotDObjectives(qc, after);
    if (qc) Release(qc);
    Release(inv);
    if (!readable)
        logger::Info("Cheats: Book of the Dead: quest progress not readable (quest not started?): held {} pages, {} "
                     "chapters -> granted {} chapter(s){}",
                     pagesHeld, held, given, failed ? " - stopped after an error" : "");
    else
        logger::Info("Cheats: Book of the Dead: held {} pages, {} chapters, turned in {} chapters; objectives {} -> {}, "
                     "completed {}, pages taken {}, granted {} chapter(s){}{}",
                     pagesHeld, held, turnedIn, before, after, completed, pagesTaken, given,
                     returnActivated ? ", \"return to Vulgrim\" activated" : "",
                     failed ? " - stopped after an error" : "");
}

// What a collect button for Lost Relics / Stonebites would do, from the quest's count of pieces found.
struct TurnInPart {
    int total = 0, held = -1, status = -1, found = -1, required = -1, turnedIn = 0, give = 0;
};
struct TurnInPlan {
    bool readable = false;  // quest started and its objectives found
    int lastStatus = -1;    // the turn-in objective
    TurnInPart parts[3];
    int total = 0, held = 0, found = 0, turnedIn = 0, give = 0;
};

TurnInPlan PlanTurnIn(void* inv, void* qc, const Collectible& c, const TurnInQuest& q) {
    TurnInPlan plan;
    plan.readable = qc != nullptr;
    for (int i = 0; i < 3; ++i) {
        TurnInPart& t = plan.parts[i];
        const CollectPart& part = c.parts[i];
        t.total = part.total;
        t.held = inv ? CountHeld(inv, part) : -1;
        ObjectiveState st = qc ? ReadObjective(qc, q.quest, q.objectives[i]) : ObjectiveState{};
        t.status = st.status;
        t.found = st.quantity;
        t.required = st.required;
        if (st.status < 0) plan.readable = false;
    }
    plan.lastStatus = qc ? ReadObjective(qc, q.quest, q.last).status : -1;
    for (TurnInPart& t : plan.parts) {
        int held = std::max(t.held, 0);
        if (plan.readable) {
            int found = std::max(t.found, 0);
            t.turnedIn = std::max(0, std::min(found, t.total) - held);
            // A completed objective means every piece was found (held or turned in): nothing is missing.
            t.give = t.status == 2 ? 0 : std::max(0, t.total - std::max(found, held));
        } else {
            t.give = std::max(0, t.total - held);  // no quest count: as before, only the held pieces are known
        }
        plan.total += t.total;
        plan.held += held;
        plan.found += std::max(t.found, 0);
        plan.turnedIn += t.turnedIn;
        plan.give += t.give;
    }
    return plan;
}

void DescribeTurnIn(const TurnInPlan& plan, const TurnInQuest& q, char* out, size_t cap) {
    if (!plan.readable)
        std::snprintf(out, cap, "quest not started: holding %d of %d (turned-in pieces can't be checked)", plan.held,
                      plan.total);
    else if (plan.give == 0 && plan.turnedIn >= plan.total)
        std::snprintf(out, cap, "all %d turned in to %s: nothing to give", plan.total, q.npc);
    else if (plan.give == 0)
        std::snprintf(out, cap, "all found (%d turned in, %d held for %s): nothing to give", plan.turnedIn, plan.held,
                      q.npc);
    else
        std::snprintf(out, cap, "%d turned in, %d held: gives the %d never found", plan.turnedIn, plan.held, plan.give);
}

// Menu status next to the buttons (written on the game thread, read by the menu).
SRWLOCK g_statusLock = SRWLOCK_INIT;
char g_status[kCollectCount][160] = {};
double g_statusAt = 0;

void SetStatus(int which, const char* text) {
    AcquireSRWLockExclusive(&g_statusLock);
    strncpy_s(g_status[which], text, _TRUNCATE);
    ReleaseSRWLockExclusive(&g_statusLock);
}

// Lost Relics / Stonebites: gives only what the quest says was never found (see the header).
void DoCollectTurnIn(void* p, const Collectible& c, const TurnInQuest& q) {
    void* inv = GetInventory(p);
    if (!inv) {
        logger::Info("Cheats: collect {}: no inventory found", c.name);
        return;
    }
    void* qc = GetQuestComponent(p);
    TurnInPlan plan = PlanTurnIn(inv, qc, c, q);
    char what[160];
    DescribeTurnIn(plan, q, what, sizeof what);
    int given = 0;
    bool failed = false;
    for (int i = 0; i < 3 && !failed; ++i)
        for (int k = 0; k < plan.parts[i].give; ++k) {
            if (!GiveOne(inv, c.parts[i].path)) {
                logger::Info("Cheats: collect {}: giving {} failed", c.name, c.parts[i].path);
                failed = true;
                break;
            }
            ++given;
        }
    TurnInPlan after = PlanTurnIn(inv, qc, c, q);
    if (qc) Release(qc);
    Release(inv);
    const TurnInPart* t = plan.parts;
    const TurnInPart* a = after.parts;
    logger::Info("Cheats: collect {}: {}. Per type (found / held / turned in / of): {}/{}/{}/{}, {}/{}/{}/{}, {}/{}/{}/{}; "
                 "objectives {}{}{}, {} {} -> granted {}{}; after: found {}/{}/{}, objectives {}{}{}, {} {}",
                 c.name, what, t[0].found, t[0].held, t[0].turnedIn, t[0].total, t[1].found, t[1].held, t[1].turnedIn,
                 t[1].total, t[2].found, t[2].held, t[2].turnedIn, t[2].total, t[0].status, t[1].status, t[2].status,
                 q.last, plan.lastStatus, given, failed ? " - stopped after an error" : "", a[0].found, a[1].found,
                 a[2].found, a[0].status, a[1].status, a[2].status, q.last, after.lastStatus);
    DescribeTurnIn(after, q, what, sizeof what);
    SetStatus(q.which, what);
}

// Refreshes the menu status of the turn-in aware buttons (game thread, every 2 s while cheats are on).
void UpdateTurnInStatus(void* p, double now) {
    if (now - g_statusAt < 2.0) return;
    g_statusAt = now;
    void* inv = GetInventory(p);
    void* qc = inv ? GetQuestComponent(p) : nullptr;
    for (auto& q : kTurnInQuests) {
        char what[160];
        if (inv) DescribeTurnIn(PlanTurnIn(inv, qc, kCollectibles[q.which], q), q, what, sizeof what);
        else std::snprintf(what, sizeof what, "%s", "");
        SetStatus(q.which, what);
    }
    if (qc) Release(qc);
    if (inv) Release(inv);
}

void DoCollect(void* p, const Collectible& c) {
    void* inv = GetInventory(p);
    if (!inv) {
        logger::Info("Cheats: collect {}: no inventory found", c.name);
        return;
    }
    int total = 0, had = 0, given = 0;
    bool failed = false;
    for (const CollectPart& part : c.parts) {
        if (!part.path) break;
        total += part.total;
        int held = CountHeld(inv, part);
        if (held < 0) {
            failed = true;
            break;
        }
        had += std::min(held, part.total);
        for (int i = held; i < part.total; ++i) {
            if (!GiveOne(inv, part.path)) {
                logger::Info("Cheats: collect {}: giving {} failed", c.name, part.path);
                failed = true;
                break;
            }
            ++given;
        }
        if (failed) break;
    }
    int now = 0;
    for (const CollectPart& part : c.parts) {
        if (!part.path) break;
        now += std::max(0, std::min(CountHeld(inv, part), part.total));
    }
    Release(inv);
    if (given == 0 && !failed)
        logger::Info("Cheats: collected 0 of {} (already holding all {})", c.name, total);
    else
        logger::Info("Cheats: collected {} of {} (had {} of {}, now {}){}", given, c.name, had, total, now,
                     failed ? " - stopped after an error" : "");
}

void OnTick() {
    int gilt = g_giltQueued.exchange(0), skill = g_skillQueued.exchange(0), levels = g_levelQueued.exchange(0),
        coins = g_boatmanQueued.exchange(0);
    if (g_maxLevelQueued.exchange(false)) levels = -1;  // -1 = up to the cap
    unsigned collect = g_collectQueued.exchange(0);
    if (!g_enabled) gilt = skill = levels = coins = 0, collect = 0;  // queued before the switch went off
    bool god = (g_god || g_devGod) && g_haveGod && g_addHealth && g_getMaxHealth, wrath = g_infWrath && g_haveWrath,
         reaper = g_infReaper && g_haveReaper;
    bool oneHit = (g_oneHit || g_oneHitBoss) && g_haveOneHit;  // only to know the player
    bool status = g_enabled && g_haveCollect && g_getQuest;      // turn-in state for the menu
    if (!god && !wrath && !oneHit && !gilt && !skill && !levels && !coins && !collect && !status) return;

    // Gilt and skill points go to the player data; the functions don't need the player object.
    if (gilt || skill) {
        if (!PlayerData()) {
            logger::Write("Cheats: no player data right now (load a save first); add gilt / skill points ignored");
        } else {
            if (gilt) {
                long long before = ReadDataInt(kGiltOffset);
                if (CallAddGilt(g_player, gilt))
                    logger::Info("Cheats: added {} gilt (was {}, now {})", gilt, before, ReadDataInt(kGiltOffset));
                else { logger::Write("Cheats: add gilt failed, button disabled"); g_haveGilt = false; }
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
    if (!god && !wrath && !oneHit && !levels && !coins && !collect && !status) return;

    void* p = FindPlayer(levels != 0 || coins > 0 || collect != 0);
    void* prev = g_player.exchange(p);
    if (p != prev && p) logger::Info("Cheats: player found (level {})", ReadLevel(p));
    if (!p) {
        if (levels) logger::Write("Cheats: no player right now (load a save first); level up ignored");
        if (coins) logger::Write("Cheats: no player right now (load a save first); add Boatman Coins ignored");
        if (collect) logger::Write("Cheats: no player right now (load a save first); collect ignored");
        return;
    }
    for (int i = 0; i < kCollectCount; ++i) {
        if (!(collect & (1u << i))) continue;
        const TurnInQuest* q = g_getQuest ? TurnInQuestFor(i) : nullptr;
        if (i == kCollectBotD) DoCollectBookOfTheDead(p, kCollectibles[i]);
        else if (q) DoCollectTurnIn(p, kCollectibles[i], *q);
        else DoCollect(p, kCollectibles[i]);
    }
    if (status) UpdateTurnInStatus(p, timing::Seconds());
    if (coins) {
        if (!IsDeath(p)) {
            logger::Write("Cheats: the player isn't Death himself right now (Soul Splitter?); add Boatman Coins ignored");
        } else {
            long long before = ReadBoatmanCoins(p);
            if (CallAddBoatman(p, coins))
                logger::Info("Cheats: added {} Boatman Coins (was {}, now {})", coins, before, ReadBoatmanCoins(p));
            else { logger::Write("Cheats: add Boatman Coins failed, button disabled"); g_haveBoatman = false; }
        }
    }
    // Riding a construct the game's player is the construct (its health was topped up to 4x, 2026-12-18). Only Death
    // himself is topped up; god mode still blocks the damage.
    if ((god || wrath || reaper) && !IsDeath(p)) {
        static void* noted = nullptr;
        if (noted != p) logger::Info("Cheats: the player is not Death himself right now (a construct?): no health / wrath top-up");
        noted = p;
    } else if (god || wrath || reaper) {
        TopUpResult r = TopUp(p, god, wrath, reaper);
        if (!r.ok) {
            logger::Write("Cheats: health/wrath top-up failed; infinite wrath and the god mode top-up are disabled "
                          "(god mode still blocks damage)");
            g_haveWrath = g_haveReaper = false;
            g_getMaxHealth = nullptr;
        }
        if (r.wrathFrom >= 0.f && g_wrathLogged < 3) {
            ++g_wrathLogged;
            logger::Info("Cheats: infinite wrath: wrath {:.0f} -> {:.0f} (max {})", r.wrathFrom, r.wrathTo, r.wrathMax);
        }
        static int reaperLogged = 0;
        if (r.reaperFrom >= 0.f && reaperLogged < 3) {
            ++reaperLogged;
            logger::Info("Cheats: infinite Reaper energy: {:.0f} -> {:.0f} (max {})", r.reaperFrom, r.reaperTo, r.reaperMax);
        }
        if (r.healthFrom >= 0.f && g_healthLogged < 3) {
            ++g_healthLogged;
            logger::Info("Cheats: god mode: health topped up {:.0f} -> {:.0f}", r.healthFrom, r.healthTo);
        }
    }
    if (levels < 0 && g_haveLevel) DoMaxLevel(p);
    for (; levels > 0 && g_haveLevel; --levels) DoLevelUp(p, true);
}

void Queue(std::atomic<int>& q, int n, bool available, const char* what) {
    if (!g_enabled) {
        logger::Info("Cheats: {} ignored: cheats are not enabled", what);
        return;
    }
    if (!available) {
        logger::Info("Cheats: {} is not available (see the install line above)", what);
        return;
    }
    q += n;
}

const char* OnOff(bool b) { return b ? "on" : "off"; }
}  // namespace

void AddGilt100k() { Queue(g_giltQueued, 100000, g_haveGilt, "add gilt"); }
void AddSkillPoint() { Queue(g_skillQueued, 1, g_haveSkill, "add skill points"); }
void LevelUp() { Queue(g_levelQueued, 1, g_haveLevel, "level up"); }
void MaxLevel() {
    if (!g_enabled) {
        logger::Write("Cheats: max level ignored: cheats are not enabled");
        return;
    }
    if (!g_haveLevel) {
        logger::Write("Cheats: max level is not available (see the install line above)");
        return;
    }
    g_maxLevelQueued = true;
}
void AddBoatmanCoins20() { Queue(g_boatmanQueued, 20, g_haveBoatman, "add Boatman Coins"); }

namespace {
void QueueCollect(int which) {
    if (!g_enabled) {
        logger::Info("Cheats: collect {} ignored: cheats are not enabled", kCollectibles[which].name);
        return;
    }
    if (!g_haveCollect) {
        logger::Write("Cheats: collectibles are not available (see the install line above)");
        return;
    }
    g_collectQueued |= 1u << which;
}
}  // namespace
void CollectBookOfTheDead() { QueueCollect(kCollectBotD); }
void CollectLostRelics() { QueueCollect(kCollectRelics); }
void CollectStonebites() { QueueCollect(kCollectStones); }
void CollectGnomes() { QueueCollect(kCollectGnomes); }
void CollectArbiterScrolls() { QueueCollect(kCollectScrolls); }

namespace {
const char* Status(int which) {
    static char copy[kCollectCount][160];  // menu thread only
    if (!g_enabled) return "";
    AcquireSRWLockShared(&g_statusLock);
    strncpy_s(copy[which], g_status[which], _TRUNCATE);
    ReleaseSRWLockShared(&g_statusLock);
    return copy[which];
}
}  // namespace
void* PlayerDataObject() { return PlayerData(); }
void Untouchable(void* creature) { g_untouchable = creature; }

const char* LostRelicsStatus() { return Status(kCollectRelics); }
const char* StonebitesStatus() { return Status(kCollectStones); }
bool Enabled() { return g_enabled; }
bool QuestTurnIn(bool stonebites, int& found, int& turnedIn, int& total) {
    const TurnInQuest* q = TurnInQuestFor(stonebites ? kCollectStones : kCollectRelics);
    void* p = g_haveCollect && g_getQuest && q ? FindPlayer(false) : nullptr;
    void* inv = p ? GetInventory(p) : nullptr;
    if (!inv) return false;
    void* qc = GetQuestComponent(p);
    TurnInPlan plan = PlanTurnIn(inv, qc, kCollectibles[q->which], *q);
    if (qc) Release(qc);
    Release(inv);
    found = plan.found;
    turnedIn = plan.turnedIn;
    total = plan.total;
    return plan.readable;
}

namespace test {
void ForceHorseStamina(bool on) { g_testHorse = on; }
HorseDash Horse() {
    return {g_lastHorse.load(), g_dashPipsBefore.load(), g_dashTaken.load(), g_dashKept.load(), g_haveHorse};
}
void ForceUnlimitedAmmo(bool on) { g_testAmmo = on; }
GunShots Gun() {
    return {g_lastGun.load(), g_ammoBefore.load(), g_shots.load(), g_shotsKept.load(), g_heatAdds.load(),
            g_heatKept.load(), g_haveAmmo};
}
int GunAmmo(void* gun) { return ReadInt(gun, kAmmoOffset); }
TurnIn ReadTurnIn(bool stonebites) {
    TurnIn r{};
    r.which = stonebites ? "Stonebites" : "Lost Relics";
    const TurnInQuest* q = TurnInQuestFor(stonebites ? kCollectStones : kCollectRelics);
    void* p = g_haveCollect && g_getQuest ? FindPlayer(false) : nullptr;
    void* inv = p ? GetInventory(p) : nullptr;
    if (!inv || !q) return r;
    r.available = true;
    void* qc = GetQuestComponent(p);
    TurnInPlan plan = PlanTurnIn(inv, qc, kCollectibles[q->which], *q);
    if (qc) Release(qc);
    Release(inv);
    r.questReadable = plan.readable;
    r.lastStatus = plan.lastStatus;
    for (int i = 0; i < 3; ++i) {
        const TurnInPart& t = plan.parts[i];
        r.parts[i] = {t.total, t.held, t.status, t.found, t.required, t.turnedIn, t.give};
    }
    DescribeTurnIn(plan, *q, r.text, sizeof r.text);
    return r;
}
int HorsePips(void* horse) {
    if (!horse) return -1;
    __try {
        return *reinterpret_cast<int*>(static_cast<char*>(horse) + 0xE4C);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
}  // namespace test

// ---- dev toolkit (devtools.cpp); game thread, independent of the master switch

namespace dev {
namespace {
int ObjectiveCall(void* qc, const char* questId, const char* objectiveId, int status) {
    void* qn[2] = {};
    void* on[2] = {};
    int now = -1;
    __try {
        g_nameCtor(qn, questId, false);
        g_nameCtor(on, objectiveId, false);
        void* quest = nullptr;
        g_getQuest(qc, &quest, qn);
        if (quest) {
            void* obj = nullptr;
            g_getObjective(quest, &obj, on);
            if (obj) {
                if (status >= 0 && status <= 2) VFunc<SetInt_t>(obj, 0x78)(obj, status);
                now = VFunc<VInt_t>(obj, 0x80)(obj);
                Release(obj);
            } else {
                now = -2;  // quest found, objective not
            }
            Release(quest);
        }
        g_nameDtor(on);
        g_nameDtor(qn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        now = -1;
    }
    return now;
}

int QuestStatusCall(void* qc, const char* questId) {
    void* qn[2] = {};
    int st = -1;
    __try {
        g_nameCtor(qn, questId, false);
        void* quest = nullptr;
        g_getQuest(qc, &quest, qn);
        if (quest) {
            st = VFunc<VInt_t>(quest, 0x78)(quest);
            Release(quest);
        }
        g_nameDtor(qn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = -1;
    }
    return st;
}
}  // namespace

void* Player() { return FindPlayer(false); }

int GiveItem(const char* classPath, int count) {
    void* p = FindPlayer(false);
    if (!p || !g_findClass || !g_classRegistry || !g_invAdd || !g_castItem) return -1;
    void* inv = GetInventory(p);
    if (!inv) return -1;
    int given = 0;
    for (int i = 0; i < count && i < 999; ++i) {
        if (!GiveOne(inv, classPath)) break;
        ++given;
    }
    Release(inv);
    return given;
}

int Level() {
    void* p = FindPlayer(false);
    return p ? ReadLevel(p) : -1;
}

bool PayGilt(int gilt) {
    void* p = Player();  // asked now: with a menu open the last player seen may be gone
    return gilt > 0 && p && g_addGiltHook && CallAddGilt(p, gilt);
}

int Holds(const char* classPath) {
    void* p = FindPlayer(false);
    if (!p || !g_findItem || !g_nameCtor || !g_nameDtor) return -1;
    void* inv = GetInventory(p);
    if (!inv) return -1;
    int n = CountHeld(inv, CollectPart{classPath, 0, false});
    Release(inv);
    return n;
}

namespace {
constexpr int kEquipExclusive = 0x538;  // item vtable: equipExclusive() (cutweapons.cpp)

void* FindHeld(void* inventory, const char* path) {
    void* name[2] = {};
    void* item = nullptr;
    __try {
        g_nameCtor(name, path, false);
        g_findItem(inventory, &item, name);
        g_nameDtor(name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        item = nullptr;
    }
    return item;
}

bool CallEquip(void* item) {
    __try {
        VFunc<void(__fastcall*)(void*)>(item, kEquipExclusive)(item);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

int EquipItem(const char* classPath) {
    void* p = FindPlayer(false);
    if (!p || !g_findItem || !g_nameCtor || !g_nameDtor || !g_findClass || !g_classRegistry || !g_invAdd || !g_castItem)
        return -1;
    void* inv = GetInventory(p);
    if (!inv) return -1;
    void* item = FindHeld(inv, classPath);
    if (!item && GiveOne(inv, classPath)) item = FindHeld(inv, classPath);
    Release(inv);
    if (!item) return 0;
    bool ok = CallEquip(item);
    Release(item);
    return ok ? 1 : 0;
}

// ---- skills (test only: dev skill= / skills)
namespace {
using SetSkillHotkey_t = void(__fastcall*)(void* player, void** item, int hotkey);
using GetSkillByHotkey_t = void**(__fastcall*)(void* player, void** out, int hotkey);
constexpr int kItemEquipped = 0x330;  // item: equipped flag (byte)

SetSkillHotkey_t SkillSetter() {
    static SetSkillHotkey_t fn = reinterpret_cast<SetSkillHotkey_t>(memory::Resolve(patches::kSetSkillHotkey));
    return fn;
}
GetSkillByHotkey_t SkillGetter() {
    static GetSkillByHotkey_t fn = reinterpret_cast<GetSkillByHotkey_t>(memory::Resolve(patches::kGetSkillByHotkey));
    return fn;
}

void* SkillOnHotkey(void* p, int hotkey) {  // owned reference or nullptr
    void* out = nullptr;
    __try {
        SkillGetter()(p, &out, hotkey);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    return out;
}

bool SetHotkey(void* p, void* item, int hotkey) {
    __try {
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));  // consumed
        void* h = item;
        SkillSetter()(p, &h, hotkey);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int Equipped(void* item) {
    __try {
        return *(static_cast<uint8_t*>(item) + kItemEquipped) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

std::string ItemText(void* item) {
    std::string lv = scriptvm::MemberText(item, "Level");
    int eq = Equipped(item);
    return std::format("{} (Level {}, {})", itemhelp::ItemClassName(item), lv.empty() ? "?" : lv,
                       eq < 0 ? "equipped ?" : eq ? "equipped" : "not equipped");
}
}  // namespace

std::string LearnSkill(const char* classPath, int hotkey) {
    void* p = FindPlayer(false);
    if (!p || !g_findItem || !g_nameCtor || !g_nameDtor || !g_findClass || !g_classRegistry || !g_invAdd || !g_castItem)
        return "FAIL no player / inventory";
    if (!SkillSetter() || !SkillGetter()) return "FAIL skill hotkey functions not found";
    if (hotkey < 0 || hotkey > 7) return "FAIL hotkey must be 0-7";
    void* inv = GetInventory(p);
    if (!inv) return "FAIL no inventory";
    void* item = FindHeld(inv, classPath);
    bool given = false;
    if (!item && GiveOne(inv, classPath)) {  // the skill tree's first point: inventory addItem, then the item's equip
        item = FindHeld(inv, classPath);
        given = item != nullptr;
    }
    Release(inv);
    if (!item) return std::format("FAIL {}: not an item class (or addItem failed)", classPath);
    bool set = SetHotkey(p, item, hotkey);  // the radial's setter: hotkey + equip
    Release(item);
    void* now = SkillOnHotkey(p, hotkey);
    std::string r = std::format("{} {}, hotkey {} set {}; hotkey {} now holds {}", given ? "learned (given)" : "held already",
                                classPath, hotkey, set ? "ok" : "FAILED", hotkey, now ? ItemText(now) : "nothing");
    Release(now);
    return r;
}

bool Wrath(float& now, int& max) {
    void* p = FindPlayer(false);
    now = -1.f, max = -1;
    if (!p) return false;
    __try {
        float* stats = *reinterpret_cast<float**>(static_cast<char*>(p) + kStatsOffset);
        int* m = VFunc<GetAttr_t>(p, 0x478)(p, kMaxWrathAttr);
        if (stats) now = stats[1];
        if (m) max = *m;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return now >= 0.f;
}

std::string SkillReport(const char* classPath) {
    void* p = FindPlayer(false);
    if (!p) return "no player";
    std::string r;
    if (SkillGetter())
        for (int k = 0; k < 8; ++k) {
            void* it = SkillOnHotkey(p, k);
            r += std::format("{}hotkey {}: {}", k ? "; " : "", k, it ? ItemText(it) : "-");
            Release(it);
        }
    else
        r = "skill hotkey getter not found";
    if (classPath && *classPath && g_findItem && g_nameCtor && g_nameDtor) {
        void* inv = GetInventory(p);
        void* item = inv ? FindHeld(inv, classPath) : nullptr;
        Release(inv);
        r += std::format(" | {}: {}", classPath, item ? "held, " + ItemText(item) : "NOT held");
        Release(item);
    }
    float w = 0.f;
    int wm = 0;
    Wrath(w, wm);
    r += std::format(" | wrath {:.0f} / {}", w, wm);
    return r;
}

bool AddXp(int xp) {
    void* p = FindPlayer(false);
    if (!p || !g_haveXp) return false;
    leveldefer::Bypass bypass;
    return CallAddXp(p, xp);
}

int LevelUpTo(int level) {
    void* p = FindPlayer(false);
    if (!p || !g_haveLevel) return -1;
    for (int guard = 0; guard < 200 && ReadLevel(p) < level; ++guard)
        if (!DoLevelUp(p, false)) break;
    return ReadLevel(p);
}

bool Heal() {
    void* p = FindPlayer(false);
    if (!p || !g_addHealth || !g_getMaxHealth) return false;
    return TopUp(p, true, g_haveWrath).ok;
}

void SetGod(bool on) { g_devGod = on; }
bool God() { return g_devGod; }

int Objective(const char* questId, const char* objectiveId, int status) {
    void* p = FindPlayer(false);
    void* qc = p ? GetQuestComponent(p) : nullptr;
    if (!qc) return -1;
    if (status == 3) {  // complete the way quest scripts count it (quantity), as the collectibles buttons do
        int r = CompleteObjective(qc, questId, objectiveId);
        Release(qc);
        return r;
    }
    int r = ObjectiveCall(qc, questId, objectiveId, status);
    Release(qc);
    return r;
}

int QuestStatus(const char* questId) {
    void* p = FindPlayer(false);
    void* qc = p ? GetQuestComponent(p) : nullptr;
    if (!qc) return -1;
    int r = QuestStatusCall(qc, questId);
    Release(qc);
    return r;
}
}  // namespace dev

void Reload() {
    auto mult = [](const wchar_t* key) {
        float v = config::GetFloat(kSection, key, 1.f);
        return std::isfinite(v) ? std::clamp(v, 0.1f, 10.f) : 1.f;
    };
    bool god = config::GetBool(kSection, L"GodMode", false), wrath = config::GetBool(kSection, L"InfiniteWrath", false),
         reaper = config::GetBool(kSection, L"InfiniteReaper", false),
         potions = config::GetBool(kSection, L"InfinitePotions", false),
         oneHit = config::GetBool(kSection, L"OneHitKills", false),
         oneHitBoss = config::GetBool(kSection, L"OneHitKillsBosses", false),
         horse = config::GetBool(kSection, L"UnlimitedHorseStamina", false),
         ammo = config::GetBool(kSection, L"UnlimitedAmmo", false),
         heat = config::GetBool(kSection, L"NoOverheat", false);
    float xp = mult(L"XpMultiplier"), gilt = mult(L"GiltMultiplier");
    bool enabled = settings::CheatsShown() && config::GetBool(kSection, L"Enabled", false);
    if (enabled != g_enabled.exchange(enabled)) logger::Write(enabled ? "Cheats: enabled" : "Cheats: disabled");
    if (!enabled) {  // saved values stay in the ini; nothing is active
        god = wrath = reaper = potions = oneHit = oneHitBoss = horse = ammo = heat = false;
        xp = gilt = 1.f;
    }
    bool changed = god != g_god || wrath != g_infWrath || reaper != g_infReaper || potions != g_infPotions || oneHit != g_oneHit ||
                   oneHitBoss != g_oneHitBoss || xp != g_xpMult || gilt != g_giltMult || horse != g_horseStamina ||
                   ammo != g_infAmmo || heat != g_noOverheat;
    g_god = god;
    g_infWrath = wrath;
    g_infReaper = reaper;
    g_infPotions = potions;
    g_oneHit = oneHit;
    g_oneHitBoss = oneHitBoss;
    g_horseStamina = horse;
    g_infAmmo = ammo;
    g_noOverheat = heat;
    g_xpMult = xp;
    g_giltMult = gilt;
    if (changed)
        logger::Info("Cheats: god mode {}, infinite wrath {}, infinite Reaper energy {}, infinite potions {}, one-hit kills {} (bosses {}), "
                     "unlimited horse stamina {}, unlimited ammo {}, no gun overheat {}, XP x{:.2f}, gilt x{:.2f}",
                     OnOff(god), OnOff(wrath), OnOff(reaper), OnOff(potions), OnOff(oneHit), OnOff(oneHitBoss), OnOff(horse),
                     OnOff(ammo), OnOff(heat), xp, gilt);
}

void Install() {
    if (!settings::CheatsShown()) logger::Write("Cheats: tab hidden and every cheat off ([Cheats] ShowTab = 0)");
    Reload();
    auto inl = [](SafetyHookInline& hook, const PatchSpec& spec, void* detour) -> uintptr_t {
        uintptr_t addr = memory::Resolve(spec);
        if (!addr) return 0;
        hooks::Inline(hook, reinterpret_cast<void*>(addr), detour);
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
    if (!g_game) logger::Write("Cheats: game object not found; gilt / skill point buttons disabled");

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
    g_addReaper = reinterpret_cast<AddStat_t>(memory::Resolve(patches::kAddReaper));
    g_haveReaper = player && g_addReaper;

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

    {
        uintptr_t start = memory::Resolve(patches::kHorseDashStart), held = memory::Resolve(patches::kHorseDashHeld);
        if (start && held) {
            g_dashStartHook = safetyhook::create_mid(reinterpret_cast<void*>(start), &OnHorseDash);
            g_dashHeldHook = safetyhook::create_mid(reinterpret_cast<void*>(held), &OnHorseDash);
            g_haveHorse = g_dashStartHook && g_dashHeldHook;
        }
        uintptr_t fire = memory::Resolve(patches::kAmmoFire), shot = memory::Resolve(patches::kAmmoShot),
                  heat = memory::Resolve(patches::kOverheatAdd);
        if (fire && shot) {
            g_ammoFireHook = safetyhook::create_mid(reinterpret_cast<void*>(fire), &OnAmmoFire);
            g_ammoShotHook = safetyhook::create_mid(reinterpret_cast<void*>(shot), &OnAmmoShot);
            g_haveAmmo = g_ammoFireHook && g_ammoShotHook;
        }
        if (heat) g_overheatHook = safetyhook::create_mid(reinterpret_cast<void*>(heat), &OnOverheatAdd);
        if (g_haveAmmo && !g_overheatHook) logger::Write("Cheats: overheat hook not installed: no gun overheat unavailable; unlimited ammo still works");
    }

    if (addExp) {
        g_descGet = reinterpret_cast<DescGet_t>(call(addExp + 0x3CA));
        g_requiredXp = reinterpret_cast<RequiredXp_t>(call(addExp + 0x3E4));
    }
    g_haveLevel = player && g_haveXp && g_descGet && g_requiredXp;

    g_sellReturn = memory::Resolve(patches::kSellGoldReturn);  // 0 = selling is scaled too (only if it isn't found)
    g_haveGilt = inl(g_addGiltHook, patches::kAddCurrency, reinterpret_cast<void*>(&AddCurrencyDetour)) != 0;
    if (!g_sellReturn) logger::Write("Cheats: merchant sell path not found; the gilt multiplier also scales selling");
    g_addSkill = reinterpret_cast<AddInt_t>(memory::Resolve(patches::kAddSkillPoints));
    g_haveSkill = g_addSkill && g_game;
    g_addBoatmanFn = memory::Resolve(patches::kAddBoatmanCoins);
    g_haveBoatman = player && g_addBoatmanFn;

    if (uintptr_t site = memory::Resolve(patches::kItemCreate)) {
        g_classRegistry = movRip(site, 0x0D);
        g_findClass = reinterpret_cast<FindClass_t>(call(site + 22));
        g_castItem = reinterpret_cast<CastItem_t>(call(site + 64));
    }
    if (uintptr_t site = memory::Resolve(patches::kInventoryAdd)) g_invAdd = reinterpret_cast<InvAdd_t>(call(site + 30));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_getInventory = reinterpret_cast<HandleOut_t>(call(site + 7));
        g_nameCtor = reinterpret_cast<NameCtor_t>(call(site + 0x4A));
        g_findItem = reinterpret_cast<FindByName_t>(call(site + 0x5A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(call(site + 0xB9));
    }
    if (uintptr_t site = memory::Resolve(patches::kQuestLookup)) {
        g_getQuestComponent = reinterpret_cast<HandleOut_t>(call(site + 0xA));
        g_getQuest = reinterpret_cast<FindByName_t>(call(site + 0x46));
    }
    if (uintptr_t site = memory::Resolve(patches::kObjectiveLookup))
        g_getObjective = reinterpret_cast<FindByName_t>(call(site + 0xE));
    if (uintptr_t site = memory::Resolve(patches::kContainerRemove)) {
        g_findInContainer = reinterpret_cast<FindByName_t>(call(site + 0x86));
        g_containerRemove = reinterpret_cast<InvAdd_t>(call(site + 0xA7));
    }
    if (!g_getQuestComponent || !g_getQuest || !g_getObjective)
        logger::Write("Cheats: quest lookup not found; Book of the Dead counts only held chapters");
    g_haveCollect = player && g_classRegistry && g_findClass && g_castItem && g_invAdd && g_getInventory && g_nameCtor &&
                    g_findItem && g_nameDtor;
    if (!g_haveCollect) buildcheck::MarkOff(buildcheck::Feature::Collectibles);
    bool giltMult = g_haveGilt;
    g_haveGilt = g_haveGilt && g_game;  // the button needs the player data; the multiplier hook works regardless

    framelimiter::AddTickListener(OnTick);
    auto ok = [](bool b) { return b ? "ok" : "NOT available"; };
    logger::Info("Cheats: installed: god mode {}, infinite wrath {}, infinite potions {}, one-hit kills {}, "
                 "horse stamina {}, unlimited ammo {}, XP multiplier {}, gilt multiplier {}, add gilt {}, skill points {}, level up {}, Boatman Coins {}, collectibles {} (player check: {})",
                 ok(g_haveGod), ok(g_haveWrath), ok(g_havePotions), ok(g_haveOneHit), ok(g_haveHorse), ok(g_haveAmmo), ok(g_haveXp), ok(giltMult),
                 ok(g_haveGilt), ok(g_haveSkill), ok(g_haveLevel), ok(g_haveBoatman), ok(g_haveCollect),
                 g_playerClass ? "game class" : (g_addExpFn ? "vtable" : "none"));
}
}  // namespace fixes::cheats
