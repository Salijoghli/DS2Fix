// Enemy level scaling (off by default). See levelscaling.h and the notes at patches::kScalingInitLevel.
//
// Where: a mid hook in the object init (0x1405192D8) right after the game's own New Game Plus level scale. By then the
// template level, the spawner's LevelOverride, the region table (base/enemy_levels_by_region) and NG+ have all been
// applied, and Character::onInit has not yet computed the attributes from the level or set the health. Changing the
// level there (setLevel, vtable slot 0x248, plus invalidateAttributes, slot 0x460, to be safe) is the same as the game
// having picked that level: health, damage, defense and resistance come from the class's stat table at that level,
// health starts full, XP for the kill follows the level (the class table's ExperienceGiven). Loot is unaffected: the
// monster scripts drop it at the player's level, not the enemy's.
//
// Which enemies: objects of the game's Monster class that are hostile to Death (getFactionID differs from Death's, the
// game's isEnemy rule), not bosses (bit 10 of [this+0xCE4], set by the script's registerBoss) unless the boss switch is
// on, and only ever raised (scalinglogic.h). Boss scripts register the boss after it spawned, so a hook on
// registerBoss puts an enemy scaled at spawn back to its own level (health rescaled) when bosses aren't scaled.
//
// No player level yet (a loading screen, or the player object isn't there): the enemy is kept (with a reference) and
// scaled on the first frame after loading with a player, through the same setLevel, a recompute of its attributes
// (vtable slot 0x468) and its health raised to the new maximum (a damaged one keeps its share).
//
// Settings apply to enemies that spawn afterwards. Everything is logged ("LevelScaling: ...").
#include "fixes/levelscaling.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/ngplus.h"
#include "log.h"
#include "memory.h"
#include "ngpluslogic.h"
#include "patches.h"
#include "scalinglogic.h"
#include "timing.h"

