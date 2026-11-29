// Armor and weapon appearance override ("transmog"). Per slot (shoulders, chest, gloves, boots, primary weapon,
// secondary weapon) Death can show the look of another armor family or weapon while the equipped piece stays equipped:
// its stats, name, level and modifiers are the real item's, only the mesh on Death changes. [Appearance] Shoulders /
// Chest / Gloves / Boots / Primary / Secondary in DS2Fix.ini (a look label from appearancelist.h, or Default), menu:
// Interface tab, Appearance section. By default the menu offers only looks of items the player holds (equipped or in
// the bag); [Appearance] AnyLook (older name AnyArmor, still read) offers every look in the game. Weapons only take
// looks of their own class (appearancelist::Fits): a secondary look set for a hammer applies while a hammer is held
// and is left alone (logged) while an axe is.
//
// How the game dresses Death (reverse engineered, Darksiders2.exe Steam v1.0):
//   An armor piece is an EquippableItem (a WorldObject) in one of the player's inventory containers. Its description
//   (EquippableItemDesc, [item+0x168]) has Container (desc+0x1D8, a Name: Shoulder / BodyArmor / Gauntlet / Boot),
//   Visual (desc+0x10, a Name such as "SlayerC02_body") and MergeSlot (desc+0x318). Equipping a piece sets Equipped
//   ([item+0x330]) and calls its load() (vtable slot 0x4C0): the item builds a stream request (0x14066FFC4; the first
//   entry is the Visual name) and streams it in the player's gear zone ([item+0x370] state 1 = streaming). When the
//   request is done (isLoaded, slot 0x4D0, polled by the item's update) the state goes to 2 and the load-complete
//   handler (slot 0x5B8) runs: createVisual (slot 0xC0, 0x1406718C4) makes the item's visual ([item+0xE8]) from the
//   Visual name, then the show logic merges that visual's meshes into Death's skin mesh in the merge slot (0x140672258
//   -> SkinMeshVisual::merge 0x1408DBEDC; [item+0x3C8] = merge state). The merge copies the meshes. unload() (slot
//   0x4C8) releases the stream request and runs onUnload (slot 0x580): unmerge by merge slot name, release the visual,
//   state 0.
//   Weapons are EquippableItems too (same createVisual, stream request, load / unload), with the same one visual
//   object ([item+0xE8]) used for everything afterwards: the show logic attaches it to Death's visual (the attach
//   path of 0x140672258: the desc's attach node, 0x1408DCEF4) instead of merging it; showing / stowing (0x140671F14,
//   the item's show state [item+0x36C]) moves the desc's StowInfo root nodes (scythes: Bone_ScytheHandle_Main / _Alt)
//   between the hand and back helpers of Death's skeleton; the weapon's update (0x140448734) creates the trail and
//   attack effects (0x14044A224 / 0x14044A4FC, effects by name from the weapon's description, added to Death's visual
//   at the weapon's nodes) once the item is loaded, and its unload (0x140448688) drops them, so they are made again
//   for the new visual. So one swap at createVisual changes the held model, the stowed model and where the trail
//   runs; the trail effect itself is the description's (no weapon in scripts.obsp sets its own, all use the default).
//
// What DS2Fix does:
//   - Hooks the stream request builder and createVisual. For an equipped armor piece of the player with an override
//     for its slot, the description's Visual name is swapped for the override's Visual name for the duration of the
//     call (and put back right after), so the game streams and creates the other family's mesh. Everything else (the
//     merge slot, the item, its stats) is the real piece's. createVisual first asks the game's asset lookup whether
//     the override's asset is loaded in the item's zone; if not, the piece keeps its own look (logged).
//   - Each frame (game thread, not on loading screens) it looks at the player's inventory: which armor looks the player
//     holds (for the menu), and for each equipped piece whether the look it shows (recorded at createVisual) is the
//     one wanted. If not (the setting changed, or the piece was loaded before the player existed), it makes the game
//     load the piece's visual again: unload() then load(), and polls isLoaded() until the game has created and merged
//     the new visual. A look that didn't take (asset not found) is not retried until the setting changes.
//   The Names for the override visuals are made with the game's Name constructor (registers the string with the
//   game's name table) and kept for the session; their hashes are checked against gearlist::NameHash.
//
// Order: after itemhelp::Install (its Name -> string is shared here).
//
// Limits: the real piece's HideMergeSlot (bracers, tonfas and gauntlets hide the gloves) stays the real piece's;
// weapon looks only within the weapon's class; elemental / ambient effects of the real weapon stay; the override is
// never saved (the save keeps the real items).

