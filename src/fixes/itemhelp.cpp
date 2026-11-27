// Explains item properties in the item info panels (inventory, merchant, chronicle, tome, quick menu).
//
// The game lists an item's properties (Damage, Critical Damage, Special Ability: Bheithir's Fire, ...) but never
// says what they do. All those screens get the property rows from one native function, the item details
// builder (0x1402BE52C, see docs/item-property-help.md): it fills a Scaleform array with one object per row,
// { name: "$Item.Attributes.CriticalDamage", attributeID, value: "+150%", possessable, diff }, which the
// screen's getItemDetails callback then passes to the movie with Invoke. The names are the game's localization
// keys (the movie translates them), so they identify the property in every language.
//
// After the builder runs, DS2Fix appends rows that explain the properties shown:
//   - the item's named special ability (always): what it does, with the trigger chance and duration taken from
//     the game data (media\scripts.obsp), e.g. "10% chance per hit, and every critical hit, to set the enemy on
//     fire for 5 s";
//   - the regular properties (Life Steal, Critical Chance, ...), one short line each ([ItemHelp] Stats = 1).
// Rows are appended at the end and their text is plain English (no "$" key); the row count is kept at or below
// kMaxRows (the builder itself never makes more than 10 property rows). If anything is missing (not an array,
// a row without a name) the panel is left as the game built it.

#include "fixes/itemhelp.h"

