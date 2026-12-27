// Explains an item's named special ability (Bheithir's Fire, Midas Touch, Execution, ...) in the item info panels
// (inventory, merchant, chronicle, tome, quick menu).
//
// The game shows "Special Ability: Execution" but never says what the ability does. DS2Fix adds one paragraph to
// the end of the item's description text (the scrollable text the panel shows for the item, see "More Info"),
// e.g. "Execution: A maximum-damage hit makes your next hit a guaranteed critical (with a short cooldown)."
// The game's own description stays as it is, above it. Items without a special ability are not touched.
//
// Where: every item screen builds its list entries with one native function, the item list entry builder
// (0x1402BD550, see docs/development.md, How the item panel explanations work): it fills a Scaleform object { name, description, image, rarity,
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
// a red "worse" arrow ("Health Per Kill 0", "Critical Damage 0%"). DS2Fix drops those: a row with value 0 and a worse
// arrow goes unless it is one of the highlighted item's own modifier rows. Labels are counted, not just matched:
// several properties share a label ("Special Ability:"), so an item with one special ability compared with an
// equipped item that has two showed "Special Ability: 0" for the second (each own label covers one row, and the
// item's own rows come first). Real comparisons (Damage 78-90 with its arrow) stay.
//
// Inventory panel (from the decompiled movie, docs section 9): the explanation is also shown in the item panel itself,
// in a text field DS2Fix creates under the property rows (createTextField on m_ItemSelection, the More Info
// description's own TextFormat, placed from the measured row clips), hidden when the item has no special ability or
// More Info is open. The mouse wheel scrolls the More Info description while it is open. Equipped items get the
// slot's own corner text field (the one that shows stack counts) set to "E" in the inventory grid.
//
// Scaling items: a few item script classes set the item to Death's level themselves (onAttach on every load, the
// Abyssal armor also onLevelUp), e.g. Chaos Fang. There is no flag for it, so the item's script class name is matched
// against a list generated from scripts.obsp (tools/scalingitems.py -> scalingitems_list.h); those items get a
// "Scales with Death's level" line in the same places as the ability text (docs section 11).
//
// Other screens (merchants, Vulgrim, Blackroot, trainer, tome, popups; movies not dumped): the panel text goes under
// the rows only where the screen's movie uses a known panel layout, read at fixed paths once the screen is still (no
// clip walk: it faulted in the game's Invoke while shops rebuilt their lists; docs section 12, GenericDraw).
//
// Item grid (DS2Fix's larger inventory, fixes/inventory.cpp): the TileList scrolls by rows past 21 entries, but the
// game placed its scroll indicator hidden and sends the movie no wheel. While the shown category has more entries
// than fit (every gear category: fixes/inventorygrid.cpp pads them to 42), the indicator is shown; with More Info
// closed the wheel calls the list's own scrollWheel. Its place (right of the grid) and the panel's are inventorygrid's.
//
// Active window: the hooks on the WindowManager's get-window-by-name / set-active-window functions record which menu
// window is in front, so menuscroll can leave the inventory grid alone (InventoryOpen()). They also hand the
// WindowManager and the window names to gamestate (gameplay vs menu check).

#include "fixes/itemhelp.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <format>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "buildcheck.h"
#include "inlinehook.h"

#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/narration.h"
#include "fixes/leveldefer.h"
#include "fixes/menutext.h"
#include "fixes/rename.h"
#include "fixes/sacrifice.h"
#include "fixes/shop.h"
#include "gfx.h"
#include "input.h"
#include "itemhelplogic.h"
#include "relicrewardlogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "shopnamelogic.h"
#include "textscroll.h"
#include "timing.h"

