#pragma once
// Possessed weapon sacrifice: special ability carry-over (src/fixes/sacrifice.cpp). The decisions and the player-facing
// texts, pure and unit tested (tests/test_sacrifice.cpp) without a game.
//
// When a weapon with a special ability (an item modifier labelled $Item.Attributes.SpecialAbility, ability key
// $Item.Attributes.Legendary.<Name>) is fed to a possessed weapon, there is a small chance (kChance, 10 %)
// that the possessed weapon gains that ability. Two kinds of abilities:
//   - data abilities (Lich Lightning, Bheithir's Fire, ...): what they do is in the modifier itself (attributes and
//     combat effects), so the copied modifier does it;
//   - script abilities (Midas Touch, Execution, Fate, ...): the modifier is only the label; the effect is in the
//     source weapon's (or talisman's) script class (onEquip attaches it as an event handler of its owner, then
//     onHitVictim / onKilled / ... do the work). For those the copied modifier names the ability and DS2Fix runs that
//     script class for the possessed weapon (src/fixes/sacrificescript.cpp); ScriptSource gives the class.
// Not when the possessed weapon already has that ability, or already shows kMaxRows attribute rows (stats such as
// Damage, Critical Chance, Fire Damage plus any special ability rows: every row its item panel lists; the rule,
// 2026-12-02, replacing a limit of 4 special abilities).

#include <cctype>
#include <cstring>
#include <string>
#include <string_view>