#include "fixes/appearance.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "appearancelist.h"
#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/itemhelp.h"
#include "gearlist.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::appearance {
namespace {
namespace al = appearancelist;
constexpr int kOwnedWords = (al::kLookCount + 63) / 64;

// ---- game layout
constexpr int kDescVisual = 0x10;      // WorldObjectDesc: Visual (Name)
constexpr int kDescContainer = 0x1D8;  // ItemDesc: Container (Name)
constexpr int kItemDescCache = 0x168;  // WorldObject: cached description
constexpr int kItemVisual = 0xE8;      // WorldObject: visual
constexpr int kItemContainer = 0x320;  // Item: its container; container+0x28 = the owner
constexpr int kContainerOwner = 0x28;
constexpr int kItemEquipped = 0x330;   // EquippableItem: Equipped (byte)
constexpr int kItemModifiers = 0x338;  // Item: modifier array, count at +0x340
constexpr int kItemLoadState = 0x370;  // EquippableItem: 0 not loaded, 1 streaming, 2 loaded, 3 waiting
constexpr int kItemMergeState = 0x3C8; // EquippableItem: 0 not merged, 1 merged, 2 attached
constexpr int kItemShowState = 0x36C;  // EquippableItem: 0 hidden, 1 in hand, 2 stowed
constexpr int kDescStowInfo = 0x330;   // EquippableItemDesc: StowInfo array (count +0x338)
constexpr int kStowRoot = 0x10, kStowShowParent = 0x18, kStowStowParent = 0x20;  // EquippableItemStowInfo Names
constexpr int kNodeParent = 0x18;      // scene node: parent
constexpr int kVisualRootNode = 0x20;  // visual: root scene node
constexpr int kSlotVisual = 0x190;     // Actor: getVisual
constexpr int kSlotCreateVisual = 0xC0, kSlotZone = 0xF0, kSlotLoad = 0x4C0, kSlotUnload = 0x4C8,
              kSlotIsLoaded = 0x4D0, kSlotName = 0x4F0;
constexpr int kInvContainers = 0x18;   // Inventory: Container** (count at +0x20)
constexpr int kContainerItems = 0x30;  // Container: Item** (count at +0x38)

using GetDesc_t = void*(__fastcall*)(void* item);
using VisualMgr_t = void*(__fastcall*)();
using AssetLookup_t = void*(__fastcall*)(void* mgr, int zone, const void* name, int* outZone);
using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using NameCtor_t = void*(__fastcall*)(void*, const char*, bool);
using NameDtor_t = void(__fastcall*)(void*);
using CStr_t = const char*(__fastcall*)(const void*);
using Localize_t = bool(__fastcall*)(const char*, void**);
using VCall_t = void*(__fastcall*)(void*);
using VZone_t = int(__fastcall*)(void*);
using VBool_t = bool(__fastcall*)(void*);
using VName_t = void*(__fastcall*)(void*, void*);
using SetShowState_t = void(__fastcall*)(void*, int);
using FindNode_t = void*(__fastcall*)(void* root, uint64_t name);

SafetyHookInline g_createHook, g_requestHook;
uintptr_t g_createVisual = 0;  // the hooked function's address (= the vtable entry of EquippableItem classes)
GetDesc_t g_getDesc = nullptr;
VisualMgr_t g_visualMgr = nullptr;
AssetLookup_t g_assetLookup = nullptr;
GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
NameCtor_t g_nameCtor = nullptr;
NameDtor_t g_nameDtor = nullptr;
CStr_t g_cstr = nullptr;
Localize_t g_localize = nullptr;
SetShowState_t g_setShowState = nullptr;
FindNode_t g_findNode = nullptr;
bool g_ready = false;

// ---- settings (any thread writes, game thread reads)
std::atomic<int> g_want[al::kSlotCount] = {-1, -1, -1, -1, -1, -1};  // kLooks index, -1 = own look
std::atomic<bool> g_any{false};
std::atomic<unsigned> g_generation{0};  // bumped by Reload: looks that didn't take are tried again

// ---- what the game thread saw (any thread reads)
std::atomic<uint64_t> g_owned[al::kSlotCount][kOwnedWords] = {};
std::atomic<int> g_equippedLook[al::kSlotCount] = {-1, -1, -1, -1, -1, -1};  // own look of the equipped piece
std::atomic<bool> g_haveInventory{false};
SRWLOCK g_statusLock = SRWLOCK_INIT;
char g_status[al::kSlotCount][128] = {};

// ---- game thread state
uint64_t g_names[al::kLookCount][al::kSlotCount] = {};  // the game Names of the look visuals (0 = not made yet)
bool g_nameBad[al::kLookCount][al::kSlotCount] = {};

struct Record {
    void* item = nullptr;
    void* desc = nullptr;
    uint64_t shown = 0;      // Visual name hash the item's current visual was created from
    uint64_t attempted = 0;  // look DS2Fix last re-loaded the piece for (0 = none)
    unsigned generation = 0;
    bool pending = false;    // re-load running
    double pendingSince = 0;
    bool seen = false;       // found in the last inventory scan
};
Record g_recs[32];
void* g_statusItem[al::kSlotCount] = {};
double g_nextScan = 0;
int g_missLogged = 0;

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}
template <class T>
T At(const void* p, int off) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(p) + off);
}