namespace fixes::itemhelp {
namespace {
SafetyHookInline g_hook;         // item list entry builder
SafetyHookInline g_detailsHook;  // item details builder
SafetyHookInline g_byNameHook;   // WindowManager get-window-by-name
SafetyHookInline g_activateHook; // WindowManager set-active-window

// ---- Explanations: the table and its formatting are in itemhelplogic.h ------------------------------------------
using itemhelplogic::Ability;
using itemhelplogic::FindAbility;
constexpr const char* kSpecialKey = "$Item.Attributes.SpecialAbility";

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

// The item's special ability keys ($Item.Attributes.Legendary.<Name>), one per "Special Ability" modifier in the
// item's order (a legendary can have two, a possessed weapon one per carried-over ability); empty if none. Same data
// the item details builder (0x1402BE52C) and its value helpers (0x1402BC560 / 0x1402BCFF0) read for the property rows,
// which show one "Special Ability:" row per such modifier. (v0.6 read only the first: Fists of Elhazar explained
// Elhazar's Glare but not Elhazar's Might.)
std::vector<std::string> SpecialAbilityKeys(const char* item) {
    std::vector<std::string> keys;
    int n = *reinterpret_cast<const int*>(item + 0x340);
    void* const* mods = *reinterpret_cast<void* const* const*>(item + 0x338);
    if (n <= 0 || n > 64 || !mods) return keys;
    for (int i = 0; i < n; ++i) {
        const char* mod = static_cast<const char*>(mods[i]);
        if (!mod) continue;
        const char* label = g_cstr(mod + 0x330);
        if (!label || strcmp(label, kSpecialKey) != 0) continue;
        int am = *reinterpret_cast<const int*>(mod + 0x358);
        void* const* ams = *reinterpret_cast<void* const* const*>(mod + 0x350);
        if (am <= 0 || !ams || !ams[0]) continue;
        const char* key = g_cstr(static_cast<const char*>(ams[0]) + 0x38);
        if (key && *key) keys.push_back(key);
    }
    return itemhelplogic::UniqueAbilityKeys(keys);
}

// The object's script class name ("weapons/weapon_scythe_chaos_fang"): class = vtable slot 0x08, its Name = class
// vtable slot 0x10 (as sacrifice.cpp reads it). nullptr if unknown. Callers run under SEH.
const char* ClassNameOf(const void* obj) {
    using GetClass_t = void*(__fastcall*)(const void*);
    using GetName_t = const void*(__fastcall*)(void*);
    void* cls = reinterpret_cast<GetClass_t>((*reinterpret_cast<void* const* const*>(obj))[0x08 / 8])(obj);
    if (!cls) return nullptr;
    const void* name = reinterpret_cast<GetName_t>((*reinterpret_cast<void* const* const*>(cls))[0x10 / 8])(cls);
    return name ? g_cstr(name) : nullptr;
}

int g_loggedMissing = 0;
int g_loggedScaling = 0;

// The help text for an item ("" if none): each of its special abilities explained, one paragraph each with its gold
// name ("Execution: ..."), and the scaling line for items whose script class keeps them at Death's level
// (itemhelplogic.h, generated list). Callers run under SEH.
std::string HelpFor(const char* item) {
    std::vector<std::string> paragraphs;
    for (const std::string& key : SpecialAbilityKeys(item)) {
        if (const Ability* a = FindAbility(key.c_str())) {
            const char* name = Translate(key.c_str());
            paragraphs.push_back(itemhelplogic::AbilityParagraph(name ? name : a->name, a->text));
        } else if (g_loggedMissing < 20) {
            ++g_loggedMissing;
            logger::Info("ItemHelp: no explanation for special ability \"{}\"", key);
        }
    }
    std::string ability = itemhelplogic::JoinLines(paragraphs);
    std::string scaling;
    const char* cls = ClassNameOf(item);
    if (const auto* sc = itemhelplogic::FindScalingClass(cls)) {
        scaling = itemhelplogic::ScalingParagraph(sc->onLevelUp);
        if (g_loggedScaling < 10) {
            ++g_loggedScaling;
            using VInt_t = int(__fastcall*)(const void*);
            int level = reinterpret_cast<VInt_t>((*reinterpret_cast<void* const* const*>(item))[0x250 / 8])(item);
            logger::Info("ItemHelp: {} scales with Death's level ({}; item level {})", cls,
                         sc->onLevelUp ? "at every level up" : "on every load", level);
        }
    }
    if (const relicreward::Relic* r = relicreward::Find(cls)) return relicreward::Sentence(*r);
    return itemhelplogic::JoinHelp(ability, scaling);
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
bool g_loggedOnce = false;

void Augment(const char* item, Value* entry) {
    if ((entry->type & 0x8F) < 8 || !entry->objif) return;  // not an object
    std::string help = HelpFor(item);
    if (help.empty()) return;  // no special ability, not a scaling item: the entry stays vanilla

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

    std::string text = itemhelplogic::AppendHelp(desc, help);
    SetMember(*entry, "description", Value::String(text.c_str()));  // the movie copies the string

    if (!g_loggedOnce) {
        g_loggedOnce = true;
        logger::Info("ItemHelp: added the help text to an item description ({})", gamestate::ActiveWindowName());
    }
}

// Equipped marker: the inventory slot (SH_CLIK_Library InventorySlot) shows `text` in its corner text field
// m_TextField (bottom right, $MenuFontSmall 18 px, white; used for stack counts). Equipped equipment has no count, so
// "E" goes there. Inventory only.
bool g_loggedEquipped = false;
void MarkEquipped(Value* entry) {
    if ((entry->type & 0x8F) < 8 || !entry->objif) return;
    Value eq, qty, txt;
    bool equipped = GetMember(*entry, "equipped", eq) && (eq.type & 0x8F) == 2 && eq.b;
    bool hasQty = GetMember(*entry, "quantity", qty) && (qty.type & 0x8F) != 0;
    bool hasText = GetMember(*entry, "text", txt) && (txt.type & 0x8F) != 0;
    Release(eq);
    Release(qty);
    Release(txt);
    if (!equipped || hasQty || hasText) return;
    SetMember(*entry, "text", Value::String("E"));
    if (!g_loggedEquipped) {
        g_loggedEquipped = true;
        logger::Write("ItemHelp: marked an equipped item in the inventory grid");
    }
}

// Menu narration: the entry's name text (translated if the game left a key) for the item, read when it is highlighted.
void NoteName(const void* item, const Value* entry) {
    if ((entry->type & 0x8F) < 8 || !entry->objif) return;
    std::string name = MemberString(*entry, "name");
    if (!name.empty() && name[0] == '$')
        if (const char* t = Translate(name.c_str())) name = t;
    narration::NoteItemName(item, name.c_str());
}
bool SafeNoteName(const void* item, const Value* entry) {
    __try {
        NoteName(item, entry);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Accessibility > Text ([ItemPanel]): the rarity word and "level too high" after the name of weapons and armor
// (itemhelplogic::NameWithTags), in every item screen (the header of the item panel shows `name`). Death's level from
// leveldefer (no player, e.g. the title menu: no level marker).
int g_loggedTags = 0;
int g_loggedContainers = 0;
void TagName(const void* item, Value* entry) {
    bool rarityOn = menutext::RarityName(), levelOn = menutext::LevelMarker();
    if ((!rarityOn && !levelOn) || (entry->type & 0x8F) < 8 || !entry->objif) return;
    Value eq, rar, req;
    bool equipment = GetMember(*entry, "isEquipment", eq) && (eq.type & 0x8F) == 2 && eq.b;
    double rarity = -1, required = 0;
    if (equipment && GetMember(*entry, "rarity", rar)) rar.Num(rarity);
    if (equipment && GetMember(*entry, "levelRequirement", req)) req.Num(required);
    Release(eq);
    Release(rar);
    Release(req);
    if (!equipment) return;
    // Death's level, read only with the level marker on (the 2026-12-06-6 log's "Death's level 0" was the marker off,
    // not a failed read; 12-06-5 with it on read 30). Unknown (no player: title menu) marks nothing.
    int level = 0;
    unsigned xp = 0;
    bool haveLevel = levelOn && leveldefer::PlayerLevel(&level, &xp);
    bool tooHigh = levelOn && itemhelplogic::LevelTooHigh(required, haveLevel ? level : 0);
    std::string name = MemberString(*entry, "name");
    if (!name.empty() && name[0] == '$')
        if (const char* t = Translate(name.c_str())) name = t;
    // The rarity word only for weapons, armor and talismans (not gear: always rarity 0).
    std::string container = MemberString(*entry, "container");
    bool rarityItem = itemhelplogic::RarityContainer(container.c_str());
    if (rarityOn && !rarityItem && g_loggedContainers < 6) {
        ++g_loggedContainers;
        logger::Info("ItemHelp: no rarity word for \"{}\" (container \"{}\", rarity {:.0f})", name, container, rarity);
    }
    int word = rarityOn && rarityItem ? static_cast<int>(rarity) : -1;
    // "Possessed Double Scythes" + "(Possessed)": the word in front goes, unless the player named the weapon (rename's
    // UserCustomName; not readable yet: left as it is).
    bool named = !rename::Ready() || !rename::CustomName(const_cast<void*>(item)).empty();
    std::string shown = named ? name : itemhelplogic::DropRarityPrefix(name, word);
    std::string tagged = itemhelplogic::NameWithTags(shown, word, tooHigh);
    if (tagged == name) return;
    SetMember(*entry, "name", Value::String(tagged.c_str()));
    if (g_loggedTags < 12) {
        ++g_loggedTags;
        logger::Info("ItemHelp: item name tagged: \"{}\" (container \"{}\", rarity {:.0f}, level {:.0f}, Death's level {})",
                     tagged, container, rarity, required,
                     !levelOn ? std::string("not read, level marker off")
                              : haveLevel ? std::to_string(level) : std::string("unknown (no player)"));
    }
}

// Possessed names in the possessed red (always on): the entry's `color` (the game's "0xRRGGBB" from
// ItemNameRarityColors) for rarity 5, whatever the tag settings. The movies colour the header / rows with it.
bool g_loggedRed = false;
void ColourName(Value* entry) {
    if ((entry->type & 0x8F) < 8 || !entry->objif) return;
    Value rar;
    double rarity = -1;
    if (GetMember(*entry, "rarity", rar)) rar.Num(rarity);
    Release(rar);
    std::string colour = itemhelplogic::EntryNameColour(static_cast<int>(rarity), true);
    if (colour.empty()) return;
    std::string before = MemberString(*entry, "color");
    SetMember(*entry, "color", Value::String(colour.c_str()));
    if (!g_loggedRed) {
        g_loggedRed = true;
        logger::Info("ItemHelp: possessed name colour {} -> {} ({})", before, colour, MemberString(*entry, "name"));
    }
}

bool SafeAugment(const void* item, Value* entry) {
    __try {
        TagName(item, entry);
        ColourName(entry);
        Augment(static_cast<const char*>(item), entry);
        if (InventoryOpen()) MarkEquipped(entry);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Inventory movie (ui_inventory/CharacterMenu_Inventory) -------------------------------------------------------
// Paths and behaviour from the decompiled movie (docs/development.md, The inventory movie):
//   kSel = the item panel (sprite 134): m_ItemHeader, m_ItemStat1..8 (rows 1-4 left column, 5-8 right column),
//          m_MoreInfoMC (the "More Info" box, toggled with _visible by the movie). (m_PosssessedLevelUp is an
//          animation parked on an empty frame 1, always _visible: not a usable "popup shown" flag.)
//   kDesc = the More Info description, a com.darksiders.components.ScrollingTextBox: m_Text (html, autoSize,
//          wordWrap), m_BaseHeight (visible height), m_Scrollbar; it scrolls by moving m_Text._y between
//          -(m_Text._height - m_BaseHeight) and 0 and sets m_Scrollbar.position = |_y / range| * m_Text._height.
// Everything below runs on the game thread from the draw listener, only for the inventory movie's root while it is
// being drawn (so the root is alive), and only while the inventory window is in front.
constexpr const char* kSel = "_root.m_PageMC.m_ItemSelection";
constexpr const char* kDesc = "_root.m_PageMC.m_ItemSelection.m_MoreInfoMC.m_DescriptionText";
constexpr const char* kField = "_root.m_PageMC.m_ItemSelection.ds2Ability";     // our text field
constexpr const char* kFmt = "_root.m_PageMC.m_ItemSelection.ds2AbilityFmt";    // its TextFormat, kept in the movie
// The item grid (SH_CLIK_Library's Inventory component): a vertical CLIK TileList over 21 placed renderers (7
// columns, 3 rows) and its scroll indicator, which the component places with `visible = false` and nothing ever
// shows (the game never had more than 21 items in a category).
constexpr const char* kGrid = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryList";
constexpr const char* kGridBar = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryScrollIndicator";
// Panel background (sprite 134's unnamed child, character 121 at (-129, 14), whose shape 118 sits at (69, 539) with
// bounds x -9..511.9, y -174..13): in m_ItemSelection coordinates x -69..452, y 379..566. It has no instance name,
// so these come from the SWF (docs section 8) and are logged next to the measured rows.
constexpr double kPanelLeft = -69, kPanelRight = 452, kPanelBottom = 566;
constexpr double kGap = 4;     // px between the rows and the explanation
constexpr double kMargin = 6;  // px kept free above the panel's bottom edge

std::atomic<DWORD> g_gameThread{0};
int g_windowSerial = 0;  // +1 on every window switch (movie roots found by probing must be found again)
void* g_highlighted = nullptr;  // item of the last details build in the inventory (game thread)
void* g_invRoot = nullptr;  // inventory movie root, found by probing drawn movies; reset on every window switch
long g_lastWheel = 0;
// Possessed weapon upgrade: the list of items to sacrifice is open (feed interface, _root.m_FeedableInventory) and
// More Info is closed, so menuscroll may turn the wheel into Up / Down there. Set by the draw listener.
bool g_feedList = false;

// Item grid: the scroll indicator as DS2Fix last set it (-1 = not yet for this movie), wheel remainder, logs.
struct GridState {
    int barShown = -1;
    long wheelRest = 0;
    int logs = 0;
};
GridState g_grid;

// The panel text for the highlighted item, set by the details builder hook (game thread).
std::string g_panelText;
bool g_panelHas = false;
int g_panelSerial = 0;

struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
};

struct PanelState {
    bool created = false;
    bool failed = false;
    double baseSize = 0;
    Rect row[9];            // m_ItemStat1..8 (index 1..8), measured once
    bool rowOk[9] = {};
    int shownSerial = -1;
    std::string tile;       // a tile of the looks page: the text shown for it ("": an item)
    int shownRows = -1;     // visible row count the field was laid out for
    int textSerial = -1;    // menutext::Serial() it was laid out at (the text size)
    bool visible = false;
    bool bgVisible = false;
    bool loggedWheel = false;
    int logs = 0;
};
PanelState g_ps;

std::string P(const char* base, const char* member) { return std::string(base) + "." + member; }

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
void SetNum(void* root, const std::string& path, double v) { gfx::SetNumber(root, path.c_str(), v); }
void SetBool(void* root, const std::string& path, bool v) { gfx::SetValue(root, path.c_str(), Value::Bool(v)); }
bool Visible(void* root, const std::string& clip) {
    double v = 0;
    return Num(root, clip + "._visible", v) && v != 0;
}
std::string Row(int i) {
    char b[24];
    std::snprintf(b, sizeof b, "m_ItemStat%d", i);
    return P(kSel, b);
}

// The game's "Special Ability: <name>" row: its value field (plain text, SubHeader.m_SubTextField) in the gold of
// legendary item names, like the name in DS2Fix's text. Set every frame the row shows it (the movie refills the rows
// on every highlight change); other rows keep their colour (the movie sets it with subTextColor when it compares).
void GoldAbilityValue(void* root, const std::string& row) {
    static std::string translated;
    static bool looked = false;
    if (!looked) {
        looked = true;
        if (const char* t = Translate(kSpecialKey)) translated = t;
    }
    std::string label;
    if (!gfx::GetString(root, (row + ".text").c_str(), label)) return;
    if (label != kSpecialKey && (translated.empty() || label != translated)) return;
    double c = -1;
    std::string field = row + ".m_SubTextField.textColor";
    if (Num(root, field, c) && static_cast<unsigned>(c) != itemhelplogic::kGoldRgb)
        SetNum(root, field, itemhelplogic::kGoldRgb);
}

// The body colour of DS2Fix's panel text: the white of the row values. (v0.5.0-94 read row 1's value colour, which
// is the comparison's red / green when that row compares a stat.)
constexpr double kBodyRgb = 0xFFFFFF;

// Fills one of DS2Fix's panel text fields with the help (itemhelplogic html): the plain text in `fmtPath`'s
// TextFormat (the row label's font, embedded; body colour), then each coloured span with setTextFormat(begin, end).
// The field is not an html field: see itemhelplogic::HtmlToSpans for why.
void SetHelpText(void* root, const std::string& field, const std::string& fmtPath, const std::string& html) {
    std::vector<itemhelplogic::ColorSpan> spans;
    std::string plain = itemhelplogic::HtmlToSpans(html, spans);
    Value fmt;
    if (!gfx::GetValue(root, fmtPath.c_str(), fmt)) {
        gfx::SetString(root, (field + ".text").c_str(), plain.c_str());
        return;
    }
    gfx::Invoke(root, (field + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    gfx::SetString(root, (field + ".text").c_str(), plain.c_str());
    double body = kBodyRgb;
    Num(root, fmtPath + ".color", body);
    for (const auto& sp : spans) {
        SetNum(root, fmtPath + ".color", sp.rgb);
        Value f2;
        if (!gfx::GetValue(root, fmtPath.c_str(), f2)) break;
        Value args[3] = {Value::Number(static_cast<double>(sp.begin)), Value::Number(static_cast<double>(sp.end)), f2};
        gfx::Invoke(root, (field + ".setTextFormat").c_str(), args, 3);
        gfx::ReleaseValue(f2);
    }
    SetNum(root, fmtPath + ".color", body);
}

// Accessibility > Text ([MenuText] Size): the More Info description at the larger size. The movie sets the description
// on every highlight (ScrollingTextBox.text: htmlText, autoSize, back to the top); DS2Fix then sets the size of the whole
// text with a TextFormat that carries only what is the same across the text (getTextFormat() without a range), so the
// colours of DS2Fix's ability text stay, and sets the box's scroll range for the new height as the component does.
struct MoreInfoSize {
    std::string text;      // plain text last seen
    int serial = -1;       // menutext::Serial() applied
    double base = 0;       // the game's size of this text
    double applied = 0;    // size DS2Fix set (0: none)
    int logs = 0;
};
MoreInfoSize g_mi;
bool g_headerHidden[2] = {};  // KeepHeaderClear hid m_ItemHeader / m_LevelRequirement

void ResetFits();  // the name fit (below)

void ResetInventoryRoot() {
    g_invRoot = nullptr;
    g_mi = MoreInfoSize();
    g_headerHidden[0] = g_headerHidden[1] = false;
    g_ps = PanelState();
    g_grid = GridState();
    ResetFits();
}

// Entries in the grid's list and how many fit on screen (rows x columns of the TileList; 21 if unreadable).
bool GridSize(void* root, int& entries, int& page) {
    double len = 0, rows = 0, cols = 0;
    if (!Num(root, P(kGrid, "dataProvider.length"), len)) return false;
    entries = static_cast<int>(len);
    page = Num(root, P(kGrid, "totalRows"), rows) && Num(root, P(kGrid, "totalColumns"), cols) && rows * cols > 0
               ? static_cast<int>(rows * cols)
               : 21;
    return true;
}

// Shows the grid's scroll indicator while the category has more items than fit (DS2Fix's larger inventory), hides
// it again otherwise, as the game had it.
void UpdateGridBar(void* root) {
    int entries = 0, page = 0;
    if (!GridSize(root, entries, page)) return;
    int want = entries > page ? 1 : 0;
    if (want == g_grid.barShown) return;
    g_grid.barShown = want;
    SetBool(root, P(kGridBar, "_visible"), want != 0);
    if (want) gfx::Call(root, P(kGrid, "updateScrollBar"));  // thumb size / position for the current list
    if (g_grid.logs < 8) {
        ++g_grid.logs;
        logger::Info("ItemHelp: inventory grid {} entries ({} per screen), scroll indicator {}", entries, page,
                     want ? "shown" : "hidden");
    }
}

bool MeasureRows(void* root) {
    int ok = 0;
    for (int i = 1; i <= 8; ++i) {
        Rect& r = g_ps.row[i];
        std::string c = Row(i);
        g_ps.rowOk[i] = Num(root, c + "._x", r.x) && Num(root, c + "._y", r.y) && Num(root, c + "._width", r.w) &&
                        Num(root, c + "._height", r.h);
        if (g_ps.rowOk[i]) {
            ++ok;
            logger::Info("ItemHelp: panel row {} at ({:.1f}, {:.1f}) size {:.1f} x {:.1f}", i, r.x, r.y, r.w, r.h);
        }
    }
    logger::Info("ItemHelp: panel background (from the SWF) x {:.0f}..{:.0f}, bottom {:.0f}", kPanelLeft, kPanelRight,
                 kPanelBottom);
    return g_ps.rowOk[1] && g_ps.rowOk[5];
}

// Where the text can go for `rows` visible property rows (rows 1..rows are the shown ones), best first: the right
// column's free part, then under all rows (itemhelplogic::InventoryAreas), inside the frame.
std::vector<itemhelplogic::TextArea> Areas(int rows) {
    itemhelplogic::Box b[8];
    for (int i = 1; i <= 8; ++i) {
        if (!g_ps.rowOk[i]) continue;
        b[i - 1] = {g_ps.row[i].x, g_ps.row[i].y, g_ps.row[i].w, g_ps.row[i].h, i <= rows};
    }
    return itemhelplogic::InventoryAreas(b, itemhelplogic::kInventoryTextRight, itemhelplogic::kInventoryTextBottom,
                                         kGap);
}

// Creates the text field once per movie in m_ItemSelection (the rows' own clip), at the next free depth: multi-line,
// word-wrapped, auto-sized, with the property row label's own text format (m_ItemStat1.m_TextField, font
// $MenuFontSmall) and its font embedding; plus a backing clip drawn in the panel's black for text that has to run
// past the panel's bottom edge.
bool CreatePanelField(void* root) {
    if (!MeasureRows(root)) return false;
    std::string label = Row(1) + ".m_TextField";
    double depth = 0;
    Value d;
    if (gfx::InvokeResult(root, P(kSel, "getNextHighestDepth").c_str(), nullptr, 0, d)) d.Num(depth);
    gfx::ReleaseValue(d);
    if (depth <= 0) depth = 16100;
    Value bgArgs[2] = {Value::String("ds2AbilityBg"), Value::Number(depth)};
    gfx::Invoke(root, P(kSel, "createEmptyMovieClip").c_str(), bgArgs, 2);
    Value a[6] = {Value::String("ds2Ability"), Value::Number(depth + 1), Value::Number(g_ps.row[5].x),
                  Value::Number(g_ps.row[5].y), Value::Number(g_ps.row[5].w), Value::Number(24)};
    if (!gfx::Invoke(root, P(kSel, "createTextField").c_str(), a, 6)) return false;
    double probe = 0;
    if (!Num(root, std::string(kField) + "._x", probe)) return false;
    std::string f = kField;
    SetBool(root, f + ".multiline", true);
    SetBool(root, f + ".wordWrap", true);
    SetBool(root, f + ".selectable", false);
    SetBool(root, f + ".html", false);  // plain text, coloured span by span (SetHelpText)
    gfx::SetString(root, (f + ".autoSize").c_str(), "left");
    double embed = 1;
    Num(root, label + ".embedFonts", embed);
    SetBool(root, f + ".embedFonts", embed != 0);

    Value fmt;
    const char* from = "row label";
    if (!gfx::InvokeResult(root, (label + ".getTextFormat").c_str(), nullptr, 0, fmt) || (fmt.type & 0x8F) < 8) {
        gfx::ReleaseValue(fmt);
        from = "More Info description";
        if (!gfx::InvokeResult(root, P(kDesc, "m_Text.getTextFormat").c_str(), nullptr, 0, fmt) ||
            (fmt.type & 0x8F) < 8) {
            gfx::ReleaseValue(fmt);
            logger::Write("ItemHelp: no text format found; panel text off");
            return false;
        }
    }
    gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    std::string font;
    double size = 0, color = 0;
    gfx::GetString(root, (std::string(kFmt) + ".font").c_str(), font);
    Num(root, std::string(kFmt) + ".size", size);
    Num(root, std::string(kFmt) + ".color", color);
    if (size <= 0) {
        size = 14;
        SetNum(root, std::string(kFmt) + ".size", size);
    }
    // The inventory opened on the looks page: no row has had a text yet, so its format has no font (small boxes instead of letters).
    if (font.empty()) {
        gfx::SetString(root, (std::string(kFmt) + ".font").c_str(), "$MenuFontSmall");
        gfx::GetString(root, (std::string(kFmt) + ".font").c_str(), font);
    }
    gfx::SetString(root, (std::string(kFmt) + ".align").c_str(), "left");
    color = kBodyRgb;
    SetNum(root, std::string(kFmt) + ".color", color);  // body in the value colour; SetHelpText colours the rest
    g_ps.baseSize = size;
    SetBool(root, f + "._visible", false);
    SetBool(root, std::string(kSel) + ".ds2AbilityBg._visible", false);
    logger::Info("ItemHelp: panel text field {} at depth {:.0f} (format from the {}: font \"{}\", size {:.0f}, colour "
                 "{:#08x}, embedded {})",
                 f, depth + 1, from, font, size, static_cast<unsigned>(color), embed != 0);
    return true;
}

// The backing clip: the panel's black (alpha 90 %, as its shape) from the panel's bottom edge down to below the text.
void DrawBacking(void* root, double bottom) {
    std::string bg = std::string(kSel) + ".ds2AbilityBg";
    gfx::Invoke(root, (bg + ".clear").c_str(), nullptr, 0);
    Value fill[2] = {Value::Number(0x000000), Value::Number(90)};
    gfx::Invoke(root, (bg + ".beginFill").c_str(), fill, 2);
    // From the inner area's bottom (the frame's lower strip is covered too, so no line sits on it) down.
    double top = itemhelplogic::kInventoryTextBottom;
    double pts[5][2] = {{kPanelLeft, top}, {kPanelRight, top}, {kPanelRight, bottom}, {kPanelLeft, bottom},
                        {kPanelLeft, top}};
    for (int i = 0; i < 5; ++i) {
        Value xy[2] = {Value::Number(pts[i][0]), Value::Number(pts[i][1])};
        gfx::Invoke(root, (bg + (i == 0 ? ".moveTo" : ".lineTo")).c_str(), xy, 2);
    }
    gfx::Invoke(root, (bg + ".endFill").c_str(), nullptr, 0);
}

// Lays the text out for `rows` visible rows: base size, stepping down to 75 % if it doesn't fit; if it still runs
// past the panel's bottom, the backing clip extends the panel under it (nothing is ever cut).
void FillPanelField(void* root, const std::string& text, int rows) {
    std::string f = kField;
    std::vector<itemhelplogic::TextArea> areas = Areas(rows);
    if (areas.empty()) return;
    itemhelplogic::Box a;
    bool column = false;
    double base = g_ps.baseSize * menutext::TextScale();  // Accessibility > Text: [MenuText] Size
    double size = base, h = 0;
    if (!g_ps.tile.empty() && areas.size() > 1 && areas[0].column) areas.erase(areas.begin());  // a looks tile: the whole width
    for (const auto& area : areas) {  // the first area the text fits in, at full size or stepped down to 75 %
        a = area.box;
        column = area.column;
        SetNum(root, f + "._x", a.x);
        SetNum(root, f + "._y", a.y);
        SetNum(root, f + "._width", a.w);
        size = base;
        for (int step = 0; step < 8; ++step) {
            SetNum(root, std::string(kFmt) + ".size", size);
            SetHelpText(root, f, kFmt, text);
            if (!Num(root, f + "._height", h)) break;
            if (h <= a.h || size <= base * 0.75) break;
            size = std::max(base * 0.75, size - 1);
        }
        if (h <= a.h) break;
    }
    double bottom = a.y + h;
    g_ps.bgVisible = bottom > itemhelplogic::kInventoryTextBottom;  // past the inner area: the backing extends it
    if (g_ps.bgVisible) DrawBacking(root, bottom + kMargin);
    SetBool(root, std::string(kSel) + ".ds2AbilityBg._visible", g_ps.visible && g_ps.bgVisible);
    if (g_ps.logs < 6) {
        ++g_ps.logs;
        double fx = 0, fy = 0, fw = 0, fh = 0;
        Num(root, f + "._x", fx);
        Num(root, f + "._y", fy);
        Num(root, f + "._width", fw);
        Num(root, f + "._height", fh);
        logger::Info("ItemHelp: panel text for {} rows: {} area ({:.1f}, {:.1f}) {:.1f} x {:.1f}; field ({:.1f}, {:.1f}) "
                     "{:.1f} x {:.1f} at size {:.0f}{}",
                     rows, column ? "right column" : "under the rows", a.x, a.y, a.w, a.h, fx, fy, fw, fh, size,
                     g_ps.bgVisible ? "; panel extended below" : "");
    }
}

int VisibleRows(void* root) {
    int n = 0;
    for (int i = 1; i <= 8; ++i)
        if (g_ps.rowOk[i] && Visible(root, Row(i))) n = i;  // rows fill in order; the last visible one counts
    return n;
}

void UpdatePanel(void* root) {
    if (g_ps.failed) return;
    char tile[420];
    const bool onTile = appearancemenu::TileText(root, tile, sizeof tile);
    if (!g_ps.created) {
        if (!g_panelHas && !onTile) return;  // create on first use
        g_ps.created = CreatePanelField(root);
        if (!g_ps.created) {
            g_ps.failed = true;
            return;
        }
    }
    bool moreInfo = Visible(root, P(kSel, "m_MoreInfoMC"));
    int rows = VisibleRows(root);
    for (int i = 1; i <= rows; ++i)
        if (g_ps.rowOk[i]) GoldAbilityValue(root, Row(i));
    const bool has = onTile || (g_panelHas && rows > 0);
    if (has && (g_ps.shownSerial != g_panelSerial || g_ps.shownRows != rows || g_ps.textSerial != menutext::Serial() || g_ps.tile != tile)) {
        g_ps.tile = tile;
        g_ps.textSerial = menutext::Serial();
        g_ps.shownSerial = g_panelSerial;
        g_ps.shownRows = rows;
        FillPanelField(root, onTile ? g_ps.tile : g_panelText, rows);
    }
    bool want = has && !moreInfo && Visible(root, kSel);
    if (want != g_ps.visible) {
        g_ps.visible = want;
        SetBool(root, std::string(kField) + "._visible", want);
        SetBool(root, std::string(kSel) + ".ds2AbilityBg._visible", want && g_ps.bgVisible);
        if (g_ps.logs < 12) {
            ++g_ps.logs;
            double vis = -1, alpha = -1;
            Num(root, std::string(kField) + "._visible", vis);
            Num(root, std::string(kField) + "._alpha", alpha);
            logger::Info("ItemHelp: panel text {} (rows {}, More Info {}; field _visible {:.0f}, _alpha {:.0f})",
                         want ? "shown" : "hidden", rows, moreInfo ? "open" : "closed", vis, alpha);
        }
    }
}

// ---- Item panels of other screens (merchants, Vulgrim, Blackroot, trainer, tome, chronicle, popups) -------------------
// Their movies are not dumped. v0.5/v0.6 found the panel by walking every clip of the movie the details builder ran
// for (MovieClip.getInstanceAtDepth over all depths, getBounds, ...). That walk ran while the screen was still building
// its lists and faulted inside the game's Invoke (exe+0xC5A17E, a null read in the clip lookup): caught when Vulgrim's
// shop switched to Sell (2026-12-02 21:00:02) and with the tome open (21:10:28), and very likely the game crash at
// 20:49:51 with the same address. It also never found a panel in any logged session. So there is no walk any more:
// only the panel layouts the dumped movies use (CharacterMenu_Inventory: m_ItemSelection holding m_ItemStat1..8 and
// m_MoreInfoMC) are looked for, at fixed paths, with plain variable reads (no method call into a clip that may not
// exist yet), and only once the screen has been still for kGenSettle seconds after its last details build or window
// switch. A screen without such a layout gets nothing here (its More Info description still has the help: the item
// list entry builder adds it for every screen). Where found, DS2Fix puts its own text field into that clip, under the
// lowest shown row, across the rows' width, with the row label's text format (as in the inventory). Hidden while the
// layout's More Info clip is shown and when the item has no help text. Logged ("ItemHelp: panel ...").
constexpr int kGenSlots = 3;
constexpr double kGenSettle = 0.5;  // s of no details build / window switch before the panel is looked for
// Panel clips of the dumped layouts, for movies that reuse them (the inventory movie itself is handled above).
constexpr const char* kGenParents[] = {"_root.m_PageMC.m_ItemSelection", "_root.m_ItemSelection"};
constexpr int kGenRows = 8;  // m_ItemStat1..8

struct GenPanel {
    void* root = nullptr;
    unsigned lastUse = 0;
    std::string text;  // the highlighted item's help ("" none)
    int serial = 0;    // +1 when the text changes
    std::vector<std::string> labels;  // row labels the game sent last (keys and their translations)
    enum Phase { kIdle, kFound, kFailed } phase = kIdle;
    double changedAt = 0;                // last details build or window switch (timing::Seconds)
    std::string parent;                  // the rows' clip
    std::vector<std::string> panelRows;  // its row clips
    std::string moreInfo;                // the layout's More Info clip ("" none)
    int windowSerial = -1;
    bool created = false, failed = false;
    double baseSize = 0;
    bool haveBounds = false;                 // never set now (no getBounds call): no backing, the text keeps its height
    double left = 0, right = 0, bottom = 0;
    int shownSerial = -1, shownRows = -1, textSerial = -1;
    bool visible = false, bgVisible = false;
    int logs = 0;
};
GenPanel g_gen[kGenSlots];
unsigned g_genClock = 0;
int g_genShown = 0;           // times a panel text was shown outside the inventory (for the probe)
std::string g_genLastWindow;  // window of the last one

GenPanel* GenFor(void* root, bool create) {
    for (auto& g : g_gen)
        if (g.root == root) return &g;
    if (!create) return nullptr;
    GenPanel* lru = &g_gen[0];
    for (auto& g : g_gen)
        if (g.lastUse < lru->lastUse) lru = &g;
    *lru = GenPanel();
    lru->root = root;
    return lru;
}

std::string MovieUrlOf(void* root) {
    std::string url;
    gfx::GetString(root, "_root._url", url);
    return url.empty() ? std::string("(no url)") : url;
}

// A movie clip at this path right now (a variable read, no call into it).
bool ClipAlive(void* root, const std::string& p) {
    double v;
    return Num(root, p + "._currentframe", v);
}

bool IsRowClip(void* root, const std::string& p) {
    double v;
    return ClipAlive(root, p) && Num(root, p + ".m_TextField._x", v) && Num(root, p + ".m_SubTextField._x", v);
}

// Looks for a known panel layout holding the rows the game just sent (plain reads only).
void FindKnownPanel(void* root, GenPanel& g) {
    std::vector<itemhelplogic::RowClip> rows;
    for (const char* parent : kGenParents) {
        if (!ClipAlive(root, parent)) continue;
        for (int i = 1; i <= kGenRows; ++i) {
            std::string p = std::string(parent) + ".m_ItemStat" + std::to_string(i);
            if (!IsRowClip(root, p)) continue;
            itemhelplogic::RowClip r;
            r.path = p;
            r.parent = parent;
            std::string label;
            gfx::GetString(root, (p + ".text").c_str(), label);
            r.matches = itemhelplogic::LabelMatches(label, g.labels);
            rows.push_back(r);
        }
    }
    g.parent = itemhelplogic::PickRowParent(rows);
    g.panelRows.clear();
    g.moreInfo.clear();
    g.created = false;
    g.shownSerial = g.shownRows = -1;
    g.visible = g.bgVisible = false;
    if (g.parent.empty()) {
        g.phase = GenPanel::kFailed;
        if (g.logs < 12) {
            ++g.logs;
            logger::Info("ItemHelp: no known item panel layout in {} (window {}); only the More Info text there",
                         MovieUrlOf(root), gamestate::ActiveWindowName());
        }
        return;
    }
    for (const auto& r : rows)
        if (r.parent == g.parent) g.panelRows.push_back(r.path);
    std::string mi = g.parent + ".m_MoreInfoMC";
    if (ClipAlive(root, mi)) g.moreInfo = mi;
    g.phase = GenPanel::kFound;
    logger::Info("ItemHelp: panel rows in {} ({} rows, More Info {}) in {} (window {})", g.parent, g.panelRows.size(),
                 g.moreInfo.empty() ? "-" : g.moreInfo, MovieUrlOf(root), gamestate::ActiveWindowName());
}

bool CreateGenField(void* root, GenPanel& g) {
    std::string f = g.parent + ".ds2Help", fmtPath = g.parent + ".ds2HelpFmt";
    double probe = 0;
    if (!Num(root, f + "._x", probe)) {  // not there yet (it stays in the movie across window switches)
        double depth = 0;
        Value d;
        if (gfx::InvokeResult(root, P(g.parent.c_str(), "getNextHighestDepth").c_str(), nullptr, 0, d)) d.Num(depth);
        gfx::ReleaseValue(d);
        if (depth <= 0) depth = 16100;
        Value bgArgs[2] = {Value::String("ds2HelpBg"), Value::Number(depth)};
        gfx::Invoke(root, P(g.parent.c_str(), "createEmptyMovieClip").c_str(), bgArgs, 2);
        Value a[6] = {Value::String("ds2Help"), Value::Number(depth + 1), Value::Number(0), Value::Number(0),
                      Value::Number(100), Value::Number(24)};
        if (!gfx::Invoke(root, P(g.parent.c_str(), "createTextField").c_str(), a, 6) || !Num(root, f + "._x", probe))
            return false;
    }
    std::string label = g.panelRows[0] + ".m_TextField";
    SetBool(root, f + ".multiline", true);
    SetBool(root, f + ".wordWrap", true);
    SetBool(root, f + ".selectable", false);
    SetBool(root, f + ".html", false);
    gfx::SetString(root, (f + ".autoSize").c_str(), "left");
    double embed = 1;
    Num(root, label + ".embedFonts", embed);
    SetBool(root, f + ".embedFonts", embed != 0);
    Value fmt;
    if (!gfx::InvokeResult(root, (label + ".getTextFormat").c_str(), nullptr, 0, fmt) || (fmt.type & 0x8F) < 8) {
        gfx::ReleaseValue(fmt);
        logger::Write("ItemHelp: panel row has no text format; panel text off there");
        return false;
    }
    gfx::SetValue(root, fmtPath.c_str(), fmt);
    gfx::ReleaseValue(fmt);
    double size = 0;
    std::string font;
    Num(root, fmtPath + ".size", size);
    gfx::GetString(root, (fmtPath + ".font").c_str(), font);
    if (size <= 0) {
        size = 14;
        SetNum(root, fmtPath + ".size", size);
    }
    gfx::SetString(root, (fmtPath + ".align").c_str(), "left");
    SetNum(root, fmtPath + ".color", kBodyRgb);
    g.baseSize = size;
    SetBool(root, f + "._visible", false);
    SetBool(root, g.parent + ".ds2HelpBg._visible", false);
    logger::Info("ItemHelp: panel text field {} (font \"{}\", size {:.0f}, embedded {})", f, font, size, embed != 0);
    return true;
}

int GenVisibleRows(void* root, const GenPanel& g, std::vector<itemhelplogic::Box>& boxes) {
    int shown = 0;
    boxes.clear();
    for (const auto& r : g.panelRows) {
        itemhelplogic::Box b;
        if (!(Num(root, r + "._x", b.x) && Num(root, r + "._y", b.y) && Num(root, r + "._width", b.w) &&
              Num(root, r + "._height", b.h)))
            continue;
        b.visible = Visible(root, r);
        shown += b.visible;
        boxes.push_back(b);
    }
    return shown;
}

void FillGenField(void* root, GenPanel& g, const std::vector<itemhelplogic::Box>& rows, int shown) {
    std::string f = g.parent + ".ds2Help", fmtPath = g.parent + ".ds2HelpFmt", bg = g.parent + ".ds2HelpBg";
    itemhelplogic::Box a = itemhelplogic::AreaBelowRows(rows, g.haveBounds ? g.bottom : 0, kGap, kMargin);
    SetNum(root, f + "._x", a.x);
    SetNum(root, f + "._y", a.y);
    SetNum(root, f + "._width", a.w);
    double base = g.baseSize * menutext::TextScale();  // Accessibility > Text: [MenuText] Size
    double size = base, h = 0;
    for (int step = 0; step < 8; ++step) {
        SetNum(root, fmtPath + ".size", size);
        SetHelpText(root, f, fmtPath, g.text);
        if (!Num(root, f + "._height", h)) break;
        if (a.h <= 0 || h <= a.h || size <= base * 0.75) break;
        size = std::max(base * 0.75, size - 1);
    }
    double end = a.y + h;
    g.bgVisible = g.haveBounds && end > g.bottom - kMargin;
    if (g.bgVisible) {
        gfx::Invoke(root, (bg + ".clear").c_str(), nullptr, 0);
        Value fill[2] = {Value::Number(0x000000), Value::Number(90)};
        gfx::Invoke(root, (bg + ".beginFill").c_str(), fill, 2);
        double pts[5][2] = {{g.left, g.bottom - 1}, {g.right, g.bottom - 1}, {g.right, end + kMargin},
                            {g.left, end + kMargin}, {g.left, g.bottom - 1}};
        for (int i = 0; i < 5; ++i) {
            Value xy[2] = {Value::Number(pts[i][0]), Value::Number(pts[i][1])};
            gfx::Invoke(root, (bg + (i == 0 ? ".moveTo" : ".lineTo")).c_str(), xy, 2);
        }
        gfx::Invoke(root, (bg + ".endFill").c_str(), nullptr, 0);
    }
    SetBool(root, bg + "._visible", g.visible && g.bgVisible);
    if (g.logs < 6) {
        ++g.logs;
        logger::Info("ItemHelp: panel text for {} rows at ({:.1f}, {:.1f}) width {:.1f}, {:.1f} px high at size {:.0f}{}",
                     shown, a.x, a.y, a.w, h, size, g.bgVisible ? "; panel extended below" : "");
    }
}

// The layout's More Info clip is shown (it covers the area under the rows, as in the inventory).
bool MoreInfoOver(void* root, const GenPanel& g) { return !g.moreInfo.empty() && Visible(root, g.moreInfo); }

void GenericDraw(void* root, GenPanel& g) {
    double now = timing::Seconds();
    if (g.windowSerial != g_windowSerial) {  // another window came and went: look again once the screen is still
        g.windowSerial = g_windowSerial;
        g.phase = GenPanel::kIdle;
        g.changedAt = now;
        g.created = false;
        g.shownSerial = -1;
        g.visible = false;
    }
    if (g.text.empty() && !g.visible) return;  // nothing to show, nothing shown
    if (now - g.changedAt < kGenSettle) return;  // the screen may still be building its lists
    if (g.phase == GenPanel::kIdle) FindKnownPanel(root, g);
    if (g.phase != GenPanel::kFound || g.failed) return;
    if (!IsRowClip(root, g.panelRows[0]) || !ClipAlive(root, g.parent)) {  // the screen rebuilt its panel
        g.phase = GenPanel::kIdle;
        g.changedAt = now;
        return;
    }
    if (!g.created) {
        g.created = CreateGenField(root, g);
        if (!g.created) {
            g.failed = true;
            return;
        }
    }
    std::vector<itemhelplogic::Box> rows;
    int shown = GenVisibleRows(root, g, rows);
    for (const auto& r : g.panelRows) GoldAbilityValue(root, r);
    if (!g.text.empty() && shown > 0 &&
        (g.shownSerial != g.serial || g.shownRows != shown || g.textSerial != menutext::Serial())) {
        g.textSerial = menutext::Serial();
        g.shownSerial = g.serial;
        g.shownRows = shown;
        FillGenField(root, g, rows, shown);
    }
    bool want = !g.text.empty() && shown > 0 && Visible(root, g.parent) && !MoreInfoOver(root, g);
    if (want != g.visible) {
        g.visible = want;
        SetBool(root, g.parent + ".ds2Help._visible", want);
        SetBool(root, g.parent + ".ds2HelpBg._visible", want && g.bgVisible);
        if (want) {
            ++g_genShown;
            g_genLastWindow = gamestate::ActiveWindowName();
        }
        if (g.logs < 12) {
            ++g.logs;
            logger::Info("ItemHelp: panel text {} in {} (window {}, rows {})", want ? "shown" : "hidden", g.parent,
                         gamestate::ActiveWindowName(), shown);
        }
    }
}

bool SafeGenericDraw(void* root, GenPanel& g) {
    __try {
        GenericDraw(root, g);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Mouse wheel scrolls the More Info description while it is shown (on PC the movie has no key for it).
void UpdateWheel(void* root) {
    long total = input::WheelTotal();
    long dw = total - g_lastWheel;
    g_lastWheel = total;
    if (dw == 0) return;
    if (!Visible(root, P(kSel, "m_MoreInfoMC"))) {
        // More Info closed: the wheel scrolls the item grid by rows when it holds more than one screen (the
        // TileList's own scrollWheel; the game sends the movie no wheel input).
        int entries = 0, page = 0;
        if (g_feedList || !GridSize(root, entries, page) || entries <= page) {
            g_grid.wheelRest = 0;
            return;
        }
        g_grid.wheelRest += dw;
        long notches = g_grid.wheelRest / 120;
        g_grid.wheelRest -= notches * 120;
        if (notches) gfx::Call(root, P(kGrid, "scrollWheel"), {Value::Number(static_cast<double>(notches))});
        return;
    }
    double th = 0, base = 0, ty = 0;
    if (!Num(root, P(kDesc, "m_Text._height"), th) || !Num(root, P(kDesc, "m_BaseHeight"), base) ||
        !Num(root, P(kDesc, "m_Text._y"), ty))
        return;
    double range = th - base;
    if (!g_ps.loggedWheel) {
        g_ps.loggedWheel = true;
        logger::Info("ItemHelp: More Info wheel: text height {:.1f}, box height {:.1f}, y {:.1f}", th, base, ty);
    }
    if (range <= 0) return;
    double y = textscroll::ScrolledY(ty, th, base, static_cast<double>(dw) / 120.0);
    SetNum(root, P(kDesc, "m_Text._y"), y);
    SetNum(root, P(kDesc, "m_Scrollbar.position"), textscroll::ScrollbarPosition(y, th, base));
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (!InventoryOpen()) g_lastWheel = input::WheelTotal();
}

// With More Info open the description box lies over the item's name line (m_ItemHeader, m_LevelRequirement), which
// shows through faded; at the larger size the description's first line runs right over it (2026-12-06 session,
// W3_inv_moreinfo). While More Info is open at a size above 100 %, DS2Fix hides those two and shows them again when More
// Info closes (the movie sets m_LevelRequirement._visible on every highlight, so it is checked every frame).
void KeepHeaderClear(void* root) {
    static const char* const kClips[2] = {"m_ItemHeader", "m_LevelRequirement"};
    bool hide = menutext::TextScale() > 1.001 && Visible(root, P(kSel, "m_MoreInfoMC"));
    for (int i = 0; i < 2; ++i) {
        std::string clip = P(kSel, kClips[i]);
        if (hide) {
            if (Visible(root, clip)) {
                SetBool(root, clip + "._visible", false);
                if (!g_headerHidden[i] && g_mi.logs < 8) {
                    ++g_mi.logs;
                    logger::Info("ItemHelp: {} hidden while the larger More Info text is open", kClips[i]);
                }
                g_headerHidden[i] = true;
            }
        } else if (g_headerHidden[i]) {
            SetBool(root, clip + "._visible", true);
            g_headerHidden[i] = false;
        }
    }
}

void UpdateMoreInfoSize(void* root) {
    double k = menutext::TextScale();
    std::string text;
    if (!gfx::GetString(root, P(kDesc, "m_Text.text").c_str(), text)) return;
    bool fresh = text != g_mi.text;
    if (!fresh && g_mi.serial == menutext::Serial()) return;
    if (fresh) {
        g_mi.text = text;
        g_mi.applied = 0;
        g_mi.base = 0;
    }
    g_mi.serial = menutext::Serial();
    if (text.empty() || (std::fabs(k - 1) < 0.001 && g_mi.applied == 0)) return;  // the game's size
    std::string field = P(kDesc, "m_Text"), fmtPath = P(kSel, "ds2MoreFmt");
    if (g_mi.base <= 0) {
        Value a[2] = {Value::Number(0), Value::Number(1)}, first;
        if (gfx::InvokeResult(root, (field + ".getTextFormat").c_str(), a, 2, first) && (first.type & 0x8F) >= 8 &&
            gfx::SetValue(root, fmtPath.c_str(), first))
            Num(root, fmtPath + ".size", g_mi.base);
        gfx::ReleaseValue(first);
        if (g_mi.base <= 0) return;
    }
    Value whole;
    bool ok = gfx::InvokeResult(root, (field + ".getTextFormat").c_str(), nullptr, 0, whole) && (whole.type & 0x8F) >= 8 &&
              gfx::SetValue(root, fmtPath.c_str(), whole);
    gfx::ReleaseValue(whole);
    if (!ok) return;
    double size = std::round(g_mi.base * k);
    SetNum(root, fmtPath + ".size", size);
    Value fmt;
    if (!gfx::GetValue(root, fmtPath.c_str(), fmt)) return;
    gfx::Invoke(root, (field + ".setTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    g_mi.applied = size;
    // The component's own reset for a new text (ScrollingTextBox.text): top, scroll range, scroll bar shown if needed.
    double th = 0, boxH = 0;
    SetNum(root, field + "._y", 0);
    if (Num(root, field + "._height", th) && Num(root, P(kDesc, "m_BaseHeight"), boxH)) {
        gfx::Call(root, P(kDesc, "m_Scrollbar.setScrollProperties"), {Value::Number(1), Value::Number(0), Value::Number(th)});
        SetNum(root, P(kDesc, "m_Scrollbar.position"), 0);
        SetBool(root, P(kDesc, "m_Scrollbar._visible"), th > boxH);
    }
    if (g_mi.logs++ < 4)
        logger::Info("ItemHelp: More Info text at size {:.0f} (game {:.0f}), {:.0f} px high in a {:.0f} px box", size,
                     g_mi.base, th, boxH);
}

// Accessibility > Text ([ItemPanel]): a name with its rarity / level tags can be wider than the movie's name fields
// (no auto-size; they would cut it). Each field's text is measured when it changes, at the game's size; too wide: the
// whole text gets the size that fits (itemhelplogic::FitSize, at least 60 %), and the field's new-text format too. The
// movie may set the same text again with its own format (the sacrifice screen's m_PossessedName.htmlText on every
// highlight, which brings back size 24): so the text's width is read every frame too, and a width other than the one
// DS2Fix left measures it again. Only with a tag setting on (both off: the game's sizes), never while the rename editor
// owns the header (it measures the header itself).
struct NameFit {
    std::string path;      // the TextField
    bool header;           // the inventory's item header (the rename editor's field)
    bool newFormat = true; // the size also for the field's next text (setNewTextFormat)
    std::string text;      // last text measured
    double width = -1;     // its textWidth as DS2Fix left it
    double base = 0;       // the game's size (first character, read before DS2Fix changed it)
    double applied = 0;    // size DS2Fix set (0: none)
    int logs = 0;
};
NameFit g_fits[] = {
    {"_root.m_PageMC.m_ItemSelection.m_ItemHeader.textField", true},
    {"_root.m_PossessedFeedInterface.m_ItemHeader.textField", false},  // the sacrifice list's highlighted item
    {"_root.m_PossessedFeedInterface.m_PossessedName", false},         // the possessed weapon, screen title (htmlText)
};
// The merchant screen's name fields (shopnamelogic.h has their sizes from the SWF): the list rows' names and the
// highlighted item's header. A row gets the next item's name with .text on scrolling (the field's new-text format):
// its size is set on the text only, so another item's name comes in at the game's size and is measured from there.
std::vector<NameFit> MakeShopFits() {
    std::vector<NameFit> v;
    for (int i = 1; i <= shopnamelogic::kRows; ++i)
        v.push_back({std::format("_root.m_PageMC.m_Renderer{}.m_ItemName.m_Text", i), false, false});
    v.push_back({"_root.m_PageMC.m_Merchant.m_ItemName", false, true});
    return v;
}
std::vector<NameFit> g_shopFits = MakeShopFits();
void* g_shopRoot = nullptr;  // the merchant movie g_shopFits were measured in
constexpr const char* kFitFmt = "_root.ds2FitFmt";

void ResetFit(NameFit& f) {
    f.text.clear();
    f.width = -1;
    f.base = 0;
    f.applied = 0;
}
void ResetFits() {
    for (auto& f : g_fits) ResetFit(f);
}

bool ApplySize(void* root, const std::string& field, double size, bool newFormat = true) {
    Value whole;
    bool ok = gfx::InvokeResult(root, (field + ".getTextFormat").c_str(), nullptr, 0, whole) && (whole.type & 0x8F) >= 8 &&
              gfx::SetValue(root, kFitFmt, whole);
    gfx::ReleaseValue(whole);
    if (!ok) return false;
    SetNum(root, std::string(kFitFmt) + ".size", size);
    Value fmt;
    if (!gfx::GetValue(root, kFitFmt, fmt)) return false;
    gfx::Invoke(root, (field + ".setTextFormat").c_str(), &fmt, 1);
    if (newFormat) gfx::Invoke(root, (field + ".setNewTextFormat").c_str(), &fmt, 1);
    gfx::ReleaseValue(fmt);
    return true;
}

void ApplySizeRaw(void* root, const char* field, double size) { ApplySize(root, field, size); }

void FitName(void* root, NameFit& f, bool on) {
    std::string field = f.path, text;
    if (!gfx::GetString(root, (field + ".text").c_str(), text)) return;
    bool editing = f.header && rename::Editing();
    if (!on || editing) {  // the game's size back
        if (f.applied > 0 && f.base > 0) ApplySize(root, field, f.base, f.newFormat);
        f.applied = 0;
        f.text.clear();
        f.width = -1;
        return;
    }
    double tw = 0;
    if (!Num(root, field + ".textWidth", tw)) return;
    if (text == f.text && std::fabs(tw - f.width) < 1) return;  // as DS2Fix left it
    bool again = text == f.text;  // the movie set the same text again (its own size)
    f.text = text;
    f.width = tw;
    if (text.empty()) return;
    if (f.applied > 0) {  // back to the game's size to measure
        ApplySize(root, field, f.base, f.newFormat);
        f.applied = 0;
    } else {  // the game's size, read before DS2Fix changes it
        Value a[2] = {Value::Number(0), Value::Number(1)}, first;
        double size = 0;
        if (gfx::InvokeResult(root, (field + ".getTextFormat").c_str(), a, 2, first) && (first.type & 0x8F) >= 8 &&
            gfx::SetValue(root, kFitFmt, first))
            Num(root, std::string(kFitFmt) + ".size", size);
        gfx::ReleaseValue(first);
        if (size > 0) f.base = size;
    }
    if (f.base <= 0) return;
    double width = 0, xscale = 100;
    if (!Num(root, field + ".textWidth", tw) || !Num(root, field + "._width", width)) return;
    Num(root, field + "._xscale", xscale);
    double room = (xscale > 1 ? width * 100 / xscale : width) - 4;  // the field's 2-unit gutters
    double size = itemhelplogic::FitSize(f.base, tw, room);
    double after = tw;
    if (size < f.base && ApplySize(root, field, size, f.newFormat)) {
        f.applied = size;
        Num(root, field + ".textWidth", after);
    }
    f.width = after;
    if (f.logs < (f.header ? 40 : 12)) {
        ++f.logs;
        logger::Info("ItemHelp: name \"{}\" in {}{}: {:.0f} wide, room {:.0f}{}", text, field,
                     again ? " (set again by the movie)" : "", tw, room,
                     f.applied > 0 ? std::format(", size {:.0f} -> {:.0f} ({:.0f} wide)", f.base, size, after)
                                   : std::string());
    }
}

void FitNames(void* root) {
    bool on = menutext::RarityName() || menutext::LevelMarker();
    for (auto& f : g_fits) FitName(root, f, on);
}

// For the shop probe (WatchShopNames): each field's text, textWidth, width and size read back after the fit.
bool g_shopWatch = false;
std::vector<NameFitReadback> g_shopRead;
std::string g_shopTestName;  // SetShopTestName: put into the first row and the header at the next draw
bool g_shopTestPending = false;
void ReadBackShop(void* root) {
    g_shopRead.clear();
    for (const auto& f : g_shopFits) {
        NameFitReadback r;
        r.field = f.path;
        double vis = 1;
        if (!gfx::GetString(root, (f.path + ".text").c_str(), r.text) || r.text.empty()) continue;
        // a row without an item hides its m_ItemName clip (the field keeps its last text)
        size_t dot = f.path.rfind(".m_Text");
        if (dot != std::string::npos && Num(root, f.path.substr(0, dot) + "._visible", vis) && vis == 0) continue;
        double xscale = 100;
        Num(root, f.path + ".textWidth", r.textWidth);
        Num(root, f.path + "._width", r.width);
        Num(root, f.path + "._xscale", xscale);
        r.room = (xscale > 1 ? r.width * 100 / xscale : r.width) - 4;
        r.base = f.base;
        Value a[2] = {Value::Number(0), Value::Number(1)}, first;
        if (gfx::InvokeResult(root, (f.path + ".getTextFormat").c_str(), a, 2, first) && (first.type & 0x8F) >= 8 &&
            gfx::SetValue(root, kFitFmt, first))
            Num(root, std::string(kFitFmt) + ".size", r.size);
        gfx::ReleaseValue(first);
        g_shopRead.push_back(std::move(r));
    }
}

// The merchant screen (shop::MerchantRoot: MerchantMenu.swf in front): its name fields, as in the inventory. Only these
// fixed paths are read (no clip walk: see the other screens' panel code).
void ShopDraw(void* root) {
    if (root != g_shopRoot) {
        g_shopRoot = root;
        for (auto& f : g_shopFits) ResetFit(f);
    }
    if (g_shopTestPending) {  // as the movie sets them (.text)
        g_shopTestPending = false;
        gfx::SetString(root, (g_shopFits.front().path + ".text").c_str(), g_shopTestName.c_str());
        gfx::SetString(root, (g_shopFits.back().path + ".text").c_str(), g_shopTestName.c_str());
    }
    bool on = menutext::RarityName() || menutext::LevelMarker();
    for (auto& f : g_shopFits) FitName(root, f, on);
    if (g_shopWatch) ReadBackShop(root);
}
bool SafeShopDraw(void* root) {
    __try {
        ShopDraw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The Serpent Tome (ui_tome/tomemenu): its Share view's item header (shopnamelogic.h: the inventory header's Label,
// 382.95 px at 24), fitted like the inventory's. The tome's movie is found by its URL while the tome window is in front.
NameFit g_tomeFit = {"_root.m_PageMC.m_ShareMC.m_ItemHeader.textField", false};
void* g_tomeRoot = nullptr;      // the tome movie g_tomeFit was measured in
void* g_tomeNot[8] = {};         // movies drawn with the tome window in front that aren't the tome
int g_tomeNotCount = 0;
void* g_tomeWindow = nullptr;    // the tome window those were seen with
bool IsTomeRoot(void* root) {
    void* w = gamestate::ActiveWindowNow();
    const char* name = w ? gamestate::WindowName(w) : nullptr;
    if (!name || !strstr(name, "ui_tome/")) return false;
    if (w != g_tomeWindow) {
        g_tomeWindow = w;
        g_tomeRoot = nullptr;
        g_tomeNotCount = 0;
        ResetFit(g_tomeFit);
    }
    if (root == g_tomeRoot) return true;
    for (int i = 0; i < g_tomeNotCount; ++i)
        if (g_tomeNot[i] == root) return false;
    std::string url;
    gfx::GetString(root, "_root._url", url);
    if (textscroll::UrlKey(url).find("tomemenu") != std::string::npos) {
        g_tomeRoot = root;
        ResetFit(g_tomeFit);
        logger::Info("ItemHelp: tome movie found ({})", textscroll::UrlKey(url));
        return true;
    }
    if (g_tomeNotCount < 8) g_tomeNot[g_tomeNotCount++] = root;
    return false;
}
void TomeDraw(void* root) {
    if (!IsTomeRoot(root)) return;
    FitName(root, g_tomeFit, menutext::RarityName() || menutext::LevelMarker());
}
bool SafeTomeDraw(void* root) {
    __try {
        TomeDraw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The sacrifice screen's title (m_PossessedName: the movie sets htmlText = the weapon's name, white from the field's
// own format) in the possessed red too. Read every frame: the movie's next htmlText (on every highlight) brings its
// white back.
constexpr const char* kTitleColour = "_root.m_PossessedFeedInterface.m_PossessedName.textColor";
bool g_titleLogged = false;
void TitleColour(void* root) {
    double now = 0;
    if (!Num(root, kTitleColour, now)) return;
    double red = static_cast<double>(std::stoul(itemhelplogic::PossessedNameColour(), nullptr, 16));
    if (now == red) return;
    SetNum(root, kTitleColour, red);
    if (!g_titleLogged) {
        g_titleLogged = true;
        logger::Info("ItemHelp: sacrifice title colour 0x{:06x} -> 0x{:06x}", static_cast<unsigned>(now),
                     static_cast<unsigned>(red));
    }
}

void InventoryDraw(void* root) {
    if (!g_invRoot) {
        double v;
        if (!gfx::GetNumber(root, "_root.m_PageMC.m_ItemSelection.m_MoreInfoMC._visible", v)) return;
        g_invRoot = root;
        g_lastWheel = input::WheelTotal();
        logger::Write("ItemHelp: inventory movie found");
    }
    if (root != g_invRoot) return;
    // The feed interface's own flag (PossessedFeedInterface.MakeActive / MakeInactive). Not m_FeedableInventory._visible:
    // that list is never hidden before the first upgrade (only its parent panel is), so it read "open" all the time and
    // the wheel went to menuscroll's Up / Down instead of scrolling the grid (run 6, 2026-11-30).
    double active = 0;
    bool feed = gfx::GetNumber(root, "_root.m_PossessedFeedInterface.m_isFeedInterfaceActive", active) && active != 0 &&
                Visible(root, "_root.m_FeedableInventory") && !Visible(root, P(kSel, "m_MoreInfoMC"));
    if (feed != g_feedList) {
        g_feedList = feed;
        logger::Info("ItemHelp: sacrifice list {}", feed ? "open (wheel scrolls it)" : "closed");
    }
    UpdateGridBar(root);
    UpdateWheel(root);
    UpdatePanel(root);
    UpdateMoreInfoSize(root);
    KeepHeaderClear(root);
    FitNames(root);
    TitleColour(root);
}

bool SafeInventoryDraw(void* root) {
    __try {
        InventoryDraw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int g_faultsOther = 0, g_faultsInventory = 0;

void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    static bool shopFailed = false;
    if (!shopFailed && root && root == shop::MerchantRoot() && !SafeShopDraw(root)) {
        shopFailed = true;
        ++g_faultsOther;
        logger::Write("ItemHelp: exception in the merchant name fit; names left at the game's size there");
    }
    static bool tomeFailed = false;
    if (!tomeFailed && root && !SafeTomeDraw(root)) {
        tomeFailed = true;
        ++g_faultsOther;
        logger::Write("ItemHelp: exception in the tome name fit; names left at the game's size there");
    }
    if (!InventoryOpen()) {
        if (GenPanel* g = GenFor(root, false)) {
            static bool loggedGen = false;
            if (!g->failed && !SafeGenericDraw(root, *g)) {
                g->failed = true;
                ++g_faultsOther;
                if (!loggedGen) {
                    loggedGen = true;
                    logger::Write("ItemHelp: exception in the item panel code of another screen; panel text off there");
                }
            }
        }
        return;
    }
    static bool logged = false;
    if (!SafeInventoryDraw(root)) {
        g_ps.failed = true;
        ++g_faultsInventory;
        if (!logged) {
            logged = true;
            logger::Write("ItemHelp: exception in the inventory panel code; panel text off");
        }
    }
}

// Help text for the highlighted item (details builder, inventory only).
void NotePanelItem(const char* item) {
    std::string text = HelpFor(item);
    if (!text.empty() != g_panelHas || text != g_panelText) {
        g_panelHas = !text.empty();
        g_panelText = text;
        ++g_panelSerial;
    }
}

bool SafeNotePanelItem(const void* item) {
    __try {
        NotePanelItem(static_cast<const char*>(item));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_panelHas = false;
        ++g_panelSerial;
        return false;
    }
}

// Another screen's item details were built (merchant, Vulgrim, ...): its help text and the row labels the game sent,
// for the run-time panel (GenericDraw). Game thread.
void NoteGeneric(const char* item, const Value* rows, void* root) {
    GenPanel& g = *GenFor(root, true);
    g.lastUse = ++g_genClock;
    g.changedAt = timing::Seconds();  // the screen is (re)building: no clip access for kGenSettle
    std::string text = HelpFor(item);
    if (text != g.text) {
        g.text = text;
        ++g.serial;
    }
    std::vector<std::string> labels;
    if ((rows->type & 0x8F) == 9 && rows->objif) {
        unsigned n = ArraySize(*rows);
        for (unsigned i = 0; i < n && i < 16; ++i) {
            Value row;
            if (GetElement(*rows, i, row) && (row.type & 0x8F) >= 8) {
                std::string name = MemberString(row, "name");
                if (!name.empty()) {
                    labels.push_back(name);
                    if (name[0] == '$')
                        if (const char* t = Translate(name.c_str())) labels.push_back(t);
                }
            }
            Release(row);
        }
    }
    if (!labels.empty()) g.labels = labels;
    // A look that found no rows tries again with the next item (rows may not have been shown yet), a few times.
    static int retries = 0;
    if (g.phase == GenPanel::kFailed && retries < 6) {
        ++retries;
        g.phase = GenPanel::kIdle;
    }
}

bool SafeNoteGeneric(const void* item, const Value* rows, void* movie) {
    __try {
        void* root = *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18);
        if (root) NoteGeneric(static_cast<const char*>(item), rows, root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Comparison rows ---------------------------------------------------------------------------------------------
int g_loggedRows = 0;

// "0", "0%", "+0", "0-0", "0.0": digits present and all zero.
bool IsZeroValue(const std::string& v) {
    bool digit = false;
    for (char c : v) {
        if (c >= '1' && c <= '9') return false;
        if (c == '0') digit = true;
    }
    return digit;
}

double Diff(const Value& row) {
    Value d;
    double out = 0;
    if (GetMember(row, "diff", d)) d.Num(out);
    Release(d);
    return out;
}

// Rebuilds the rows array without the second loop's rows (properties only the compared item has). The new array is complete before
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
    std::string dropped;
    for (unsigned i = 0; i < n; ++i) {
        keep[i] = true;  // anything unreadable is kept
        Value row;
        if (GetElement(*arr, i, row) && (row.type & 0x8F) >= 8) {
            std::string name = MemberString(row, "name");
            if (!name.empty()) {
                bool own = false;  // an own label not used up by an earlier row
                for (int k = 0; k < nl && !own; ++k)
                    if (labels[k] == name) {
                        own = true;
                        labels[k].clear();  // used: a second row with this label isn't the item's own
                    }
                // The second loop's rows: a label the item has no modifier for, value 0, worse arrow. Base rows such
                // as Damage / Defense also have no modifier label of the item, but a real value: they stay.
                if (!own && IsZeroValue(MemberString(row, "value")) && Diff(row) < 0) {
                    keep[i] = false;
                    if (dropped.size() < 200) dropped += (dropped.empty() ? "" : ", ") + name;
                }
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
    if (g_loggedRows < 10) {
        ++g_loggedRows;
        logger::Info("ItemHelp: dropped {} comparison rows ({} kept): {}", n - kept, kept, dropped);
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

// Ostegoth's Lost Relics (relicrewardlogic.h): what one gives when sold, as value rows like a weapon's (the game shows none
// for them). A row is an object with name / value / diff, made as the builder makes its own.
bool CreateObject(void* root, Value& out) {
    using Fn = void(__fastcall*)(void*, Value*, const char*, const Value*, unsigned);
    reinterpret_cast<Fn>((*reinterpret_cast<void***>(root))[0x108 / 8])(root, &out, nullptr, nullptr, 0);
    return out.objif != nullptr && (out.type & 0x8F) >= 8;
}

void AddRelicRows(const char* item, Value* arr, void* root) {
    const relicreward::Relic* r = relicreward::Find(ClassNameOf(item));
    if (!r || (arr->type & 0x8F) != 9 || ArraySize(*arr) != 0) return;
    const int* held = *reinterpret_cast<const int* const*>(item + 0x3F0);  // a Consumable's quantity (cheats.cpp)
    std::string shown;
    for (const auto& line : relicreward::Rows(*r, held ? *held : 1)) {
        const char* text = Translate(line.key.c_str());
        const std::string label = relicreward::Label(line, text ? text : "");
        Value row;
        if (CreateObject(root, row)) {
            SetMember(row, "name", Value::String(label.c_str()));
            SetMember(row, "value", Value::String(line.value.c_str()));
            SetMember(row, "diff", Value::Number(0));
            PushBack(*arr, row);
            shown += (shown.empty() ? "" : ", ") + label + " " + line.value;
        }
        Release(row);
    }
    static int logged = 0;
    if (logged < 12) ++logged, logger::Info("ItemHelp: relic {}: {} ({})", r->cls, shown, gamestate::ActiveWindowName());
}

bool SafeAddRelicRows(const void* item, Value* arr, void* movie) {
    __try {
        void* root = *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18);
        if (root) AddRelicRows(static_cast<const char*>(item), arr, root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The item details builder: (owner, item, Value* outArray, movie, bool, bool). movie+0x18 is its MovieRoot.
void __fastcall DetailsDetour(void* owner, void* item, Value* out, void* movie, bool a, bool b) {
    sacrifice::BeforeItemDetails(item);  // a possessed weapon's special abilities after its stats
    g_detailsHook.call<void>(owner, item, out, movie, a, b);
    if (!item || !out || !movie) return;
    // Not for a sacrifice candidate (the possessed weapon upgrade's list): its rows are built through the same builder,
    // and its ability's explanation then showed in the possessed weapon's panel as if the weapon would get it (run35).
    if (InventoryOpen() && !sacrifice::InFeedDetails()) {
        g_highlighted = item;
        SafeNotePanelItem(item);  // the panel text follows every highlight change
        narration::ItemHighlighted(item);
    }
    sacrifice::OnItemDetails(item);                 // sacrifice candidate rows: the carry-over note
    static bool logged = false;
    if (!SafeDropForeignRows(item, out, movie) && !logged) {
        logged = true;
        logger::Write("ItemHelp: exception while filtering comparison rows; panel left as the game built it");
    }
    static bool loggedRelic = false;
    if (!SafeAddRelicRows(item, out, movie) && !loggedRelic) {
        loggedRelic = true;
        logger::Write("ItemHelp: exception while adding a relic's reward rows");
    }
    // Other screens (merchant, Vulgrim, Blackroot, trainer, tome, chronicle, popups): the run-time panel.
    static bool loggedGen = false;
    if (!InventoryOpen() && !SafeNoteGeneric(item, out, movie) && !loggedGen) {
        loggedGen = true;
        logger::Write("ItemHelp: exception while noting another screen's item panel");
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
        gamestate::NoteWindowName(window, name);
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
    gamestate::NoteWindowManager(wm);
    void* r = g_byNameHook.call<void*>(wm, out, name);
    if (out && name) NoteWindow(name, *out);
    return r;
}

void __fastcall WindowActivateDetour(void* wm, void** windowRef) {
    gamestate::NoteWindowManager(wm);
    void* next = windowRef ? *windowRef : nullptr;  // read before the call: the callee releases the reference
    if (next != g_activeWindow) {
        ResetInventoryRoot();  // the inventory movie may be replaced: find it again
        ++g_windowSerial;
    }
    g_activeWindow = next;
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
    if (narration::Enabled()) SafeNoteName(item, out);
}
const char* SafeClassName(const void* item) {
    __try {
        return ClassNameOf(item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

void HelpInto(const void* item, std::string& out) { out = HelpFor(static_cast<const char*>(item)); }
bool SafeHelp(const void* item, std::string& out) {
    __try {
        HelpInto(item, out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace

bool FeedListOpen() { return g_feedList && InventoryOpen(); }

void* InventoryRoot() { return InventoryOpen() ? g_invRoot : nullptr; }
void* HighlightedItem() { return InventoryOpen() ? g_highlighted : nullptr; }

int WindowSerial() { return g_windowSerial; }
void WatchShopNames(bool on) {
    g_shopWatch = on;
    if (!on) g_shopRead.clear();
}
std::vector<NameFitReadback> ShopNameFits() { return g_shopRead; }
void SetShopTestName(const std::string& name) {
    g_shopTestName = name;
    g_shopTestPending = true;
}

void HeaderToGameSize(void* root) {
    NameFit& f = g_fits[0];
    if (!root || f.applied <= 0 || f.base <= 0) return;
    __try {
        ApplySizeRaw(root, f.path.c_str(), f.base);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    f.applied = 0;
    f.text.clear();
    f.width = -1;
}

std::string HelpText(const void* item) {
    std::string out;
    if (!item || !g_cstr) return out;
    SafeHelp(item, out);
    return out;
}

bool ScalesWithLevel(const void* item, bool* onLevelUp) {
    if (!item || !g_cstr) return false;
    const char* cls = SafeClassName(item);
    const auto* sc = itemhelplogic::FindScalingClass(cls);
    if (sc && onLevelUp) *onLevelUp = sc->onLevelUp;
    return sc != nullptr;
}

std::string ItemClassName(const void* item) {
    const char* cls = item && g_cstr && memory::LooksLikeObject(item) ? SafeClassName(item) : nullptr;
    return cls ? cls : "";
}

int PanelFaults(bool otherScreens) { return otherScreens ? g_faultsOther : g_faultsInventory; }

int OtherPanelShows(std::string* window) {
    if (window) *window = g_genLastWindow;
    return g_genShown;
}

bool InventoryOpen() {
    if (!g_activeWindow) {
        g_feedList = false;
        return false;
    }
    for (auto w : g_inventoryWindows)
        if (w == g_activeWindow) return true;
    return false;
}

const char* Translated(const char* key) { return Translate(key); }

const char* NameString(const void* name) { return g_cstr && name ? g_cstr(name) : nullptr; }

void Install() {
    uintptr_t at = memory::Resolve(patches::kItemListEntry);
    uintptr_t loc = memory::Resolve(patches::kLocalize);
    if (!at || !loc) {
        logger::Write("ItemHelp: item list builder or localization lookup not found, NOT applied");
        buildcheck::MarkOff(buildcheck::Feature::ItemHelp);
        return;
    }
    // The builder's `call CStr` on the item name (see patches::kItemListEntryCStrCall).
    uintptr_t call = at + patches::kItemListEntryCStrCall;
    if (*reinterpret_cast<const uint8_t*>(call) != 0xE8) {
        logger::Write("ItemHelp: unexpected code in the item list builder, NOT applied");
        buildcheck::MarkOff(buildcheck::Feature::ItemHelp);
        return;
    }
    g_cstr = reinterpret_cast<CStr_t>(memory::RelTarget(call, 1, 5));
    g_localize = reinterpret_cast<Localize_t>(loc);
    hooks::Inline(g_hook, reinterpret_cast<void*>(at), reinterpret_cast<void*>(&EntryDetour));
    if (!g_hook) logger::Info("ItemHelp: failed to hook {:#x}", at);

    if (uintptr_t d = memory::Resolve(patches::kItemDetails)) {
        hooks::Inline(g_detailsHook, reinterpret_cast<void*>(d), reinterpret_cast<void*>(&DetailsDetour));
        if (!g_detailsHook) logger::Info("ItemHelp: failed to hook {:#x}", d);
    }
    uintptr_t byName = memory::Resolve(patches::kWindowByName), activate = memory::Resolve(patches::kWindowActivate);
    if (byName && activate) {
        hooks::Inline(g_byNameHook, reinterpret_cast<void*>(byName), reinterpret_cast<void*>(&WindowByNameDetour));
        if (g_byNameHook)
            hooks::Inline(g_activateHook, reinterpret_cast<void*>(activate), reinterpret_cast<void*>(&WindowActivateDetour));
    }
    if (g_activateHook) {
        framelimiter::AddTickListener(OnTick);
        hud::AddDrawListener(OnDraw);
    }
    logger::Info("ItemHelp: installed (description {}, comparison rows {}, window tracking {})", g_hook ? "on" : "off",
                 g_detailsHook ? "on" : "off", g_activateHook ? "on" : "off");
}
}  // namespace fixes::itemhelp