namespace sacrificelogic {

constexpr int kMaxRows = 4;  // attribute rows the possessed weapon may have before an ability can't carry over
constexpr int kChance = 10;  // percent (fixed: low so possessed weapons don't get overpowered)
constexpr int kMinChance = 1, kMaxChance = 100;

// Script abilities: the item class whose script does the work (docs/development.md, "Special abilities: what the data says", scripts.obsp).
// Midas Touch has two sources (Goldbringer, a scythe; Belial's polearm): the class whose weapon slot matches the
// possessed weapon is used, because those scripts only act on hits made with a weapon of their own type.
struct ScriptAbility {
    const char* name;       // key suffix
    const char* primary;    // class for a possessed primary weapon (scythe)
    const char* secondary;  // class for a possessed secondary weapon (nullptr = same as primary)
};
inline constexpr ScriptAbility kScriptAbilities[] = {
    {"MidasTouch", "weapons/weapon_scythe_goldbringer", "weapons/weapon_polearm_belial"},
    {"Execution", "weapons/weapon_claws_executioners_hooks", nullptr},
    {"Fate", "weapons/weapon_scythe_guillotine", nullptr},
    {"MightOfSaron", "weapons/weapon_gauntlets_fists_of_saron", nullptr},
    {"GazeOfSaron", "weapons/weapon_gauntlets_fists_of_saron", nullptr},
    {"Gnomad", "weapons/weapon_scythe_gnomad", nullptr},
    {"Mortis", "weapons/weapon_buckler_mortis", nullptr},
    {"Skeletal", "weapons/weapon_axe_skeletal_axe", nullptr},
    {"SearingVenom", "weapons/weapon_claws_achidnas_fangs", nullptr},
    {"DarkTalons", "weapons/weapon_claws_dark_talons", nullptr},
    {"BlackenedHeart", "weapons/weapon_scythe_black_demise", nullptr},
    {"Grim", "items/talisman_grim", nullptr},
    {"Demonheart", "items/talisman_demonheart", nullptr},
    {"Hoardseeker", "items/talisman_hoardseeker", nullptr},
    {"Blademaster", "items/talisman_blademaster", nullptr},
};

// "$Item.Attributes.Legendary.MidasTouch" -> "MidasTouch" (text after the last dot; the whole text without one).
inline std::string AbilityName(const char* key) {
    if (!key) return {};
    const char* dot = std::strrchr(key, '.');
    return dot ? std::string(dot + 1) : std::string(key);
}

// The script class that carries this ability (nullptr: a data ability, or unknown). `primarySlot`: the possessed
// weapon is a primary weapon.
inline const char* ScriptSource(const char* key, bool primarySlot) {
    std::string n = AbilityName(key);
    for (auto& a : kScriptAbilities)
        if (n == a.name) return (!primarySlot && a.secondary) ? a.secondary : a.primary;
    return nullptr;
}
inline bool IsScriptAbility(const char* key) { return ScriptSource(key, true) != nullptr; }

// Can this ability be carried over: a plain ItemModifier (not a scripted modifier subclass) that either carries its
// effect (an attribute or a combat effect: `functional`) or names a script ability DS2Fix can run.
inline bool Transferable(const char* key, bool functional, bool plainModifier) {
    return plainModifier && (functional || IsScriptAbility(key));
}

inline int ClampChance(int pct) { return pct < kMinChance ? kMinChance : pct > kMaxChance ? kMaxChance : pct; }

// A roll in [0, 100) succeeds when it is below the chance in percent.
inline bool RollWins(int roll, int chancePct) { return roll >= 0 && roll < ClampChance(chancePct); }

enum class Verdict {
    kNotTransferable,  // script ability / nothing to copy
    kAlreadyHas,       // the possessed weapon has this ability
    kFull,             // the possessed weapon already shows kMaxRows attribute rows
    kLost,             // the roll failed
    kCarriedOver,      // the roll won: copy the ability
};

// One sacrificed ability. `rows` = attribute rows the possessed weapon shows now (stats and special abilities);
// `roll` in [0, 100).
inline Verdict Decide(bool transferable, bool alreadyHas, int rows, int chancePct, int roll) {
    if (!transferable) return Verdict::kNotTransferable;
    if (alreadyHas) return Verdict::kAlreadyHas;
    if (rows >= kMaxRows) return Verdict::kFull;
    return RollWins(roll, chancePct) ? Verdict::kCarriedOver : Verdict::kLost;
}

inline const char* VerdictName(Verdict v) {
    switch (v) {
        case Verdict::kNotTransferable: return "can't carry over";
        case Verdict::kAlreadyHas: return "already has it";
        case Verdict::kFull: return "weapon full";
        case Verdict::kLost: return "no luck";
        case Verdict::kCarriedOver: return "carried over";
    }
    return "?";
}

// The line in the sacrifice panel for the highlighted item (empty: no line). `ability` is the shown ability name.
inline std::string NoteText(bool hasAbility, bool transferable, bool alreadyHas, int rows,
                            const std::string& ability, int chancePct) {
    if (!hasAbility) return {};
    if (!transferable) return ability + " can't carry over";
    if (alreadyHas) return "Your possessed weapon already has " + ability;
    if (rows >= kMaxRows)
        return ability + " can't carry over: the weapon already has " + std::to_string(kMaxRows) + " attributes";
    return std::to_string(ClampChance(chancePct)) + "% chance that " + ability + " carries over";
}

// Warning before a sacrifice. The game asks only before a possessed weapon is sacrificed: the sacrifice screen calls
// the inventory script's needsFeedConfirmation(container, index), which answers Game.isPossessed(item), and on true
// confirmFeedOperation opens the game's popup ($UI.FeedItem.Header / $UI.FeedItem.Confirmation, Yes / No). Legendaries
// (items with a special ability, which only DS2Fix puts in the list) got no question. DS2Fix answers true for them,
// so the same popup comes, with WarnText as its text. Possessed weapons keep the game's own text.
inline bool WarnBeforeSacrifice(bool enabled, bool possessed, bool hasAbility) {
    return enabled && !possessed && hasAbility;
}

// The popup text for a legendary (same cases as NoteText; `ability` is the shown ability name).
inline std::string WarnText(bool transferable, bool alreadyHas, int rows, const std::string& ability,
                            int chancePct) {
    std::string s = "This is a legendary item: sacrificing it destroys it. ";
    if (!transferable) s += ability + " can't carry over.";
    else if (alreadyHas) s += "Your possessed weapon already has " + ability + ", so it won't carry over.";
    else if (rows >= kMaxRows)
        s += ability + " can't carry over: your possessed weapon already has " + std::to_string(kMaxRows) +
             " attributes.";
    else
        s += "Its special ability, " + ability + ", has a " + std::to_string(ClampChance(chancePct)) +
             "% chance to carry over.";
    return s + " Sacrifice it?";
}

// The game's question before a possessed item is sacrificed, for armor ("" = no "Weapon" in it: another language, left alone).
inline std::string ArmorQuestion(std::string text) {
    constexpr std::string_view kGame = "Possessed Weapon";
    size_t at = text.find(kGame);
    return at == std::string::npos ? std::string{} : text.replace(at, kGame.size(), "Possessed Armor piece");
}

// For the popup's htmlText field: & < > as entities.
inline std::string HtmlEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}