namespace fixes::levelscaling {
namespace {
using scalinglogic::Config;
using scalinglogic::Decision;
using scalinglogic::Mode;
using scalinglogic::Reason;

constexpr const wchar_t* kSection = L"LevelScaling";

// vtable slots (Character / Monster)
constexpr int kNameSlot = 0x58;        // WorldObject: getName -> const GameName*
constexpr int kSetLevelSlot = 0x248;   // [this+0xA4] = level
constexpr int kGetLevelSlot = 0x250;   // [this+0xA4]
constexpr int kInvalidateSlot = 0x460; // stats valid flag = 0 (script invalidateAttributes)
constexpr int kRecomputeSlot = 0x468;  // recompute attributes from the level (Creature: + its own step)
constexpr int kAttrSlot = 0x478;       // int* attribute(index)
// fields
constexpr int kStats = 0x3D0;          // Character: float* stats (+0 health, +0x11 valid, +0x14 + 4 * i attribute i)
constexpr int kBossFlags = 0xCE4;      // Monster: bit 10 = registered boss
constexpr int kDescTable = 0x30;       // CharacterClassDesc: Name of the stat table
// attribute -> CharacterClassDesc multiplier applied after the table (attribute recompute 0x14053D5E0)
struct AttrScale {
    int attr, descOffset;
};
constexpr AttrScale kAttrScales[] = {{0x1E, 0x4C}, {0x07, 0x48}, {0x3F, 0x50}, {0x40, 0x54}};

constexpr size_t kMaxPending = 1024;
constexpr int kLogEach = 300;  // scaled enemies logged one by one per session; then a summary every 100

using GameName = uint64_t;  // the game's interned name handle
using NameStr_t = const char*(__fastcall*)(const GameName*);
using NameCtor_t = void*(__fastcall*)(GameName*, const char*, bool);
using GetPlayer_t = void*(__fastcall*)(void*);
using GetClass_t = void*(__fastcall*)(void*);
using IsA_t = bool(__fastcall*)(void*, void*);
using VInt_t = int(__fastcall*)(void*);
using SetInt_t = void(__fastcall*)(void*, int);
using VVoid_t = void(__fastcall*)(void*);
using GetAttr_t = int*(__fastcall*)(void*, int);
using GetName_t = const GameName*(__fastcall*)(void*);
using Faction_t = int(__fastcall*)(void*);
using GetMaxHealth_t = int(__fastcall*)(void*);
using DescGet_t = void**(__fastcall*)(void*, void**);  // (this, Handle* out) -> out
using XpGiven_t = int(__fastcall*)(void*, int);
using Registry_t = void*(__fastcall*)();
using Lookup_t = void**(__fastcall*)(void*, void**, const GameName*);
using Column_t = int(__fastcall*)(void*, const GameName*);
using Value_t = float(__fastcall*)(void*, float, int);
using ColumnAttr_t = int(__fastcall*)(const GameName*);
using RegisterBoss_t = uintptr_t(__fastcall*)(void*);

SafetyHookMid g_initHook, g_attributesHook;
SafetyHookInline g_bossHook;
void** g_monsterClass = nullptr;
void** g_playerClass = nullptr;
GetPlayer_t g_getPlayer = nullptr;
Faction_t g_faction = nullptr;
NameStr_t g_nameStr = nullptr;
NameCtor_t g_nameCtor = nullptr;
GetMaxHealth_t g_getMaxHealth = nullptr;
DescGet_t g_descGet = nullptr;
XpGiven_t g_xpGiven = nullptr;
Registry_t g_registry = nullptr;
Lookup_t g_lookup = nullptr;
Column_t g_column = nullptr;
Value_t g_value = nullptr;
ColumnAttr_t g_columnAttr = nullptr;
bool g_installed = false;

// Settings (menu thread writes, game thread reads).
std::atomic<bool> g_enabled{false}, g_bosses{false};
std::atomic<int> g_mode{0}, g_below{scalinglogic::kDefaultBelow};
// In-game check.
std::atomic<bool> g_testForce{false};
std::atomic<int> g_testRaise{0};
test::Hooks g_testHooks;

// Game thread (the init hook and registerBoss run there too; a lock in case an object is ever initialised elsewhere).
SRWLOCK g_lock = SRWLOCK_INIT;
// Enemies DS2Fix raised (for registerBoss), cleared at each loading screen; an address is forgotten when a new enemy
// is initialised there (scalinglogic::ScaledTracker).
scalinglogic::ScaledTracker<void*> g_scaled;
std::vector<void*> g_pending;                // spawned without a player level, referenced until scaled
int g_playerFaction = scalinglogic::kFactionNone;
bool g_wasLoading = false;
int g_scaledCount = 0, g_bossLogged = 0, g_failLogged = 0;

struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
};

Config Current() {
    Config c;
    c.enabled = g_enabled || g_testForce;
    c.mode = g_mode == 1 ? Mode::Below : Mode::Match;
    c.below = g_below;
    c.bosses = g_bosses;
    return c;
}

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}

// ---- guarded game access (no C++ objects with destructors in these: SEH)

void AddRefRaw(void* p) { _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8)); }