#include <windows.h>
#include <cctype>
#include <cstring>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::itemhelp {
namespace {
constexpr unsigned kMaxRows = 10;   // rows the panel is assumed to show (the builder caps properties at 10)
constexpr size_t kWrap = 36;        // characters per explanation row

SafetyHookInline g_hook;
bool g_stats = true;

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

// Regular properties, by localization key. Short: one or two rows each.
struct Stat {
    const char* key;
    const char* text;
};
constexpr Stat kStats[] = {
    {"$Item.Attributes.Strength", "Strength: raises weapon damage."},
    {"$Item.Attributes.Defense", "Defense: less physical damage taken."},
    {"$Item.Attributes.Arcane", "Arcane: raises Wrath skill damage."},
    {"$Item.Attributes.Resistance", "Resistance: less elemental damage taken."},
    {"$Item.Attributes.Health", "Health: raises your maximum health."},
    {"$Item.Attributes.Wrath", "Wrath: raises your maximum Wrath."},
    {"$Item.Attributes.CriticalChance", "Critical Chance: chance for a hit to be a critical hit."},
    {"$Item.Attributes.CriticalDamage", "Critical Damage: extra damage dealt by critical hits."},
    {"$Item.Attributes.ArcaneCriticalChance", "Arcane Crit Chance: chance for a Wrath skill hit to be critical."},
    {"$Item.Attributes.ArcaneCriticalDamage", "Arcane Crit Damage: extra damage of critical skill hits."},
    {"$Item.Attributes.HealthSteal", "Life Steal: heals you for this % of the damage you deal."},
    {"$Item.Attributes.WrathSteal", "Wrath Steal: restores Wrath by this % of the damage you deal."},
    {"$Item.Attributes.HealthRegen", "Health Regen: health refills slowly over time."},
    {"$Item.Attributes.WrathRegen", "Wrath Regen: Wrath refills slowly over time."},
    {"$Item.Attributes.ReaperRegen", "Reaper Regen: Reaper energy refills slowly over time."},
    {"$Item.Attributes.HealthPerHit", "Health per Hit: health gained on each hit."},
    {"$Item.Attributes.WrathPerHit", "Wrath per Hit: Wrath gained on each hit."},
    {"$Item.Attributes.ReaperEnergyPerHit", "Reaper Energy per Hit: Reaper form energy gained on each hit."},
    {"$Item.Attributes.HealthPerKill", "Health per Kill: health gained for each kill."},
    {"$Item.Attributes.WrathPerKill", "Wrath per Kill: Wrath gained for each kill."},
    {"$Item.Attributes.ReaperEnergyPerKill", "Reaper Energy per Kill: Reaper energy gained per kill."},
    {"$Item.Attributes.HealthOnCrit", "Health on Crit: health gained on each critical hit."},
    {"$Item.Attributes.WrathOnCrit", "Wrath on Crit: Wrath gained on each critical hit."},
    {"$Item.Attributes.ReaperEnergyOnCrit", "Reaper Energy on Crit: energy gained on critical hits."},
    {"$Item.Attributes.HealthOnExecution", "Health on Execution: health gained per execution."},
    {"$Item.Attributes.WrathOnExecution", "Wrath on Execution: Wrath gained per execution."},
    {"$Item.Attributes.ReaperEnergyOnExecution", "Reaper Energy on Execution: energy gained per execution."},
    {"$Item.Attributes.ReaperEnergy", "Reaper Energy: raises your maximum Reaper energy."},
    {"$Item.Attributes.FireDamage", "Fire Damage: extra Fire damage on each hit; can set enemies on fire."},
    {"$Item.Attributes.InfernoDamage", "Inferno: extra Fire damage on each hit; can set enemies on fire."},
    {"$Item.Attributes.OmegaFire", "Omega Fire: extra Fire damage on each hit; can set enemies on fire."},
    {"$Item.Attributes.IceDamage", "Ice Damage: extra Ice damage on each hit; can slow or freeze."},
    {"$Item.Attributes.FrostDamage", "Frost Damage: extra Ice damage on each hit; can slow or freeze."},
    {"$Item.Attributes.LightningDamage", "Lightning Damage: extra Lightning damage; can shock enemies."},
    {"$Item.Attributes.ShockDamage", "Shock Damage: extra Lightning damage; can shock enemies."},
    {"$Item.Attributes.ElementalDamageMod", "Elemental Damage: boosts all Fire, Ice and Lightning damage."},
    {"$Item.Attributes.DamageMod", "Damage bonus: boosts all damage you deal."},
    {"$Item.Attributes.MeleeDamageMod", "Melee Damage: boosts damage of melee hits."},
    {"$Item.Attributes.ScytheDamageMod", "Scythe Damage: boosts damage of scythe hits."},
    {"$Item.Attributes.RangedDamage", "Ranged Damage: extra damage for Redemption (the pistol)."},
    {"$Item.Attributes.RangedDamageMod", "Ranged Damage: boosts Redemption (pistol) damage."},
    {"$Item.Attributes.StrengthBonus", "Strength Bonus: boosts how much your Strength adds."},
    {"$Item.Attributes.PiercingDamage", "Piercing Damage: damage that goes through armor."},
    {"$Item.Attributes.ExecutionChance", "Execution Chance: chance a hit triggers an instant-kill execution."},
    {"$Item.Attributes.KnockbackBonus", "Knockback: hits push enemies back farther."},
    {"$Item.Attributes.Thorns", "Thorns: enemies that hit you take damage back."},
    {"$Item.Attributes.SnareResistance", "Snare Resistance: slows and holds on you are shorter."},
    {"$Item.Attributes.GiltFound", "Gilt Found: more gold from enemies and chests."},
    {"$Item.Attributes.HealingBonus", "Healing Bonus: heals (potions, Life Steal) restore more."},
    {"$Item.Attributes.WrathCost", "Wrath Cost: your Wrath skills cost less Wrath."},
    {"$Item.Attributes.Experience", "Experience: more experience from kills."},
    {"$Item.Attributes.AltFormDefense", "Reaper Defense: less damage taken in Reaper form."},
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

const Stat* FindStat(const char* key) {
    for (auto& s : kStats)
        if (_stricmp(s.key, key) == 0) return &s;
    return nullptr;
}

std::vector<std::string> Wrap(const char* text, size_t width) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flushWord = [&] {
        if (word.empty()) return;
        if (!line.empty() && line.size() + 1 + word.size() > width) {
            lines.push_back(line);
            line.clear();
        }
        if (!line.empty()) line += ' ';
        line += word;
        word.clear();
    };
    for (const char* p = text; *p; ++p) {
        if (*p == ' ') flushWord();
        else word += *p;
    }
    flushWord();
    if (!line.empty()) lines.push_back(line);
    return lines;
}

// ---- Scaleform object access (GFx 4 ObjectInterface vtable; offsets verified against the builder's own calls:
// release 0x10, GetMember 0x20, SetMember 0x28, PushBack 0x78; the array slots in between follow the GFx 4.1
// layout) ------------------------------------------------------------------------------------------------------
using Value = gfx::Value;
template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }  // pData at +0x10
bool IsDObj(const Value& v) { return (v.type & 0x8F) == 10; }
bool IsManaged(const Value& v) { return (v.type & 0x40) != 0; }

