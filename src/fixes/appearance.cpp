// Armor and weapon appearance override ("transmog"). Per slot (shoulders, chest, gloves, boots, primary weapon,
// secondary weapon) Death can show the look of another armor family or weapon while the equipped piece stays equipped:
// its stats, name, level and modifiers are the real item's, only the mesh on Death changes. [Appearance] Shoulders /
// Chest / Gloves / Boots / Primary / Secondary in DS2Fix.ini (a look label from appearancelist.h, or Default), menu:
// General tab, Appearance section. By default the menu offers only looks of items the player holds (equipped or in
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
//     the new visual. A look that didn't take (asset not found) is tried
//     a few times (lookretrylogic.h), then not again until the setting changes.
//   - The inventory's 3D Death (a PaperDoll, see patches::kPaperDollSetup) draws Death's own visual in its own scene,
//     filled once when it opens: a piece merged / attached afterwards (new mesh sub-visuals) stays in the world scene
//     and is missing from the preview (the body was gone after a Chest pick in the catalog). The game refreshes the doll
//     after the items it equips itself have loaded (removeVisual + addVisual); DS2Fix does the same after each re-load
//     it finished, for every live doll that shows Death's visual (the dolls are tracked by hooks on their setup and
//     destructor).
//   - Photo mode's "hide Death" (SetDeathHidden) uses the same parts: each mesh sub-visual of Death's visual (also
//     further down, under sub-visuals that are no mesh themselves) and of the visuals of every item of his inventory
//     (equipped weapons, gear: Redemption's pistols in their holsters were left drawn while only the weapon slots were
//     looked at) is taken out of its scene with Scene::remove (the call inside removeVisual) and later put back into
//     that scene with Scene::add (the call inside addVisual). Split by Soul Splitter, Death has three bodies (two souls
//     and his own, turned to stone); the one in control is the player, the other two come from the split's
//     DeathSplitter (effecthidelogic.h deathbodies), and each is hidden the same way (only the one in control was).
//     The effects played on those visuals (gear hand effects, weapon trails, item ambient effects) are not mesh parts:
//     each visual keeps them in its effect set, and their render proxies get the not-drawn byte the game's own fade
//     sets (see "the effects played on Death").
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
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "buildcheck.h"
#include "inlinehook.h"

#include "appearancelist.h"
#include "config.h"
#include "effecthidelogic.h"
#include "fixes/framelimiter.h"
#include "fixes/itemhelp.h"
#include "gearlist.h"
#include "headpiecelogic.h"
#include "lookretrylogic.h"
#include "log.h"
#include "scriptvm.h"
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
constexpr int kPlayerShared = 0xE18;   // Player: the player data Death and his Soul Splitter bodies share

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
using ViewVisual_t = void(__fastcall*)(void* view, void* visual);
using IsA_t = bool(__fastcall*)(void* cls, void* other);

SafetyHookInline g_createHook, g_requestHook, g_dollSetupHook, g_dollDtorHook;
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

// ---- inventory preview (PaperDoll; game thread)
constexpr int kDollVisual = 0x1F0;     // PaperDoll: the visual it shows
constexpr int kDollScene = 0x78;       // PaperDoll (view): its scene
constexpr int kVisualSubs = 0x28;      // Visual: sub-visuals (count +0x30)
constexpr int kSubRenderObject = 0xA0; // mesh sub-visual: its render object; the object's scene at +0x78
constexpr int kRenderScene = 0x78;
ViewVisual_t g_viewAdd = nullptr, g_viewRemove = nullptr;
void** g_meshClasses[3] = {};  // globals holding the StaticMeshVisual / SkinMeshVisual / ClothVisual class objects
void* g_dolls[4] = {};
void HeadTick();  // hide head piece (below): also right after the inventory preview took Death's parts
bool HiddenHeadPiece(void* sub);  // a head piece DS2Fix keeps out of the scene (not counted as missing)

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
    lookretry::Tries tries;  // re-loads for `attempted`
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