// Where the panel note goes. The candidate's rows are two columns of three (rows 1-3 left, 4-6 right; the movie fills
// them in order). Under the rows the panel's dark area ends right below row 3 (in-game screenshot: the note under three
// rows sat on the frame's lower edge), so the note goes into the free right column: beside row 1 when no right row
// is shown, else under the lowest shown right row, as wide as that column. Only with all six rows shown does it go
// under them, across both columns (the caller shrinks the font if it runs past the panel). x / y / w of the field.
struct NoteRow {
    double x = 0, y = 0, w = 0, h = 0;
    bool ok = false;       // position readable
    bool visible = false;  // shown
};
struct NoteSpot {
    double x = 0, y = 0, w = 0;
    bool beside = false;  // in the right column
};
inline NoteSpot PlaceNote(const NoteRow (&rows)[6], double panelRight, double margin, double gap, double fallbackY,
                          double fallbackX) {
    NoteSpot s;
    double left = 1e9, right = -1e9, bottom = 0, rightBottom = 0;
    int rightShown = 0;
    for (int i = 0; i < 6; ++i) {
        const NoteRow& r = rows[i];
        if (!r.ok) continue;
        left = left < r.x ? left : r.x;
        right = right > r.x + r.w ? right : r.x + r.w;
        if (!r.visible) continue;
        bottom = bottom > r.y + r.h ? bottom : r.y + r.h;
        if (i >= 3) {
            ++rightShown;
            rightBottom = rightBottom > r.y + r.h ? rightBottom : r.y + r.h;
        }
    }
    double maxR = panelRight - margin;
    if (rightShown < 3 && rows[3].ok && rows[0].ok && rows[3].x > rows[0].x) {
        s.beside = true;
        s.x = rows[3].x;
        s.y = rightShown == 0 ? rows[0].y : rightBottom + gap;
        double colR = rows[3].x + rows[3].w;
        s.w = (colR < maxR ? colR : maxR) - s.x;
        return s;
    }
    if (left > right) {
        left = fallbackX;
        right = maxR;
    }
    s.x = left;
    s.y = (bottom > 0 ? bottom : fallbackY) + gap;
    s.w = (right < maxR ? right : maxR) - left;
    return s;
}

// The second place for the note, when it doesn't fit under the rows inside the panel's inner area (six rows shown:
// under them only ~10 px are left above the frame, and a backing drawn past it showed as a strip below the box): the
// header line's free right part, beside the candidate's name, where the game puts its level requirement. From
// `titleRight` + `gap` (at least the right column's x) to the inner right edge (`panelRight` - `inset`), from the
// header's top to the first row's top. `ok` when it is at least kHeaderMinW wide and 10 px high.
constexpr double kHeaderMinW = 80;
struct HeaderArea {
    double x = 0, y = 0, w = 0, h = 0;
    bool ok = false;
};
inline HeaderArea HeaderSpot(double titleRight, double columnX, double panelRight, double inset, double top,
                             double bottom, double gap) {
    HeaderArea a;
    a.x = titleRight + gap > columnX ? titleRight + gap : columnX;
    a.y = top;
    a.w = panelRight - inset - a.x;
    a.h = bottom - top;
    a.ok = a.w >= kHeaderMinW && a.h >= 10;
    return a;
}

