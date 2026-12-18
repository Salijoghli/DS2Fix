// Script special abilities on a possessed weapon (Midas Touch, Execution, Fate, Might / Gaze of Saron, Gnomad, Mortis,
// Skeletal, Searing Venom, Dark Talons, Blackened Heart, the talismans' abilities).
//
// What those abilities are (scripts.obsp, the source item's script class; method names and strings): every one has the
// same shape. onEquip registers the item with its owner, `this.getOwner().attachEventHandler(this)` (or sets a
// MainPlayer flag / adds a buff or trainer items), onUnequip undoes it (`getPlayer().detachEventHandler(this)`,
// flag back, buff removed), and the effect is in an event handler the owner then calls: onHitVictim(_hitinfo)
// (Midas Touch spawns item_coin_lurcher gilt from the damage / max health, Execution adds the executioner buff,
// Skeletal / Searing Venom addHealth on crits, Gnomad / Dark Talons / Gaze of Saron play combat effects, Mortis
// shoots death/mortis_projectile, Might of Saron stacks its buff), or onKilled (Hoardseeker's loot tables). The weapon
// scripts only act on hits whose weapon type matches their own Description.WeaponType.
//
// So the most faithful way is to run that same script: DS2Fix keeps a stand-in instance of the source class (created
// through the class registry like any item, never put in a container), attaches it to the possessed weapon's owner
// with the base attach the inventory uses (base vfunc 0x450: sets the container pointer +0x320, through which
// getOwner (vfunc 0x4A0) finds the owner, and raises onAttach), points its cached Description (+0x168) at the possessed
// weapon's (so a weapon-type check sees the possessed weapon's type), and raises onEquip on it, exactly the call the
// game makes when an item is equipped (0x1406712A4 -> 0x140105480). From then on the game calls the stand-in's own
// handlers. When the possessed weapon is unequipped (or leaves the inventory) the stand-in gets onUnequip and the base
// detach (vfunc 0x458) and is released.
//
// Save / load: nothing extra is saved. The copied "Special Ability" modifier is in the save (sacrifice.cpp); the
// equip watcher below scans the player's equipped items four times a second, and any possessed weapon with a script
// ability's modifier gets its stand-in armed again, also after loading. Legendary weapons are never possessed, so a
// script ability on a possessed weapon is always a copy.
//
// When a stand-in starts: only in gameplay (gamestate::InGameplay) and only once the game has attached the weapon to
// its inventory container (+0x320 set). During a save load the equipped weapon is already listed in its container but
// its own container pointer is still empty; v0.6 then attached the stand-in to that listing container, and those
// stand-ins never got a single handler call (2026-12-03: "Fate: 0 fires in 18 hits", 0 script calls, while the ones
// started in gameplay got onHitVictim on every hit), and one such session logged five access violations in game
// script code right after (exe+0x95FBAF, 4 a second). So that fallback is gone: the watcher waits.
//
// Bodies: the player object the watcher scans is the body in control. Soul Splitter switches it (each split body has
// its own copy of the gear), and the body left behind lives on with its stand-in still registered as its event
// handler. v0.6 dropped every stand-in on each switch without onUnequip and started a new one, so Death's handler list
// and inventory kept the old ones (and for Fate one more Guillotine buff item per switch). Now a switch only parks
// them (no calls, nothing released): a parked stand-in runs on for its own body, and when that body is in control
// again with the same weapon in the same container it is simply taken up again. A load (framelimiter::Loading) parks
// everything too; stand-ins whose weapon isn't back after it are dropped without calling into them (their owner went
// with the old world), as are parked ones beyond kMaxParked (the oldest first), and so are all parked ones when a
// different Death object appears (death and respawn: no load screen in framelimiter's sense).
//
// Only Death himself runs stand-ins (vtable slot 0x708 is his addBoatmanCurrency, as cheats.cpp checks); a Soul
// Splitter body gets none. The split bodies' inventory is Death's: a stand-in started on a body (2026-12-03 run,
// 23:06) added its Fate buff to Death's inventory, and nothing ever took it away when the body went.
//
// Equip buffs (sacrificelogic::EquipBuff: Fate's items/enhancement_guillotine_buff). The buff item is saved with the
// inventory, so every onEquip without its onUnequip left one more in the save: v0.6 restarted the script on every
// load and every switch, and the report save had 134. A start notes the buff its onEquip added (the one new item of
// that class), and Dedupe takes every other one out of the inventory of Death with the game's own removal
// (Container::removeItem, what Fate's own onUnequip does), right after a start or a take-up and every 10 s, logged with
// the counts. Buffs of armed copies (running or parked) stay. Each one gives Critical Chance from
// base/Misc_Modifier_Values GuillotineCriticalChance at its own Level (the combo count at its last update; 10 at
// levels 1-4 up to 18 at 40), so equipped leftovers at a level of 1 or more raised Death's crit chance.

