// GnoMAD (Serpent Tome letter without the scythe, known bug #53): hands the Gnomad scythe over when the quest's
// reward was lost.
//
// How the reward is meant to arrive (media/scripts.obsp, decoded): each gnome statue (gbl_statue_gn/
// item_gbl_statue_gn, a Quest-container consumable) adds to the quantity of Z1SQ15_obj1_find_gnomes
// (quest_sq15_gnomads_statues) in its onConsumableAdded and subscribes onAddToTome to the world timer. On that tick,
// with the objective's quantity complete, it builds a Gift (GifterName / Location / Letter = $Item.GnoMAD.Letter...,
// Items.addElement(Item01 = weapons/weapon_scythe_gnomad)) and calls MainPlayer's GiftComponent.addGift. The player
// opens the letter at a mailbox; the scythe's own onAttach then completes Z1SQ15_obj2_visit_a_mailbox (and with it the
// quest). An empty letter leaves obj1 completed, obj2 open and no scythe anywhere.
//
// The game's data (addGift 0x140369970, its remove-when-full helper 0x1403696B8, Gift factory 0x140367B14):
// GiftComponent +0x20 Gift** gifts, +0x28 count; Gift (0x58 bytes) +0x14 Number, +0x20 UniqueId, +0x30 / +0x38 /
// +0x40 GifterName / Location / Letter, +0x48 Item** Items, +0x50 count. A character's components are at +0x40
// (array) / +0x48 (count); getComponent (0x14095FB78) compares each one's class (vfunc 0x08) with the wanted class,
// which DS2Fix finds by name ("GiftComponent") in the class registry like any item class.
//
// The fix (always on): every 2 s in gameplay it reads obj1 / obj2, counts the Gnomad scythes in the inventory
// (Inventory::findItem by class) and in the GiftComponent's gifts (each gift item's class). When obj1 is completed,
// obj2 isn't, no scythe is held and none is waiting in a gift, for 10 s in a row (the game adds the gift a timer tick
// after the fourth statue), it gives the scythe through the game's Inventory::addItem, as the mailbox would: its
// onAttach completes obj2 like the normal way. Once per player object (each load is looked at again).
#include "fixes/gnomad.h"

#include <windows.h>
#include <intrin.h>
#include <atomic>
#include <cstdint>
#include <cstdio>