// Special abilities after the stats (the item panel lists an item's modifiers in list order; a possessed weapon's
// level-ups append stats after a carried-over ability). Moves every entry `isAbility` picks to the end, keeping the
// order within both groups. Returns how many abilities were moved (0: already in order, nothing changed). Up to 64.
template <class T, class IsAbility>
int AbilitiesLast(T* list, int count, IsAbility isAbility) {
    if (!list || count < 2 || count > 64) return 0;
    T others[64], abilities[64];
    int no = 0, na = 0;
    bool outOfPlace = false;
    for (int i = 0; i < count; ++i) {
        if (isAbility(list[i])) {
            abilities[na++] = list[i];
        } else {
            others[no++] = list[i];
            outOfPlace = outOfPlace || na > 0;  // a stat after an ability
        }
    }
    if (!outOfPlace) return 0;
    for (int i = 0; i < no; ++i) list[i] = others[i];
    for (int i = 0; i < na; ++i) list[no + i] = abilities[i];
    return na;
}

// The possessed weapon's level-up preview: entries of 4 ints {attributeId, now, attributeId, next}. Entries without an
// attribute (id < 0: a special ability's label attribute, shown as "INVALID ID -1 > -1") are taken out, the others
// keep their order. Returns the new count.
inline int DropInvalidPassives(int* entries, int count) {
    if (!entries || count <= 0) return count < 0 ? 0 : count;
    int kept = 0;
    for (int i = 0; i < count; ++i) {
        if (entries[i * 4] < 0) continue;
        if (kept != i)
            for (int k = 0; k < 4; ++k) entries[kept * 4 + k] = entries[i * 4 + k];
        ++kept;
    }
    return kept;
}

// ---- Does a carried-over ability fire in combat (src/fixes/sacrificefire.cpp) ----------------------------------------
// How each ability shows that it worked (docs/development.md, "Special abilities: what the data says"): most data abilities apply an
// enhancement (a timed effect item) to the enemy or to Death through their combat effect: `effect` is a part of that
// enhancement's class name, `trigger` what it rolls on and `chancePct` its chance there. Script abilities run their
// source script's handlers (onHitVictim, ...); some of them also apply an enhancement (Execution, Might of Saron).
enum class Trigger { Hit, Crit, Script };
struct FireSpec {
    const char* name;    // key suffix ($Item.Attributes.Legendary.<name>)
    const char* effect;  // part of the enhancement class it applies (nullptr: none to watch)
    Trigger trigger;
    int chancePct;       // per hit / crit (Script: unused)
};
inline constexpr FireSpec kFireSpecs[] = {
    {"Defile", "enhancement_elemental_defile", Trigger::Crit, 50},
    {"BheithirsFire", "enhancement_elemental_fire_bheithirtalons", Trigger::Hit, 10},
    {"Demonfire", "enhancement_elemental_demonfire", Trigger::Crit, 100},
    {"Lifebane", "enhancement_elemental_lifebane", Trigger::Hit, 100},
    {"Absolution", "enhancement_elemental_absolution", Trigger::Hit, 20},
    {"Arcing", "enhancement_elemental_storming", Trigger::Crit, 100},
    {"StaticShock", "enhancement_elemental_static_shock", Trigger::Crit, 100},
    {"LichLightning", "enhancement_lich_spines_buff", Trigger::Crit, 100},
    {"Shielding", "enhancement_sunder_buff", Trigger::Crit, 100},
    {"Execution", "enhancement_executioner_buff", Trigger::Script, 0},
    {"MightOfSaron", "enhancement_might_of_saron_buff", Trigger::Script, 0},
    {"Fate", "enhancement_guillotine_buff", Trigger::Script, 0},
};

// The spec for an ability key ("$Item.Attributes.Legendary.Defile" or "Defile"). Script abilities without an
// enhancement to watch get {name, nullptr, Script, 0}; a data ability not in the table gets name nullptr.
inline FireSpec FireSpecFor(const char* key) {
    std::string n = AbilityName(key);
    for (auto& f : kFireSpecs)
        if (n == f.name) return f;
    for (auto& a : kScriptAbilities)
        if (n == a.name) return {a.name, nullptr, Trigger::Script, 0};
    return {nullptr, nullptr, Trigger::Hit, 0};
}