#include "fixes/sacrificescript.h"

#include <windows.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "buildcheck.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/sacrifice.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "sacrificelogic.h"
#include "timing.h"

namespace fixes::sacrificescript {
namespace {
namespace sl = sacrificelogic;

constexpr int kContainer = 0x320;   // object: container (raw pointer); container+0x28 = owner, +0x10 = its name
constexpr int kEquipped = 0x330;    // item: equipped flag
constexpr int kDescCache = 0x168;   // object: cached Description (reference counted)
constexpr int kVAttach = 0x450, kVDetach = 0x458, kVOwner = 0x4A0;  // base object vfuncs

using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using NameCtor_t = void*(__fastcall*)(void*, const char*, bool);
using NameDtor_t = void(__fastcall*)(void*);
using FindClass_t = void*(__fastcall*)(void*, void*, bool);
using CreateInstance_t = void**(__fastcall*)(void*, void**, void*);
using CastItem_t = void**(__fastcall*)(void**, void**);
using Raise_t = void(__fastcall*)(void*, const void* name);
using ObjFn_t = void*(__fastcall*)(void*);
using Attach_t = void(__fastcall*)(void*, void*);
using Detach_t = void(__fastcall*)(void*);
using CStr_t = const char*(__fastcall*)(const void*);

GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
void** g_classRegistry = nullptr;
FindClass_t g_findClass = nullptr;
CastItem_t g_castItem = nullptr;
Raise_t g_raise = nullptr;
ObjFn_t g_getDesc = nullptr;
Attach_t g_baseAttach = nullptr;
Detach_t g_baseDetach = nullptr;
CStr_t g_cstr = nullptr;
using ItemOp_t = void(__fastcall*)(void*, void**);  // (container, Handle* item), reference consumed
ItemOp_t g_containerRemove = nullptr;
uintptr_t g_addBoatman = 0;  // Death::addBoatmanCurrency: only Death's own class has it in vtable slot 0x708
constexpr int kBoatmanSlot = 0x708;
void* g_nameEquip[2] = {};    // Name objects, built once (the game keeps its event names static the same way)
void* g_nameUnequip[2] = {};

template <class T>
T& At(void* p, int off) {
    return *reinterpret_cast<T*>(static_cast<char*>(p) + off);
}
template <class Fn>
Fn VFunc(void* obj, int off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(obj))[off / 8]);
}
void AddRef(void* obj) { _InterlockedIncrement(&At<volatile long>(obj, 8)); }
void Release(void* obj) {
    if (_InterlockedDecrement(&At<volatile long>(obj, 8)) == 0) {
        At<uint32_t>(obj, 8) = 0xDEADDEAD;
        VFunc<void(__fastcall*)(void*, int)>(obj, 0)(obj, 1);
    }
}

