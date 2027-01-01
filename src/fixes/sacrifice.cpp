// Possessed weapon sacrifice: when a weapon with a special ability (Lich Lightning, Bheithir's Fire, ...) is fed to a
// possessed weapon, there is a small chance ([Sacrifice] Chance, default 10 %) that the possessed weapon gains that
// ability. Decisions and texts: sacrificelogic.h.
//
// How the game stores it (reverse engineered from Darksiders2.exe v1.0 Steam):
//   - An item's properties are ItemModifier objects in item+0x338 (count +0x340). A special ability is a modifier
//     labelled $Item.Attributes.SpecialAbility (+0x330) whose first AttributeModifier (+0x350[0]) carries the ability
//     key $Item.Attributes.Legendary.<Name> as DisplayedValueOverride (+0x38). What it does is in the same modifier:
//     its attribute modifiers (Attribute name +0x18, e.g. LightningDamage) and its combat effect modifiers (+0x360,
//     count +0x368: the on-hit / on-crit effects). Abilities written in the weapon's script (Midas Touch, Execution,
//     ...) have a modifier with only the label: it is copied the same way (name, tooltip, save), and
//     sacrificescript.cpp runs the source weapon's script class for the possessed weapon while it is equipped.
//   - Possessed weapon level-ups add modifiers the same way (0x1405A0964: build a modifier, push it into item+0x338,
//     modifier vfunc 0x520 = attach to the item, then the item refresh 0x140673B30). Item::Save (item vfunc 0x510,
//     0x140674078) writes every modifier in item+0x338 in full (class name, label, level offset, attribute and combat
//     effect modifiers), and the loader rebuilds them by class name, so an added modifier is kept in the save.
//   - The copy is built like the level-up builds its modifiers: a new ItemModifier (allocator + constructor), the
//     label and fields copied, each plain AttributeModifier copied field by field (as the level-up copies one into a
//     PossessedAttributeModifier), the combat effect modifiers shared (reference counted; the sacrificed weapon is
//     destroyed right after, so they end up owned by the copy alone). Then pushed into the possessed weapon's
//     modifiers and attached with the game's own attach, and the item refreshed.
//
// When: the feed function (patches::kFeedItems) gets the possessed weapon and the items being sacrificed. Their
// abilities are read before it runs; when it reports success (the items are consumed, now or after the level-up
// choice), each ability is rolled.
//
// Level count through drop and pickup (vanilla exploit, always on): EquippableItem::onPickup (patches::kPossessedPickup)
// sets the possessed component's level back to the item level and the cap to item level + 5, so a maxed weapon that
// is dropped and picked up again levels 5 more times (stats gained stay). The hook reads the component before the
// pickup and puts the gained levels back after it (sacrificelogic PickupLevel). Weapons over-levelled this way before
// keep their stats; their component only allows the levels it shows.
//
// UI: the sacrifice panel of the inventory movie (CharacterMenu_Inventory, _root.m_PossessedFeedInterface: the
// candidate's rows m_ItemStat1..6, background x 488..1038, y 202..652 from the SWF) gets one line of text: the chance,
// or why the ability can't carry over (the possessed weapon already shows 4 attribute rows / already has it / can't
// be copied). It goes into the free
// right column of the rows (sacrificelogic::PlaceNote; under three rows it ran onto the panel's lower frame), word
// wrapped there; only with all six rows shown under them, shrinking to 75 % before passing the panel's bottom.
// Whether an ability carried over is never shown to the player (only logged): the "mystery" rule: the result stays a secret.
// Sacrificing a legendary (special ability, not possessed) asks first, in the game's own sacrifice question (which the
// game shows only for possessed weapons), with DS2Fix's text: see "Warning before a legendary" below.

#include "fixes/sacrifice.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <format>
#include <random>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "fixes/appearance.h"
#include "fixes/framelimiter.h"
#include "possessedarmorlogic.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "itemhelplogic.h"
#include "menu/native.h"
#include "sacrificelogic.h"
#include "timing.h"

namespace fixes::sacrifice {
namespace sl = sacrificelogic;
namespace {
// ---- Layouts --------------------------------------------------------------------------------------------------------
constexpr int kItemMods = 0x338;     // Item: Vector<ItemModifier*> (data, count +8, capacity +0xC)
constexpr int kModLabel = 0x330;     // ItemModifier: ModifierLabel (name handle)
constexpr int kModLevelOffset = 0x338;
constexpr int kModFloats = 0x340;    // 4 floats (saved)
constexpr int kModAttrs = 0x350;     // Vector<AttributeModifier*>
constexpr int kModEffects = 0x360;   // Vector<CombatEffectModifier*>
constexpr int kModOwner = 0x370;     // attached item
constexpr size_t kModSize = 0x380;
constexpr int kAttrName = 0x18;      // AttributeModifier: Attribute (name handle)
constexpr int kAttrDisplay = 0x38;   // DisplayedValueOverride
constexpr size_t kAttrSize = 0x48;
constexpr int kVAttach = 0x520, kVDetach = 0x528;  // ItemModifier vfuncs (attach(Ref<Item>* consumed), detach(bool))
constexpr const char* kSpecialLabel = "$Item.Attributes.SpecialAbility";

// ---- Game functions ---------------------------------------------------------------------------------------------------
using Alloc_t = void*(__fastcall*)(uint64_t size, uint64_t align, uint64_t, uint64_t);
using Ctor_t = void*(__fastcall*)(void* mem);
using Assign_t = void*(__fastcall*)(void* dst, const void* src);
using Push_t = void(__fastcall*)(void* vec, void* const* ref);
using ItemFn_t = void*(__fastcall*)(void* item);
using CStr_t = const char*(__fastcall*)(const void* handle);
using Localize_t = bool(__fastcall*)(const char* key, void** entry);
using Attach_t = void(__fastcall*)(void* mod, void** itemRef);
using Detach_t = void(__fastcall*)(void* mod, bool resetRim);
using Feed_t = bool(__fastcall*)(void*, void*, void*, void*);

Alloc_t g_alloc = nullptr;
Ctor_t g_modCtor = nullptr;
Assign_t g_assign = nullptr;
Push_t g_push = nullptr;
ItemFn_t g_getComponent = nullptr;
ItemFn_t g_refresh = nullptr;
CStr_t g_cstr = nullptr;
Localize_t g_localize = nullptr;
void* g_modVtbl = nullptr;
void* g_attrVtbl = nullptr;

SafetyHookInline g_feedHook;
SafetyHookInline g_detailsHook;
SafetyHookInline g_canFeedHook;
SafetyHookInline g_pickupHook;
uintptr_t g_pickupFn = 0;
using Pickup_t = void(__fastcall*)(void*);
uintptr_t g_canFeedFn = 0;

std::mt19937 g_rng{std::random_device{}()};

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
        At<uint32_t>(obj, 8) = 0xDEADDEAD;  // as the game does before its deleting destructor
        VFunc<void(__fastcall*)(void*, int)>(obj, 0)(obj, 1);
    }
}

