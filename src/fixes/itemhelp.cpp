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
SafetyHookInline g_hook;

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
    if (!g_hook) {
        logger::Info("ItemHelp: failed to hook {:#x}", at);
        return;
    }
    logger::Info("ItemHelp: installed");
}
}  // namespace fixes::itemhelp
