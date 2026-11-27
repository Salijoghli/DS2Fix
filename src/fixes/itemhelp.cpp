// Explains an item's named special ability (Bheithir's Fire, Midas Touch, Execution, ...) in the item info panels
// (inventory, merchant, chronicle, tome, quick menu).
//
// The game shows "Special Ability: Execution" but never says what the ability does. DS2Fix adds one paragraph to
// the end of the item's description text (the scrollable text the panel shows for the item, see "More Info"),
// e.g. "Execution: A maximum-damage hit makes your next hit a guaranteed critical (with a short cooldown)."
// The game's own description stays as it is, above it. Items without a special ability are not touched.
//
// Where: every item screen builds its list entries with one native function, the item list entry builder
// (0x1402BD550, see docs/item-property-help.md): it fills a Scaleform object { name, description, image, rarity,
// ... } for one item. After it returns, DS2Fix looks at the item's modifiers (item+0x338, count item+0x340): a
// modifier whose label (modifier+0x330) is $Item.Attributes.SpecialAbility carries the ability name as the
// DisplayedValueOverride of its first attribute modifier (+0x350[0], string at +0x38), a localization key such as
// $Item.Attributes.Legendary.Execution. That key picks the explanation; the ability name shown in front of it is
// the game's own translation of the key.
//
// Why the description and not extra property rows: the property rows are fixed-width cells laid out in two
// columns, so explanation rows were clipped and split over cells. The description is a multi-line, word-wrapping,
// scrollable text box (the panel has a "Scroll description" control), so text of any length fits without being
// cut, at the width the game itself uses, in every language and resolution.
//
// If anything is missing (no description member, a key the language table does not have, an exception) the entry
// is left exactly as the game built it.
//
// Comparison rows: when an item is compared with the equipped one, the item details builder (0x1402BE52C) first adds
// a row per property of the highlighted item, then a row per property only the equipped item has, with value 0 and
// a red "worse" arrow ("Health Per Kill 0", "Critical Damage 0%"). DS2Fix keeps only the rows whose label is one of
// the highlighted item's own modifier labels, so real comparisons (Damage 78-90 with its arrow) stay.
//
// Active window: the hooks on the WindowManager's get-window-by-name / set-active-window functions record which menu
// window is in front, so menuscroll can leave the inventory grid alone (InventoryOpen()).

#include "fixes/itemhelp.h"