#include "buildcheck.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "gnomadlogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::gnomad {
namespace {
constexpr const char* kQuest = "quest_sq15_gnomads_statues";
constexpr const char* kObjFind = "Z1SQ15_obj1_find_gnomes";
constexpr const char* kObjMailbox = "Z1SQ15_obj2_visit_a_mailbox";
constexpr const char* kScythe = "weapons/weapon_scythe_gnomad";

constexpr double kPeriod = 2.0;  // seconds of gameplay between looks
constexpr int kComponents = 0x40;  // character: Component** (count at +0x48)
constexpr int kGifts = 0x20;       // GiftComponent: Gift** (count at +0x28)
constexpr int kGiftItems = 0x48;   // Gift: Item** (count at +0x50)

using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using NameCtor_t = void*(__fastcall*)(void*, const char*, bool);
using NameDtor_t = void(__fastcall*)(void*);
using FindClass_t = void*(__fastcall*)(void*, void*, bool);
using CreateInstance_t = void**(__fastcall*)(void*, void**, void*);
using CastItem_t = void**(__fastcall*)(void**, void**);
using FindByName_t = void**(__fastcall*)(void*, void**, void*);
using InvAdd_t = void(__fastcall*)(void*, void**);
using GetClass_t = void*(__fastcall*)(void*);
using VInt_t = int(__fastcall*)(void*);

GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr, g_getQuestComponent = nullptr;
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
void** g_classRegistry = nullptr;
FindClass_t g_findClass = nullptr;
CastItem_t g_castItem = nullptr;
FindByName_t g_findItem = nullptr, g_getQuest = nullptr, g_getObjective = nullptr;
InvAdd_t g_invAdd = nullptr;

void* g_lastPlayer = nullptr;
bool g_testOn = true;  // game thread; dev sw=gnomad
gnomadlogic::Watch g_watch;
double g_next = 0;
int g_giftReadLogs = 0;
std::atomic<int> g_gives{0};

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

// ---- guarded game calls (SEH; no C++ objects with destructors in these)

void* CallGetPlayer() {
    __try {
        return g_getPlayer(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* FindClassRaw(const char* path) {
    void* name[2] = {};
    __try {
        g_nameCtor(name, path, false);
        void* cls = g_findClass(*g_classRegistry, name, true);
        g_nameDtor(name);
        return cls;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int ObjectiveStatusRaw(void* player, const char* objectiveId) {
    void* qn[2] = {};
    void* on[2] = {};
    int status = -1;
    __try {
        void* qc = nullptr;
        g_getQuestComponent(player, &qc);
        if (!qc) return -1;
        g_nameCtor(qn, kQuest, false);
        g_nameCtor(on, objectiveId, false);
        void* quest = nullptr;
        g_getQuest(qc, &quest, qn);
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
        Release(qc);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        status = -1;
    }
    return status;
}

// Inventory: 1 if it holds a Gnomad scythe, 0 if not, -1 unreadable.
int HeldRaw(void* player) {
    void* name[2] = {};
    __try {
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return -1;
        g_nameCtor(name, kScythe, false);
        void* item = nullptr;
        g_findItem(inv, &item, name);
        g_nameDtor(name);
        int n = item ? 1 : 0;
        Release(item);
        Release(inv);
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Gnomad scythes in the player's GiftComponent's gifts (-1 = component not found / unreadable). *gifts = gift count.
int InGiftsRaw(void* player, void* giftClass, void* scytheClass, int* gifts) {
    *gifts = -1;
    __try {
        auto* p = static_cast<char*>(player);
        int nc = *reinterpret_cast<int*>(p + kComponents + 8);
        void** comps = *reinterpret_cast<void***>(p + kComponents);
        if (nc <= 0 || nc > 256 || !comps) return -1;
        char* gc = nullptr;
        for (int i = 0; i < nc && !gc; ++i)
            if (comps[i] && VFunc<GetClass_t>(comps[i], 8)(comps[i]) == giftClass) gc = static_cast<char*>(comps[i]);
        if (!gc) return -1;
        int ng = *reinterpret_cast<int*>(gc + kGifts + 8);
        void** list = *reinterpret_cast<void***>(gc + kGifts);
        if (ng < 0 || ng > 4096 || (ng && !list)) return -1;
        *gifts = ng;
        int found = 0;
        for (int i = 0; i < ng; ++i) {
            auto* gift = static_cast<char*>(list[i]);
            if (!gift) continue;
            int ni = *reinterpret_cast<int*>(gift + kGiftItems + 8);
            void** items = *reinterpret_cast<void***>(gift + kGiftItems);
            if (ni < 0 || ni > 64 || (ni && !items)) return -1;
            for (int k = 0; k < ni; ++k)
                if (items[k] && VFunc<GetClass_t>(items[k], 8)(items[k]) == scytheClass) ++found;
        }
        return found;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *gifts = -1;
        return -1;
    }
}

bool GiveRaw(void* player, void* scytheClass) {
    __try {
        void* inv = nullptr;
        g_getInventory(player, &inv);
        if (!inv) return false;
        void* created = nullptr;
        VFunc<CreateInstance_t>(scytheClass, 0x30)(scytheClass, &created, nullptr);
        void* item = nullptr;
        g_castItem(&item, &created);
        Release(created);
        if (!item) {
            Release(inv);
            return false;
        }
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));  // consumed by addItem
        void* arg = item;
        g_invAdd(inv, &arg);
        Release(item);
        Release(inv);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Ready() {
    return g_getPlayer && g_getInventory && g_getQuestComponent && g_nameCtor && g_nameDtor && g_classRegistry &&
           g_findClass && g_castItem && g_findItem && g_getQuest && g_getObjective && g_invAdd;
}

Snapshot Read(void* player, bool full = false) {
    Snapshot s;
    s.player = player != nullptr;
    if (!player) return s;
    s.findStatus = ObjectiveStatusRaw(player, kObjFind);
    s.mailboxStatus = ObjectiveStatusRaw(player, kObjMailbox);
    if (s.findStatus < 0 && !full) return s;  // quest not started: nothing else matters
    void* scythe = FindClassRaw(kScythe);
    void* giftClass = FindClassRaw("GiftComponent");
    s.classes = scythe && giftClass;
    if (!s.classes) return s;
    s.held = HeldRaw(player);
    s.inGifts = InGiftsRaw(player, giftClass, scythe, &s.gifts);
    return s;
}

void OnTick() {
    if (framelimiter::Loading() || !gamestate::InGameplay()) return;
    double now = timing::Seconds();
    if (now < g_next) return;
    g_next = now + kPeriod;

    void* player = CallGetPlayer();
    if (!player) return;
    if (player != g_lastPlayer) {  // new save / level: look again
        g_lastPlayer = player;
        g_watch = {};
    }
    if (g_watch.done || !g_testOn) return;
    Snapshot s = Read(player);
    if (s.findStatus != 2) return;  // the common case: nothing to read further
    if (s.classes && s.inGifts < 0 && g_giftReadLogs < 3) {
        ++g_giftReadLogs;
        logger::Write("GnoMAD: the Serpent Tome's gifts couldn't be read; the scythe is left to the game");
    }
    gnomadlogic::State st{s.findStatus, s.mailboxStatus, s.held, s.inGifts};
    if (!g_watch.Step(st, kPeriod)) return;
    void* scythe = FindClassRaw(kScythe);
    bool ok = scythe && GiveRaw(player, scythe);
    Snapshot after = Read(player);
    g_gives.fetch_add(1);
    logger::Info("GnoMAD: all four gnome statues found but the Gnomad scythe never arrived (empty Serpent Tome letter): "
                 "{} (now held {}, mailbox objective {})",
                 ok ? "gave it to the inventory" : "giving it FAILED", after.held, after.mailboxStatus);
}

uintptr_t CallTarget(uintptr_t site) {
    return site && *reinterpret_cast<const uint8_t*>(site) == 0xE8 ? memory::RelTarget(site, 1, 5) : 0;
}
}  // namespace

Snapshot Probe() { return Ready() ? Read(CallGetPlayer(), true) : Snapshot{}; }
int Gives() { return g_gives.load(); }
void SetTestEnabled(bool on) { g_testOn = on; }

void Install() {
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t site = memory::Resolve(patches::kInventoryFind)) {
        g_getInventory = reinterpret_cast<HandleOut_t>(CallTarget(site + 7));
        g_nameCtor = reinterpret_cast<NameCtor_t>(CallTarget(site + 0x4A));
        g_findItem = reinterpret_cast<FindByName_t>(CallTarget(site + 0x5A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(CallTarget(site + 0xB9));
    }
    if (uintptr_t site = memory::Resolve(patches::kItemCreate)) {
        auto* b = reinterpret_cast<const uint8_t*>(site);
        if (b[0] == 0x48 && b[1] == 0x8B && b[2] == 0x0D)
            g_classRegistry = reinterpret_cast<void**>(memory::RelTarget(site, 3, 7));
        g_findClass = reinterpret_cast<FindClass_t>(CallTarget(site + 22));
        g_castItem = reinterpret_cast<CastItem_t>(CallTarget(site + 64));
    }
    if (uintptr_t site = memory::Resolve(patches::kInventoryAdd)) g_invAdd = reinterpret_cast<InvAdd_t>(CallTarget(site + 30));
    if (uintptr_t site = memory::Resolve(patches::kQuestLookup)) {
        g_getQuestComponent = reinterpret_cast<HandleOut_t>(CallTarget(site + 0xA));
        g_getQuest = reinterpret_cast<FindByName_t>(CallTarget(site + 0x46));
    }
    if (uintptr_t site = memory::Resolve(patches::kObjectiveLookup))
        g_getObjective = reinterpret_cast<FindByName_t>(CallTarget(site + 0xE));
    if (!Ready()) {
        logger::Write("GnoMAD: game functions not found; the lost-scythe fix is off");
        buildcheck::MarkOff(buildcheck::Feature::Gnomad);
        return;
    }
    framelimiter::AddTickListener(OnTick);
    logger::Write("GnoMAD: on (gives the Gnomad scythe if the Serpent Tome letter came without it)");
}
}  // namespace fixes::gnomad