// Soul Splitter: the other soul is an object of its own with its own items, and the player data pointer (+0xE18) is
// the one Death shares with both souls (copied onto each at its spawn). Its pieces get the look too: before, only the
// player's did, and the soul not in control showed no hands with a gloves look set. SEH: the caller's.
bool SameDeath(void* owner, void* player) {
    if (!owner || !player || !memory::LooksLikeObject(owner)) return false;
    void* data = At<void*>(player, kPlayerShared);
    return data && At<void*>(owner, kPlayerShared) == data;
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
    void* owner = nullptr;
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
        // After a trip to another area Death's worn pieces load before their container has its owner: only he wears any.
        d.owner = owner;
        d.mine = !player || owner == player || (d.equipped && !owner) || SameDeath(owner, player);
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
        if (armor && !had && d.equipped && !d.mine && g_want[d.slot].load(std::memory_order_relaxed) >= 0) {
            static int logs = 0;
            if (logs < 40 && ++logs)
                logger::Info("Appearance: {}: {} made with its own look: its owner {} isn't known as Death", al::kSlots[d.slot].label,
                             VisualName(reinterpret_cast<uint64_t*>(static_cast<char*>(d.desc) + kDescVisual)), d.owner);
        }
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

void* ActorVisual(void* actor) {
    __try {
        return actor ? VFunc<VCall_t>(actor, kSlotVisual)(actor) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// The visual of the item's owner (Death's), or nullptr.
void* OwnerVisual(void* item) {
    __try {
        void* container = At<void*>(item, kItemContainer);
        return ActorVisual(container ? At<void*>(container, kContainerOwner) : nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool IsMeshVisual(void* sub) {  // a StaticMeshVisual, SkinMeshVisual or ClothVisual (what addVisual moves)
    void* cls = VFunc<VCall_t>(sub, 8)(sub);
    if (!cls) return false;
    for (void** g : g_meshClasses)
        if (g && *g && VFunc<IsA_t>(cls, 0x20)(cls, *g)) return true;
    return false;
}

// Mesh sub-visuals of `visual`, and how many of them are in `scene` (SEH).
bool CountInScene(void* visual, void* scene, int& parts, int& inScene) {
    parts = inScene = 0;
    __try {
        int n = At<int>(visual, kVisualSubs + 8);
        void** subs = n > 0 ? At<void**>(visual, kVisualSubs) : nullptr;
        for (int i = 0; i < n && i < 256 && subs; ++i) {
            void* sub = subs[i];
            if (!sub || !IsMeshVisual(sub) || HiddenHeadPiece(sub)) continue;
            ++parts;
            if (At<void*>(static_cast<char*>(sub) + kSubRenderObject, kRenderScene) == scene) ++inScene;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The live doll showing `visual` (nullptr: none).
void* DollFor(void* visual) {
    if (!visual) return nullptr;
    for (void* d : g_dolls) {
        __try {
            if (d && At<void*>(d, kDollVisual) == visual) return d;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    return nullptr;
}

bool RefreshDollRaw(void* doll, void* visual) {
    __try {
        g_viewRemove(doll, visual);
        g_viewAdd(doll, visual);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// After a re-load: the inventory preview (if open) takes Death's new mesh sub-visuals into its scene, the way the
// game's CharacterMenu does after its own equips.
void RefreshPreview(void* item, int slot) {
    if (!g_viewAdd || !g_viewRemove) return;
    void* visual = OwnerVisual(item);
    void* doll = DollFor(visual);
    if (!doll) return;
    int before = 0, parts = 0, in = 0;
    void* scene = At<void*>(doll, kDollScene);
    CountInScene(visual, scene, parts, before);
    bool ok = RefreshDollRaw(doll, visual);
    HeadTick();
    CountInScene(visual, At<void*>(doll, kDollScene), parts, in);
    logger::Info("Appearance: {}: inventory preview {} ({} of {} mesh parts of Death in it, {} before)",
                 al::kSlots[slot].label, ok ? "updated" : "update FAILED (exception)", in, parts, before);
}

// ---- photo mode: Death's mesh parts out of their scene (game thread)
using SceneAdd_t = void(__fastcall*)(void* scene, void* renderObject, bool);
using SceneRemove_t = void(__fastcall*)(void* scene, void* renderObject);
SceneAdd_t g_sceneAdd = nullptr;
SceneRemove_t g_sceneRemove = nullptr;
// Kinds of parts: 0 Death's visual (with what is attached to it as a sub-visual), 1 an equipped weapon, 2 the pickup
// gun in his hands, 3 his other items (gear such as Redemption's pistols, anything else of his inventory with a visual
// in a scene), 4 objects hanging on his bodies (the world's attachment manager: Soul Splitter's reaper figure).
constexpr int kKinds = 5;
static_assert(sizeof(HideState::partsOf) / sizeof(int) == deathbodies::kMax, "HideState's per-body arrays");
constexpr int kSharedSplitter = 0x18;  // player data: the DeathSplitter (nullptr until Soul Splitter was used)
constexpr int kSharedSplit = 0x11;     // player data: set while split
struct OutPart {
    void* sub = nullptr;    // the mesh sub-visual (a reference held while it is out)
    void* scene = nullptr;  // the scene it was taken out of
    int kind = 0;
    int body = 0;           // index in the bodies of the hide (0 = the body in control)
};
constexpr int kMaxOut = 512;
OutPart g_out[kMaxOut];      // out of their scene now
int g_outCount = 0;
OutPart g_back[kMaxOut];     // put back by the last restore (no references held; read under SEH)
int g_backCount = 0;
std::atomic<int> g_outBody{0}, g_outWeapons{0}, g_outGun{0}, g_outItems{0}, g_outAttached{0}, g_lastBack{0},
    g_lastGone{0};
std::atomic<unsigned> g_retaken{0};
// Death's bodies (deathbodies::Collect), as of the last hide; game thread.
void* g_bodies[deathbodies::kMax] = {};
int g_bodyRole[deathbodies::kMax] = {};
int g_bodyCount = 0;
int g_bodyParts[deathbodies::kMax] = {};
bool g_split = false;
int g_itemsHidden = 0;  // inventory items of his whose visual had parts taken out (kinds 1 and 3)
unsigned g_walkFaultsLogged = 0;  // guarded faults of the mesh walk already logged
int g_walkLogs = 0;               // fault log lines written (at most 10 per session)
bool g_walkLoggedThisHide = false;
unsigned g_walkFaultsHide = 0;    // g_walkFault.count when the current hide started
bool g_attachLoggedThisHide = false;
bool g_hiding = false;            // between the first SetDeathHidden(true) of a hide and the put-back

void* RenderObject(void* sub) { return static_cast<char*>(sub) + kSubRenderObject; }

// Takes one mesh sub-visual out of the scene it is in (already out / in no scene: nothing). SEH by the caller.
bool TakeOut(void* sub, int kind, int body) {
    for (int i = 0; i < g_outCount; ++i) {
        if (g_out[i].sub != sub) continue;
        if (void* s = At<void*>(RenderObject(sub), kRenderScene)) {  // the game put it back: out again
            g_sceneRemove(s, RenderObject(sub));
            g_retaken.fetch_add(1);
        }
        return false;
    }
    void* scene = At<void*>(RenderObject(sub), kRenderScene);
    if (!scene || g_outCount >= kMaxOut) return false;
    _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(sub) + 8));
    g_sceneRemove(scene, RenderObject(sub));
    g_out[g_outCount++] = {sub, scene, kind, body};
    return true;
}

// The mesh parts under a visual (meshwalk, effecthidelogic.h): its mesh sub-visuals, and those under sub-visuals that
// are no mesh themselves (a visual holding two pistol meshes). A mesh visual is taken as a whole, never looked into.
// Every visual is looked at under its own guard, so a fault (counted and logged) loses only that branch; a fault in
// the first part's branch used to stop the whole walk. Returns the parts newly taken out.
struct WalkFault {
    unsigned count = 0;     // guarded faults since startup
    uintptr_t at = 0, read = 0;
    unsigned code = 0;
    int depth = 0, kind = 0;
};
WalkFault g_walkFault;

int WalkFilter(EXCEPTION_POINTERS* e, int depth, int kind) {
    ++g_walkFault.count;
    g_walkFault.code = e->ExceptionRecord->ExceptionCode;
    g_walkFault.at = reinterpret_cast<uintptr_t>(e->ExceptionRecord->ExceptionAddress);
    g_walkFault.read = e->ExceptionRecord->NumberParameters >= 2 ? e->ExceptionRecord->ExceptionInformation[1] : 0;
    g_walkFault.depth = depth;
    g_walkFault.kind = kind;
    return EXCEPTION_EXECUTE_HANDLER;
}

int TakeOutNode(void* v, int kind, int body, int depth);

// The entries of `visual`'s sub-visual list (the visual at `depth`). SEH by the caller.
int TakeOutSubs(void* visual, int kind, int body, int depth) {
    int n = meshwalk::ListCount(At<int>(visual, kVisualSubs + 8), depth);
    void** subs = n > 0 ? At<void**>(visual, kVisualSubs) : nullptr;
    int taken = 0;
    for (int i = 0; i < n && subs; ++i)
        if (subs[i] && subs[i] != visual) taken += TakeOutNode(subs[i], kind, body, depth + 1);
    return taken;
}

// One visual at `depth`, under its own guard.
int TakeOutNode(void* v, int kind, int body, int depth) {
    __try {
        bool looks = depth < 2 || memory::LooksLikeObject(v);
        switch (meshwalk::Decide(looks && IsMeshVisual(v), looks, depth)) {
            case meshwalk::Step::Take: return TakeOut(v, kind, body) ? 1 : 0;
            case meshwalk::Step::Descend: return TakeOutSubs(v, kind, body, depth);
            default: return 0;
        }
    } __except (WalkFilter(GetExceptionInformation(), depth, kind)) {
        return 0;
    }
}

// `self`: the visual itself may be a part (an item's visual: a mesh is taken, anything else looked into); not for a
// body's visual, whose meshes are its sub-visuals.
int TakeOutVisual(void* visual, int kind, int body, bool self) {
    if (self) return TakeOutNode(visual, kind, body, 0);
    __try {
        return TakeOutSubs(visual, kind, body, 0);
    } __except (WalkFilter(GetExceptionInformation(), 0, kind)) {
        return 0;
    }
}

// Every item of an actor's inventory (all containers, not only armor and weapons), with its armor slot (-1: none, or
// not an equippable item). SEH.
template <class Fn>
bool ForEachItem(void* actor, Fn&& fn) {
    void* inv = nullptr;
    __try {
        g_getInventory(actor, &inv);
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
                if (!item) continue;
                int slot = -1;
                void* desc = IsEquippable(item) ? At<void*>(item, kItemDescCache) : nullptr;
                if (desc) slot = al::SlotOfContainer(At<uint64_t>(desc, kDescContainer));
                fn(item, slot);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    Release(inv);
    return ok;
}

// The visual of an inventory item (a WorldObject's), nullptr if none or unreadable.
void* ItemVisual(void* item) {
    __try {
        return item ? At<void*>(item, kItemVisual) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Death's bodies right now: the body in control and, while Soul Splitter has him split, the other soul and his stone
// body (deathbodies, effecthidelogic.h). Pointers read out of the splitter are checked to look like objects. SEH.
int FindBodies(void* player, void* (&out)[deathbodies::kMax], int (&role)[deathbodies::kMax], bool& split) {
    void* slots[4] = {};
    split = false;
    __try {
        void* data = player ? At<void*>(player, kPlayerShared) : nullptr;
        void* splitter = data ? At<void*>(data, kSharedSplitter) : nullptr;
        split = splitter && At<uint8_t>(data, kSharedSplit) != 0 && memory::LooksLikeObject(splitter);
        for (int i = 0; split && i < 4; ++i) {
            void* b = At<void*>(splitter, deathbodies::kSlotOffsets[i]);
            slots[i] = memory::LooksLikeObject(b) ? b : nullptr;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        split = false;
    }
    return deathbodies::Collect(player, split, slots, out, role);
}

// ---- photo mode: objects hanging on Death's bodies (attachwalk, effecthidelogic.h; game thread)
// The world's attachment manager (patches::kAttachToObject): a component of the world's component map, with a map of
// attached objects (child -> the object it hangs on). Both are MSVC std::maps, read here without calling anything.
constexpr int kObjWorld = 0x58;          // WorldObject: World*
constexpr int kWorldComponents = 0x170;  // World: component map (head node at +0)
constexpr int kAttachMap = 0x10;         // attachment manager: its map of attached objects (head node at +0)
constexpr int kAttachParent = 0x30;      // attached object's node: the object it hangs on
constexpr int kMaxPairs = 1024;
const uint64_t* g_attachType = nullptr;  // the attachment manager's type key (nullptr: pattern not found)
void* g_pairs[kMaxPairs][2];             // child, parent (game thread scratch)
int g_pairCount = 0;
void* g_attached[attachwalk::kMaxOut] = {};
int g_attachedCount = 0;

// The value under `key` in the std::map at `map` (stdmap, effecthidelogic.h). SEH by the caller.
void* MapFind(void* map, uint64_t key) {
    const void* node = stdmap::Find(map, key);
    return node ? stdmap::Read<void*>(node, stdmap::kValue) : nullptr;
}

// Every node of the attachment map at `map` (in order): {child, parent}. SEH by the caller.
int ReadPairs(void* map) {
    int n = 0;
    stdmap::ForEach(map, kMaxPairs, [&n](const void* node) {
        g_pairs[n][0] = stdmap::Read<void*>(node, stdmap::kKey);
        g_pairs[n][1] = stdmap::Read<void*>(node, kAttachParent);
        ++n;
    });
    return n;
}

// Why the last FindAttached found nothing (for the log).
enum class AttachWhy { Ok, NoPattern, NoWorld, NoManager, Fault, Off };
AttachWhy g_attachWhy = AttachWhy::Ok;
bool g_attachOff = false;  // a fault while reading the maps: not read again this session (never a fault per frame)

// What hangs on the bodies (and, split, what they hang on) right now, into g_attached. false: the manager wasn't found.
bool FindAttached(void* const* bodies, int nb, bool split) {
    g_attachedCount = 0;
    g_pairCount = 0;
    if (nb <= 0) return false;
    if (!g_attachType || g_attachOff) {
        g_attachWhy = g_attachOff ? AttachWhy::Off : AttachWhy::NoPattern;
        return false;
    }
    __try {
        void* world = At<void*>(bodies[0], kObjWorld);
        if (!memory::LooksLikeObject(world)) {
            g_attachWhy = AttachWhy::NoWorld;
            return false;
        }
        void* mgr = MapFind(static_cast<char*>(world) + kWorldComponents, *g_attachType);
        if (!memory::LooksLikeObject(mgr)) {
            g_attachWhy = AttachWhy::NoManager;
            return false;
        }
        g_pairCount = ReadPairs(static_cast<char*>(mgr) + kAttachMap);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_pairCount = 0;
        g_attachOff = true;
        g_attachWhy = AttachWhy::Fault;
        return false;
    }
    g_attachWhy = AttachWhy::Ok;
    g_attachedCount = attachwalk::Collect<void*>(&g_pairs[0][0], g_pairCount, bodies, nb, split, g_attached);
    return true;
}

// Split: every object of Soul Splitter's own in the attachment map (script class gear_splitter/..., not one of the
// bodies), whatever it hangs on or what hangs on it: the reaper figure (gear_splitter/splitterfocusactor) is hidden
// even when it hangs on none of the bodies. Found once per hide (class names are not read every frame); a reference
// is held on each until the hide ends.
constexpr int kMaxSplitObjs = 8;
void* g_splitObjs[kMaxSplitObjs] = {};
int g_splitObjCount = 0;

void DropSplitterObjects() {
    for (int i = 0; i < g_splitObjCount; ++i) Release(g_splitObjs[i]);
    g_splitObjCount = 0;
}

void ScanSplitterObjects(void* const* bodies, int nb) {
    DropSplitterObjects();
    for (int k = 0; k < g_pairCount * 2 && g_splitObjCount < kMaxSplitObjs; ++k) {
        void* obj = g_pairs[k / 2][k % 2];
        if (!obj || attachwalk::In<void*>(bodies, nb, obj) || attachwalk::In<void*>(g_splitObjs, g_splitObjCount, obj))
            continue;
        if (itemhelp::ItemClassName(obj).rfind("gear_splitter/", 0) != 0) continue;
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(obj) + 8));
        g_splitObjs[g_splitObjCount++] = obj;
    }
}

// The visual of an object hanging on Death (a WorldObject's, +0xE8), nullptr if none or not an object.
void* AttachedVisual(void* obj) {
    void* v = nullptr;
    __try {
        v = obj ? At<void*>(obj, kItemVisual) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        v = nullptr;
    }
    return memory::LooksLikeObject(v) ? v : nullptr;
}

void PutBackAll() {
    int back = 0, gone = 0;
    for (int i = 0; i < g_outCount; ++i) {
        OutPart& p = g_out[i];
        __try {
            // Our reference the last one: the game dropped the part meanwhile, it is not put back.
            if (At<long>(p.sub, 8) <= 1) {
                ++gone;
            } else {
                if (!At<void*>(RenderObject(p.sub), kRenderScene)) g_sceneAdd(p.scene, RenderObject(p.sub), true);
                ++back;
            }
            Release(p.sub);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ++gone;
        }
        g_back[i] = p;
    }
    g_backCount = g_outCount;
    g_outCount = 0;
    g_outBody = g_outWeapons = g_outGun = g_outItems = g_outAttached = 0;
    g_lastBack = back;
    g_lastGone = gone;
}

// How many of `parts` are in the scene they belong to / in any scene (SEH reads).
void CountScenes(const OutPart* parts, int n, int& inOwn, int& inAny) {
    inOwn = inAny = 0;
    for (int i = 0; i < n; ++i) {
        // A part the game has freed meanwhile (a level load since it was put back) is skipped, not read.
        if (!memory::LooksLikeObject(parts[i].sub)) continue;
        __try {
            void* s = At<void*>(RenderObject(parts[i].sub), kRenderScene);
            inAny += s != nullptr;
            inOwn += s == parts[i].scene;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
}

// The pickup gun's visual (a WorldObject: its visual at the same place as an item's), nullptr if unreadable.
void* GunVisual(void* gun) {
    __try {
        return gun ? At<void*>(gun, kItemVisual) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// ---- photo mode: the effects played on Death (game thread)
// Every effect played on a visual (Deathgrip's and Voidwalker's hand effects, weapon trails and glows, item ambient
// effects, script effects) is in the visual's effect set (patches::kVisualEffectsGet / kVisualEffectsHide): weak
// handles to its particle systems, each with a render proxy whose byte +0x120 keeps it from being drawn (what the
// game's own fade of an actor sets). Death's mesh parts going out of the scene doesn't touch them: they are drawn on
// their own at his nodes.
constexpr int kVisualEffectSet = 0x80;  // Visual: effect set (nullptr until an effect was played on it)
constexpr int kSetHandles = 0x20;       // effect set: weak handles {block, serial}, 16 bytes each, count at +0x28
constexpr int kEffectProxy = 0x140;     // effect (particle system): its render proxy
constexpr int kProxyHidden = 0x120;     // render proxy: not drawn while set
bool g_fxReady = false;                 // both patterns found (the offsets above are the game's)
struct OutFx {
    void* proxy = nullptr;  // a proxy whose byte DS2Fix set (no reference: only ever matched against live effects)
    int kind = 0;           // 0 Death, 1 an equipped weapon, 2 the pickup gun in his hands
};
constexpr int kMaxFx = 256;
OutFx g_fx[kMaxFx];
int g_fxCount = 0;
void* g_fxGun = nullptr;  // the held gun of the last hide (read back through GunVisual, under SEH)
std::atomic<int> g_fxOut{0}, g_fxBack{0}, g_fxGone{0};
std::atomic<unsigned> g_fxRetaken{0};

int FindFx(void* proxy) {
    for (int i = 0; i < g_fxCount; ++i)
        if (g_fx[i].proxy == proxy) return i;
    return -1;
}

// Calls fn(proxy) for every live effect of `visual` with a render proxy (SEH).
template <class Fn>
void ForEachEffect(void* visual, Fn&& fn) {
    __try {
        void* set = visual ? At<void*>(visual, kVisualEffectSet) : nullptr;
        if (!set) return;
        int n = At<int>(set, kSetHandles + 8);
        auto* h = n > 0 ? At<char*>(set, kSetHandles) : nullptr;
        for (int i = 0; i < n && i < 512 && h; ++i, h += 16) {
            void* block = At<void*>(h, 0);
            if (!block || !effecthide::HandleLive(At<uint32_t>(block, 8), At<uint32_t>(h, 8))) continue;
            void* effect = At<void*>(block, 0);
            if (void* proxy = effect ? At<void*>(effect, kEffectProxy) : nullptr) fn(proxy);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void HideEffects(void* visual, int kind) {
    ForEachEffect(visual, [kind](void* proxy) {
        auto* hidden = static_cast<uint8_t*>(proxy) + kProxyHidden;
        switch (effecthide::Decide(FindFx(proxy) >= 0, *hidden != 0)) {
            case effecthide::OnHide::Take:
                if (g_fxCount >= kMaxFx) return;
                *hidden = 1;
                g_fx[g_fxCount++] = {proxy, kind};
                return;
            case effecthide::OnHide::Retake:
                *hidden = 1;
                g_fxRetaken.fetch_add(1);
                return;
            default: return;
        }
    });
}

// The visuals whose effects are Death's: those of each of his bodies (FindBodies; kind 0), of every item of their
// inventories with a visual and of the objects hanging on them (weapons, gear, the rest; 1) and of the held pickup gun
// (2).
template <class Fn>
void ForEachDeathVisual(void* player, void* heldGun, Fn&& fn) {
    void* bodies[deathbodies::kMax];
    int role[deathbodies::kMax];
    bool split = false;
    int n = FindBodies(player, bodies, role, split);
    for (int b = 0; b < n; ++b) {
        if (void* v = ActorVisual(bodies[b])) fn(v, 0);
        ForEachItem(bodies[b], [&](void* item, int) {
            if (void* iv = ItemVisual(item)) fn(iv, 1);
        });
    }
    FindAttached(bodies, n, split);
    for (int i = 0; i < g_attachedCount; ++i)
        if (void* av = AttachedVisual(g_attached[i])) fn(av, 1);
    for (int i = 0; i < g_splitObjCount; ++i)
        if (void* sv = AttachedVisual(g_splitObjs[i])) fn(sv, 1);
    if (void* gv = GunVisual(heldGun)) fn(gv, 2);
}

// Clears the byte of every effect DS2Fix hid that is still live; the rest the game dropped meanwhile.
void PutBackEffects(void* heldGun) {
    int back = 0;
    if (void* player = g_fxCount ? Player() : nullptr) {
        ForEachDeathVisual(player, heldGun, [&](void* visual, int) {
            ForEachEffect(visual, [&](void* proxy) {
                auto* hidden = static_cast<uint8_t*>(proxy) + kProxyHidden;
                int i = FindFx(proxy);
                if (i < 0 || !effecthide::Restore(true, *hidden != 0)) return;
                *hidden = 0;
                g_fx[i].proxy = nullptr;  // once only (a proxy listed in two sets)
                ++back;
            });
        });
    }
    g_fxBack = back;
    g_fxGone = g_fxCount - back;
    g_fxCount = 0;
    g_fxOut = 0;
}

// DS2Fix's hidden effects that are drawn now (byte cleared), read back.
int EffectsDrawn(void* heldGun) {
    int drawn = 0;
    if (void* player = g_fxCount ? Player() : nullptr)
        ForEachDeathVisual(player, heldGun, [&](void* visual, int) {
            ForEachEffect(visual, [&](void* proxy) {
                if (FindFx(proxy) >= 0 && !At<uint8_t>(proxy, kProxyHidden)) ++drawn;
            });
        });
    return drawn;
}

void __fastcall DollSetupDetour(void* doll, void* visual, void* desc) {
    g_dollSetupHook.call<void>(doll, visual, desc);
    HeadTick();  // the doll took Death's parts into its scene: the head piece out again before it is drawn
    for (void* d : g_dolls)
        if (d == doll) return;
    for (void*& d : g_dolls)
        if (!d) {
            d = doll;
            return;
        }
}

void* __fastcall DollDtorDetour(void* doll) {
    for (void*& d : g_dolls)
        if (d == doll) d = nullptr;
    return g_dollDtorHook.call<void*>(doll);
}

// Whose inventory the scan walks (game thread): "" the body in control, else a deathbodies role name (logged).
const char* g_scanBody = "";
bool g_scanMarkOnly = false;  // Death's stone body: keep its records, never load its pieces again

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
                lookretry::Done(r->tries, false, now);
                logger::Info("Appearance: {}: the piece's visual is still streaming after 30 s", al::kSlots[slot].label);
            }
            return;
        }
        if (state == 2 && vis) {
            r->pending = false;
            lookretry::Done(r->tries, r->shown == r->attempted, now);
            RefreshShow(item, slot);
            RefreshPreview(item, slot);
            int look = al::LookByVisual(slot, r->shown);
            logger::Info("Appearance: {}: re-loaded, shows {} (merge state {})", al::kSlots[slot].label,
                         r->shown == own ? "its own look" : LookLabel(look), At<int>(item, kItemMergeState));
        } else if (now - r->pendingSince > 30) {
            r->pending = false;
            lookretry::Done(r->tries, false, now);
        } else {
            return;
        }
    }
    uint64_t shown = r ? r->shown : own;
    if (!shown) shown = own;
    if (shown == want || g_scanMarkOnly) return;
    if (state != 2 || !vis) return;  // not loaded: the hooks pick the look when it loads
    bool again = r && r->attempted == want && r->generation == gen;
    if (again && !lookretry::May(r->tries, now)) return;  // tried; it didn't take
    r = GetRec(item);
    if (!r) return;
    if (!again) r->tries = {};
    lookretry::Start(r->tries, now);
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
    logger::Info("Appearance: {}: '{}' {} -> {}: re-loading the piece's visual{}{}", al::kSlots[slot].label, name,
                 shown == own ? "own look" : LookLabel(from), want == own ? "own look" : LookLabel(to),
                 *g_scanBody ? " on " : "", g_scanBody);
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

int FindBodies(void* player, void* (&out)[deathbodies::kMax], int (&role)[deathbodies::kMax], bool& split);

void ScanOtherBodies(void* player, double now, unsigned gen) {
    void* bodies[deathbodies::kMax] = {};
    int role[deathbodies::kMax] = {};
    bool split = false;
    int n = FindBodies(player, bodies, role, split);
    static int logs = 0;
    for (int i = 1; i < n; ++i) {
        uint64_t owned[al::kSlotCount][kOwnedWords] = {};
        void* equipped[al::kSlotCount] = {};
        void* equippedDesc[al::kSlotCount] = {};
        g_scanBody = deathbodies::RoleName(role[i]);
        g_scanMarkOnly = role[i] == deathbodies::kDeath;
        bool ok = ScanGuarded(bodies[i], now, gen, owned, equipped, equippedDesc);
        g_scanBody = "";
        g_scanMarkOnly = false;
        if (!ok && logs < 3) {
            ++logs;
            logger::Info("Appearance: exception while reading the inventory of {}", deathbodies::RoleName(role[i]));
        }
    }
}

// ---- Hide head piece ([Appearance] HideHeadPiece; game thread)
// The part a shoulder piece puts on Death's head (headpiecelogic.h: merge slot Shoulder, attached to Bone_Head; the
// Abyssal horns) is taken out of the scene it is drawn in (Scene::remove, as photo mode's hide), the rest of the piece
// stays. Every frame for each of Death's bodies (split: both souls and his stone body): a part the game puts back
// (the inventory's 3D Death takes his parts into its own scene and gives them back when it closes) or a new one (a
// re-load, a look change, a map load, a new player after death) is taken out again. With the setting off, the parts
// DS2Fix took out go back into the scene the rest of that body is drawn in (not while photo mode hides Death).
// Only pointers are kept (no references): a recorded part is touched only when it is found in a body's list again.
constexpr int kSubSlot = 0x10;         // merged mesh part: the piece's merge slot (Name)
constexpr int kSubAttachNode = 0x148;  // the node it is attached to (Name; static, skin and cloth meshes)
constexpr int kSubMesh = 0x158;        // its mesh (Name; logs only)
std::atomic<bool> g_hideHead{false};
constexpr int kMaxHeadOut = 32;
void* g_headOut[kMaxHeadOut] = {};  // parts DS2Fix took out (and hasn't put back)
int g_headOutCount = 0;
std::atomic<unsigned> g_headTaken{0}, g_headRetaken{0}, g_headPutBack{0}, g_headFaults{0};
double g_headLogAt = -10;
int g_headLogs = 0;
bool g_headUnavailableLogged = false;

struct NameClass {
    uint64_t hash = 0;
    bool shoulder = false, head = false;
};
NameClass g_nameClass[64] = {};
int g_nameClassCount = 0;

const char* NameText(uint64_t hash) {
    __try {
        return g_cstr && hash ? g_cstr(&hash) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const NameClass& ClassOf(uint64_t hash) {
    for (int i = 0; i < g_nameClassCount; ++i)
        if (g_nameClass[i].hash == hash) return g_nameClass[i];
    const char* text = NameText(hash);
    NameClass c{hash, headpiece::IsShoulderSlot(hash, text), headpiece::IsHeadBone(hash, text)};
    if (g_nameClassCount < 64) return g_nameClass[g_nameClassCount++] = c;
    static NameClass last;
    return last = c;
}

struct PartKind {
    bool mesh = false, shoulder = false, head = false;
    void* scene = nullptr;
};
PartKind KindOf(void* sub) {  // SEH by the caller
    PartKind k;
    k.mesh = IsMeshVisual(sub);
    if (!k.mesh) return k;
    k.shoulder = ClassOf(At<uint64_t>(sub, kSubSlot)).shoulder;
    k.head = k.shoulder && ClassOf(At<uint64_t>(sub, kSubAttachNode)).head;
    k.scene = At<void*>(RenderObject(sub), kRenderScene);
    return k;
}

int FindHeadOut(void* sub) {
    for (int i = 0; i < g_headOutCount; ++i)
        if (g_headOut[i] == sub) return i;
    return -1;
}

struct HeadScan {
    int bodies = 0, parts = 0, drawn = 0, shoulder = 0, shoulderDrawn = 0, ours = 0;
    int taken = 0, retaken = 0, putBack = 0;
};

// One body's visual: counts its head pieces and, with `act`, takes them out / puts them back. `seen` marks the
// g_headOut entries found. SEH inside.
void HeadVisual(void* visual, bool act, bool hide, bool (&seen)[kMaxHeadOut], HeadScan& sc) {
    __try {
        int n = At<int>(visual, kVisualSubs + 8);
        void** subs = n > 0 ? At<void**>(visual, kVisualSubs) : nullptr;
        if (n > 256) n = 256;
        void* sibling = nullptr;  // the scene the rest of this body is drawn in
        for (int i = 0; i < n && subs; ++i) {
            void* sub = subs[i];
            if (!sub) continue;
            PartKind k = KindOf(sub);
            if (!k.mesh) continue;
            if (k.head) {
                ++sc.parts;
                sc.drawn += k.scene != nullptr;
            } else {
                if (k.shoulder) {
                    ++sc.shoulder;
                    sc.shoulderDrawn += k.scene != nullptr;
                }
                if (k.scene && !sibling) sibling = k.scene;
            }
        }
        for (int i = 0; i < n && subs; ++i) {
            void* sub = subs[i];
            if (!sub) continue;
            PartKind k = KindOf(sub);
            if (!k.head) continue;
            int at = FindHeadOut(sub);
            if (at >= 0) {
                seen[at] = true;
                ++sc.ours;
            }
            if (!act) continue;
            switch (headpiece::Decide(hide, k.scene != nullptr, at >= 0, sibling != nullptr, g_hiding)) {
                case headpiece::Act::TakeOut:
                    g_sceneRemove(k.scene, RenderObject(sub));
                    --sc.drawn;
                    if (at >= 0) {
                        ++sc.retaken;
                    } else if (g_headOutCount < kMaxHeadOut) {
                        seen[g_headOutCount] = true;
                        g_headOut[g_headOutCount++] = sub;
                        ++sc.taken;
                        ++sc.ours;
                    }
                    break;
                case headpiece::Act::PutBack:
                    g_sceneAdd(sibling, RenderObject(sub), true);
                    ++sc.drawn;
                    --sc.ours;
                    ++sc.putBack;
                    g_headOut[at] = g_headOut[--g_headOutCount];
                    seen[at] = seen[g_headOutCount];
                    seen[g_headOutCount] = false;
                    break;
                default:
                    break;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_headFaults.fetch_add(1);
    }
}

// Every body of Death's (deathbodies): `act` = take out / put back as the setting wants. Game thread.
HeadScan HeadPass(bool act) {
    HeadScan sc;
    void* player = Player();
    if (!player) return sc;
    void* bodies[deathbodies::kMax] = {};
    int role[deathbodies::kMax] = {};
    bool split = false;
    int nb = FindBodies(player, bodies, role, split);
    bool hide = g_hideHead.load();
    bool seen[kMaxHeadOut] = {};
    for (int b = 0; b < nb; ++b) {
        void* visual = ActorVisual(bodies[b]);
        if (!visual) continue;
        ++sc.bodies;
        HeadVisual(visual, act, hide, seen, sc);
    }
    // While hiding, the list is what is out now (a part gone with a rebuilt visual is dropped); with the setting off,
    // the parts not found stay listed (nothing to put back into yet).
    if (act && hide && sc.bodies)
        for (int i = g_headOutCount - 1; i >= 0; --i)
            if (!seen[i]) g_headOut[i] = g_headOut[--g_headOutCount];
    return sc;
}

bool HiddenHeadPiece(void* sub) { return FindHeadOut(sub) >= 0; }

// Game thread: riding a construct the game's player is the construct. Its inventory and visual aren't Death's (walking
// them raised an access violation in the game's code, caught, a 180 ms stutter, 2026-12-18). Cached per player object.
bool ConstructPlayer(void* player) {
    static void* last = nullptr;
    static bool construct = false;
    if (player != last) {
        last = player;
        construct = player && scriptvm::Ready() && scriptvm::ClassName(player).find("construct") != std::string::npos;
    }
    return construct;
}

void HeadTick() {
    bool hide = g_hideHead.load();
    if (!hide && !g_headOutCount) return;
    if (!g_sceneAdd || !g_sceneRemove) {
        if (!g_headUnavailableLogged) {
            g_headUnavailableLogged = true;
            logger::Write("Appearance: hide head piece: the scene calls were not found; the head piece stays");
        }
        return;
    }
    if (ConstructPlayer(Player())) return;
    HeadScan sc = HeadPass(true);
    g_headTaken.fetch_add(sc.taken);
    g_headRetaken.fetch_add(sc.retaken);
    g_headPutBack.fetch_add(sc.putBack);
    if (!sc.taken && !sc.putBack && !sc.retaken) return;
    double now = timing::Seconds();
    if (now - g_headLogAt < 2 || g_headLogs >= 60) return;
    g_headLogAt = now;
    ++g_headLogs;
    logger::Info("Appearance: head piece: {} part(s) taken out, {} again after the game put them back, {} put back "
                 "({} bod{}, {} head part(s), {} drawn; {} other shoulder part(s), {} drawn)",
                 sc.taken, sc.retaken, sc.putBack, sc.bodies, sc.bodies == 1 ? "y" : "ies", sc.parts, sc.drawn,
                 sc.shoulder, sc.shoulderDrawn);
}

void OnTick() {
    if (!g_ready || framelimiter::Loading()) return;
    HeadTick();
    double now = timing::Seconds();
    if (now < g_nextScan) return;
    g_nextScan = now + 0.25;
    void* player = Player();
    if (!player) return;
    if (ConstructPlayer(player)) return;  // its inventory isn't Death's
    unsigned gen = g_generation.load();
    for (auto& r : g_recs) r.seen = false;
    uint64_t owned[al::kSlotCount][kOwnedWords] = {};
    void* equipped[al::kSlotCount] = {};
    void* equippedDesc[al::kSlotCount] = {};
    if (!ScanGuarded(player, now, gen, owned, equipped, equippedDesc)) {
        if (g_missLogged++ < 3) logger::Write("Appearance: exception while reading the inventory");
        return;
    }
    // Split by Soul Splitter: the other soul's own pieces too (its items are its own objects), and Death's stone body
    // (his records stay, so the rejoin doesn't load his pieces again). The menu's lists come from the body in control.
    ScanOtherBodies(player, now, gen);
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

int SlotOf(void* item) {
    Decision d;
    return g_getDesc && DecideRaw(item, d) ? d.slot : -1;
}

void* WornItem(int slot) { return slot >= 0 && slot < al::kSlotCount ? g_statusItem[slot] : nullptr; }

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
    bool head = config::GetBool(L"Appearance", L"HideHeadPiece", false);
    if (g_hideHead.exchange(head) != head) logger::Info("Appearance: hide head piece {}", head ? "on" : "off");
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

bool PreviewParts(int& parts, int& inPreview) {
    parts = inPreview = 0;
    if (!g_ready || !g_viewAdd) return false;
    void* visual = ActorVisual(Player());
    void* doll = DollFor(visual);
    return doll && CountInScene(visual, At<void*>(doll, kDollScene), parts, inPreview);
}

// The world's attachment map of `obj`'s world, {child, parent} pairs (dusttest: Dust perched on Death). Game thread.
int AttachmentPairs(void* obj, void* (*out)[2], int cap) {
    if (!obj || !g_attachType || g_attachOff || cap <= 0) return -1;
    int n = 0;
    __try {
        void* world = At<void*>(obj, kObjWorld);
        if (!memory::LooksLikeObject(world)) return -1;
        void* mgr = MapFind(static_cast<char*>(world) + kWorldComponents, *g_attachType);
        if (!memory::LooksLikeObject(mgr)) return -1;
        stdmap::ForEach(static_cast<char*>(mgr) + kAttachMap, cap, [&n, out](const void* node) {
            out[n][0] = stdmap::Read<void*>(node, stdmap::kKey);
            out[n][1] = stdmap::Read<void*>(node, kAttachParent);
            ++n;
        });
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// Once per hide: what hangs on Death's bodies, by script class and what it hangs on; split, also every attachment of a
// Soul Splitter object (to find what is still drawn if something of it isn't hung on a body).
std::string ObjLabel(void* obj) {
    for (int b = 0; b < g_bodyCount; ++b)
        if (g_bodies[b] == obj) return deathbodies::RoleName(g_bodyRole[b]);
    std::string c = itemhelp::ItemClassName(obj);
    return c.empty() ? "?" : c;
}

void LogAttached(bool ok) {
    if (!ok) {
        const char* why = g_attachWhy == AttachWhy::NoPattern ? "pattern not found"
                          : g_attachWhy == AttachWhy::NoWorld   ? "not reached (Death's world pointer is no object)"
                          : g_attachWhy == AttachWhy::NoManager ? "not found in the world's components"
                          : g_attachWhy == AttachWhy::Fault     ? "could not be read (a guarded fault; not read again)"
                          : g_attachWhy == AttachWhy::Off       ? "not read (a fault earlier this session)"
                                                                : "not found";
        logger::Info("Appearance: photo mode hide: the world's attachment manager {}; objects hanging on Death are not "
                     "hidden",
                     why);
        return;
    }
    std::string list;
    for (int i = 0; i < g_attachedCount; ++i) {
        void* parent = nullptr;
        for (int k = 0; k < g_pairCount; ++k) {
            if (g_pairs[k][0] == g_attached[i]) parent = g_pairs[k][1];
            if (g_pairs[k][1] == g_attached[i] && !parent) parent = g_pairs[k][0];  // split: a body hangs on it
        }
        list += std::string(i ? ", " : "") + ObjLabel(g_attached[i]) + " (with " + (parent ? ObjLabel(parent) : "?") +
                (AttachedVisual(g_attached[i]) ? ")" : ", no visual)");
    }
    logger::Info("Appearance: photo mode hide: {} attachment(s) in the world, {} object(s) hang on Death's bodies{}{}",
                 g_pairCount, g_attachedCount, g_attachedCount ? ": " : "", list);
    if (!g_split) return;
    std::string spl;
    for (int i = 0; i < g_splitObjCount; ++i) {
        void* with = nullptr;
        for (int k = 0; k < g_pairCount && !with; ++k)
            if (g_pairs[k][0] == g_splitObjs[i]) with = g_pairs[k][1];
            else if (g_pairs[k][1] == g_splitObjs[i]) with = g_pairs[k][0];
        spl += std::string(i ? ", " : "") + ObjLabel(g_splitObjs[i]) + " (with " + (with ? ObjLabel(with) : "?") +
               (AttachedVisual(g_splitObjs[i]) ? ")" : ", no visual)");
    }
    logger::Info("Appearance: photo mode hide: Soul Splitter objects in the attachments (hidden too): {}",
                 g_splitObjCount ? spl : std::string("none"));
}

bool SetDeathHidden(bool hidden, void* heldGun, bool effects) {
    if (!hidden || !effects) {
        if (g_fxCount) PutBackEffects(heldGun);
    }
    if (!hidden) {
        if (g_outCount) PutBackAll();
        DropSplitterObjects();
        g_hiding = false;
        return true;
    }
    if (!g_ready || !g_sceneAdd || !g_sceneRemove) return false;
    void* player = Player();
    if (!ActorVisual(player)) return false;
    if (!g_hiding) {  // a new hide: the last put-back list is history (its parts may be gone)
        g_hiding = true;
        g_backCount = 0;
        g_itemsHidden = 0;
        g_walkLoggedThisHide = false;
        g_walkFaultsHide = g_walkFault.count;
        g_attachLoggedThisHide = false;
        DropSplitterObjects();
    }
    // Every body of Death's: the one in control and, split by Soul Splitter, the other soul and his stone body.
    g_bodyCount = FindBodies(player, g_bodies, g_bodyRole, g_split);
    for (int b = 0; b < g_bodyCount; ++b) {
        if (void* visual = ActorVisual(g_bodies[b])) TakeOutVisual(visual, 0, b, false);
        // What he carries: equipped weapons (in hand or on his back), gear (Redemption's pistols in their holsters) and
        // any other item of his with a visual in a scene; their own visuals, attached to his. Nothing else (the horse,
        // Dust, world effects) is touched.
        ForEachItem(g_bodies[b], [b](void* item, int slot) {
            void* iv = ItemVisual(item);
            if (iv && TakeOutVisual(iv, al::IsWeaponSlot(slot) ? 1 : 3, b, true) > 0) ++g_itemsHidden;
        });
    }
    // What hangs on his bodies (the attachment manager; Soul Splitter's reaper figure between the souls) and, split,
    // what they hang on.
    bool attachOk = FindAttached(g_bodies, g_bodyCount, g_split);
    if (!g_attachLoggedThisHide) {  // the first frame of a hide
        g_attachLoggedThisHide = true;
        if (attachOk && g_split) ScanSplitterObjects(g_bodies, g_bodyCount);
        LogAttached(attachOk);
    }
    for (int i = 0; i < g_attachedCount; ++i)
        if (void* av = AttachedVisual(g_attached[i])) TakeOutVisual(av, 4, 0, true);
    for (int i = 0; i < g_splitObjCount; ++i)
        if (void* sv = AttachedVisual(g_splitObjs[i])) TakeOutVisual(sv, 4, 0, true);
    // A pickup gun in his hands (Salvation, the Earth guns): not an inventory item, its own world object on his BFG
    // attach point.
    if (void* gv = GunVisual(heldGun)) TakeOutVisual(gv, 2, 0, true);
    // One line per hide (the walk runs every frame), at most 10 in a session.
    if (g_walkFault.count != g_walkFaultsLogged && !g_walkLoggedThisHide && g_walkLogs < 10) {
        ++g_walkLogs;
        g_walkLoggedThisHide = true;
        logger::Info("Appearance: photo mode hide: {} guarded fault(s) while looking through Death's visuals (last: code "
                     "{:#x} reading {:#x} at {:#x}, depth {}, kind {}); that branch was skipped",
                     g_walkFault.count - g_walkFaultsLogged, g_walkFault.code, g_walkFault.read, g_walkFault.at,
                     g_walkFault.depth, g_walkFault.kind);
    }
    g_walkFaultsLogged = g_walkFault.count;
    int counts[kKinds] = {};
    int perBody[deathbodies::kMax] = {};
    for (int i = 0; i < g_outCount; ++i) {
        ++counts[std::clamp(g_out[i].kind, 0, kKinds - 1)];
        ++perBody[std::clamp(g_out[i].body, 0, deathbodies::kMax - 1)];
    }
    g_outBody = counts[0];
    g_outWeapons = counts[1];
    g_outGun = counts[2];
    g_outItems = counts[3];
    g_outAttached = counts[4];
    std::memcpy(g_bodyParts, perBody, sizeof perBody);
    // The effects played on those visuals (every frame too: one the game starts or shows again is hidden again).
    if (effects && g_fxReady) {
        if (!g_fxCount) g_fxBack = g_fxGone = 0;
        g_fxGun = heldGun;
        ForEachDeathVisual(player, heldGun, [](void* v, int kind) { HideEffects(v, kind); });
        g_fxOut = g_fxCount;
    }
    return true;
}

HideState GetHideState() {
    HideState s;
    s.available = g_ready && g_sceneAdd && g_sceneRemove;
    s.bodyParts = g_outBody.load();
    s.weaponParts = g_outWeapons.load();
    s.gunParts = g_outGun.load();
    s.itemParts = g_outItems.load();
    s.items = g_itemsHidden;
    s.attachedParts = g_outAttached.load();
    s.attached = g_attachedCount;
    s.walkFaults = g_walkFault.count - g_walkFaultsHide;
    s.split = g_split;
    s.bodies = g_bodyCount;
    for (int b = 0; b < g_bodyCount && b < deathbodies::kMax; ++b) {
        s.bodyRole[b] = g_bodyRole[b];
        s.partsOf[b] = g_bodyParts[b];
    }
    int own = 0;
    CountScenes(g_out, g_outCount, own, s.drawn);
    s.retaken = g_retaken.load();
    s.restored = g_lastBack.load();
    s.gone = g_lastGone.load();
    s.restoredParts = g_backCount;
    CountScenes(g_back, g_backCount, s.backInOwnScene, own);
    s.effectsAvailable = g_fxReady;
    s.effects = g_fxOut.load();
    for (int i = 0; i < g_fxCount; ++i) s.effectsBody += g_fx[i].kind == 0;
    s.effectsDrawn = EffectsDrawn(g_fxGun);
    s.effectsRetaken = g_fxRetaken.load();
    s.effectsRestored = g_fxBack.load();
    s.effectsGone = g_fxGone.load();
    return s;
}

HeadPieceState GetHeadPieceState() {
    HeadPieceState s;
    s.available = g_ready && g_sceneAdd && g_sceneRemove;
    s.on = g_hideHead.load();
    if (g_ready) {
        HeadScan sc = HeadPass(false);
        s.bodies = sc.bodies;
        s.parts = sc.parts;
        s.drawn = sc.drawn;
        s.shoulder = sc.shoulder;
        s.shoulderDrawn = sc.shoulderDrawn;
        s.ours = sc.ours;
    }
    s.taken = g_headTaken.load();
    s.retaken = g_headRetaken.load();
    s.putBack = g_headPutBack.load();
    s.faults = g_headFaults.load();
    return s;
}

namespace {
struct PartInfo {
    PartKind k;
    uint64_t slot = 0, node = 0, mesh = 0;
};
int CopySubs(void* visual, void* (&subs)[256]) {
    __try {
        int n = std::min(At<int>(visual, kVisualSubs + 8), 256);
        void** list = n > 0 ? At<void**>(visual, kVisualSubs) : nullptr;
        for (int i = 0; i < n && list; ++i) subs[i] = list[i];
        return list ? n : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool ReadPart(void* sub, PartInfo& p) {
    __try {
        p.k = KindOf(sub);
        if (p.k.mesh) {
            p.slot = At<uint64_t>(sub, kSubSlot);
            p.node = At<uint64_t>(sub, kSubAttachNode);
            p.mesh = At<uint64_t>(sub, kSubMesh);
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
std::string NameOrHash(uint64_t h) {
    const char* t = NameText(h);
    if (t && *t) return t;
    char buf[24];
    std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(h));
    return buf;
}
}  // namespace

std::string DescribeParts(bool shoulderOnly) {
    void* visual = g_ready ? ActorVisual(Player()) : nullptr;
    if (!visual) return "no visual";
    void* subs[256] = {};
    int n = CopySubs(visual, subs);
    if (n < 0) return "unreadable";
    std::string out;
    for (int i = 0; i < n; ++i) {
        PartInfo p;
        if (!subs[i] || !ReadPart(subs[i], p) || !p.k.mesh || (shoulderOnly && !p.k.shoulder)) continue;
        if (!out.empty()) out += "; ";
        out += NameOrHash(p.slot) + "/" + NameOrHash(p.node) + "/" + NameOrHash(p.mesh) + (p.k.scene ? " drawn" : " out") +
               (p.k.head ? " (head piece)" : "");
    }
    return out.empty() ? "none" : out;
}

int DeathEffects(int& hidden) {
    int total = 0;
    hidden = 0;
    if (!g_fxReady) return -1;
    void* player = Player();
    if (!player) return -1;
    ForEachDeathVisual(player, nullptr, [&](void* visual, int) {
        ForEachEffect(visual, [&](void* proxy) {
            ++total;
            hidden += At<uint8_t>(proxy, kProxyHidden) != 0;
        });
    });
    return total;
}

// The inventory preview hooks (optional: without them a look changed while the inventory is open shows in the world
// but not on the inventory's Death until it is opened again).
void InstallPreview() {
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    uintptr_t setup = memory::Resolve(patches::kPaperDollSetup);
    uintptr_t dtor = memory::Resolve(patches::kPaperDollDtor);
    uintptr_t add = call(setup ? setup + patches::kPaperDollSetupAddCall : 0);
    uintptr_t remove = call(dtor ? dtor + patches::kPaperDollDtorRemoveCall : 0);
    bool classes = add != 0;
    for (int i = 0; i < 3 && add; ++i) {
        auto* insn = reinterpret_cast<const uint8_t*>(add + patches::kAddVisualClassLoads[i]);
        if (insn[0] == 0x48 && insn[1] == 0x8B && insn[2] == 0x15)
            g_meshClasses[i] = reinterpret_cast<void**>(memory::RelTarget(add + patches::kAddVisualClassLoads[i], 3, 7));
        else
            classes = false;
    }
    if (!setup || !dtor || !add || !remove || !classes) {
        logger::Info("Appearance: inventory preview hooks not found (setup {}, destructor {}, addVisual {}, removeVisual "
                     "{}, mesh classes {}); a look changed in the inventory shows there after reopening it",
                     setup != 0, dtor != 0, add != 0, remove != 0, classes);
        return;
    }
    hooks::Inline(g_dollSetupHook, reinterpret_cast<void*>(setup), reinterpret_cast<void*>(&DollSetupDetour));
    hooks::Inline(g_dollDtorHook, reinterpret_cast<void*>(dtor), reinterpret_cast<void*>(&DollDtorDetour));
    if (!g_dollSetupHook || !g_dollDtorHook) {
        g_dollSetupHook = {};
        g_dollDtorHook = {};
        logger::Write("Appearance: inventory preview hooks failed; a look changed in the inventory shows there after "
                      "reopening it");
        return;
    }
    g_viewAdd = reinterpret_cast<ViewVisual_t>(add);
    g_viewRemove = reinterpret_cast<ViewVisual_t>(remove);
    g_sceneAdd = reinterpret_cast<SceneAdd_t>(call(add + patches::kAddVisualSceneAddCall));
    g_sceneRemove = reinterpret_cast<SceneRemove_t>(call(remove + patches::kRemoveVisualSceneRemoveCall));
    if (!g_sceneAdd || !g_sceneRemove) {
        g_sceneAdd = nullptr;
        g_sceneRemove = nullptr;
        logger::Write("Appearance: scene add / remove calls not found; photo mode cannot hide Death");
    }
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
        buildcheck::MarkOff(buildcheck::Feature::Appearance);
        return;
    }
    g_createVisual = create;
    hooks::Inline(g_createHook, reinterpret_cast<void*>(create), reinterpret_cast<void*>(&CreateVisualDetour));
    if (g_createHook)
        hooks::Inline(g_requestHook, reinterpret_cast<void*>(request), reinterpret_cast<void*>(&RequestDetour));
    if (!g_createHook || !g_requestHook) {
        g_createHook = {};
        g_requestHook = {};
        logger::Write("Appearance: hooks failed, armor appearance override NOT available");
        buildcheck::MarkOff(buildcheck::Feature::Appearance);
        return;
    }
    InstallPreview();
    g_fxReady = memory::Resolve(patches::kVisualEffectsGet) && memory::Resolve(patches::kVisualEffectsHide);
    if (!g_fxReady) logger::Write("Appearance: effect set calls not found; photo mode hides Death without his effects");
    if (uintptr_t at = memory::Resolve(patches::kAttachToObject))
        g_attachType = reinterpret_cast<const uint64_t*>(memory::RelTarget(at + patches::kAttachToObjectTypeLea, 3, 7));
    else
        logger::Write("Appearance: attachToObject not found; photo mode hides Death without what hangs on him");
    g_ready = true;
    framelimiter::AddTickListener(OnTick);
    int weapons = 0;
    for (auto& l : al::kLooks) weapons += l.family != al::kAnyFamily;
    logger::Info("Appearance: installed ({} armor and {} weapon looks{})", al::kLookCount - weapons, weapons,
                 g_viewAdd ? "; inventory preview refreshed after a change" : "");
}
}  // namespace fixes::appearance