void Release(void* p) {  // the game's intrusive ref-counted handle (refcount at +8)
    if (!p) return;
    auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
    if (_InterlockedDecrement(rc) == 0) {
        *rc = static_cast<long>(0xdeaddead);
        (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
    }
}

const char* LookLabel(int look) {
    struct Labels {
        char text[al::kLookCount][40];
    };
    static const Labels labels = [] {
        Labels l{};
        for (int i = 0; i < al::kLookCount; ++i) {
            int k = 0;
            for (const wchar_t* w = al::kLooks[i].label; *w && k < 39; ++w) l.text[i][k++] = static_cast<char>(*w);
        }
        return l;
    }();
    return look >= 0 && look < al::kLookCount ? labels.text[look] : "its own look";
}

std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}

Record* FindRec(void* item) {
    for (auto& r : g_recs)
        if (r.item == item) return &r;
    return nullptr;
}
Record* GetRec(void* item) {
    if (Record* r = FindRec(item)) return r;
    for (auto& r : g_recs)
        if (!r.item) {
            r = Record{};
            r.item = item;
            return &r;
        }
    for (auto& r : g_recs)  // full: drop a record that isn't waiting for anything
        if (!r.pending) {
            r = Record{};
            r.item = item;
            return &r;
        }
    return nullptr;
}

uint64_t MakeName(const char* vis) {
    uint64_t n = 0;
    __try {
        g_nameCtor(&n, vis, false);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = 0;
    }
    return n;
}

// The game Name of look `look`'s visual for `slot` (made on first use; game thread). nullptr if the look has no such
// piece.
uint64_t* NameObj(int look, int slot) {
    if (look < 0 || look >= al::kLookCount || slot < 0 || slot >= al::kSlotCount) return nullptr;
    const char* vis = al::kLooks[look].visual[slot];
    if (!vis || !g_nameCtor) return nullptr;
    uint64_t& n = g_names[look][slot];
    if (!n) {
        n = MakeName(vis);
        if (n != gearlist::NameHash(vis) && !g_nameBad[look][slot]) {
            g_nameBad[look][slot] = true;
            logger::Info("Appearance: the game's Name of '{}' is {:#x}, expected {:#x}", vis, n, gearlist::NameHash(vis));
        }
    }
    return n ? &n : nullptr;
}

void* Player() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool IsEquippable(void* item) {
    return item && reinterpret_cast<uintptr_t>(VFunc<void*>(item, kSlotCreateVisual)) == g_createVisual;
}

// What the hooks need to know about an item (SEH: no C++ objects).
struct Decision {
    void* desc = nullptr;
    int slot = -1;        // armor slot, -1 = not an armor piece
    bool equipped = false;
    bool mine = false;    // owned by the player (or the player isn't known yet)
    int look = -1;        // wanted look, -1 = own
    uint64_t* name = nullptr;  // the override's Name, nullptr = no override
    bool misfit = false;       // the wanted look is another weapon class than the piece
};

bool DecideRaw(void* item, Decision& d) {
    __try {
        if (!IsEquippable(item)) return false;
        d.desc = g_getDesc(item);
        if (!d.desc) return false;
        d.slot = al::SlotOfContainer(At<uint64_t>(d.desc, kDescContainer));
        if (d.slot < 0) return false;
        d.equipped = At<uint8_t>(item, kItemEquipped) != 0;
        void* container = At<void*>(item, kItemContainer);
        void* owner = container ? At<void*>(container, kContainerOwner) : nullptr;
        void* player = Player();
        d.mine = !player || owner == player;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        d = Decision{};
        return false;
    }
}

bool Decide(void* item, Decision& d) {
    if (!DecideRaw(item, d)) return false;
    if (!d.equipped || !d.mine) return true;
    d.look = g_want[d.slot].load(std::memory_order_relaxed);
    if (d.look < 0) return true;
    if (!al::Fits(d.look, d.slot, al::LookByVisual(d.slot, At<uint64_t>(d.desc, kDescVisual)))) {
        d.misfit = true;  // another weapon class: the piece keeps its own look
        return true;
    }
    uint64_t* n = NameObj(d.look, d.slot);
    if (n && *n != At<uint64_t>(d.desc, kDescVisual)) d.name = n;
    return true;
}