void Release(Value& v) {
    if (v.objif && IsManaged(v))
        Slot<void(__fastcall*)(void*, Value*, void*)>(v, 0x10)(v.objif, &v, Data(v));
    v = Value();
}
unsigned ArraySize(const Value& arr) {
    return Slot<unsigned(__fastcall*)(void*, void*)>(arr, 0x50)(arr.objif, Data(arr));
}
bool GetElement(const Value& arr, unsigned i, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned, Value*)>(arr, 0x60)(arr.objif, Data(arr), i, &out);
}
bool PushBack(const Value& arr, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, const Value*)>(arr, 0x78)(arr.objif, Data(arr), &v);
}
bool GetMember(const Value& obj, const char* name, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, Value*, bool)>(obj, 0x20)(obj.objif, Data(obj), name,
                                                                                       &out, IsDObj(obj));
}
bool SetMember(const Value& obj, const char* name, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, const Value*, bool)>(obj, 0x28)(obj.objif, Data(obj),
                                                                                              name, &v, IsDObj(obj));
}
// MovieRoot::CreateObject (vtable 0x108), as the builder calls it.
bool CreateObject(void* root, Value& out) {
    using Fn = void(__fastcall*)(void*, Value*, const char*, const Value*, unsigned);
    reinterpret_cast<Fn>((*reinterpret_cast<void***>(root))[0x108 / 8])(root, &out, nullptr, nullptr, 0);
    return out.objif != nullptr && (out.type & 0x8F) >= 8;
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
int g_loggedValues = 0;
bool g_loggedOnce = false;

void AddRow(void* root, const Value& arr, const std::string& text) {
    Value row;
    if (!CreateObject(root, row)) return;
    SetMember(row, "name", Value::String(text.c_str()));
    Value id;
    id.type = 3;  // int, like the builder's attributeID
    id.i = -1;
    SetMember(row, "attributeID", id);
    SetMember(row, "value", Value::String(""));
    PushBack(arr, row);
    Release(row);
}

void Augment(void* root, Value* arr) {
    if ((arr->type & 0x8F) != 9 || !arr->objif) return;  // not an array
    unsigned n = ArraySize(*arr);
    if (n == 0 || n >= kMaxRows) return;

    std::vector<std::string> special, stats;
    std::vector<std::string> seen;
    for (unsigned i = 0; i < n; ++i) {
        Value row;
        if (!GetElement(*arr, i, row)) continue;
        if ((row.type & 0x8F) >= 8) {
            std::string name = MemberString(row, "name");
            if (name == kSpecialKey) {
                std::string value = MemberString(row, "value");
                if (const Ability* a = FindAbility(value.c_str())) {
                    for (auto& l : Wrap(a->text, kWrap)) special.push_back(l);
                } else if (g_loggedValues < 20) {
                    ++g_loggedValues;
                    logger::Info("ItemHelp: no explanation for special ability \"{}\"", value);
                }
            } else if (g_stats && !name.empty()) {
                bool dup = false;
                for (auto& s : seen) dup |= (s == name);
                if (!dup) {
                    seen.push_back(name);
                    if (const Stat* s = FindStat(name.c_str()))
                        for (auto& l : Wrap(s->text, kWrap)) stats.push_back(l);
                }
            }
        }
        Release(row);
    }

    unsigned added = 0;
    for (auto* list : {&special, &stats})
        for (auto& line : *list) {
            if (n + added >= kMaxRows) break;
            AddRow(root, *arr, line);
            ++added;
        }
    if (added && !g_loggedOnce) {
        g_loggedOnce = true;
        logger::Info("ItemHelp: added {} explanation rows to an item panel ({} property rows)", added, n);
    }
}

bool SafeAugment(void* movie, Value* out) {
    __try {
        void* root = *reinterpret_cast<void**>(reinterpret_cast<char*>(movie) + 0x18);
        if (root) Augment(root, out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The item details builder: (owner, item, Value* outArray, movie, bool, bool). movie+0x18 is its MovieRoot.
void __fastcall DetailsDetour(void* owner, void* item, Value* out, void* movie, bool a, bool b) {
    g_hook.call<void>(owner, item, out, movie, a, b);
    if (!out || !movie) return;
    static bool logged = false;
    if (!SafeAugment(movie, out) && !logged) {
        logged = true;
        logger::Write("ItemHelp: exception while adding explanations; panel left as the game built it");
    }
}
}  // namespace

void Reload() { g_stats = config::GetBool(L"ItemHelp", L"Stats", true); }

void Install() {
    Reload();
    uintptr_t at = memory::Resolve(patches::kItemDetails);
    if (!at) {
        logger::Write("ItemHelp: item details builder not found, NOT applied");
        return;
    }
    g_hook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&DetailsDetour));
    if (!g_hook) {
        logger::Info("ItemHelp: failed to hook {:#x}", at);
        return;
    }
    logger::Info("ItemHelp: installed (stat explanations {})", g_stats ? "on" : "off");
}
}  // namespace fixes::itemhelp