// An enhancement class name (e.g. "items/enhancement_elemental_defile") is the one `spec` applies.
inline bool EffectMatches(const FireSpec& spec, const char* cls) {
    return spec.effect && cls && std::strstr(cls, spec.effect) != nullptr;
}

// What starts a script ability: the event its source script handles and the check the script makes before it acts
// (scripts.obsp: handler names and the strings of each handler's condition; "this weapon's type" = the hit's WType
// against the script item's Description.WeaponType, which DS2Fix points at the possessed weapon's). Fate, Execution
// and Might of Saron add their buff items to Death's inventory themselves (getInventory().addItem; Fate once on equip,
// then on each qualifying hit `mBuffItem.Level = getCurrentComboCount()` and executeEvent("updateMods")), so the
// Enhancement apply never sees them: what proves them is the script doing something while its handler runs.
enum class ScriptEvent { Hit, Kill, Equip };
struct ScriptTrigger {
    const char* name;  // key suffix
    ScriptEvent event;
    const char* when;  // the condition, as the log names it
};
inline constexpr ScriptTrigger kScriptTriggers[] = {
    {"MidasTouch", ScriptEvent::Hit, "a hit on a monster with this weapon's type, then its gilt roll"},
    {"Execution", ScriptEvent::Hit, "a max-damage hit on a monster with this weapon's type"},
    {"Fate", ScriptEvent::Hit, "a hit on a monster with this weapon's type (the buff's level follows the combo)"},
    {"MightOfSaron", ScriptEvent::Hit, "a hit on a monster"},
    {"GazeOfSaron", ScriptEvent::Hit, "a critical hit on a monster with Might of Saron stacks"},
    {"Gnomad", ScriptEvent::Hit, "a hit with this weapon's type, then its roll"},
    {"Mortis", ScriptEvent::Hit, "a hit with this weapon's type, then its roll"},
    {"Skeletal", ScriptEvent::Hit, "a critical hit with this weapon's type"},
    {"SearingVenom", ScriptEvent::Hit, "a critical hit on a monster"},
    {"DarkTalons", ScriptEvent::Hit, "a hit with this weapon's type"},
    {"BlackenedHeart", ScriptEvent::Equip, "being equipped"},
    {"Grim", ScriptEvent::Equip, "being equipped"},
    {"Demonheart", ScriptEvent::Equip, "being equipped"},
    {"Hoardseeker", ScriptEvent::Kill, "a kill"},
    {"Blademaster", ScriptEvent::Equip, "being equipped"},
};
// The trigger of a script ability (name nullptr: not a script ability).
inline ScriptTrigger ScriptTriggerFor(const char* key) {
    std::string n = AbilityName(key);
    for (auto& t : kScriptTriggers)
        if (n == t.name) return t;
    return {nullptr, ScriptEvent::Hit, ""};
}
// The buff item a script class adds to its owner's inventory in onEquip and removes in onUnequip (nullptr: none).
// Only the Guillotine (Fate) keeps one for as long as it is equipped; Execution and Might of Saron add theirs per hit
// and their own scripts take them away again (by type on the next crit, clearAllItems), so those can't pile up. The
// buff item is saved with the inventory, so every onEquip without its onUnequip leaves one more in the save (v0.6:
// one per load and per Soul Splitter switch; a report save had 134).
inline const char* EquipBuff(const char* scriptClass) {
    return scriptClass && std::strcmp(scriptClass, "weapons/weapon_scythe_guillotine") == 0
               ? "items/enhancement_guillotine_buff"
               : nullptr;
}

// The handler that event reaches ("onHitVictim", "onKilled"; nullptr for Equip).
inline const char* ScriptHandler(ScriptEvent e) {
    return e == ScriptEvent::Hit ? "onHitVictim" : e == ScriptEvent::Kill ? "onKilled" : nullptr;
}