#include <windows.h>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::itemhelp {
namespace {
SafetyHookInline g_hook;         // item list entry builder
SafetyHookInline g_detailsHook;  // item details builder
SafetyHookInline g_byNameHook;   // WindowManager get-window-by-name
SafetyHookInline g_activateHook; // WindowManager set-active-window

// ---- Explanations --------------------------------------------------------------------------------------------
// Named special abilities ($Item.Attributes.Legendary.<Name>). Numbers are from the item and enhancement data in
// scripts.obsp; what the item scripts do was read from their bytecode strings. See the doc for sources and for
// the parts that are inferred.
struct Ability {
    const char* name;  // key suffix
    const char* text;
};
constexpr Ability kAbilities[] = {
    {"BheithirsFire", "Adds Fire damage to every hit. 10% chance per hit, and every critical hit, to set the enemy "
                      "on fire (burns for 5 s)."},
    {"Demonfire", "Adds Fire damage to every hit. Critical hits set the enemy on fire (5 s) and set off a fire "
                  "burst that hits enemies around it."},
    {"Lifebane", "Adds Ice damage. Each hit slows the enemy a little more (up to 70%), and it can end up frozen."},
    {"Absolution", "Adds Ice damage. 20% chance per hit to chill the enemy for 4 s: slowed, and hit for extra Ice "
                   "damage."},
    {"DarkTalons", "Hits on a frozen enemy shatter it for extra damage. (Its Ice damage has a 15% chance per hit "
                   "to freeze.)"},
    {"Arcing", "Adds Lightning damage. 10-20% chance per hit to arc to 2 nearby enemies. Critical hits electrify "
               "the enemy for 4 s."},
    {"StaticShock", "Adds Lightning damage. Critical hits electrify the enemy for 3 s; the shock can jump to "
                    "another enemy."},
    {"LichLightning", "Adds Lightning damage. Critical hits strike extra lightning and raise your Arcane for 5 s "
                      "(stacks up to 3)."},
    {"Shielding", "Critical hits raise your Defense and Resistance for 7 s."},
    {"Defile", "Critical hits have a 50% chance to defile the enemy: it deals less damage for 10 s."},
    {"Skeletal", "Critical hits heal you for part of the damage they deal."},
    {"SearingVenom", "Adds Fire damage. Critical hits heal you for part of the damage they deal."},
    {"Bloodlust", "Widens the weapon's damage range: hits vary more and can roll much higher."},
    {"Execution", "A maximum-damage hit makes your next hit a guaranteed critical (with a short cooldown)."},
    {"Fate", "Your Critical Chance rises with your current combo count."},
    {"MightOfSaron", "Each hit adds +3% Critical Chance for 5 s, stacking. A critical hit uses up the stacks."},
    {"GazeOfSaron", "Critical hits unleash Saron's gaze: extra fire damage, stronger with more Might of Saron "
                    "stacks."},
    {"Gnomad", "Hits can trigger a random effect: burn, freeze, shock, or a double-damage knockback blast."},
    {"MidasTouch", "Hits on enemies can knock gold out of them."},
    {"BlackenedHeart", "Your Wrath does not regenerate while this is equipped (it relies on Life Steal instead)."},
    {"Mortis", "Can fire a homing soul projectile when you hit or guard with it."},
    {"Grim", "Changes how much Reaper energy you gain from hits, whatever weapon you use."},
    {"Demonheart", "Ordinary weapons you find can drop as Possessed weapons."},
    {"Hoardseeker", "Enemies you kill drop extra loot."},
    {"Blademaster", "Unlocks a set of trainer combat moves while equipped."},
};
constexpr const char* kSpecialKey = "$Item.Attributes.SpecialAbility";

// Lowercase letters and digits only: "Bheithir's Fire" and "$Item.Attributes.Legendary.BheithirsFire" (after
// the last dot) both become "bheithirsfire".
std::string Norm(const char* s) {
    std::string out;
    for (; *s; ++s)
        if (isalnum(static_cast<unsigned char>(*s))) out += static_cast<char>(tolower(static_cast<unsigned char>(*s)));
    return out;
}

const Ability* FindAbility(const char* value) {
    const char* v = value;
    if (*v == '$')
        if (const char* dot = strrchr(v, '.')) v = dot + 1;
    std::string n = Norm(v);
    if (n.empty()) return nullptr;
    for (auto& a : kAbilities)
        if (Norm(a.name) == n) return &a;
    return nullptr;
}

// ---- Game functions ------------------------------------------------------------------------------------------
// Name string handle -> C string ("" when empty), 0x1400C1BFC; resolved from its call in the list entry builder.
using CStr_t = const char*(__fastcall*)(const void* handle);
// Localization lookup (0x1400BAB90): key with or without "$" -> entry, entry+8 = the translated text (UTF-8).
// The script function Game.getLocalizedString (0x140146528) uses it the same way.
using Localize_t = bool(__fastcall*)(const char* key, void** entry);
CStr_t g_cstr = nullptr;
Localize_t g_localize = nullptr;

const char* Translate(const char* key) {
    void* entry = nullptr;
    if (!g_localize || !g_localize(key, &entry) || !entry) return nullptr;
    const char* s = *reinterpret_cast<const char* const*>(reinterpret_cast<const char*>(entry) + 8);
    return (s && *s) ? s : nullptr;
}

// The item's special ability key ($Item.Attributes.Legendary.<Name>), or "" if it has none. Same data the item
// details builder (0x1402BE52C) and its value helpers (0x1402BC560 / 0x1402BCFF0) read for the property rows.
std::string SpecialAbilityKey(const char* item) {
    int n = *reinterpret_cast<const int*>(item + 0x340);
    void* const* mods = *reinterpret_cast<void* const* const*>(item + 0x338);
    if (n <= 0 || n > 64 || !mods) return {};
    for (int i = 0; i < n; ++i) {
        const char* mod = static_cast<const char*>(mods[i]);
        if (!mod) continue;
        const char* label = g_cstr(mod + 0x330);
        if (!label || strcmp(label, kSpecialKey) != 0) continue;
        int am = *reinterpret_cast<const int*>(mod + 0x358);
        void* const* ams = *reinterpret_cast<void* const* const*>(mod + 0x350);
        if (am <= 0 || !ams || !ams[0]) continue;
        const char* key = g_cstr(static_cast<const char*>(ams[0]) + 0x38);
        if (key && *key) return key;
    }
    return {};
}

// ---- Scaleform object access (GFx 4 ObjectInterface vtable: release 0x10, GetMember 0x20, SetMember 0x28, the
// slots the builder itself calls) --------------------------------------------------------------------------------
using Value = gfx::Value;
template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }  // pData at +0x10
bool IsDObj(const Value& v) { return (v.type & 0x8F) == 10; }