bool HasVisual(void* item) {
    __try {
        return item && At<void*>(item, kItemVisual) != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void* LookupAsset(void* item, const void* name) {
    __try {
        int zone = VFunc<VZone_t>(item, kSlotZone)(item);
        return g_assetLookup(g_visualMgr(), zone, name, nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const char* VisualName(const void* name) {
    __try {
        const char* s = g_cstr ? g_cstr(name) : nullptr;
        return s && *s ? s : "?";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return "?";
    }
}

// ---- hooks (game thread)

// EquippableItem stream request builder: (item, Handle* request, int zone).
void* __fastcall RequestDetour(void* item, void* request, int zone) {
    Decision d;
    if (!Decide(item, d) || !d.name) return g_requestHook.call<void*>(item, request, zone);
    auto* field = reinterpret_cast<uint64_t*>(static_cast<char*>(d.desc) + kDescVisual);
    uint64_t own = *field;
    logger::Info("Appearance: {}: streaming {} ({}) instead of {}", al::kSlots[d.slot].label, LookLabel(d.look),
                 al::kLooks[d.look].visual[d.slot], VisualName(field));
    *field = *d.name;
    void* r = g_requestHook.call<void*>(item, request, zone);
    *field = own;
    return r;
}

void RecordShown(void* item, void* desc, uint64_t shown) {
    if (Record* r = GetRec(item)) {
        r->desc = desc;
        r->shown = shown;
    }
}

const char* OwnFamilyName(int slot, uint64_t ownVisual) {
    int own = al::LookByVisual(slot, ownVisual);
    return own >= 0 ? al::kFamilyNames[al::kLooks[own].family] : "not in DS2Fix's list";
}

// EquippableItem::createVisual: (item, node).
void __fastcall CreateVisualDetour(void* item, void* node) {
    Decision d;
    bool armor = Decide(item, d) && d.slot >= 0;
    bool had = HasVisual(item);
    if (armor && d.misfit && !had)
        logger::Info("Appearance: {}: {} is {}, the equipped one is {}; it keeps its own look", al::kSlots[d.slot].label,
                     LookLabel(d.look), al::kFamilyNames[al::kLooks[d.look].family],
                     OwnFamilyName(d.slot, At<uint64_t>(d.desc, kDescVisual)));
    if (!armor || !d.name || had) {
        g_createHook.call<void>(item, node);
        if (armor && !had && At<void*>(item, kItemVisual)) RecordShown(item, d.desc, At<uint64_t>(d.desc, kDescVisual));
        return;
    }
    auto* field = reinterpret_cast<uint64_t*>(static_cast<char*>(d.desc) + kDescVisual);
    const char* ownName = VisualName(field);
    if (!LookupAsset(item, d.name)) {
        logger::Info("Appearance: {}: {} ({}) is not loaded; the piece keeps its own look ({})", al::kSlots[d.slot].label,
                     LookLabel(d.look), al::kLooks[d.look].visual[d.slot], ownName);
        g_createHook.call<void>(item, node);
        if (At<void*>(item, kItemVisual)) RecordShown(item, d.desc, *field);
        return;
    }
    uint64_t own = *field;
    *field = *d.name;
    g_createHook.call<void>(item, node);
    *field = own;
    if (At<void*>(item, kItemVisual)) {
        RecordShown(item, d.desc, *d.name);
        logger::Info("Appearance: {}: showing {} ({}) instead of {}", al::kSlots[d.slot].label, LookLabel(d.look),
                     al::kLooks[d.look].visual[d.slot], ownName);
    }
}

// ---- inventory walk (game thread)

void ItemName(void* item, char* out, size_t cap) {
    out[0] = 0;
    uint64_t name = 0;
    __try {
        VFunc<VName_t>(item, kSlotName)(item, &name);
        const char* s = g_cstr(&name);
        if (s && *s == '$' && g_localize) {
            void* entry = nullptr;
            if (g_localize(s, &entry) && entry) {
                const char* t = *reinterpret_cast<const char* const*>(static_cast<char*>(entry) + 8);
                if (t && *t) s = t;
            }
        }
        if (s) std::snprintf(out, cap, "%s", s);
        g_nameDtor(&name);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
    }
}

template <class Fn>
bool ForEachArmor(void* player, Fn&& fn) {
    void* inv = nullptr;
    __try {
        g_getInventory(player, &inv);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        inv = nullptr;
    }
    if (!inv) return false;
    bool ok = true;
    __try {
        int nc = At<int>(inv, kInvContainers + 8);
        void** containers = nc > 0 ? At<void**>(inv, kInvContainers) : nullptr;
        for (int c = 0; c < nc && c < 64 && containers; ++c) {
            void* cont = containers[c];
            if (!cont) continue;
            int ni = At<int>(cont, kContainerItems + 8);
            void** items = ni > 0 ? At<void**>(cont, kContainerItems) : nullptr;
            for (int i = 0; i < ni && i < 512 && items; ++i) {
                void* item = items[i];
                if (!IsEquippable(item)) continue;
                void* desc = At<void*>(item, kItemDescCache);
                if (!desc) continue;
                int slot = al::SlotOfContainer(At<uint64_t>(desc, kDescContainer));
                if (slot < 0) continue;
                fn(item, desc, slot);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    Release(inv);
    return ok;
}

// The visual name hash a look should show for a slot, given the piece's own.
uint64_t WantedHash(int slot, uint64_t own) {
    int look = g_want[slot].load(std::memory_order_relaxed);
    uint64_t* n = look >= 0 && al::Fits(look, slot, al::LookByVisual(slot, own)) ? NameObj(look, slot) : nullptr;
    return n ? *n : own;
}

// After DS2Fix re-loaded an item: the game's show logic merged / attached the new visual, but a weapon's StowInfo root
// nodes come in under the mesh's own parent, and setShowState, which puts them under Death's hand or back helper,
// returns at once while the show state is unchanged (the weapon stayed shown / stowed), so the weapon hung nowhere
// visible (in the inventory and in the world, until the next draw / stow). Run it again: the stored state is made
// different first so the call does its work for the same state. Armor has no StowInfo: only the no-op show logic runs.
void RefreshShow(void* item, int slot) {
    if (!g_setShowState) return;
    int state = At<int>(item, kItemShowState);
    if (state < 0 || state > 2) return;
    *reinterpret_cast<int*>(static_cast<char*>(item) + kItemShowState) = -1;
    g_setShowState(item, state);
    if (al::IsWeaponSlot(slot))
        logger::Info("Appearance: {}: show state {} applied again (weapon nodes under Death's {} helper)",
                     al::kSlots[slot].label, state, state == 2 ? "back" : state == 1 ? "hand" : "hidden-state");
}

// How many of the item's StowInfo root nodes sit in Death's node tree under the parent its show state wants (weapons;
// SEH, game thread).
void CountPlaced(void* item, void* desc, int& total, int& placed) {
    total = placed = 0;
    if (!g_findNode) return;
    __try {
        int state = At<int>(item, kItemShowState);
        void* container = At<void*>(item, kItemContainer);
        void* owner = container ? At<void*>(container, kContainerOwner) : nullptr;
        void* visual = owner ? VFunc<VCall_t>(owner, kSlotVisual)(owner) : nullptr;
        void* root = visual ? At<void*>(visual, kVisualRootNode) : nullptr;
        int n = At<int>(desc, kDescStowInfo + 8);
        void** infos = n > 0 ? At<void**>(desc, kDescStowInfo) : nullptr;
        for (int i = 0; i < n && i < 8 && infos && root; ++i) {
            char* info = static_cast<char*>(infos[i]);
            if (!info) continue;
            ++total;
            void* node = g_findNode(root, At<uint64_t>(info, kStowRoot));
            void* parent = g_findNode(root, At<uint64_t>(info, state == 2 ? kStowStowParent : kStowShowParent));
            if (node && parent && At<void*>(node, kNodeParent) == parent) ++placed;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        placed = -1;
    }
}

void Reconcile(void* item, void* desc, int slot, double now, unsigned gen) {
    uint64_t own = At<uint64_t>(desc, kDescVisual);
    uint64_t want = WantedHash(slot, own);
    Record* r = FindRec(item);
    if (r && r->desc != desc) {  // the pointer now holds another item
        *r = Record{};
        r->item = item;
    }
    if (r) r->seen = true;
    int state = At<int>(item, kItemLoadState);
    void* vis = At<void*>(item, kItemVisual);
    if (r && r->pending) {
        if (state == 1) {
            VFunc<VBool_t>(item, kSlotIsLoaded)(item);  // what the item's own update does: finishes the load when ready
            if (now - r->pendingSince > 30) {
                r->pending = false;
                logger::Info("Appearance: {}: the piece's visual is still streaming after 30 s", al::kSlots[slot].label);
            }
            return;
        }
        if (state == 2 && vis) {
            r->pending = false;
            RefreshShow(item, slot);
            int look = al::LookByVisual(slot, r->shown);
            logger::Info("Appearance: {}: re-loaded, shows {} (merge state {})", al::kSlots[slot].label,
                         r->shown == own ? "its own look" : LookLabel(look), At<int>(item, kItemMergeState));
        } else if (now - r->pendingSince > 30) {
            r->pending = false;
        } else {
            return;
        }
    }
    uint64_t shown = r ? r->shown : own;
    if (!shown) shown = own;
    if (shown == want) return;
    if (state != 2 || !vis) return;  // not loaded: the hooks pick the look when it loads
    if (r && r->attempted == want && r->generation == gen) return;  // tried; it didn't take
    r = GetRec(item);
    if (!r) return;
    r->desc = desc;
    if (!r->shown) r->shown = own;
    r->attempted = want;
    r->generation = gen;
    r->pending = true;
    r->pendingSince = now;
    r->seen = true;
    char name[96];
    ItemName(item, name, sizeof name);
    int from = al::LookByVisual(slot, shown), to = al::LookByVisual(slot, want);
    logger::Info("Appearance: {}: '{}' {} -> {}: re-loading the piece's visual", al::kSlots[slot].label, name,
                 shown == own ? "own look" : LookLabel(from), want == own ? "own look" : LookLabel(to));
    VFunc<VCall_t>(item, kSlotUnload)(item);
    if (At<int>(item, kItemLoadState) != 0) {
        r->pending = false;
        logger::Info("Appearance: {}: the piece stays loaded (always-loaded item); look not changed", al::kSlots[slot].label);
        return;
    }
    VFunc<VCall_t>(item, kSlotLoad)(item);
}

void SetStatus(int slot, const char* text) {
    AcquireSRWLockExclusive(&g_statusLock);
    std::snprintf(g_status[slot], sizeof g_status[slot], "%s", text);
    ReleaseSRWLockExclusive(&g_statusLock);
}

bool ScanGuarded(void* player, double now, unsigned gen, uint64_t (&owned)[al::kSlotCount][kOwnedWords],
                 void* (&equipped)[al::kSlotCount],
                 void* (&equippedDesc)[al::kSlotCount]) {
    return ForEachArmor(player, [&](void* item, void* desc, int slot) {
        if (Record* r = FindRec(item)) r->seen = r->desc == desc;
        int look = al::LookByVisual(slot, At<uint64_t>(desc, kDescVisual));
        if (look >= 0) owned[slot][look / 64] |= 1ull << (look % 64);
        if (At<uint8_t>(item, kItemEquipped)) {
            equipped[slot] = item;
            equippedDesc[slot] = desc;
            Reconcile(item, desc, slot, now, gen);
        }
    });
}

void OnTick() {
    if (!g_ready || framelimiter::Loading()) return;
    double now = timing::Seconds();
    if (now < g_nextScan) return;
    g_nextScan = now + 0.25;
    void* player = Player();
    if (!player) return;
    unsigned gen = g_generation.load();
    for (auto& r : g_recs) r.seen = false;
    uint64_t owned[al::kSlotCount][kOwnedWords] = {};
    void* equipped[al::kSlotCount] = {};
    void* equippedDesc[al::kSlotCount] = {};
    if (!ScanGuarded(player, now, gen, owned, equipped, equippedDesc)) {
        if (g_missLogged++ < 3) logger::Write("Appearance: exception while reading the inventory");
        return;
    }
    for (auto& r : g_recs)
        if (r.item && !r.seen && !r.pending) r = Record{};  // gone from the inventory (or unequipped and never shown)
    for (int s = 0; s < al::kSlotCount; ++s) {
        for (int w = 0; w < kOwnedWords; ++w) g_owned[s][w].store(owned[s][w]);
        g_equippedLook[s].store(equipped[s] ? al::LookByVisual(s, At<uint64_t>(equippedDesc[s], kDescVisual)) : -1);
        if (equipped[s] == g_statusItem[s]) continue;
        g_statusItem[s] = equipped[s];
        char text[128] = "nothing equipped";
        if (equipped[s]) {
            char name[96];
            ItemName(equipped[s], name, sizeof name);
            int own = al::LookByVisual(s, At<uint64_t>(equippedDesc[s], kDescVisual));
            std::snprintf(text, sizeof text, "%s: %s (%s)", al::IsWeaponSlot(s) ? "held" : "worn", name[0] ? name : "?",
                          own >= 0 ? LookLabel(own) : "look not in DS2Fix's list");
        }
        SetStatus(s, text);
    }
    g_haveInventory = true;
}

const char* Status(int slot) {
    static thread_local char buf[al::kSlotCount][128];
    if (!g_haveInventory) return "";
    AcquireSRWLockShared(&g_statusLock);
    std::memcpy(buf[slot], g_status[slot], sizeof buf[slot]);
    ReleaseSRWLockShared(&g_statusLock);
    return buf[slot];
}

int SlotOfKey(const wchar_t* key) {
    for (int s = 0; s < al::kSlotCount; ++s)
        if (key && _wcsicmp(key, al::kSlots[s].key) == 0) return s;
    return -1;
}
}  // namespace

void Reload() {
    bool changed = false;
    for (int s = 0; s < al::kSlotCount; ++s) {
        std::wstring v = config::GetString(L"Appearance", al::kSlots[s].key);
        int look = v.empty() ? -1 : al::LookByLabel(v);
        if (look >= 0 && !al::kLooks[look].visual[s]) look = -1;  // the family has no piece for this slot
        if (!v.empty() && look < 0 && _wcsicmp(v.c_str(), al::kDefault) != 0)
            logger::Info("Appearance: [Appearance] {} = '{}' is not an armor look for that slot; using Default",
                         al::kSlots[s].label, Narrow(v));
        if (g_want[s].exchange(look) != look) {
            changed = true;
            logger::Info("Appearance: {} = {}", al::kSlots[s].label, look >= 0 ? LookLabel(look) : "Default");
        }
    }
    // AnyLook (weapons too); the older name AnyArmor is still read when AnyLook isn't there.
    if (!config::GetString(L"Appearance", L"AnyLook").empty()) g_any = config::GetBool(L"Appearance", L"AnyLook", false);
    else g_any = config::GetBool(L"Appearance", L"AnyArmor", false);
    if (changed) ++g_generation;
}

bool ChoiceAvailable(const wchar_t* key, const wchar_t* choice) {
    int slot = SlotOfKey(key);
    if (slot < 0 || !choice) return true;
    if (_wcsicmp(choice, al::kDefault) == 0) return true;
    int look = al::LookByLabel(choice);
    if (look < 0) return false;
    if (al::IsWeaponSlot(slot) && !al::Fits(look, slot, g_equippedLook[slot].load())) return false;  // other class
    return g_any || (g_owned[slot][look / 64].load() >> (look % 64) & 1);
}

const char* StatusShoulders() { return Status(al::kShoulders); }
const char* StatusChest() { return Status(al::kChest); }
const char* StatusGloves() { return Status(al::kGloves); }
const char* StatusBoots() { return Status(al::kBoots); }
const char* StatusPrimary() { return Status(al::kPrimary); }
const char* StatusSecondary() { return Status(al::kSecondary); }

int EquippedLook(int slot) { return slot >= 0 && slot < al::kSlotCount ? g_equippedLook[slot].load() : -1; }

int ItemSlot(void* item, int& ownLook) {
    ownLook = -1;
    if (!g_ready || !item) return -1;
    void* player = Player();
    if (!player) return -1;
    int found = -1;
    ForEachArmor(player, [&](void* it, void* desc, int s) {
        if (it != item || found >= 0) return;
        found = s;
        ownLook = al::LookByVisual(s, At<uint64_t>(desc, kDescVisual));
    });
    return found;
}

int Wanted(int slot) { return slot >= 0 && slot < al::kSlotCount ? g_want[slot].load() : -1; }

bool Owned(int slot, int look) {
    if (slot < 0 || slot >= al::kSlotCount || look < 0 || look >= al::kLookCount) return false;
    return g_owned[slot][look / 64].load() >> (look % 64) & 1;
}

bool AnyLook() { return g_any.load(); }

bool Inspect(int slot, SlotState& out) {
    out = SlotState{};
    if (!g_ready || slot < 0 || slot >= al::kSlotCount) return false;
    void* player = Player();
    if (!player) return false;
    bool found = false;
    ForEachArmor(player, [&](void* item, void* desc, int s) {
        if (s != slot || !At<uint8_t>(item, kItemEquipped) || found) return;
        found = true;
        out.item = item;
        out.desc = desc;
        out.visual = At<void*>(item, kItemVisual);
        out.modifiers = At<void*>(item, kItemModifiers);
        out.modifierCount = At<int>(item, kItemModifiers + 8);
        out.loadState = At<int>(item, kItemLoadState);
        out.mergeState = At<int>(item, kItemMergeState);
        out.ownVisual = At<uint64_t>(desc, kDescVisual);
        Record* r = FindRec(item);
        out.shownVisual = r && r->desc == desc && r->shown ? r->shown : out.ownVisual;
        out.pending = r && r->pending;
        out.showState = At<int>(item, kItemShowState);
        if (al::IsWeaponSlot(s)) CountPlaced(item, desc, out.stowNodes, out.stowNodesPlaced);
        out.ownLook = al::LookByVisual(s, out.ownVisual);
        out.shownLook = al::LookByVisual(s, out.shownVisual);
    });
    if (found) ItemName(out.item, out.name, sizeof out.name);
    return found;
}

void* AssetFor(void* item, uint64_t visualHash) {
    if (!g_ready || !item) return nullptr;
    void* desc = nullptr;
    int slot = -1;
    __try {
        desc = At<void*>(item, kItemDescCache);
        slot = desc ? al::SlotOfContainer(At<uint64_t>(desc, kDescContainer)) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
    if (slot < 0) return nullptr;
    if (visualHash == At<uint64_t>(desc, kDescVisual))
        return LookupAsset(item, static_cast<char*>(desc) + kDescVisual);
    int look = al::LookByVisual(slot, visualHash);
    uint64_t* n = NameObj(look, slot);
    return n ? LookupAsset(item, n) : nullptr;
}

void Install() {
    Reload();
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    uintptr_t create = memory::Resolve(patches::kItemCreateVisual);
    uintptr_t request = memory::Resolve(patches::kItemLoadRequest);
    uintptr_t find = memory::Resolve(patches::kInventoryFind);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_localize = reinterpret_cast<Localize_t>(memory::Resolve(patches::kLocalize));
    if (create) {
        g_getDesc = reinterpret_cast<GetDesc_t>(call(create + patches::kCreateVisualGetDescCall));
        g_visualMgr = reinterpret_cast<VisualMgr_t>(call(create + patches::kCreateVisualMgrCall));
        uintptr_t byName = call(create + patches::kCreateVisualByNameCall);
        g_assetLookup = reinterpret_cast<AssetLookup_t>(call(byName ? byName + patches::kVisualByNameLookupCall : 0));
    }
    if (uintptr_t show = memory::Resolve(patches::kItemSetShowState)) {
        g_setShowState = reinterpret_cast<SetShowState_t>(show);
        g_findNode = reinterpret_cast<FindNode_t>(call(show + patches::kSetShowStateFindNodeCall));
    }
    if (!g_setShowState)
        logger::Write("Appearance: setShowState not found; a re-loaded weapon may not be put back in hand / on the back");
    if (find) {
        g_getInventory = reinterpret_cast<HandleOut_t>(call(find + 7));
        g_nameCtor = reinterpret_cast<NameCtor_t>(call(find + 0x4A));
        g_nameDtor = reinterpret_cast<NameDtor_t>(call(find + 0xB9));
    }
    // Name -> C string: itemhelp's (it hooks the item list builder kItemListEntry was found in, so that pattern no
    // longer matches here). Only used for log and menu text; without it names show as "?".
    g_cstr = &itemhelp::NameString;
    struct Need {
        const char* what;
        bool ok;
    } const need[] = {
        {"createVisual (appearance.createVisual)", create != 0},
        {"stream request builder (appearance.loadRequest)", request != 0},
        {"getDesc (call in createVisual)", g_getDesc != nullptr},
        {"visual manager (call in createVisual)", g_visualMgr != nullptr},
        {"asset lookup (call in createVisualByName)", g_assetLookup != nullptr},
        {"getPlayer (cheats.getPlayer)", g_getPlayer != nullptr},
        {"getInventory (cheats.inventoryFind +7)", g_getInventory != nullptr},
        {"Name constructor (cheats.inventoryFind +0x4A)", g_nameCtor != nullptr},
        {"Name destructor (cheats.inventoryFind +0xB9)", g_nameDtor != nullptr},
    };
    std::string missing;
    for (auto& n : need)
        if (!n.ok) missing += std::string(missing.empty() ? "" : ", ") + n.what;
    if (!missing.empty()) {
        logger::Info("Appearance: not found: {}; armor appearance override NOT available", missing);
        return;
    }
    g_createVisual = create;
    g_createHook = safetyhook::create_inline(reinterpret_cast<void*>(create), reinterpret_cast<void*>(&CreateVisualDetour));
    if (g_createHook)
        g_requestHook =
            safetyhook::create_inline(reinterpret_cast<void*>(request), reinterpret_cast<void*>(&RequestDetour));
    if (!g_createHook || !g_requestHook) {
        g_createHook = {};
        g_requestHook = {};
        logger::Write("Appearance: hooks failed, armor appearance override NOT available");
        return;
    }
    g_ready = true;
    framelimiter::AddTickListener(OnTick);
    int weapons = 0;
    for (auto& l : al::kLooks) weapons += l.family != al::kAnyFamily;
    logger::Info("Appearance: installed ({} armor and {} weapon looks)", al::kLookCount - weapons, weapons);
}
}  // namespace fixes::appearance