// Expected to fire but doesn't: `attempts` = crits (Crit), hits (Hit) or hits for a script ability's handler calls
// (Script, chance 100: every hit reaches onHitVictim). True when at least kBrokenExpected fires were expected and
// none came.
constexpr int kBrokenExpected = 10;
inline bool LooksBroken(int attempts, int fires, int chancePct) {
    if (fires > 0 || attempts <= 0 || chancePct <= 0) return false;
    return attempts * ClampChance(chancePct) >= kBrokenExpected * 100;
}

inline std::string CountText(int n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

// The minute line of a data ability: was its trigger met, and did it fire as often as its chance says ("Defile:
// trigger (critical hit) met 12 times in the last minute, fired 6 times (50% chance: about 6 expected)").
inline std::string DataRateText(const std::string& label, Trigger t, int attempts, int fires, int chancePct) {
    std::string s = label + ": trigger (" + (t == Trigger::Crit ? "critical hit" : "hit") + ") met " +
                    CountText(attempts, "time", "times") + " in the last minute, fired " +
                    CountText(fires, "time", "times");
    if (chancePct > 0)
        s += " (" + std::to_string(chancePct) + "% chance: about " +
             std::to_string((attempts * ClampChance(chancePct) + 50) / 100) + " expected)";
    return s;
}

// The minute line of a script ability started by hits or kills: how many of them reached its script and on how many
// its own condition passed (it did something while its handler ran). `visible` false: what the script does can't be
// seen (the script call hook is missing). ("Fate: its script got 22 of 22 hits in the last minute; trigger (a hit on
// a monster ...) met on 18 of them")
inline std::string ScriptRateText(const std::string& label, ScriptEvent e, int events, int calls, int acted,
                                  bool visible, const char* when) {
    const char* what = e == ScriptEvent::Kill ? "kills" : "hits";
    std::string s = label + ": its script got " + std::to_string(calls) + " of " + std::to_string(events) + " " + what +
                    " in the last minute; trigger (" + (when ? when : "?") + ") ";
    if (!visible) return s + "can't be checked";
    return s + "met on " + std::to_string(acted) + " of them";
}

// The warning when a script ability's handler got none of the events: DS2Fix's copy of the script isn't attached
// ("Fate: its script got 0 of 18 hits - not running?").
inline std::string ScriptMissText(const std::string& label, ScriptEvent e, int events) {
    return label + ": its script got 0 of " + std::to_string(events) + (e == ScriptEvent::Kill ? " kills" : " hits") +
           " - not running?";
}

// The warning line when LooksBroken ("Defile: 0 fires in 30 crits - not working?").
inline std::string BrokenText(const std::string& label, Trigger t, int attempts) {
    const char* what = t == Trigger::Crit ? (attempts == 1 ? " crit" : " crits") : (attempts == 1 ? " hit" : " hits");
    return label + ": 0 fires in " + std::to_string(attempts) + what + " - not working?";
}

// Possessed weapon level count through drop and pickup (vanilla exploit). The weapon's PossessedItemComponent keeps
// the level (+0x1C, from the item level up to the cap) and the cap (+0x20, item level + kPossessedLevels; a level-up
// past the cap is refused). EquippableItem::onPickup sets both again from the item level, so a dropped and picked up
// weapon starts over at 0 of kPossessedLevels levels while keeping the stats it gained. Given the component before
// and after the pickup, the level it should have: the levels it had gained (level - (cap - kPossessedLevels), 0 to
// kPossessedLevels) on top of the level the pickup set, never past the new cap and never below what the game set.
constexpr int kPossessedLevels = 5;  // `add eax, 5` in onPickup (patches::kPossessedPickup)

inline int GainedLevels(int level, int cap) {
    int g = level - (cap - kPossessedLevels);
    return g < 0 ? 0 : g > kPossessedLevels ? kPossessedLevels : g;
}

inline int PickupLevel(int oldLevel, int oldCap, int newLevel, int newCap) {
    int want = newLevel + GainedLevels(oldLevel, oldCap);
    if (want > newCap) want = newCap;
    return want < newLevel ? newLevel : want;
}

}  // namespace sacrificelogic