// ---- Raw reads (SEH, no C++ objects) ----------------------------------------------------------------------------------
struct RawAbility {
    void* mod;
    const char* key;  // interned game string
    bool functional;  // an attribute or a combat effect to copy
    bool plain;       // exactly an ItemModifier (not a scripted subclass)
};

int ReadAbilitiesRaw(void* item, RawAbility* out, int max) {
    int n = 0;
    __try {
        int count = At<int>(item, kItemMods + 8);
        void** mods = At<void**>(item, kItemMods);
        if (count <= 0 || count > 64 || !mods) return 0;
        for (int i = 0; i < count && n < max; ++i) {
            void* mod = mods[i];
            if (!mod) continue;
            const char* label = g_cstr(static_cast<char*>(mod) + kModLabel);
            if (!label || std::strcmp(label, kSpecialLabel) != 0) continue;
            int na = At<int>(mod, kModAttrs + 8);
            void** attrs = At<void**>(mod, kModAttrs);
            if (na <= 0 || na > 32 || !attrs || !attrs[0]) continue;
            const char* key = g_cstr(static_cast<char*>(attrs[0]) + kAttrDisplay);
            if (!key || !*key) continue;
            bool functional = At<int>(mod, kModEffects + 8) > 0;
            for (int a = 0; a < na && !functional; ++a)
                if (attrs[a])
                    if (const char* name = g_cstr(static_cast<char*>(attrs[a]) + kAttrName)) functional = *name != 0;
            out[n++] = {mod, key, functional, *static_cast<void**>(mod) == g_modVtbl};
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

void* CloneAttr(void* src) {
    void* a = g_alloc(kAttrSize, 8, 0, 0);
    if (!a) return nullptr;
    std::memset(a, 0, kAttrSize);
    *static_cast<void**>(a) = g_attrVtbl;  // refcount (+8) 0: the vector push takes the first reference
    At<int>(a, 0x10) = At<int>(src, 0x10);
    At<int>(a, 0x20) = At<int>(src, 0x20);
    At<int>(a, 0x24) = At<int>(src, 0x24);
    At<uint64_t>(a, 0x40) = At<uint64_t>(src, 0x40);
    for (int h : {0x18, 0x28, 0x30, 0x38}) g_assign(static_cast<char*>(a) + h, static_cast<char*>(src) + h);
    return a;
}

// New ItemModifier with the source's contents, pushed into the possessed item's modifiers and attached to it.
void* CloneAndAttachRaw(void* possessed, void* src) {
    __try {
        void* mem = g_alloc(kModSize, 0x10, 0, 0);
        if (!mem) return nullptr;
        void* dst = g_modCtor(mem);
        // Base object fields the modifier's save writes (0x1405C3A78): flags +0x300 / +0x302, +0x308. The level
        // (+0xA4) is set by attach from the item.
        At<uint8_t>(dst, 0x300) = At<uint8_t>(src, 0x300);
        At<uint8_t>(dst, 0x302) = At<uint8_t>(src, 0x302);
        At<int>(dst, 0x308) = At<int>(src, 0x308);
        g_assign(static_cast<char*>(dst) + kModLabel, static_cast<char*>(src) + kModLabel);
        At<int>(dst, kModLevelOffset) = At<int>(src, kModLevelOffset);
        std::memcpy(static_cast<char*>(dst) + kModFloats, static_cast<char*>(src) + kModFloats, 16);
        int na = At<int>(src, kModAttrs + 8);
        void** attrs = At<void**>(src, kModAttrs);
        for (int i = 0; i < na; ++i) {
            void* a = attrs[i];
            if (!a) continue;
            void* copy = *static_cast<void**>(a) == g_attrVtbl ? CloneAttr(a) : a;  // other classes: shared
            if (copy) g_push(static_cast<char*>(dst) + kModAttrs, &copy);
        }
        int ne = At<int>(src, kModEffects + 8);
        void** effects = At<void**>(src, kModEffects);
        for (int i = 0; i < ne; ++i)
            if (void* e = effects[i]) g_push(static_cast<char*>(dst) + kModEffects, &e);
        void* ref = dst;
        g_push(static_cast<char*>(possessed) + kItemMods, &ref);  // the item's reference
        AddRef(possessed);
        void* itemRef = possessed;  // consumed by attach
        VFunc<Attach_t>(dst, kVAttach)(dst, &itemRef);
        g_refresh(possessed);
        return dst;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool RemoveRaw(void* possessed, void* copy) {
    __try {
        int& count = At<int>(possessed, kItemMods + 8);
        void** mods = At<void**>(possessed, kItemMods);
        int idx = -1;
        for (int i = 0; i < count; ++i)
            if (mods[i] == copy) idx = i;
        if (idx < 0) return false;
        for (int i = idx; i + 1 < count; ++i) mods[i] = mods[i + 1];
        --count;
        VFunc<Detach_t>(copy, kVDetach)(copy, false);
        Release(copy);  // the item's reference
        g_refresh(possessed);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsPossessedRaw(void* item) {
    __try {
        return item && g_getComponent(item) != nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Special abilities after the stats, as on the game's legendaries: the item panel lists the modifiers in their order
// (item+0x338), and a possessed weapon gets new stat modifiers appended by its level-ups after a carried-over ability,
// so the ability row ended up above them. Moves the special ability modifiers to the end of the list, keeping the order
// of the others (a permutation of the same references: nothing added, released or re-attached; the next save keeps
// the new order). Returns how many were moved (0 = already last, -1 = unreadable).
bool IsAbilityModRaw(void* m) {
    const char* label = m ? g_cstr(static_cast<char*>(m) + kModLabel) : nullptr;
    return label && std::strcmp(label, kSpecialLabel) == 0;
}

int AbilitiesLastRaw(void* item) {
    __try {
        int count = At<int>(item, kItemMods + 8);
        void** mods = At<void**>(item, kItemMods);
        return sl::AbilitiesLast(mods, count, &IsAbilityModRaw);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Attribute rows the item panel shows for the item: the details builder (0x1402BE52C) lists modifier i (up to 10)
// when 0x1402BCFF0 finds a first attribute modifier, i.e. the modifier has a label (+0x330 set) and at least one
// attribute modifier (+0x358). Stats (Damage, Critical Chance, ...) and special abilities alike. -1 = unreadable.
int RowCountRaw(void* item) {
    __try {
        int count = At<int>(item, kItemMods + 8);
        void** mods = At<void**>(item, kItemMods);
        if (count < 0 || count > 64 || (count && !mods)) return -1;
        int rows = 0;
        for (int i = 0; i < count && rows < 10; ++i) {
            void* m = mods[i];
            if (m && At<void*>(m, kModLabel) && At<int>(m, kModAttrs + 8) > 0) ++rows;
        }
        return rows;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// Possessed weapon level-up preview (patches::kPassiveIncreases): entries {attributeId, now, attributeId, next} for
// every attribute modifier of the weapon. A special ability's label attribute has no attribute (id -2: the game's
// "INVALID ID -1 > -1" row); such entries are taken out (a special ability doesn't increase with the level).
SafetyHookInline g_passiveHook;
int g_passiveLogs = 0;

int DropInvalidPassivesRaw(void* out) {
    __try {
        int& count = At<int>(out, 8);
        int* entries = At<int*>(out, 0);
        if (count <= 0 || count > 4096) return 0;
        int kept = sl::DropInvalidPassives(entries, count);
        int dropped = count - kept;
        count = kept;
        return dropped;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void* __fastcall PassiveDetour(void* itemRef, void* out) {
    void* r = g_passiveHook.call<void*>(itemRef, out);
    if (int dropped = out ? DropInvalidPassivesRaw(out) : 0; dropped > 0 && g_passiveLogs < 20) {
        ++g_passiveLogs;
        logger::Info("Sacrifice: level-up preview: {} entr{} without an attribute left out (special ability)", dropped,
                     dropped == 1 ? "y" : "ies");
    }
    return r;
}

const char* ClassNameRaw(const void* obj) {
    __try {
        void* cls = VFunc<void*(__fastcall*)(const void*)>(const_cast<void*>(obj), 8)(obj);
        if (!cls) return nullptr;
        const void* name = VFunc<const void*(__fastcall*)(void*)>(cls, 0x10)(cls);
        return name ? g_cstr(name) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

const char* TranslateRaw(const char* key) {
    __try {
        void* entry = nullptr;
        if (!g_localize || !g_localize(key, &entry) || !entry) return nullptr;
        const char* s = At<const char*>(entry, 8);
        return s && *s ? s : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void* HelperPossessedRaw(void* helper) {
    __try {
        void* h = At<void*>(helper, 0x20);
        return h ? At<void*>(h, 0x10) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int ReadIntRaw(void* p, int off) {
    __try {
        return p ? At<int>(p, off) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// ---- Possessed level (component +0x18 XP, +0x1C level, +0x20 cap) ----------------------------------------------------
constexpr int kCompXp = 0x18, kCompLevel = 0x1C, kCompCap = 0x20;

void* ComponentRaw(void* item) {
    __try {
        return item && g_getComponent ? g_getComponent(item) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

bool ReadLevelRaw(void* comp, int& level, int& cap, int& xp) {
    __try {
        if (!comp) return false;
        level = At<int>(comp, kCompLevel);
        cap = At<int>(comp, kCompCap);
        xp = At<int>(comp, kCompXp);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteLevelRaw(void* comp, int level, int cap) {
    __try {
        if (!comp) return false;
        At<int>(comp, kCompLevel) = level;
        At<int>(comp, kCompCap) = cap;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int g_pickupLogs = 0;

void __fastcall PickupDetour(void* item) {
    void* comp = ComponentRaw(item);
    int level = 0, cap = 0, xp = 0;
    bool had = ReadLevelRaw(comp, level, cap, xp);
    g_pickupHook.call<void>(item);
    if (!had || ComponentRaw(item) != comp) return;
    int newLevel = 0, newCap = 0, newXp = 0;
    if (!ReadLevelRaw(comp, newLevel, newCap, newXp)) return;
    int want = sl::PickupLevel(level, cap, newLevel, newCap);
    bool fixed = want != newLevel && WriteLevelRaw(comp, want, newCap);
    if ((fixed || newLevel != level || newCap != cap) && g_pickupLogs < 50) {
        ++g_pickupLogs;
        logger::Info("Possessed: {} picked up: level {} of cap {} before, the game set {} of {}{}", ClassName(item), level,
                     cap, newLevel, newCap,
                     fixed ? " -> kept the " + std::to_string(sl::GainedLevels(level, cap)) + " gained level(s): " +
                                 std::to_string(want) + " of " + std::to_string(newCap) +
                                 (want >= newCap ? " (maxed)" : "")
                           : std::string(" (no levels gained to keep)"));
    }
}

// ---- The decision --------------------------------------------------------------------------------------------------
Ability MakeAbility(const RawAbility& r) {
    Ability a{r.mod, r.key, false, ""};
    a.script = sl::IsScriptAbility(r.key);
    if (!r.plain) a.why = "scripted modifier class";
    else if (!r.functional && !a.script) a.why = "nothing to copy";
    else a.transferable = sl::Transferable(r.key, r.functional, r.plain);
    return a;
}

std::vector<Ability> ReadAbilities(void* item) {
    RawAbility raw[16];
    int n = item ? ReadAbilitiesRaw(item, raw, 16) : 0;
    std::vector<Ability> out;
    for (int i = 0; i < n; ++i) out.push_back(MakeAbility(raw[i]));
    return out;
}

bool HasKey(const std::vector<Ability>& list, const std::string& key) {
    for (auto& a : list)
        if (a.key == key) return true;
    return false;
}

// forceWin: the test probe's forced roll (SacrificeAbility); a sacrifice in play always rolls.
// Special abilities are weapon abilities (hits with that weapon, a script on it): possessed armor doesn't take them.
bool IsArmorPiece(void* item) { return ::possessedarmor::IsArmor(appearance::SlotOf(item)); }

void* Decide(void* possessed, const Ability& ab, bool forceWin, bool ignoreLimit = false) {
    auto have = ReadAbilities(possessed);
    int rows = RowCountRaw(possessed);
    if (rows < 0) rows = sl::kMaxRows;  // unreadable: nothing is added
    if (ignoreLimit) rows = 0;          // test probe only (the fight check needs an ability on the weapon)
    int roll = forceWin ? 0 : std::uniform_int_distribution<int>(0, 99)(g_rng);
    // A forced roll still keeps the limit.
    auto v = sl::Decide(ab.transferable && !IsArmorPiece(possessed), HasKey(have, ab.key), rows, forceWin ? 100 : sl::kChance, roll);
    std::string label = AbilityLabel(ab.key);
    logger::Info("Sacrifice: {} -> {}: {}{}{} (roll {} of chance {}%{}, weapon shows {} attribute row(s), {} special "
                 "abilit{})",
                 label, ClassName(possessed), sl::VerdictName(v), *ab.why ? ": " : "", ab.why, roll,
                 forceWin ? 100 : sl::kChance, forceWin ? ", forced" : "", rows, have.size(),
                 have.size() == 1 ? "y" : "ies");
    if (v != sl::Verdict::kCarriedOver) return nullptr;
    void* copy = CloneAndAttachRaw(possessed, ab.modifier);
    if (!copy) {
        logger::Info("Sacrifice: copying {} FAILED; the possessed weapon is unchanged", label);
        return nullptr;
    }
    logger::Info("Sacrifice: {} carried over to {}: {} attribute(s), {} combat effect(s), now {} special abilities, {} "
                 "modifiers, {} rows (nothing is shown to the player)",
                 label, ClassName(possessed), AttributeCount(copy), EffectCount(copy), ReadAbilities(possessed).size(),
                 ModifierCount(possessed), RowCountRaw(possessed));
    if (ab.script)
        logger::Info("Sacrifice: {} is a script ability: its source script runs for this weapon while it is equipped",
                     label);
    return copy;
}

// ---- Feed hook ---------------------------------------------------------------------------------------------------------
struct Captured {
    RawAbility ab[8];
    void* item[8];
    int n = 0;
};

void CaptureRaw(void* items, Captured& c) {
    __try {
        int count = At<int>(items, 8);
        void** data = At<void**>(items, 0);
        for (int i = 0; i < count && i < 16 && data; ++i) {
            void* item = data[i];
            if (!item) continue;
            RawAbility raw[4];
            int k = ReadAbilitiesRaw(item, raw, 4);
            for (int j = 0; j < k && c.n < 8; ++j) {
                AddRef(raw[j].mod);  // kept alive until after the roll
                c.item[c.n] = item;
                c.ab[c.n++] = raw[j];
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void ReleaseRaw(Captured& c) {
    __try {
        for (int i = 0; i < c.n; ++i) Release(c.ab[i].mod);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    c.n = 0;
}

bool __fastcall FeedDetour(void* possessed, void* pending, void* items, void* out) {
    Captured c;
    if (possessed && items) CaptureRaw(items, c);
    bool ok = g_feedHook.call<bool>(possessed, pending, items, out);
    if (c.n) {
        if (ok) {
            for (int i = 0; i < c.n; ++i) {
                logger::Info("Sacrifice: {} sacrificed to {} (special ability {})", ClassName(c.item[i]),
                             ClassName(possessed), c.ab[i].key);
                Decide(possessed, MakeAbility(c.ab[i]), false);
            }
        } else {
            logger::Write("Sacrifice: the game refused the sacrifice; no roll");
        }
        ReleaseRaw(c);
    }
    if (ok && possessed) AbilitiesLastRaw(possessed);  // stats a partial level added go above the abilities
    return ok;
}

// ---- Sacrifice panel note ------------------------------------------------------------------------------------------------
void* g_helper = nullptr;
bool g_inFeedDetails = false;
bool g_noteSet = false;
std::string g_note;
int g_noteSerial = 0;

void SetNote(const std::string& s) {
    if (s != g_note) {
        g_note = s;
        ++g_noteSerial;
        if (!s.empty()) logger::Info("Sacrifice: panel note \"{}\"", s);
    }
}

// ---- Warning before a legendary is sacrificed (sacrificelogic::WarnBeforeSacrifice) ---------------------------------
// The highlighted candidate's warning is worked out with its panel rows (OnItemDetails, the item at hand); the
// sacrifice screen then asks needsFeedConfirmation for the item it is about to sacrifice, by the same container
// index. No item pointer is kept between the two.
constexpr const char* kFeedConfirmKey = "$UI.FeedItem.Confirmation";  // the game's popup text for possessed weapons
int g_detailIndex = -1;  // containerIndex of the getFeedItemDetails call running
struct Warn {
    int index = -1;
    bool armor = false;  // the candidate is possessed armor (the game's question says "Possessed Weapon")
    std::string text;  // "" = no warning (not a legendary, or a possessed weapon: the game asks itself)
    std::string what;  // class name, for the log
} g_warn;
std::atomic<bool> g_warnOn{true};  // always on; dev sw=sacwarn=0 for comparisons (session only)
int g_warnLogs = 0;
bool g_gameTextLogged = false;

bool IsStr(const gfx::Value& v, const char* s) {
    const char* x = v.Str();
    return x && std::strcmp(x, s) == 0;
}

// ActionScript calls from the movies (game thread).
bool OnExternal(void* root, const char* method, gfx::Value* args, unsigned n) {
    if (!method || std::strcmp(method, "A") != 0 || n < 2 || !IsStr(args[0], "parent") ||
        !IsStr(args[1], "needsFeedConfirmation"))
        return false;
    menu::native::SetPopupText(kFeedConfirmKey, {});  // the game's own text unless this is a legendary
    double index = -1;
    if (g_warn.armor && n >= 4 && args[3].Num(index) && static_cast<int>(index) == g_warn.index) {
        if (const char* game = TranslateRaw(kFeedConfirmKey))
            if (std::string text = sl::ArmorQuestion(game); !text.empty()) menu::native::SetPopupText(kFeedConfirmKey, sl::HtmlEscape(text));
        return false;  // the game asks, as for a weapon
    }
    if (!g_warnOn.load(std::memory_order_relaxed) || g_warn.text.empty()) return false;
    if (n < 4 || !args[3].Num(index) || static_cast<int>(index) != g_warn.index) {
        if (g_warnLogs < 20) {
            ++g_warnLogs;
            logger::Info("Sacrifice: sacrifice question for container index {:.0f}, but the warning is for {} ({}); the "
                         "game decides",
                         index, g_warn.index, g_warn.what);
        }
        return false;
    }
    if (!g_gameTextLogged) {
        g_gameTextLogged = true;
        const char* header = TranslateRaw("$UI.FeedItem.Header");
        const char* desc = TranslateRaw(kFeedConfirmKey);
        logger::Info("Sacrifice: the game's sacrifice question: '{}' / '{}'", header ? header : "?", desc ? desc : "?");
    }
    // The game's script would answer false (not possessed); the movie gets true and asks confirmFeedOperation, the
    // game's own popup. Only its text is DS2Fix's.
    if (!gfx::SetExternalResult(root, gfx::Value::Bool(true))) {
        logger::Write("Sacrifice: could not answer the sacrifice question; no warning, the game decides");
        return false;
    }
    menu::native::SetPopupText(kFeedConfirmKey, sl::HtmlEscape(g_warn.text));
    if (g_warnLogs < 20) {
        ++g_warnLogs;
        logger::Info("Sacrifice: {} is a legendary: the game's sacrifice question is asked (\"{}\")", g_warn.what,
                     g_warn.text);
    }
    return true;  // answered
}

void __fastcall FeedDetailsDetour(void* helper, void* movie, void* path, void* container, int index) {
    g_helper = helper;
    g_inFeedDetails = true;
    g_noteSet = false;
    g_detailIndex = index;
    g_warn = Warn();
    g_detailsHook.call<void>(helper, movie, path, container, index);
    g_inFeedDetails = false;
    if (!g_noteSet) SetNote({});
}

// Inventory movie, sacrifice panel. Game thread, from the draw listener while the inventory is in front.
constexpr const char* kFeed = "_root.m_PossessedFeedInterface";
constexpr const char* kField = "_root.m_PossessedFeedInterface.ds2Sacrifice";
constexpr const char* kFmt = "_root.m_PossessedFeedInterface.ds2SacrificeFmt";
constexpr double kPanelLeft = 488, kPanelRight = 1038, kPanelBottom = 652, kMargin = 6;
// The inner area's bottom: the background's SWF bound minus its frame strip and padding, as measured in the inventory
// panel (itemhelplogic::kFrameBottomInset). Text below it ran onto the frame.
constexpr double kTextBottom = kPanelBottom - itemhelplogic::kFrameBottomInset;
constexpr const char* kBg = "_root.m_PossessedFeedInterface.ds2SacrificeBg";
constexpr unsigned kNoteColor = 0xAAD4FF, kWarnColor = 0xB0B0B0;

std::atomic<DWORD> g_gameThread{0};
void* g_root = nullptr;
int g_rootSerial = -1;
struct Field {
    bool created = false, failed = false;
    double baseSize = 0;
    std::string shown;
    unsigned shownColor = 0;
    int shownRows = -1;
    double shownTitle = -2;  // where the candidate's name ended at the last layout (the note may sit beside it)
    bool visible = false;
    bool bgVisible = false;  // the note runs past the inner area: the backing extends the panel under it
    int logs = 0;
} g_f;

using Value = gfx::Value;
std::string P(const char* base, const char* m) { return std::string(base) + "." + m; }
bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
bool Visible(void* root, const std::string& clip) {
    double v = 0;
    return Num(root, clip + "._visible", v) && v != 0;
}
std::string Row(int i) { return P(kFeed, ("m_ItemStat" + std::to_string(i)).c_str()); }

bool CreateField(void* root) {
    std::string label = Row(1) + ".m_TextField";
    double depth = 0;
    Value d;
    if (gfx::InvokeResult(root, P(kFeed, "getNextHighestDepth").c_str(), nullptr, 0, d)) d.Num(depth);
    gfx::ReleaseValue(d);
    if (depth <= 0) depth = 16200;
    Value bgArgs[2] = {Value::String("ds2SacrificeBg"), Value::Number(depth)};  // backing, under the field
    gfx::Invoke(root, P(kFeed, "createEmptyMovieClip").c_str(), bgArgs, 2);
    depth += 1;
    Value a[6] = {Value::String("ds2Sacrifice"), Value::Number(depth), Value::Number(522), Value::Number(620),
                  Value::Number(500), Value::Number(24)};
    if (!gfx::Invoke(root, P(kFeed, "createTextField").c_str(), a, 6)) return false;
    double probe = 0;
    if (!Num(root, std::string(kField) + "._x", probe)) return false;
    std::string f = kField;
    gfx::SetValue(root, (f + ".multiline").c_str(), Value::Bool(true));
    gfx::SetValue(root, (f + ".wordWrap").c_str(), Value::Bool(true));
    gfx::SetValue(root, (f + ".selectable").c_str(), Value::Bool(false));
    gfx::SetValue(root, (f + ".html").c_str(), Value::Bool(false));
    gfx::SetString(root, (f + ".autoSize").c_str(), "left");
    double embed = 1;
    Num(root, label + ".embedFonts", embed);
    gfx::SetValue(root, (f + ".embedFonts").c_str(), Value::Bool(embed != 0));
    Value fmt;
    if (!gfx::InvokeResult(root, (label + ".getTextFormat").c_str(), nullptr, 0, fmt) || (fmt.type & 0x8F) < 8) {
        gfx::ReleaseValue(fmt);
        logger::Write("Sacrifice: no text format in the sacrifice panel; note off");
        return false;
    }
    gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    double size = 0;
    Num(root, std::string(kFmt) + ".size", size);
    if (size <= 0) size = 14;
    gfx::SetString(root, (std::string(kFmt) + ".align").c_str(), "left");
    g_f.baseSize = size;
    gfx::SetValue(root, (f + "._visible").c_str(), Value::Bool(false));
    logger::Info("Sacrifice: panel note field created at depth {:.0f} (size {:.0f}, embedded {})", depth, size,
                 embed != 0);
    return true;
}

// The candidate rows (1-3 left column, 4-6 right): positions and which are shown; returns how many are shown.
int ReadRows(void* root, sl::NoteRow (&rows)[6]) {
    int shown = 0;
    for (int i = 1; i <= 6; ++i) {
        std::string r = Row(i);
        sl::NoteRow& n = rows[i - 1];
        n = sl::NoteRow();
        n.ok = Num(root, r + "._x", n.x) && Num(root, r + "._y", n.y) && Num(root, r + "._width", n.w) &&
               Num(root, r + "._height", n.h);
        n.visible = n.ok && Visible(root, r);
        shown += n.visible;
    }
    return shown;
}

// Puts the note at x / y, `w` wide, and steps the text down from the rows' size (to 75 % at most) until it ends at
// `maxBottom`. Returns its height; `size` is the size used.
double Fit(void* root, const std::string& text, double x, double y, double w, double maxBottom, const char* align,
           double& size) {
    std::string f = kField;
    gfx::SetNumber(root, (f + "._x").c_str(), x);
    gfx::SetNumber(root, (f + "._y").c_str(), y);
    gfx::SetNumber(root, (f + "._width").c_str(), w);
    gfx::SetString(root, (std::string(kFmt) + ".align").c_str(), align);
    size = g_f.baseSize;
    double h = 0;
    for (int step = 0; step < 6; ++step) {
        gfx::SetNumber(root, (std::string(kFmt) + ".size").c_str(), size);
        Value fmt;
        if (gfx::GetValue(root, kFmt, fmt)) {
            gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fmt, 1);
            gfx::ReleaseValue(fmt);
        }
        gfx::SetString(root, (f + ".text").c_str(), text.c_str());
        if (!Num(root, f + "._height", h)) break;
        if (y + h <= maxBottom || size <= g_f.baseSize * 0.75) break;
        size = std::max(g_f.baseSize * 0.75, size - 1);
    }
    return h;
}

// Where the candidate's name ends on the header line (x), or -1 if unreadable.
double TitleRight(void* root) {
    std::string hd = P(kFeed, "m_ItemHeader");
    double hx = 0, tx = 0, tw = 0;
    if (!Num(root, hd + "._x", hx) || !Num(root, hd + ".textField.textWidth", tw)) return -1;
    Num(root, hd + ".textField._x", tx);
    return hx + tx + tw;
}

void Layout(void* root, const std::string& text, unsigned color) {
    sl::NoteRow rows[6];
    int shown = ReadRows(root, rows);
    gfx::SetNumber(root, (std::string(kFmt) + ".color").c_str(), color);
    // Right edge: the background's SWF bound minus its frame and the inner padding, as in the inventory panel
    // (itemhelplogic::kFrameTextInset; text up to the bound touched the frame there).
    sl::NoteSpot spot = sl::PlaceNote(rows, kPanelRight, itemhelplogic::kFrameTextInset, 2, 545, 522);
    double x = spot.x, y = spot.y, w = spot.w, size = 0;
    double h = Fit(root, text, x, y, w, kTextBottom, "left", size);
    const char* where = spot.beside ? "right column" : "under the rows";
    double titleRight = -1;
    // Under six rows there is no room inside the box: beside the candidate's name on the header line instead (where
    // the game shows its level requirement, so not while that shows), vertically centred there.
    if (y + h > kTextBottom && rows[0].ok && rows[3].ok && !Visible(root, P(kFeed, "m_LevelRequirement"))) {
        double top = 0;
        titleRight = TitleRight(root);
        if (Num(root, P(kFeed, "m_ItemHeader._y"), top)) {
            sl::HeaderArea a = sl::HeaderSpot(titleRight < 0 ? rows[3].x - 12 : titleRight, rows[3].x, kPanelRight,
                                              itemhelplogic::kFrameTextInset, top, rows[0].y - 1, 12);
            double s2 = 0;
            double h2 = a.ok ? Fit(root, text, a.x, a.y, a.w, a.y + a.h, "right", s2) : 0;
            if (a.ok && h2 > 0 && h2 <= a.h) {
                x = a.x, w = a.w, size = s2, h = h2;
                y = a.y + (a.h - h2) / 2;
                gfx::SetNumber(root, (std::string(kField) + "._y").c_str(), y);
                where = "beside the name";
            } else if (a.ok) {
                h = Fit(root, text, x, y, w, kTextBottom, "left", size);  // back under the rows
            }
        }
    }
    // Still past the inner area: the panel's black is extended under the note, over the frame's lower strip, so no
    // line is cut (last resort: it shows as a strip below the box).
    g_f.bgVisible = y + h > kTextBottom;
    if (g_f.bgVisible) {
        std::string bg = kBg;
        gfx::Invoke(root, (bg + ".clear").c_str(), nullptr, 0);
        Value fill[2] = {Value::Number(0x000000), Value::Number(90)};
        gfx::Invoke(root, (bg + ".beginFill").c_str(), fill, 2);
        double bottom = y + h + kMargin;
        double pts[5][2] = {{kPanelLeft, kTextBottom}, {kPanelRight, kTextBottom}, {kPanelRight, bottom},
                            {kPanelLeft, bottom}, {kPanelLeft, kTextBottom}};
        for (int i = 0; i < 5; ++i) {
            Value xy[2] = {Value::Number(pts[i][0]), Value::Number(pts[i][1])};
            gfx::Invoke(root, (bg + (i == 0 ? ".moveTo" : ".lineTo")).c_str(), xy, 2);
        }
        gfx::Invoke(root, (bg + ".endFill").c_str(), nullptr, 0);
    }
    gfx::SetValue(root, (std::string(kBg) + "._visible").c_str(), Value::Bool(g_f.visible && g_f.bgVisible));
    if (g_f.logs < 8) {
        ++g_f.logs;
        logger::Info("Sacrifice: panel note at ({:.0f}, {:.0f}) width {:.0f}, {:.0f} px high, size {:.0f} of {:.0f}, {} "
                     "rows, {}{}{}",
                     x, y, w, h, size, g_f.baseSize, shown, where,
                     titleRight >= 0 ? " (name ends at x " + std::to_string(static_cast<int>(titleRight)) + ")"
                                     : std::string(),
                     g_f.bgVisible ? " (past the inner area: panel extended below)" : "");
    }
    g_f.shownRows = shown;
    g_f.shownTitle = TitleRight(root);
}

void UpdatePanel(void* root) {
    if (g_f.failed) return;
    bool open = Visible(root, kFeed);
    bool levelUp = Visible(root, "_root.m_LevelUp");
    bool rows = Visible(root, Row(1));
    // Only the note before a sacrifice: whether an ability carried over is never shown (the "mystery" rule: the result stays a secret).
    std::string text = rows ? g_note : std::string();
    unsigned color = g_note.find('%') != std::string::npos ? kNoteColor : kWarnColor;
    bool want = open && !levelUp && !text.empty();
    if (want && !g_f.created) {
        g_f.created = CreateField(root);
        if (!g_f.created) {
            g_f.failed = true;
            return;
        }
    }
    if (!g_f.created) return;
    if (want) {
        sl::NoteRow rows[6];
        int shown = ReadRows(root, rows);
        if (text != g_f.shown || color != g_f.shownColor || shown != g_f.shownRows ||
            TitleRight(root) != g_f.shownTitle) {
            g_f.shown = text;
            g_f.shownColor = color;
            Layout(root, text, color);
        }
    }
    if (want != g_f.visible) {
        g_f.visible = want;
        gfx::SetValue(root, (std::string(kField) + "._visible").c_str(), Value::Bool(want));
        gfx::SetValue(root, (std::string(kBg) + "._visible").c_str(), Value::Bool(want && g_f.bgVisible));
    }
}

void Draw(void* root) {
    if (!g_root) {
        double v;
        if (!gfx::GetNumber(root, "_root.m_PossessedFeedInterface._visible", v)) return;
        g_root = root;
        logger::Write("Sacrifice: sacrifice panel found in the inventory movie");
    }
    if (root == g_root) UpdatePanel(root);
}

bool SafeDraw(void* root) {
    __try {
        Draw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnTick() { g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed); }

void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!itemhelp::InventoryOpen()) {
        g_root = nullptr;
        return;
    }
    if (itemhelp::WindowSerial() != g_rootSerial) {
        g_rootSerial = itemhelp::WindowSerial();
        g_root = nullptr;
        g_f = Field();
        g_warn = Warn();
    }
    static bool logged = false;
    if (!SafeDraw(root)) {
        g_f.failed = true;
        if (!logged) {
            logged = true;
            logger::Write("Sacrifice: exception in the sacrifice panel code; note off");
        }
    }
}

uintptr_t CallTarget(uintptr_t site) {
    return site && *reinterpret_cast<const uint8_t*>(site) == 0xE8 ? memory::RelTarget(site, 1, 5) : 0;
}
uintptr_t LeaRaxTarget(uintptr_t site) {
    auto* b = reinterpret_cast<const uint8_t*>(site);
    return site && b[0] == 0x48 && b[1] == 0x8D && b[2] == 0x05 ? memory::RelTarget(site, 3, 7) : 0;
}
}  // namespace

// ---- Sacrifice list: legendary weapons -------------------------------------------------------------------------------
// canFeed (patches::kCanFeed) refuses rarity 4, i.e. every legendary weapon, so the special ability weapons never
// reach the sacrifice list or the sacrifice action. With [Sacrifice] on, a non-possessed item that has a special
// ability that can carry over is checked once more with its rarity override (item+0x308, read by the rarity getter
// before the description's) set to 3 for the call, so every other check of the game's (equippable item, excluded
// classes) still applies; the list's own checks (not equipped, not the possessed weapon itself) are untouched.
constexpr int kRarityOverride = 0x308;
using CanFeed_t = bool(__fastcall*)(void*);
int g_canFeedLogs = 0;

bool CanFeedAsRarity3Raw(void* item) {
    int& rarity = At<int>(item, kRarityOverride);
    int old = rarity;
    rarity = 3;
    bool r = false;
    __try {
        r = g_canFeedHook.call<bool>(item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = false;
    }
    rarity = old;
    return r;
}

bool __fastcall CanFeedDetour(void* item) {
    bool r = g_canFeedHook.call<bool>(item);
    if (r || !item || IsPossessedRaw(item)) return r;
    bool carry = false;
    for (auto& a : ReadAbilities(item)) carry = carry || a.transferable;
    if (!carry) return false;
    bool ok = CanFeedAsRarity3Raw(item);
    if (ok && g_canFeedLogs < 20) {
        ++g_canFeedLogs;
        logger::Info("Sacrifice: {} offered for sacrifice (special ability weapon; the game leaves legendaries out)",
                     ClassName(item));
    }
    return ok;
}

// ---- Public -----------------------------------------------------------------------------------------------------------
bool Ready() {
    return g_alloc && g_modCtor && g_assign && g_push && g_getComponent && g_refresh && g_cstr && g_modVtbl && g_attrVtbl;
}

void OnItemDetails(const void* item) {
    if (!g_inFeedDetails || !item || !Ready()) return;
    g_noteSet = true;
    void* possessed = HelperPossessedRaw(g_helper);
    void* candidate = const_cast<void*>(item);
    SetNote(possessed ? NoteFor(possessed, candidate) : std::string());
    g_warn = Warn();
    if (possessed) {
        g_warn.index = g_detailIndex;
        g_warn.text = WarnFor(possessed, candidate);
        g_warn.armor = IsPossessedRaw(candidate) && IsArmorPiece(candidate);
        if (!g_warn.text.empty()) g_warn.what = ClassName(candidate);
    }
}

int g_orderLogs = 0;
void BeforeItemDetails(const void* item) {
    void* it = const_cast<void*>(item);
    if (!it || !Ready() || !IsPossessedRaw(it)) return;
    int moved = AbilitiesLastRaw(it);
    if (moved > 0 && g_orderLogs < 20) {
        ++g_orderLogs;
        logger::Info("Sacrifice: {}: {} special abilit{} moved after the stats (item panel order)", ClassName(it), moved,
                     moved == 1 ? "y" : "ies");
    }
}

int AbilitiesLast(void* item) { return Ready() && item ? AbilitiesLastRaw(item) : -1; }

bool InFeedDetails() { return g_inFeedDetails; }

bool IsPossessed(void* item) { return Ready() && IsPossessedRaw(item); }

bool CanFeed(void* item) {
    if (!g_canFeedFn || !item) return false;
    __try {
        return reinterpret_cast<CanFeed_t>(g_canFeedFn)(item);  // through the hook, as the game calls it
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool GameCanFeed(void* item) {
    if (!g_canFeedHook || !item) return false;
    __try {
        return g_canFeedHook.original<CanFeed_t>()(item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
std::vector<Ability> Abilities(void* item) { return Ready() ? ReadAbilities(item) : std::vector<Ability>{}; }
int RowCount(void* item) { return Ready() && item ? RowCountRaw(item) : -1; }
int ModifierCount(void* item) { return ReadIntRaw(item, kItemMods + 8); }
int AttributeCount(void* modifier) { return ReadIntRaw(modifier, kModAttrs + 8); }
int EffectCount(void* modifier) { return ReadIntRaw(modifier, kModEffects + 8); }
void* CopyOwner(void* copy) {
    __try {
        return copy ? At<void*>(copy, kModOwner) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

std::string ClassName(const void* object) {
    const char* s = object && g_cstr ? ClassNameRaw(object) : nullptr;
    return s ? s : "?";
}

std::string AbilityLabel(const std::string& key) {
    if (const char* t = TranslateRaw(key.c_str())) return t;
    return sl::AbilityName(key.c_str());
}

// The ability the panel and the warning talk about: the first that can carry over (Fists of Saron has two script
// ones), else the first. nullptr when the item has none.
static const Ability* Shown(const std::vector<Ability>& abilities) {
    for (auto& a : abilities)
        if (a.transferable) return &a;
    return abilities.empty() ? nullptr : &abilities[0];
}

std::string NoteFor(void* possessed, void* candidate) {
    auto abilities = ReadAbilities(candidate);
    const Ability* pick = Shown(abilities);
    if (!pick) return {};
    auto have = ReadAbilities(possessed);
    int rows = RowCountRaw(possessed);
    return sl::NoteText(true, pick->transferable && !IsArmorPiece(possessed), HasKey(have, pick->key), rows < 0 ? sl::kMaxRows : rows,
                        AbilityLabel(pick->key), sl::kChance);
}

std::string WarnFor(void* possessed, void* candidate) {
    if (!Ready() || !possessed || !candidate) return {};
    auto abilities = ReadAbilities(candidate);
    if (!sl::WarnBeforeSacrifice(true, IsPossessedRaw(candidate), !abilities.empty())) return {};
    const Ability* pick = Shown(abilities);
    auto have = ReadAbilities(possessed);
    int rows = RowCountRaw(possessed);
    return sl::WarnText(pick->transferable && !IsArmorPiece(possessed), HasKey(have, pick->key), rows < 0 ? sl::kMaxRows : rows,
                        AbilityLabel(pick->key), sl::kChance);
}

bool WarnLegendary() { return g_warnOn.load(); }
void SetWarnLegendary(bool on) {
    if (g_warnOn.exchange(on) != on)
        logger::Info("Sacrifice: question before a legendary is sacrificed {} (test switch)", on ? "on" : "off");
}

void* SacrificeAbility(void* possessed, const Ability& ability, bool forceWin, bool ignoreLimit) {
    if (!Ready() || !possessed || !ability.modifier) return nullptr;
    return Decide(possessed, ability, forceWin, ignoreLimit);
}

bool RemoveCopiedAbility(void* possessed, void* copy) { return Ready() && possessed && copy && RemoveRaw(possessed, copy); }

bool PickupHooked() { return static_cast<bool>(g_pickupHook); }

bool PossessedLevel(void* item, int& level, int& cap, int& xp) { return ReadLevelRaw(ComponentRaw(item), level, cap, xp); }

bool SetPossessedLevel(void* item, int level, int cap) { return WriteLevelRaw(ComponentRaw(item), level, cap); }

using PossessItem_t = bool(__fastcall*)(void*);
static int PossessRaw(PossessItem_t fn, void* item) {
    __try {
        return fn(item) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
int PossessItem(void* item) {
    static const auto fn = reinterpret_cast<PossessItem_t>(memory::Resolve(patches::kPossessItem));
    return fn && item ? PossessRaw(fn, item) : -1;
}

namespace {
void* ElemRaw(void* obj, int vec, int i) {  // element i of the pointer vector at obj+vec
    __try {
        return obj && i < At<int>(obj, vec + 8) ? At<void**>(obj, vec)[i] : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
const char* NameAtRaw(void* obj, int off) {
    __try {
        const char* s = obj ? g_cstr(static_cast<char*>(obj) + off) : nullptr;
        return s ? s : "";
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return "?";
    }
}
}  // namespace

std::string Describe(void* item) {
    int level = 0, cap = 0, xp = 0;
    std::string out = ClassName(item) + ": rarity " + std::to_string(ReadIntRaw(item, kRarityOverride));
    out += PossessedLevel(item, level, cap, xp)
               ? ", possessed level " + std::to_string(level) + " / " + std::to_string(cap) + " xp " + std::to_string(xp)
               : std::string(", not possessed");
    for (int i = 0; void* mod = ElemRaw(item, kItemMods, i); ++i) {
        out += std::string("; ") + NameAtRaw(mod, kModLabel) + " (offset " + std::to_string(ReadIntRaw(mod, kModLevelOffset)) + ")";
        for (int k = 0; void* attr = ElemRaw(mod, 0x350, k); ++k)
            out += std::string(" ") + (ClassNameRaw(attr) ? ClassNameRaw(attr) : "?") + ":" + NameAtRaw(attr, 0x18);
    }
    return out;
}

namespace {
// The number the item panel shows for an attribute modifier: its value (vtable +0x58) at the level of its item modifier (+0x250), as in
// the panel's own helper (0x1402BC560).
float ShownValueRaw(void* mod, void* attr) {
    __try {
        const int level = (*reinterpret_cast<int(__fastcall***)(void*)>(mod))[0x250 / 8](mod);
        return (*reinterpret_cast<float(__fastcall***)(void*, int)>(attr))[0x58 / 8](attr, level);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1e9f;
    }
}
}  // namespace

std::string Stats(void* item, bool numbers) {
    int level = 0, cap = 0, xp = 0;
    std::string out;
    if (PossessedLevel(item, level, cap, xp)) {
        out = "possessed";
        if (numbers) out += std::format(" {}/{} {}", level, cap, xp);
    }
    for (int i = 0; void* mod = ElemRaw(item, kItemMods, i); ++i) {
        out += std::format(";{} {}", NameAtRaw(mod, kModLabel), ReadIntRaw(mod, kModLevelOffset));
        for (int k = 0; void* attr = ElemRaw(mod, kModAttrs, k); ++k) {
            out += std::format(" {}:{}", NameAtRaw(attr, kAttrName), NameAtRaw(attr, kAttrDisplay));
            if (numbers) out += std::format("={:.4f}", ShownValueRaw(mod, attr));
        }
        for (int k = 0; void* effect = ElemRaw(mod, kModEffects, k); ++k) out += std::format(" {}", ClassNameRaw(effect) ? ClassNameRaw(effect) : "?");
    }
    return out;
}

bool SimulatePickup(void* item, bool vanilla) {
    if (!g_pickupHook || !item) return false;
    Pickup_t fn = vanilla ? g_pickupHook.original<Pickup_t>() : reinterpret_cast<Pickup_t>(g_pickupFn);  // or the hook
    __try {
        fn(item);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void Install() {
    // The pickup fix needs only its own function and the component getter in it, so it goes in first, whatever the
    // carry-over lookups find.
    if (uintptr_t pickup = g_pickupFn = memory::Resolve(patches::kPossessedPickup)) {
        g_getComponent =
            reinterpret_cast<ItemFn_t>(CallTarget(pickup + patches::kPossessedPickupComponentCall));
        if (g_getComponent) {
            hooks::Inline(g_pickupHook, reinterpret_cast<void*>(pickup), reinterpret_cast<void*>(&PickupDetour));
            logger::Info("Possessed: level count kept through drop and pickup ({})",
                         g_pickupHook ? "on" : "NOT hooked");
        }
    }
    if (!g_pickupHook) logger::Write("Possessed: pickup fix NOT applied (sacrifice.possessedPickup not found)");
    uintptr_t create = memory::Resolve(patches::kModifierCreate);
    uintptr_t levelUp = memory::Resolve(patches::kPossessedLevelUp);
    // Not kItemListEntry + kItemListEntryCStrCall: itemhelp has inline-hooked that builder by now, so its pattern no
    // longer matches (that was why this lookup failed in game).
    uintptr_t cstrCall = memory::Resolve(patches::kSacrificeCStrCall);
    if (create) {
        g_alloc = reinterpret_cast<Alloc_t>(CallTarget(create + 0x42));
        g_modCtor = reinterpret_cast<Ctor_t>(CallTarget(create + 0x57));
        g_assign = reinterpret_cast<Assign_t>(CallTarget(create + 0x8C));
        g_attrVtbl = reinterpret_cast<void*>(LeaRaxTarget(create + 0xD8));
        g_push = reinterpret_cast<Push_t>(CallTarget(create + 0x16A));
        if (g_modCtor) g_modVtbl = reinterpret_cast<void*>(LeaRaxTarget(reinterpret_cast<uintptr_t>(g_modCtor) + 0x10));
    }
    if (levelUp) {
        if (!g_getComponent) g_getComponent = reinterpret_cast<ItemFn_t>(CallTarget(levelUp + 0xE7));
        g_refresh = reinterpret_cast<ItemFn_t>(CallTarget(levelUp + 0x3DC));
    }
    g_cstr = reinterpret_cast<CStr_t>(CallTarget(cstrCall));
    g_localize = reinterpret_cast<Localize_t>(memory::Resolve(patches::kLocalize));
    if (!Ready()) {
        // Name each failing lookup with the pattern it comes from.
        std::string missing;
        auto need = [&](const void* p, const char* what) {
            if (!p) missing += (missing.empty() ? "" : ", ") + std::string(what);
        };
        need(reinterpret_cast<void*>(g_alloc), "allocator (sacrifice.modifierCreate +0x42)");
        need(reinterpret_cast<void*>(g_modCtor), "ItemModifier constructor (sacrifice.modifierCreate +0x57)");
        need(reinterpret_cast<void*>(g_assign), "name handle assign (sacrifice.modifierCreate +0x8C)");
        need(g_attrVtbl, "AttributeModifier vtable (sacrifice.modifierCreate +0xD8)");
        need(reinterpret_cast<void*>(g_push), "vector push_back (sacrifice.modifierCreate +0x16A)");
        need(g_modVtbl, "ItemModifier vtable (constructor +0x10)");
        need(reinterpret_cast<void*>(g_getComponent), "getPossessedItemComponent (sacrifice.possessedLevelUp +0xE7)");
        need(reinterpret_cast<void*>(g_refresh), "item refresh (sacrifice.possessedLevelUp +0x3DC)");
        need(reinterpret_cast<void*>(g_cstr), "name handle -> string (sacrifice.cstrCall)");
        logger::Info("Sacrifice: NOT applied; game function lookups failed: {}", missing);
        return;
    }
    if (uintptr_t feed = memory::Resolve(patches::kFeedItems))
        hooks::Inline(g_feedHook, reinterpret_cast<void*>(feed), reinterpret_cast<void*>(&FeedDetour));
    if (uintptr_t det = memory::Resolve(patches::kFeedItemDetails))
        hooks::Inline(g_detailsHook, reinterpret_cast<void*>(det), reinterpret_cast<void*>(&FeedDetailsDetour));
    if ((g_canFeedFn = memory::Resolve(patches::kCanFeed)))
        hooks::Inline(g_canFeedHook, reinterpret_cast<void*>(g_canFeedFn), reinterpret_cast<void*>(&CanFeedDetour));
    if (uintptr_t passive = memory::Resolve(patches::kPassiveIncreases))
        hooks::Inline(g_passiveHook, reinterpret_cast<void*>(passive), reinterpret_cast<void*>(&PassiveDetour));
    bool warn = false;
    if (g_detailsHook) {
        framelimiter::AddTickListener(OnTick);
        hud::AddDrawListener(OnDraw);
        if ((warn = gfx::Install() && gfx::InstallExternal())) gfx::AddExternalFilter(OnExternal);
    }
    logger::Info("Sacrifice: installed (carry-over {}, panel note {}, legendaries in the sacrifice list {}, question "
                 "before a legendary {}, level-up preview without ability rows {}); {}% chance, not on a weapon with {} "
                 "attribute rows",
                 g_feedHook ? "on" : "NOT hooked", g_detailsHook ? "on" : "off", g_canFeedHook ? "on" : "NOT hooked",
                 warn ? "on" : "off", g_passiveHook ? "on" : "NOT hooked", sl::kChance, sl::kMaxRows);
}
}  // namespace fixes::sacrifice