void Release(Value& v) {
    if (v.objif && (v.type & 0x40))
        Slot<void(__fastcall*)(void*, Value*, void*)>(v, 0x10)(v.objif, &v, Data(v));
    v = Value();
}
bool GetMember(const Value& obj, const char* name, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, Value*, bool)>(obj, 0x20)(obj.objif, Data(obj), name,
                                                                                       &out, IsDObj(obj));
}
bool SetMember(const Value& obj, const char* name, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, const Value*, bool)>(obj, 0x28)(obj.objif, Data(obj),
                                                                                              name, &v, IsDObj(obj));
}
// Array slots (GFx 4.1 layout; ArraySize / GetElement worked in game in v1, PushBack is the builder's own call).
unsigned ArraySize(const Value& arr) {
    return Slot<unsigned(__fastcall*)(void*, void*)>(arr, 0x50)(arr.objif, Data(arr));
}
bool GetElement(const Value& arr, unsigned i, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned, Value*)>(arr, 0x60)(arr.objif, Data(arr), i, &out);
}
bool PushBack(const Value& arr, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, const Value*)>(arr, 0x78)(arr.objif, Data(arr), &v);
}
// MovieRoot::CreateArray (vtable 0x110), as the details builder calls it.
bool CreateArray(void* root, Value& out) {
    using Fn = void(__fastcall*)(void*, Value*);
    reinterpret_cast<Fn>((*reinterpret_cast<void***>(root))[0x110 / 8])(root, &out);
    return out.objif != nullptr && (out.type & 0x8F) == 9;
}
std::string MemberString(const Value& obj, const char* name) {
    Value v;
    std::string s;
    if (GetMember(obj, name, v))
        if (const char* p = v.Str()) s = p;
    Release(v);
    return s;
}

// ---- The hook --------------------------------------------------------------------------------------------------
int g_loggedMissing = 0;
bool g_loggedOnce = false;

void Augment(const char* item, Value* entry) {
    if ((entry->type & 0x8F) < 8 || !entry->objif) return;  // not an object
    std::string key = SpecialAbilityKey(item);
    if (key.empty()) return;  // no special ability: the entry stays vanilla
    const Ability* a = FindAbility(key.c_str());
    if (!a) {
        if (g_loggedMissing < 20) {
            ++g_loggedMissing;
            logger::Info("ItemHelp: no explanation for special ability \"{}\"", key);
        }
        return;
    }

    // The game's description: a translated text, or a "$" key the movie would translate. A key is translated
    // here (the movie could not translate key + our text); if that fails, the entry is left alone.
    Value cur;
    if (!GetMember(*entry, "description", cur)) return;
    std::string desc;
    bool ok = true;
    if (const char* s = cur.Str()) {
        if (*s == '$') {
            if (const char* t = Translate(s)) desc = t;
            else ok = false;
        } else {
            desc = s;
        }
    } else if ((cur.type & 0x8F) != 0) {
        ok = false;  // neither a string nor undefined: unknown, don't touch
    }
    Release(cur);
    if (!ok) return;

    const char* name = Translate(key.c_str());
    std::string text = desc;
    while (!text.empty() && (text.back() == ' ' || text.back() == '\n' || text.back() == '\r')) text.pop_back();
    if (!text.empty()) text += "\n\n";
    text += name ? name : a->name;
    text += ": ";
    text += a->text;
    SetMember(*entry, "description", Value::String(text.c_str()));  // the movie copies the string

    if (!g_loggedOnce) {
        g_loggedOnce = true;
        logger::Info("ItemHelp: explained special ability {} in an item description", a->name);
    }
}