// ---- Raw steps (SEH) ---------------------------------------------------------------------------------------------------
void* CreateRaw(const char* cls) {
    void* name[2] = {};
    __try {
        g_nameCtor(name, cls, false);
        void* c = g_findClass(*g_classRegistry, name, true);
        g_nameDtor(name);
        if (!c) return nullptr;
        void* created = nullptr;
        VFunc<CreateInstance_t>(c, 0x30)(c, &created, nullptr);
        void* item = nullptr;
        g_castItem(&item, &created);
        if (created) Release(created);
        return item;  // one reference, ours
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* OwnerRaw(void* obj) {
    __try {
        void* owner = nullptr;
        VFunc<void**(__fastcall*)(void*, void**)>(obj, kVOwner)(obj, &owner);
        if (owner) Release(owner);  // borrowed: the container keeps it
        return owner;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* ContainerRaw(void* item) {
    __try {
        return At<void*>(item, kContainer);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const char* SlotRaw(void* item) {
    __try {
        void* c = At<void*>(item, kContainer);
        return c ? g_cstr(static_cast<char*>(c) + 0x10) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Attach to the possessed weapon's container (owner), share its Description, onEquip. 0 = ok, else the failed step
// (1 no container, 2 attach, 3 no owner after the attach, 4 description, 5 onEquip). The container is the weapon's
// own (+0x320), set when the game attaches it; never the container that merely lists it (see the top).
int ArmRaw(void* standIn, void* possessed, bool weapon) {
    int step = 1;
    __try {
        void* container = At<void*>(possessed, kContainer);
        if (!container) return 1;
        step = 2;
        g_baseAttach(standIn, container);
        step = 3;
        void* owner = nullptr;
        VFunc<void**(__fastcall*)(void*, void**)>(standIn, kVOwner)(standIn, &owner);
        if (!owner) return 3;  // the script's getOwner().attachEventHandler(this) would go nowhere
        Release(owner);        // borrowed: the container keeps it
        step = 4;
        if (weapon) {
            void* desc = g_getDesc(possessed);
            g_getDesc(standIn);  // fills the stand-in's own cache first, so the swap below replaces it
            if (desc && At<void*>(standIn, kDescCache) != desc) {
                AddRef(desc);
                void* old = At<void*>(standIn, kDescCache);
                At<void*>(standIn, kDescCache) = desc;
                if (old) Release(old);
            }
        }
        step = 5;
        g_raise(standIn, g_nameEquip);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return step;
    }
}

bool DisarmRaw(void* standIn) {
    __try {
        g_raise(standIn, g_nameUnequip);
        g_baseDetach(standIn);
        Release(standIn);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Attached, but onEquip never ran: detach (no onUnequip) and release.
void DetachRaw(void* standIn) {
    __try {
        g_baseDetach(standIn);
        Release(standIn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// The owner is gone: no calls into the stand-in, only its container pointer cleared before the release.
void DropRaw(void* standIn) {
    __try {
        At<void*>(standIn, kContainer) = nullptr;
        Release(standIn);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void ReleaseRaw(void* obj) {
    __try {
        Release(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void AddRefRaw(void* obj) {
    __try {
        AddRef(obj);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Equipped items of the player (borrowed). -1 = unreadable.
int EquippedRaw(void* player, void** out, int max) {
    int n = 0;
    __try {
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return -1;
        int nc = At<int>(inv, 0x18 + 8);
        void** cs = At<void**>(inv, 0x18);
        for (int i = 0; i < nc && i < 64 && cs; ++i) {
            void* c = cs[i];
            if (!c) continue;
            int ni = At<int>(c, 0x38);
            void** items = At<void**>(c, 0x30);
            for (int k = 0; k < ni && k < 1024 && items && n < max; ++k)
                if (items[k] && At<uint8_t>(items[k], kEquipped)) out[n++] = items[k];
        }
        Release(inv);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// Every item in the player's inventory, all containers (borrowed). -1 = unreadable.
int AllItemsRaw(void* player, void** out, int max) {
    int n = 0;
    __try {
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return -1;
        int nc = At<int>(inv, 0x18 + 8);
        void** cs = At<void**>(inv, 0x18);
        for (int i = 0; i < nc && i < 64 && cs; ++i) {
            void* c = cs[i];
            if (!c) continue;
            int ni = At<int>(c, 0x38);
            void** items = At<void**>(c, 0x30);
            for (int k = 0; k < ni && k < 1024 && items && n < max; ++k)
                if (items[k]) out[n++] = items[k];
        }
        Release(inv);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// Death himself (not a Soul Splitter body): his class's vtable slot 0x708 is addBoatmanCurrency (cheats.cpp checks the
// same). Without that function found every player counts as Death.
bool IsDeathRaw(void* player) {
    if (!g_addBoatman) return true;
    __try {
        return reinterpret_cast<uintptr_t>((*reinterpret_cast<void***>(player))[kBoatmanSlot / 8]) == g_addBoatman;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsEquippedRaw(void* item) {
    __try {
        return At<uint8_t>(item, kEquipped) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's own removal from the item's container (Container::removeItem, what merchants and Fate's own onUnequip
// use). False if the item has no container or the call failed.
bool RemoveRaw(void* item) {
    __try {
        void* c = At<void*>(item, kContainer);
        if (!c) return false;
        AddRef(item);  // the handle's reference is consumed
        void* arg = item;
        g_containerRemove(c, &arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* PlayerRaw() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// ---- Equip watcher ---------------------------------------------------------------------------------------------------
struct ArmedEntry {
    void* item;       // possessed weapon (we hold a reference)
    void* standIn;    // our reference
    std::string cls;
    void* container;      // the weapon's container when it was armed: the stand-in is attached to it
    bool parked = false;  // its body isn't in control, or a load runs: no calls into it
    bool byLoad = false;  // parked by a load: dropped after it unless its weapon is back
    double parkedAt = 0;
    void* buff = nullptr;  // the buff item its onEquip added (Fate), our reference; nullptr if none
};
std::vector<ArmedEntry> g_armed;
std::vector<Carried> g_carried;  // every special ability on an equipped possessed weapon (sacrificefire)
void* g_player = nullptr;
double g_next = 0;
int g_failLogs = 0, g_waitLogs = 0, g_parkLogs = 0, g_dedupeLogs = 0;
void* g_lastDeath = nullptr;  // the last player object that was Death himself
bool g_bodyLogged = false;
double g_nextDedupe = 0;
// A failed arm is tried again after kRetry seconds (not 4 times a second: run35 logged it 21 times at startup).
struct Failed {
    void* item;
    std::string cls;
    double retryAt;
};
std::vector<Failed> g_failed;
constexpr double kRetry = 10;
constexpr size_t kMaxParked = 8;
constexpr int kParkLogs = 40;

// Without calling into it (see the top): container pointer cleared, both references released.
void Drop(size_t i, const char* why) {
    ArmedEntry& a = g_armed[i];
    if (g_parkLogs < kParkLogs) {
        ++g_parkLogs;
        logger::Info("Sacrifice: {} for {} dropped ({}; nothing called)", a.cls, sacrifice::ClassName(a.item), why);
    }
    DropRaw(a.standIn);
    ReleaseRaw(a.item);
    if (a.buff) ReleaseRaw(a.buff);  // left where it is: its inventory may be gone with its owner
    g_armed.erase(g_armed.begin() + static_cast<long>(i));
}

// Items of `cls` in the player's inventory (borrowed), at most `max`.
int ClassItems(void* player, const char* cls, void** out, int max) {
    static void* all[2048];  // game thread only
    int n = AllItemsRaw(player, all, 2048), k = 0;
    for (int i = 0; i < n && k < max; ++i)
        if (sacrifice::ClassName(all[i]) == cls) out[k++] = all[i];
    return n < 0 ? -1 : k;
}

// One equip buff per running copy: every other item of a buff class in the inventory of the body in control is taken
// out with the game's own removal. Those are left over from onEquips whose onUnequip never came (v0.6 restarts on load
// and Soul Splitter switches); the buff is saved with the inventory, so they had piled up in the save. Buffs of any
// armed copy (running or parked) are kept.
void Dedupe(void* player) {
    for (auto& a : g_armed) {
        const char* cls = sl::EquipBuff(a.cls.c_str());
        if (!cls || a.parked || !a.buff) continue;  // its own buff unknown: nothing is taken out
        static void* found[2048];
        int n = ClassItems(player, cls, found, 2048);
        if (n <= 1) continue;
        int removed = 0, equipped = 0, failed = 0;
        for (int i = 0; i < n; ++i) {
            bool owned = false;
            for (auto& b : g_armed) owned = owned || b.buff == found[i];
            if (owned) continue;
            equipped += IsEquippedRaw(found[i]);
            if (RemoveRaw(found[i])) ++removed;
            else ++failed;
        }
        if ((removed || failed) && g_dedupeLogs < 10) {
            ++g_dedupeLogs;
            logger::Info("Sacrifice: {} {} items in the inventory: {} extra removed ({} of them equipped), {} kept (the "
                         "running copy's own){}",
                         n, cls, removed, equipped, n - removed,
                         failed ? ", " + std::to_string(failed) + " could not be removed" : std::string());
        }
        break;  // one buff class (Fate) is all there is
    }
}

void ParkAll(const char* why, bool byLoad) {
    int n = 0;
    for (auto& a : g_armed) {
        if (!a.parked) {
            a.parked = true;
            a.parkedAt = timing::Seconds();
            ++n;
        }
        a.byLoad = a.byLoad || byLoad;
    }
    if (n && g_parkLogs < kParkLogs) {
        ++g_parkLogs;
        logger::Info("Sacrifice: {} script abilit{} parked ({}): left running for their body, not stopped", n,
                     n == 1 ? "y" : "ies", why);
    }
}

void Poll() {
    // While a load runs nothing is called and nothing scanned: the old world's objects are going away.
    if (framelimiter::Loading()) {
        ParkAll("a load is running", true);
        return;
    }
    void* player = PlayerRaw();
    // Riding a construct the game's player is the construct: not a body of Death's. Its inventory and items aren't
    // read (reading them raised an access violation in the game's code, caught, 2026-12-18): parked as with no player.
    if (player && !IsDeathRaw(player) && sacrifice::ClassName(player).find("construct") != std::string::npos)
        player = nullptr;
    if (player != g_player) {
        if (g_player)
            ParkAll(player ? "the body in control changed: Soul Splitter or a new player object" : "no player", false);
        g_carried.clear();
        g_failed.clear();
        g_player = player;
        // Another Death than before (death and respawn, a reload the load screen check missed): the old one is gone,
        // and so are the bodies of every parked copy.
        if (player && IsDeathRaw(player)) {
            if (g_lastDeath && g_lastDeath != player)
                for (auto& a : g_armed) a.byLoad = a.byLoad || a.parked;
            g_lastDeath = player;
        }
    }
    if (!player) return;
    void* eq[64];
    int n = EquippedRaw(player, eq, 64);
    if (n < 0) return;
    struct Want {
        void* item;
        std::string cls;
    };
    std::vector<Want> want;
    std::vector<Carried> carried;
    for (int i = 0; i < n; ++i) {
        if (!sacrifice::IsPossessed(eq[i])) continue;
        for (auto& ab : sacrifice::Abilities(eq[i])) {
            carried.push_back({eq[i], ab.key, nullptr, ClassFor(eq[i], ab.key)});
            std::string cls = carried.back().cls;
            if (cls.empty()) continue;
            bool dup = false;
            for (auto& w : want) dup = dup || (w.item == eq[i] && w.cls == cls);  // Might + Gaze of Saron: one class
            if (!dup) want.push_back({eq[i], cls});
        }
    }
    auto wanted = [&](const ArmedEntry& a) {
        for (auto& w : want)
            if (w.item == a.item && w.cls == a.cls) return true;
        return false;
    };
    // Parked ones whose weapon the body in control has equipped, in the same container: taken up again (they never
    // stopped). In another container now: dropped, and armed anew below.
    for (size_t i = 0; i < g_armed.size();) {
        ArmedEntry& a = g_armed[i];
        if (a.parked && wanted(a)) {
            if (ContainerRaw(a.item) != a.container) {
                Drop(i, "its weapon is in another container now");
                continue;
            }
            a.parked = a.byLoad = false;
            g_nextDedupe = 0;
            if (g_parkLogs < kParkLogs) {
                ++g_parkLogs;
                logger::Info("Sacrifice: {} for {} taken up again (its body is in control)", a.cls,
                             sacrifice::ClassName(a.item));
            }
        }
        ++i;
    }
    // Parked by a load and not back: their owner went with the old world.
    for (size_t i = 0; i < g_armed.size();)
        if (g_armed[i].parked && g_armed[i].byLoad) Drop(i, "its weapon isn't back after the load");
        else ++i;
    // Running for the body in control and no longer equipped: stopped as the game stops an item (onUnequip, detach).
    for (size_t i = 0; i < g_armed.size();) {
        if (g_armed[i].parked || wanted(g_armed[i])) {
            ++i;
            continue;
        }
        bool ok = DisarmRaw(g_armed[i].standIn);  // its onUnequip takes its buff away
        logger::Info("Sacrifice: {} script stopped for {} (unequipped){}", g_armed[i].cls,
                     sacrifice::ClassName(g_armed[i].item), ok ? "" : " - EXCEPTION in onUnequip");
        ReleaseRaw(g_armed[i].item);
        if (g_armed[i].buff) ReleaseRaw(g_armed[i].buff);
        g_armed.erase(g_armed.begin() + static_cast<long>(i));
    }
    // Arm what is new: in gameplay, once the game has attached the weapon (see the top), and only on Death himself.
    bool gameplay = gamestate::InGameplay();
    bool death = IsDeathRaw(player);
    for (auto& w : want) {
        bool have = false;
        for (auto& a : g_armed) have = have || (a.item == w.item && a.cls == w.cls);
        if (have) continue;
        if (!death) {
            if (!g_bodyLogged) {
                g_bodyLogged = true;
                logger::Info("Sacrifice: {} not started on a Soul Splitter body (its copy stays with Death; each start "
                             "on a body left one more buff behind)",
                             w.cls);
            }
            continue;
        }
        bool attached = ContainerRaw(w.item) != nullptr;
        if (!gameplay || !attached) {
            if (g_waitLogs < 5) {
                ++g_waitLogs;
                logger::Info("Sacrifice: {} for the equipped {} starts later ({})", w.cls, sacrifice::ClassName(w.item),
                             attached ? "not in gameplay" : "the game hasn't attached the weapon yet");
            }
            continue;
        }
        double now = timing::Seconds();
        bool wait = false;
        for (auto& f : g_failed) wait = wait || (f.item == w.item && f.cls == w.cls && now < f.retryAt);
        if (wait) continue;
        const char* buffCls = sl::EquipBuff(w.cls.c_str());
        static void* before[2048];
        int nb = buffCls ? ClassItems(player, buffCls, before, 2048) : 0;
        void* s = Arm(w.item, w.cls.c_str());
        if (!s) {
            if (g_failLogs < 10) {
                ++g_failLogs;
                logger::Info("Sacrifice: could not run {} for {} (tried again in {:.0f} s)", w.cls,
                             sacrifice::ClassName(w.item), kRetry);
            }
            bool known = false;
            for (auto& f : g_failed)
                if (f.item == w.item && f.cls == w.cls) {
                    f.retryAt = now + kRetry;
                    known = true;
                }
            if (!known) g_failed.push_back({w.item, w.cls, now + kRetry});
            continue;
        }
        for (size_t i = 0; i < g_failed.size();)
            if (g_failed[i].item == w.item && g_failed[i].cls == w.cls) g_failed.erase(g_failed.begin() + static_cast<long>(i));
            else ++i;
        AddRefRaw(w.item);
        g_armed.push_back({w.item, s, w.cls, ContainerRaw(w.item)});
        // Its own buff: the one item of the buff class its onEquip just added.
        if (buffCls && nb >= 0) {
            static void* after[2048];
            int na = ClassItems(player, buffCls, after, 2048);
            void* mine = nullptr;
            int fresh = 0;
            for (int i = 0; i < na; ++i) {
                bool old = false;
                for (int k = 0; k < nb && !old; ++k) old = before[k] == after[i];
                if (!old) mine = after[i], ++fresh;
            }
            if (fresh == 1) {
                AddRefRaw(mine);
                g_armed.back().buff = mine;
            }
            logger::Info("Sacrifice: {} script running for the equipped {} ({} {} items before its onEquip, {} after)",
                         w.cls, sacrifice::ClassName(w.item), nb, buffCls, na);
            g_nextDedupe = 0;  // right away
        } else {
            logger::Info("Sacrifice: {} script running for the equipped {}", w.cls, sacrifice::ClassName(w.item));
        }
    }
    // Leftover equip buffs: right after a start, then every 10 s (in gameplay, on Death).
    if (gameplay && death && timing::Seconds() >= g_nextDedupe) {
        g_nextDedupe = timing::Seconds() + 10;
        Dedupe(player);
    }
    // Too many parked (split bodies come and go without a load): the one parked longest is dropped.
    for (;;) {
        size_t parked = 0, oldest = g_armed.size();
        for (size_t i = 0; i < g_armed.size(); ++i) {
            if (!g_armed[i].parked) continue;
            ++parked;
            if (oldest == g_armed.size() || g_armed[i].parkedAt < g_armed[oldest].parkedAt) oldest = i;
        }
        if (parked <= kMaxParked) break;
        Drop(oldest, "parked the longest, more than 8 parked");
    }
    for (auto& c : carried)
        for (auto& a : g_armed)
            if (!a.parked && a.item == c.item && a.cls == c.cls) c.standIn = a.standIn;
    g_carried = std::move(carried);
}

void OnTick() {
    if (!Ready()) return;
    double now = timing::Seconds();
    if (now < g_next) return;
    g_next = now + 0.25;
    Poll();
}

uintptr_t CallTarget(uintptr_t site) {
    return site && *reinterpret_cast<const uint8_t*>(site) == 0xE8 ? memory::RelTarget(site, 1, 5) : 0;
}
}  // namespace

bool Ready() {
    return g_getPlayer && g_getInventory && g_nameCtor && g_nameDtor && g_classRegistry && g_findClass && g_castItem &&
           g_raise && g_getDesc && g_baseAttach && g_baseDetach && g_cstr && g_containerRemove && sacrifice::Ready();
}

std::string ClassFor(void* possessed, const std::string& abilityKey) {
    if (!sl::IsScriptAbility(abilityKey.c_str())) return {};
    const char* slot = possessed ? SlotRaw(possessed) : nullptr;
    bool primary = !slot || std::strcmp(slot, "SecondaryWeapon") != 0;
    const char* cls = sl::ScriptSource(abilityKey.c_str(), primary);
    return cls ? cls : "";
}

void* Arm(void* possessed, const char* className) {
    if (!Ready() || !possessed || !className) return nullptr;
    if (!ContainerRaw(possessed)) {
        logger::Info("Sacrifice: {} not started for {}: the weapon isn't attached to a container yet", className,
                     sacrifice::ClassName(possessed));
        return nullptr;
    }
    void* s = CreateRaw(className);
    if (!s) {
        logger::Info("Sacrifice: class {} not found or not an item", className);
        return nullptr;
    }
    int failed = ArmRaw(s, possessed, std::strncmp(className, "weapons/", 8) == 0);
    if (failed) {
        static const char* kSteps[] = {"", "no container", "attach", "no owner after the attach", "description",
                                       "onEquip"};
        static int logs = 0;
        if (logs < 10) {
            ++logs;
            logger::Info("Sacrifice: running {} for {} failed at {}", className, sacrifice::ClassName(possessed),
                         kSteps[failed < 6 ? failed : 0]);
        }
        if (failed == 5) DisarmRaw(s);       // onEquip ran (in part): undo it as the game would
        else if (failed >= 2) DetachRaw(s);  // attached, no script ran
        else ReleaseRaw(s);
        return nullptr;
    }
    return s;
}

bool Disarm(void* standIn) { return standIn && DisarmRaw(standIn); }
void* Owner(void* object) { return object ? OwnerRaw(object) : nullptr; }
int Armed() {
    int n = 0;
    for (auto& a : g_armed) n += !a.parked;
    return n;
}
int Parked() { return static_cast<int>(g_armed.size()) - Armed(); }
std::vector<Carried> CarriedEquipped() { return g_carried; }
void* Player() { return g_player; }

int CountInInventory(const char* className) {
    if (!g_player || !className || !Ready()) return -1;
    static void* items[2048];  // game thread only
    int n = AllItemsRaw(g_player, items, 2048);
    if (n < 0) return -1;
    int c = 0;
    for (int i = 0; i < n; ++i) c += sacrifice::ClassName(items[i]) == className;
    return c;
}

void Install() {
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_getInventory = reinterpret_cast<HandleOut_t>(CallTarget(site + 7));
        g_nameCtor = reinterpret_cast<NameCtor_t>(CallTarget(site + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(CallTarget(site + 0xB9));
    }
    if (uintptr_t site = memory::Resolve(patches::kItemCreate)) {
        auto* b = reinterpret_cast<const uint8_t*>(site);
        if (b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D)
            g_classRegistry = reinterpret_cast<void**>(memory::RelTarget(site, 3, 7));
        g_findClass = reinterpret_cast<FindClass_t>(CallTarget(site + 22));
        g_castItem = reinterpret_cast<CastItem_t>(CallTarget(site + 64));
    }
    if (uintptr_t lu = memory::Resolve(patches::kPossessedLevelUp)) g_raise = reinterpret_cast<Raise_t>(CallTarget(lu + 0x3D4));
    g_getDesc = reinterpret_cast<ObjFn_t>(CallTarget(memory::Resolve(patches::kSacrificeDescCall)));
    g_cstr = reinterpret_cast<CStr_t>(CallTarget(memory::Resolve(patches::kSacrificeCStrCall)));
    // The base attach / detach: ItemModifier's vtable has them unchanged (slots 0x450 / 0x458); items override them
    // with extras (possession roll, auto-equip) a stand-in must not get.
    if (uintptr_t create = memory::Resolve(patches::kModifierCreate))
        if (uintptr_t ctor = CallTarget(create + 0x57)) {
            auto* b = reinterpret_cast<const uint8_t*>(ctor + 0x10);
            if (b[0] == 0x48 && b[1] == 0x8D && b[2] == 0x05) {
                auto** vt = reinterpret_cast<void**>(memory::RelTarget(ctor + 0x10, 3, 7));
                g_baseAttach = reinterpret_cast<Attach_t>(vt[kVAttach / 8]);
                g_baseDetach = reinterpret_cast<Detach_t>(vt[kVDetach / 8]);
            }
        }
    if (uintptr_t site = memory::Resolve(patches::kContainerRemove))
        g_containerRemove = reinterpret_cast<ItemOp_t>(CallTarget(site + 0xA7));
    g_addBoatman = memory::Resolve(patches::kAddBoatmanCoins);
    if (!g_addBoatman) logger::Info("Sacrifice: Death's class check not found: script abilities also start on Soul "
                                    "Splitter bodies");
    if (g_nameCtor) {
        g_nameCtor(g_nameEquip, "onEquip", false);
        g_nameCtor(g_nameUnequip, "onUnequip", false);
    }
    if (!Ready()) {
        logger::Info("Sacrifice: script abilities NOT available (player {} inventory {} names {} classes {}/{}/{} raise {} "
                     "description {} attach {}/{} cstr {} remove {} sacrifice {})",
                     g_getPlayer != nullptr, g_getInventory != nullptr, g_nameCtor && g_nameDtor,
                     g_classRegistry != nullptr, g_findClass != nullptr, g_castItem != nullptr, g_raise != nullptr,
                     g_getDesc != nullptr, g_baseAttach != nullptr, g_baseDetach != nullptr, g_cstr != nullptr,
                     g_containerRemove != nullptr, sacrifice::Ready());
        buildcheck::MarkOff(buildcheck::Feature::ScriptAbilities);
        return;
    }
    framelimiter::AddTickListener(OnTick);
    logger::Write("Sacrifice: script abilities on (equipped possessed weapons are watched)");
}
}  // namespace fixes::sacrificescript