void ReleaseRaw(void* p) {  // the game's intrusive reference count (+8); the last one runs the deleting destructor
    if (!p) return;
    __try {
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool IsA(void* obj, void** classRef) {
    if (!obj || !classRef) return false;
    __try {
        void* want = *classRef;
        if (!want) return false;
        void* cls = VFunc<GetClass_t>(obj, 8)(obj);
        return cls && VFunc<IsA_t>(cls, 0x20)(cls, want);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadLevel(void* obj) {
    __try {
        return VFunc<VInt_t>(obj, kGetLevelSlot)(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool CallSetLevel(void* obj, int level) {
    __try {
        VFunc<SetInt_t>(obj, kSetLevelSlot)(obj, level);
        VFunc<VVoid_t>(obj, kInvalidateSlot)(obj);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallRecompute(void* obj) {
    __try {
        VFunc<VVoid_t>(obj, kRecomputeSlot)(obj);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int ReadAttr(void* obj, int index) {
    __try {
        int* p = VFunc<GetAttr_t>(obj, kAttrSlot)(obj, index);
        return p ? *p : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

float ReadHealth(void* obj) {
    __try {
        float* s = *reinterpret_cast<float**>(static_cast<char*>(obj) + kStats);
        return s ? s[0] : -1.f;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1.f;
    }
}

void WriteHealth(void* obj, float v) {
    __try {
        float* s = *reinterpret_cast<float**>(static_cast<char*>(obj) + kStats);
        if (s) s[0] = v;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

int CallMaxHealth(void* obj) {
    if (!g_getMaxHealth) return 0;
    __try {
        return g_getMaxHealth(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool ReadBoss(void* obj) {
    __try {
        return (*reinterpret_cast<uint32_t*>(static_cast<char*>(obj) + kBossFlags) & 0x400) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int CallFaction(void* obj) {
    if (!g_faction) return scalinglogic::kFactionAll;  // unknown: treat as hostile (only Monsters get here)
    __try {
        return g_faction(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return scalinglogic::kFactionNone;
    }
}

void* CallGetPlayer() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool ReadName(void* obj, char* buf, int size) {
    buf[0] = 0;
    if (!g_nameStr) return false;
    __try {
        const GameName* n = VFunc<GetName_t>(obj, kNameSlot)(obj);
        const char* s = n ? g_nameStr(n) : nullptr;
        if (!s) return false;
        int i = 0;
        for (; i < size - 1 && s[i]; ++i) buf[i] = s[i];
        buf[i] = 0;
        return i > 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        buf[0] = 0;
        return false;
    }
}

// The class desc (CharacterClassDesc: stat table, multipliers, XP); referenced, Release it.
void* CallDesc(void* obj) {
    if (!g_descGet) return nullptr;
    __try {
        void* h = nullptr;
        g_descGet(obj, &h);
        return h;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int CallXpGiven(void* desc, int level) {
    if (!g_xpGiven || !desc) return -1;
    __try {
        return g_xpGiven(desc, level);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int XpFor(void* obj, int level) {
    void* desc = CallDesc(obj);
    int xp = CallXpGiven(desc, level);
    ReleaseRaw(desc);
    return xp;
}

// ---- the player

struct PlayerInfo {
    bool valid = false;  // a player with a level, not loading
    int level = 0;
};

PlayerInfo Player() {
    PlayerInfo r;
    if (framelimiter::Loading()) return r;
    void* p = CallGetPlayer();
    if (!p || !IsA(p, g_playerClass)) return r;
    int level = ReadLevel(p);
    if (level < 1 || level > scalinglogic::kMaxLevel) return r;
    g_playerFaction = CallFaction(p);
    r.valid = true;
    r.level = level;
    return r;
}

// ---- scaling

std::string NameOf(void* obj) {
    char b[96];
    if (!ReadName(obj, b, sizeof b)) std::snprintf(b, sizeof b, "enemy %p", obj);
    return b;
}

void Apply(void* obj, const PlayerInfo& player, bool deferred) {
    Config cfg = Current();
    int level = ReadLevel(obj);
    scalinglogic::Input in;
    in.level = level;
    in.playerLevel = player.level;
    in.boss = ReadBoss(obj);
    in.hostile = scalinglogic::Hostile(CallFaction(obj), g_playerFaction);
    Decision d = scalinglogic::Decide(cfg, in);
    bool testRaise = false;
    int raise = g_testRaise;
    if (!d.Changed() && d.reason == Reason::AtOrAbove && raise > 0 && g_testForce) {
        d.level = level + raise > scalinglogic::kMaxLevel ? scalinglogic::kMaxLevel : level + raise;
        d.reason = d.level > level ? Reason::Scaled : d.reason;
        testRaise = d.Changed();
    }
    if (!d.Changed()) {
        if (d.reason == Reason::Boss && g_bossLogged < 50) {
            ++g_bossLogged;
            logger::Info("LevelScaling: {} is a boss, left at level {} (player {}; boss scaling is off)", NameOf(obj),
                         level, player.level);
        }
        return;
    }
    if (g_testHooks.before) g_testHooks.before(obj, level, d.level, deferred);
    float health = 0.f;
    int oldMax = 0;
    if (deferred) {
        health = ReadHealth(obj);
        oldMax = CallMaxHealth(obj);
    }
    if (!CallSetLevel(obj, d.level)) {
        if (g_failLogged++ < 5) logger::Info("LevelScaling: setting the level of {} failed", NameOf(obj));
        return;
    }
    std::string extra;
    if (deferred) {
        CallRecompute(obj);
        int newMax = CallMaxHealth(obj);
        float h = scalinglogic::RescaleHealth(health, static_cast<float>(oldMax), static_cast<float>(newMax));
        WriteHealth(obj, h);
        extra = std::format(", after loading: health {:.0f}/{} -> {:.0f}/{}", health, oldMax, h, newMax);
    }
    {
        Lock l;
        g_scaled.Record(obj, level, d.level);
    }
    ++g_scaledCount;
    if (g_scaledCount <= kLogEach || g_testForce)
        logger::Info("LevelScaling: {} level {} -> {} (player {}{}; XP {} -> {}{}{})", NameOf(obj), level, d.level,
                     player.level, cfg.mode == Mode::Below ? std::format(" - {}", cfg.below) : std::string(),
                     XpFor(obj, level), XpFor(obj, d.level), in.boss ? ", boss" : "", testRaise ? ", test raise" : "",
                     extra);
    else if (g_scaledCount % 100 == 0)
        logger::Info("LevelScaling: {} enemies scaled so far this session", g_scaledCount);
    if (g_testHooks.after) g_testHooks.after(obj, level, d.level, deferred);
}

void OnInit(void* obj) {
    if (!obj) return;
    {
        Lock l;  // a new object at this address: whatever was recorded for it was another one (also while off)
        g_scaled.Spawned(obj);
    }
    if (!(g_enabled || g_testForce)) return;
    if (!IsA(obj, g_monsterClass)) return;
    int level = ReadLevel(obj);
    if (level < 1 || level > scalinglogic::kMaxLevel) return;
    PlayerInfo player = Player();
    if (!player.valid) {
        Lock l;
        if (g_pending.size() < kMaxPending) {
            AddRefRaw(obj);
            g_pending.push_back(obj);
        }
        return;
    }
    Apply(obj, player, false);
}

void InitDetour(SafetyHookContext& ctx) { OnInit(reinterpret_cast<void*>(ctx.r14)); }

// Puts a scaled enemy back to its own level before the game makes it the boss (registerBoss also raises the script
// event onRegisterBoss and sets up the boss health bar, which then see the boss's own level and health).
uintptr_t __fastcall RegisterBossDetour(void* self) {
    Config cfg = Current();
    int now = ReadLevel(self);
    int back = 0;
    bool had = false;
    {
        Lock l;
        had = g_scaled.Has(self);
        back = g_scaled.TakeForBoss(self, cfg, now);
    }
    if (had && !back)
        logger::Info("LevelScaling: {} registered as a boss, keeps level {} (boss scaling {})", NameOf(self), now,
                     cfg.bosses ? "on" : "off, but its level was changed since");
    if (back) {
        float health = ReadHealth(self);
        int oldMax = CallMaxHealth(self);
        if (CallSetLevel(self, back)) {
            CallRecompute(self);
            int newMax = CallMaxHealth(self);
            float h = scalinglogic::RescaleHealth(health, static_cast<float>(oldMax), static_cast<float>(newMax));
            WriteHealth(self, h);
            logger::Info("LevelScaling: {} registered as a boss: back to its own level {} -> {} (health {:.0f}/{} -> "
                         "{:.0f}/{})",
                         NameOf(self), now, back, health, oldMax, h, newMax);
            if (g_testHooks.reverted) g_testHooks.reverted(self, now, back);
        }
    }
    return g_bossHook.call<uintptr_t>(self);
}

// ---- later New Game Plus runs (ngplus::Step): more health and damage for enemies, bosses too

// Computed while a save loads, before Death is there: the save's run or his faction may not be known yet. Looked at again once he is.
struct Early {
    int step = 0;      // what it was computed with
    double since = 0;  // when Death was there first
};
std::unordered_map<void*, Early> g_early;  // referenced
constexpr double kEarlySeconds = 10;       // one that isn't alive by then is let go
int g_stepLogged = -1;

bool Multiplied(void* obj, int step) {
    __try {
        auto* stats = *reinterpret_cast<char**>(static_cast<char*>(obj) + kStats);
        if (!stats) return false;
        auto at = [stats](int attr) { return reinterpret_cast<int*>(stats + 0x14 + 4 * attr); };
        *at(0x1E) = static_cast<int>(static_cast<float>(*at(0x1E)) * ngpluslogic::Health(step));
        *at(0x07) = static_cast<int>(static_cast<float>(*at(0x07)) * ngpluslogic::Damage(step));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool DeathThere() {  // and his faction read
    void* player = framelimiter::Loading() ? nullptr : CallGetPlayer();
    if (!player || !IsA(player, g_playerClass)) return false;
    const int faction = CallFaction(player);
    if (faction == scalinglogic::kFactionNone) return false;
    g_playerFaction = faction;
    return true;
}

int StepFor(void* obj) {
    const int step = ngplus::Step();
    return step && scalinglogic::Hostile(CallFaction(obj), g_playerFaction) ? step : 0;
}

void AttributesDetour(SafetyHookContext& ctx) {
    void* obj = reinterpret_cast<void*>(ctx.rdi);
    if (!IsA(obj, g_monsterClass)) return;
    const bool sure = DeathThere();
    int step = StepFor(obj);
    if (step && !Multiplied(obj, step)) step = 0;
    Lock l;
    if (auto it = g_early.find(obj); it != g_early.end())
        it->second.step = step;
    else if (!sure && g_early.size() < kMaxPending) {
        AddRefRaw(obj);
        g_early.emplace(obj, Early{step, 0});
    }
}

void AfterLoading() {
    if (!Player().valid || !DeathThere()) return;
    const int now = ngplus::Step();
    if (now != g_stepLogged) {
        g_stepLogged = now;
        logger::Info("NewGamePlus: enemies' health x{:.2f}, damage x{:.2f}, XP and gilt x{:.2f}", ngpluslogic::Health(now),
                     ngpluslogic::Damage(now), ngpluslogic::Reward(now));
    }
    std::vector<void*> alive, gone;
    {
        Lock l;
        if (g_early.empty()) return;
        const double time = timing::Seconds();
        for (auto& [obj, e] : g_early) {
            if (!e.since) e.since = time;
            if (ReadHealth(obj) > 0.f) alive.push_back(obj);
            else if (time - e.since > kEarlySeconds) gone.push_back(obj);
        }
        for (void* obj : gone) g_early.erase(obj);
    }
    int again = 0;
    for (void* obj : alive) {
        int used = 0;
        {
            Lock l;
            used = g_early[obj].step;
            g_early.erase(obj);
        }
        if (StepFor(obj) != used) {
            const float health = ReadHealth(obj);
            const int oldMax = CallMaxHealth(obj);
            if (CallRecompute(obj)) {
                WriteHealth(obj, scalinglogic::RescaleHealth(health, static_cast<float>(oldMax), static_cast<float>(CallMaxHealth(obj))));
                ++again;
            }
        }
        ReleaseRaw(obj);
    }
    for (void* obj : gone) ReleaseRaw(obj);
    if (again) logger::Info("NewGamePlus: {} of {} enemies that came with the save got this run's strength", again, alive.size());
}

void OnTick() {
    if (g_attributesHook) AfterLoading();
    bool loading = framelimiter::Loading();
    bool active = g_enabled || g_testForce;
    std::vector<void*> todo;
    {
        Lock l;
        if (loading && !g_wasLoading) g_scaled.Clear();  // the area's enemies go away with it
        g_wasLoading = loading;
        if (g_pending.empty()) return;
        if (!active) todo.swap(g_pending);
    }
    if (!active) {  // switched off while waiting: just let them go
        for (void* p : todo) ReleaseRaw(p);
        return;
    }
    PlayerInfo player = Player();
    if (!player.valid) return;
    {
        Lock l;
        todo.swap(g_pending);
    }
    int n = 0;
    for (void* p : todo) {
        if (ReadHealth(p) > 0.f) {
            Apply(p, player, true);
            ++n;
        }
        ReleaseRaw(p);
    }
    logger::Info("LevelScaling: {} enemies that spawned during loading checked against player level {}", n,
                 player.level);
}
}  // namespace

bool Enabled() { return kAvailable && config::GetBool(kSection, L"Enabled", false); }

void Reload() {
    bool enabled = kAvailable && config::GetBool(kSection, L"Enabled", false);
    // Not the old LevelsBelow: ini files from 1.0 carry a 2 there that never counted (Mode = Match).
    int below = scalinglogic::Clamp(config::GetInt(kSection, L"BelowYou", 0), 0, scalinglogic::kMaxBelow);
    const int mode = below > 0 ? 1 : 0;  // 0 levels below = the player's own level
    bool bosses = config::GetBool(kSection, L"Bosses", false);
    bool changed = enabled != g_enabled || mode != g_mode || below != g_below || bosses != g_bosses;
    g_enabled = enabled;
    g_mode = mode;
    g_below = below;
    g_bosses = bosses;
    if (changed)
        logger::Info("LevelScaling: {}{}, bosses {} (applies to enemies that spawn from now on)",
                     enabled ? "on, " : "off", enabled ? (mode ? std::format("player level - {}", below) : "match player level") : "",
                     bosses ? "scaled" : "not scaled");
}

void Install(const std::wstring& gameDir) {
    if (!kAvailable) {
        if (GetFileAttributesW((gameDir + L"DS2Fix_scalingtest").c_str()) == INVALID_FILE_ATTRIBUTES) {
            logger::Info("LevelScaling: not installed: untested, disabled for now ([LevelScaling] in DS2Fix.ini is "
                         "ignored)");
            return;
        }
        logger::Info("LevelScaling: untested, installed only for the in-game check (DS2Fix_scalingtest; [LevelScaling] "
                     "Enabled in DS2Fix.ini is still ignored)");
    }
    auto call = [](uintptr_t insn) -> uintptr_t {  // target of an E8 call, 0 if it isn't one
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    auto movRip = [](uintptr_t insn, uint8_t modrm) -> void** {  // `mov reg, [rip+X]` (48 8B modrm) -> &X
        auto* b = reinterpret_cast<const uint8_t*>(insn);
        return insn && b[0] == 0x48 && b[1] == 0x8B && b[2] == modrm ? reinterpret_cast<void**>(memory::RelTarget(insn, 3, 7))
                                                                      : nullptr;
    };
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_playerClass = movRip(memory::Resolve(patches::kPlayerClassRef), 0x15);
    g_monsterClass = movRip(memory::Resolve(patches::kArenaMonsterClassRef), 0x15);
    g_faction = reinterpret_cast<Faction_t>(memory::Resolve(patches::kGetFactionId));
    if (uintptr_t site = memory::Resolve(patches::kItemListEntry))  // before itemhelp hooks it
        g_nameStr = reinterpret_cast<NameStr_t>(call(site + patches::kItemListEntryCStrCall));
    if (uintptr_t addHealth = memory::Resolve(patches::kAddHealth)) {
        g_getMaxHealth = reinterpret_cast<GetMaxHealth_t>(call(addHealth + 0x9D));
        // getMaxHealth starts with the class desc getter (this, Handle* out): `call` at +0x11
        if (g_getMaxHealth) g_descGet = reinterpret_cast<DescGet_t>(call(reinterpret_cast<uintptr_t>(g_getMaxHealth) + 0x11));
    }
    if (uintptr_t xp = memory::Resolve(patches::kExperienceGiven)) {
        g_xpGiven = reinterpret_cast<XpGiven_t>(xp);
        g_registry = reinterpret_cast<Registry_t>(call(xp + patches::kExperienceGivenRegistryCall));
        g_lookup = reinterpret_cast<Lookup_t>(call(xp + patches::kExperienceGivenLookupCall));
        g_column = reinterpret_cast<Column_t>(call(xp + patches::kExperienceGivenColumnCall));
        g_value = reinterpret_cast<Value_t>(call(xp + patches::kExperienceGivenValueCall));
    }
    if (uintptr_t site = memory::Resolve(patches::kStatColumnAttr))
        g_columnAttr = reinterpret_cast<ColumnAttr_t>(call(site + patches::kStatColumnAttrCall));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind))
        g_nameCtor = reinterpret_cast<NameCtor_t>(call(site + 0x4A));

    uintptr_t init = memory::Resolve(patches::kScalingInitLevel);
    if (!g_getPlayer || !g_playerClass || !g_monsterClass || !g_getMaxHealth || !init) {
        logger::Info("LevelScaling: NOT installed (player {}, Player class {}, Monster class {}, max health {}, init "
                     "site {})",
                     g_getPlayer != nullptr, g_playerClass != nullptr, g_monsterClass != nullptr,
                     g_getMaxHealth != nullptr, init != 0);
        return;
    }
    if (!g_faction) logger::Write("LevelScaling: getFactionID not found; every Monster counts as hostile");
    g_initHook = safetyhook::create_mid(reinterpret_cast<void*>(init), &InitDetour);
    if (!g_initHook) {
        logger::Info("LevelScaling: NOT installed (hook on the init site at {:#x} failed)", init);
        return;
    }
    if (uintptr_t boss = memory::Resolve(patches::kRegisterBoss))
        hooks::Inline(g_bossHook, reinterpret_cast<void*>(boss), reinterpret_cast<void*>(&RegisterBossDetour));
    if (!g_bossHook) logger::Write("LevelScaling: registerBoss hook not installed; bosses scaled at spawn stay scaled");
    if (uintptr_t done = memory::Resolve(patches::kAttributesDone))
        g_attributesHook = safetyhook::create_mid(reinterpret_cast<void*>(done), &AttributesDetour);
    if (!g_attributesHook) logger::Write("NewGamePlus: later runs don't get harder (hook not installed)");
    g_installed = true;
    framelimiter::AddTickListener(OnTick);
    Reload();
    logger::Info("LevelScaling: installed (XP lookup {}, desc {}, name {})", g_xpGiven != nullptr, g_descGet != nullptr,
                 g_nameStr != nullptr);
}

namespace {
bool Multiply(void* desc, int offset, float by) {
    __try {
        *reinterpret_cast<float*>(static_cast<char*>(desc) + offset) *= by;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

void SetHealth(void* enemy, float health) { WriteHealth(enemy, health); }

bool Toughen(void* enemy, int level, float health, float damage) {
    void* desc = CallDesc(enemy);
    if (!desc) return false;
    constexpr int kHealth = 0x1E, kDamage = 0x07;  // attributes; the class's multipliers for them: kAttrScales
    constexpr int kHealthAt = 0x4C, kDamageAt = 0x48;
    const float was = ReadHealth(enemy);
    const int own = ReadLevel(enemy), oldMax = CallMaxHealth(enemy), h0 = ReadAttr(enemy, kHealth), d0 = ReadAttr(enemy, kDamage);
    bool ok = CallSetLevel(enemy, level > own ? level : own);
    // The class's own multipliers, for this one recompute: every other one of the class stays as it is.
    if (ok && Multiply(desc, kHealthAt, health)) {
        const bool both = Multiply(desc, kDamageAt, damage);
        ok = CallRecompute(enemy) && both;
        if (both) Multiply(desc, kDamageAt, 1 / damage);
        Multiply(desc, kHealthAt, 1 / health);
    }
    ReleaseRaw(desc);
    const int newMax = CallMaxHealth(enemy);
    WriteHealth(enemy, scalinglogic::RescaleHealth(was, static_cast<float>(oldMax), static_cast<float>(newMax)));
    logger::Info("LevelScaling: {} made tougher: level {} -> {}, health {} -> {} (attribute {} -> {}), damage {} -> {}", NameOf(enemy), own, ReadLevel(enemy),
                 oldMax, newMax, h0, ReadAttr(enemy, kHealth), d0, ReadAttr(enemy, kDamage));
    return ok;
}

// ---- in-game check

namespace test {
void Force(int raise, const Hooks& hooks) {
    g_testHooks = hooks;
    g_testRaise = raise;
    g_testForce = true;
    logger::Info("LevelScaling: test: forced on (mode {}, bosses {}), test raise {}", g_mode ? "below" : "match",
                 g_bosses ? "scaled" : "not scaled", raise);
}

const char* ColumnName(int i) {
    static const char* const k[kColumns] = {"Health", "Damage", "Defense", "Resistance"};
    return i >= 0 && i < kColumns ? k[i] : "?";
}

namespace {
GameName g_colNames[kColumns] = {};
bool g_colNamesMade = false;

bool MakeNames() {
    if (g_colNamesMade) return true;
    if (!g_nameCtor) return false;
    __try {
        for (int i = 0; i < kColumns; ++i) g_nameCtor(&g_colNames[i], ColumnName(i), true);  // kept for good
        g_colNamesMade = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

bool ReadTableRaw(void* desc, int level, Table* out) {
    __try {
        void* reg = g_registry();
        if (!reg) return false;
        void* h = nullptr;
        g_lookup(reg, &h, reinterpret_cast<const GameName*>(static_cast<char*>(desc) + kDescTable));
        if (!h) return false;
        for (int i = 0; i < kColumns; ++i) {
            int col = g_column(h, &g_colNames[i]);
            out->attr[i] = g_columnAttr ? g_columnAttr(&g_colNames[i]) : -1;
            out->scale[i] = 1.f;
            for (auto& a : kAttrScales)
                if (a.attr == out->attr[i]) out->scale[i] = *reinterpret_cast<float*>(static_cast<char*>(desc) + a.descOffset);
            if (col < 0) continue;
            out->have[i] = true;
            out->value[i] = g_value(h, static_cast<float>(level), col);
        }
        ReleaseRaw(h);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

bool ReadTable(void* enemy, int level, Table* out) {
    *out = Table{};
    if (!g_registry || !g_lookup || !g_column || !g_value || !MakeNames()) return false;
    void* desc = CallDesc(enemy);
    if (!desc) return false;
    bool ok = ReadTableRaw(desc, level, out);
    out->xp = CallXpGiven(desc, level);
    ReleaseRaw(desc);
    return ok;
}

bool Measure(void* enemy, const Table& t, int out[kColumns]) {
    if (!CallRecompute(enemy)) return false;
    for (int i = 0; i < kColumns; ++i) out[i] = t.attr[i] >= 0 ? ReadAttr(enemy, t.attr[i]) : -1;
    return true;
}

int Level(void* enemy) { return ReadLevel(enemy); }
float Health(void* enemy) { return ReadHealth(enemy); }
int MaxHealth(void* enemy) { return CallMaxHealth(enemy); }
bool EnemyName(void* enemy, char* buf, int size) { return ReadName(enemy, buf, size); }
void AddRef(void* obj) { AddRefRaw(obj); }
void Release(void* obj) { ReleaseRaw(obj); }
}  // namespace test
}  // namespace fixes::levelscaling