bool SafeAugment(const void* item, Value* entry) {
    __try {
        Augment(static_cast<const char*>(item), entry);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Comparison rows ---------------------------------------------------------------------------------------------
bool g_loggedRows = false;

// Rebuilds the rows array without the rows for properties the item does not have. The new array is complete before
// it replaces the old one, so a failure part-way leaves the game's array in place.
void DropForeignRows(const char* item, Value* arr, void* root) {
    if ((arr->type & 0x8F) != 9 || !arr->objif) return;
    int nmods = *reinterpret_cast<const int*>(item + 0x340);
    void* const* mods = *reinterpret_cast<void* const* const*>(item + 0x338);
    if (nmods <= 0 || nmods > 64 || !mods) return;
    std::string labels[10];
    int nl = 0;
    for (int i = 0; i < nmods && nl < 10; ++i)  // the builder lists at most the first 10 modifiers
        if (mods[i])
            if (const char* l = g_cstr(static_cast<const char*>(mods[i]) + 0x330)) labels[nl++] = l;
    if (nl == 0) return;

    unsigned n = ArraySize(*arr);
    if (n == 0 || n > 64) return;
    bool keep[64];
    unsigned kept = 0;
    for (unsigned i = 0; i < n; ++i) {
        keep[i] = true;  // anything unreadable is kept
        Value row;
        if (GetElement(*arr, i, row) && (row.type & 0x8F) >= 8) {
            std::string name = MemberString(row, "name");
            if (!name.empty()) {
                bool own = false;
                for (int k = 0; k < nl && !own; ++k) own = labels[k] == name;
                keep[i] = own;
            }
        }
        Release(row);
        kept += keep[i];
    }
    if (kept == n || kept == 0) return;

    Value fresh;
    if (!CreateArray(root, fresh)) {
        Release(fresh);
        return;
    }
    for (unsigned i = 0; i < n; ++i) {
        if (!keep[i]) continue;
        Value row;
        bool ok = GetElement(*arr, i, row) && PushBack(fresh, row);
        Release(row);
        if (!ok) {
            Release(fresh);
            return;
        }
    }
    Release(*arr);
    *arr = fresh;  // the caller passes it to the movie and releases it
    if (!g_loggedRows) {
        g_loggedRows = true;
        logger::Info("ItemHelp: dropped {} comparison rows for properties the item does not have ({} kept)", n - kept,
                     kept);
    }
}

bool SafeDropForeignRows(const void* item, Value* arr, void* movie) {
    __try {
        void* root = *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18);
        if (root) DropForeignRows(static_cast<const char*>(item), arr, root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The item details builder: (owner, item, Value* outArray, movie, bool, bool). movie+0x18 is its MovieRoot.
void __fastcall DetailsDetour(void* owner, void* item, Value* out, void* movie, bool a, bool b) {
    g_detailsHook.call<void>(owner, item, out, movie, a, b);
    if (!item || !out || !movie) return;
    static bool logged = false;
    if (!SafeDropForeignRows(item, out, movie) && !logged) {
        logged = true;
        logger::Write("ItemHelp: exception while filtering comparison rows; panel left as the game built it");
    }
}

// ---- Active menu window ------------------------------------------------------------------------------------------
// Window objects the WindowManager handed out for the inventory name (a few: one per CharacterMenu instance), and
// the window that is in front. Pointers are only compared, never dereferenced. Game thread.
void* g_inventoryWindows[4] = {};
void* g_activeWindow = nullptr;
bool g_loggedWindow = false;

bool IsInventoryName(const char* name) { return _stricmp(name, "ui_inventory/charactermenu_inventory") == 0; }

void NoteWindow(const void* nameHandle, void* window) {
    __try {
        const char* name = g_cstr(nameHandle);
        if (!window || !name) return;
        bool inv = IsInventoryName(name);
        for (auto& w : g_inventoryWindows)
            if (w == window && !inv) w = nullptr;  // a reused pointer now holds another window
        if (!inv) return;
        for (auto& w : g_inventoryWindows)
            if (w == window) return;
        for (auto& w : g_inventoryWindows)
            if (!w) {
                w = window;
                return;
            }
        g_inventoryWindows[0] = window;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void* __fastcall WindowByNameDetour(void* wm, void** out, const void* name) {
    void* r = g_byNameHook.call<void*>(wm, out, name);
    if (out && name) NoteWindow(name, *out);
    return r;
}

void __fastcall WindowActivateDetour(void* wm, void** windowRef) {
    g_activeWindow = windowRef ? *windowRef : nullptr;  // read before the call: the callee releases the reference
    if (!g_loggedWindow && InventoryOpen()) {
        g_loggedWindow = true;
        logger::Write("ItemHelp: inventory window active (menu scrolling off there)");
    }
    g_activateHook.call<void>(wm, windowRef);
}

// The item list entry builder: (item, GFx::Value* outObject, movie).
void __fastcall EntryDetour(void* item, Value* out, void* movie) {
    g_hook.call<void>(item, out, movie);
    if (!item || !out) return;
    static bool logged = false;
    if (!SafeAugment(item, out) && !logged) {
        logged = true;
        logger::Write("ItemHelp: exception while adding an explanation; entry left as the game built it");
    }
}
}  // namespace

bool InventoryOpen() {
    if (!g_activeWindow) return false;
    for (auto w : g_inventoryWindows)
        if (w == g_activeWindow) return true;
    return false;
}

void Install() {
    uintptr_t at = memory::Resolve(patches::kItemListEntry);
    uintptr_t loc = memory::Resolve(patches::kLocalize);
    if (!at || !loc) {
        logger::Write("ItemHelp: item list builder or localization lookup not found, NOT applied");
        return;
    }
    // The builder's `call CStr` on the item name (see patches::kItemListEntryCStrCall).
    uintptr_t call = at + patches::kItemListEntryCStrCall;
    if (*reinterpret_cast<const uint8_t*>(call) != 0xE8) {
        logger::Write("ItemHelp: unexpected code in the item list builder, NOT applied");
        return;
    }
    g_cstr = reinterpret_cast<CStr_t>(memory::RelTarget(call, 1, 5));
    g_localize = reinterpret_cast<Localize_t>(loc);
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&EntryDetour));
    if (!g_hook) logger::Info("ItemHelp: failed to hook {:#x}", at);

    if (uintptr_t d = memory::Resolve(patches::kItemDetails)) {
        g_detailsHook = safetyhook::create_inline(reinterpret_cast<void*>(d), reinterpret_cast<void*>(&DetailsDetour));
        if (!g_detailsHook) logger::Info("ItemHelp: failed to hook {:#x}", d);
    }
    uintptr_t byName = memory::Resolve(patches::kWindowByName), activate = memory::Resolve(patches::kWindowActivate);
    if (byName && activate) {
        g_byNameHook =
            safetyhook::create_inline(reinterpret_cast<void*>(byName), reinterpret_cast<void*>(&WindowByNameDetour));
        if (g_byNameHook)
            g_activateHook = safetyhook::create_inline(reinterpret_cast<void*>(activate),
                                                       reinterpret_cast<void*>(&WindowActivateDetour));
    }
    logger::Info("ItemHelp: installed (description {}, comparison rows {}, window tracking {})", g_hook ? "on" : "off",
                 g_detailsHook ? "on" : "off", g_activateHook ? "on" : "off");
}
}  // namespace fixes::itemhelp
