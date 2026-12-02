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
// the rows of a panel found at run time in the movie the details builder ran for (docs section 12, GenericDraw).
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
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/sacrifice.h"
#include "gfx.h"
#include "input.h"
#include "itemhelplogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "textscroll.h"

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

// The help text for an item ("" if none): its special ability explained ("Execution: ..."), and the scaling line
// for items whose script class keeps them at Death's level (itemhelplogic.h, generated list). Callers run under SEH.
std::string HelpFor(const char* item) {
    std::string ability;
    std::string key = SpecialAbilityKey(item);
    if (!key.empty()) {
        if (const Ability* a = FindAbility(key.c_str())) {
            const char* name = Translate(key.c_str());
            ability = itemhelplogic::AbilityParagraph(name ? name : a->name, a->text);
        } else if (g_loggedMissing < 20) {
            ++g_loggedMissing;
            logger::Info("ItemHelp: no explanation for special ability \"{}\"", key);
        }
    }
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

bool SafeAugment(const void* item, Value* entry) {
    __try {
        Augment(static_cast<const char*>(item), entry);
        if (InventoryOpen()) MarkEquipped(entry);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- Inventory movie (ui_inventory/CharacterMenu_Inventory) -------------------------------------------------------
// Paths and behaviour from the decompiled movie (docs/item-property-help.md, section 9):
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
    int shownRows = -1;     // visible row count the field was laid out for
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

void ResetInventoryRoot() {
    g_invRoot = nullptr;
    g_ps = PanelState();
    g_grid = GridState();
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

// The area for the text, for `rows` visible property rows: with 4 or fewer, the free right column (rows 5..8 down to
// the panel's bottom); with more, the full width under the lowest visible row.
Rect Area(int rows) {
    Rect a;
    if (rows <= 4) {
        a.x = g_ps.row[5].x;
        a.y = g_ps.row[5].y;
        a.w = itemhelplogic::ColumnWidth(a.x, g_ps.row[5].w, itemhelplogic::kInventoryTextRight);
    } else {
        double minX = 1e9, maxR = -1e9, maxB = -1e9;
        for (int i = 1; i <= 8; ++i) {
            if (!g_ps.rowOk[i]) continue;
            minX = std::min(minX, g_ps.row[i].x);
            maxR = std::max(maxR, g_ps.row[i].x + g_ps.row[i].w);
            if (i <= rows) maxB = std::max(maxB, g_ps.row[i].y + g_ps.row[i].h);  // rows 1..rows are the shown ones
        }
        a.x = minX;
        a.y = maxB + kGap;
        a.w = std::min(maxR, itemhelplogic::kInventoryTextRight) - minX;  // inside the frame (itemhelplogic)
    }
    a.h = kPanelBottom - kMargin - a.y;
    return a;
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
    double pts[5][2] = {{kPanelLeft, kPanelBottom - 1}, {kPanelRight, kPanelBottom - 1}, {kPanelRight, bottom},
                        {kPanelLeft, bottom}, {kPanelLeft, kPanelBottom - 1}};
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
    Rect a = Area(rows);
    SetNum(root, f + "._x", a.x);
    SetNum(root, f + "._y", a.y);
    SetNum(root, f + "._width", a.w);
    double size = g_ps.baseSize, h = 0;
    for (int step = 0; step < 8; ++step) {
        SetNum(root, std::string(kFmt) + ".size", size);
        SetHelpText(root, f, kFmt, text);
        if (!Num(root, f + "._height", h)) break;
        if (h <= a.h || size <= g_ps.baseSize * 0.75) break;
        size = std::max(g_ps.baseSize * 0.75, size - 1);
    }
    double bottom = a.y + h;
    g_ps.bgVisible = bottom > kPanelBottom - kMargin;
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
                     rows, rows <= 4 ? "right column" : "under the rows", a.x, a.y, a.w, a.h, fx, fy, fw, fh, size,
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
    if (!g_ps.created) {
        if (!g_panelHas) return;  // create on first use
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
    if (g_panelHas && rows > 0 && (g_ps.shownSerial != g_panelSerial || g_ps.shownRows != rows)) {
        g_ps.shownSerial = g_panelSerial;
        g_ps.shownRows = rows;
        FillPanelField(root, g_panelText, rows);
    }
    bool want = g_panelHas && rows > 0 && !moreInfo && Visible(root, kSel);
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
// Their movies are not dumped, so the panel is found at run time, in the movie whose item details the game just built
// (the details builder's movie+0x18 MovieRoot): a breadth-first walk over its clips (MovieClip.getInstanceAtDepth over
// the timeline depths and the first dynamic ones, each child addressed by its _target), a few thousand calls per
// frame, finds every property row clip (the shared SubHeader component: m_TextField label + m_SubTextField value,
// SH_CLIK_Library) and every ScrollingTextBox (the "More Info" description). The rows' clip is the parent with the
// most rows whose label is one of the rows the game just sent (itemhelplogic::PickRowParent). DS2Fix then puts its
// own text field into that clip, under the lowest shown row, across the rows' width, with the row label's text format
// (as in the inventory), shrinking to 75 % before running past the panel's bottom (the clip's bounds), and a backing in
// the panel's black below it if it still does. Hidden while the description box's clip in the panel is shown over it
// (More Info open) and when the item has no help text. Logged ("ItemHelp: panel ...").
constexpr int kGenSlots = 3;
constexpr int kGenMaxClips = 500;     // clips visited per search
constexpr int kGenBudget = 3000;      // game calls per frame for the search
constexpr int kTimelineDepths = 256;  // timeline children: getInstanceAtDepth(-16384 + 1 .. 256)
constexpr int kDynamicDepths = 48;    // attachMovie / createEmptyMovieClip children at depths 0..47
constexpr int kMaxPathSegments = 12;

struct GenPanel {
    void* root = nullptr;
    unsigned lastUse = 0;
    std::string text;  // the highlighted item's help ("" none)
    int serial = 0;    // +1 when the text changes
    std::vector<std::string> labels;  // row labels the game sent last (keys and their translations)
    enum Phase { kIdle, kSearch, kFound, kFailed } phase = kIdle;
    std::vector<std::string> queue, seen;
    size_t next = 0;
    int clips = 0;
    std::vector<itemhelplogic::RowClip> rows;
    std::vector<std::string> boxes;      // ScrollingTextBox paths
    std::string parent;                  // the rows' clip
    std::vector<std::string> panelRows;  // its row clips
    std::string moreInfo;                // the description box's ancestor directly under parent ("" none)
    int windowSerial = -1;
    bool created = false, failed = false;
    double baseSize = 0;
    bool haveBounds = false;
    double left = 0, right = 0, bottom = 0;  // the rows' clip's bounds (own coordinates)
    int shownSerial = -1, shownRows = -1;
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

// Bounds of `clip` in `space`'s coordinates (MovieClip.getBounds).
bool Bounds(void* root, const std::string& clip, const std::string& space, double& xMin, double& xMax, double& yMin,
            double& yMax) {
    Value sp, b;
    if (!gfx::GetValue(root, space.c_str(), sp)) return false;
    bool ok = gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &sp, 1, b) && (b.type & 0x8F) >= 8;
    gfx::ReleaseValue(sp);
    if (ok) {
        const char* names[4] = {"xMin", "xMax", "yMin", "yMax"};
        double* outs[4] = {&xMin, &xMax, &yMin, &yMax};
        for (int i = 0; i < 4 && ok; ++i) {
            Value v;
            ok = GetMember(b, names[i], v) && v.Num(*outs[i]);
            Release(v);
        }
    }
    gfx::ReleaseValue(b);
    return ok && xMax > xMin && yMax > yMin && xMax - xMin < 1e6;
}

bool IsRowClip(void* root, const std::string& p) {
    double v;
    return Num(root, p + ".m_TextField._x", v) && Num(root, p + ".m_SubTextField._x", v);
}
bool IsTextBoxClip(void* root, const std::string& p) {
    double v;
    return Num(root, p + ".m_BaseHeight", v) && Num(root, p + ".m_Text._height", v);
}

// Queues the clip children of `p`; returns the game calls made.
int QueueChildren(void* root, GenPanel& g, const std::string& p) {
    double frame;
    if (!Num(root, p + "._currentframe", frame)) return 1;  // not a movie clip
    if (std::count(p.begin(), p.end(), '.') >= kMaxPathSegments) return 1;
    std::string fn = p + ".getInstanceAtDepth";
    int calls = 1;
    auto visit = [&](int depth) {
        Value d = Value::Number(depth), child;
        ++calls;
        if (gfx::InvokeResult(root, fn.c_str(), &d, 1, child) && IsDObj(child)) {
            std::string path = textscroll::TargetToPath(MemberString(child, "_target"));
            if (!path.empty() && path != p && std::find(g.seen.begin(), g.seen.end(), path) == g.seen.end()) {
                g.seen.push_back(path);
                g.queue.push_back(path);
            }
        }
        gfx::ReleaseValue(child);
    };
    for (int i = 1; i <= kTimelineDepths; ++i) visit(-16384 + i);
    for (int i = 0; i < kDynamicDepths; ++i) visit(i);
    return calls;
}

void StartSearch(GenPanel& g) {
    g.phase = GenPanel::kSearch;
    g.queue.assign(1, "_root");
    g.seen.assign(1, "_root");
    g.next = 0;
    g.clips = 0;
    g.rows.clear();
    g.boxes.clear();
    g.parent.clear();
    g.panelRows.clear();
    g.moreInfo.clear();
    g.created = g.failed = false;
    g.shownSerial = g.shownRows = -1;
    g.visible = g.bgVisible = false;
}

void FinishSearch(void* root, GenPanel& g) {
    g.queue.clear();
    g.seen.clear();
    g.parent = itemhelplogic::PickRowParent(g.rows);
    if (g.parent.empty()) {
        g.phase = GenPanel::kFailed;
        logger::Info("ItemHelp: panel rows not found in {} ({} clips, {} row clips; window {})", MovieUrlOf(root),
                     g.clips, g.rows.size(), gamestate::ActiveWindowName());
        return;
    }
    for (const auto& r : g.rows)
        if (r.parent == g.parent) g.panelRows.push_back(r.path);
    for (const auto& b : g.boxes)
        if (b.size() > g.parent.size() + 1 && b.compare(0, g.parent.size() + 1, g.parent + ".") == 0) {
            size_t end = b.find('.', g.parent.size() + 1);
            g.moreInfo = b.substr(0, end);
            break;
        }
    double y0 = 0;
    g.haveBounds = Bounds(root, g.parent, g.parent, g.left, g.right, y0, g.bottom);
    g.phase = GenPanel::kFound;
    logger::Info("ItemHelp: panel rows in {} ({} rows, description box {}, bounds x {:.0f}..{:.0f} bottom {:.0f}{}) in "
                 "{} (window {}; {} clips searched)",
                 g.parent, g.panelRows.size(), g.moreInfo.empty() ? "-" : g.moreInfo, g.left, g.right, g.bottom,
                 g.haveBounds ? "" : " (unknown)", MovieUrlOf(root), gamestate::ActiveWindowName(), g.clips);
}

void SearchStep(void* root, GenPanel& g) {
    int budget = kGenBudget;
    while (budget > 0 && g.next < g.queue.size() && g.clips < kGenMaxClips) {
        std::string p = g.queue[g.next++];
        ++g.clips;
        if (IsRowClip(root, p)) {
            itemhelplogic::RowClip r;
            r.path = p;
            r.parent = itemhelplogic::ParentPath(p);
            std::string label;
            gfx::GetString(root, (p + ".text").c_str(), label);
            r.matches = itemhelplogic::LabelMatches(label, g.labels);
            g.rows.push_back(r);
            budget -= 3;
            continue;
        }
        if (IsTextBoxClip(root, p)) {
            g.boxes.push_back(p);
            budget -= 2;
            continue;
        }
        budget -= QueueChildren(root, g, p);
    }
    if (g.next >= g.queue.size() || g.clips >= kGenMaxClips) FinishSearch(root, g);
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
    double size = g.baseSize, h = 0;
    for (int step = 0; step < 8; ++step) {
        SetNum(root, fmtPath + ".size", size);
        SetHelpText(root, f, fmtPath, g.text);
        if (!Num(root, f + "._height", h)) break;
        if (a.h <= 0 || h <= a.h || size <= g.baseSize * 0.75) break;
        size = std::max(g.baseSize * 0.75, size - 1);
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

// The description box covers our text (More Info open)?
bool MoreInfoOver(void* root, const GenPanel& g) {
    if (g.moreInfo.empty() || !Visible(root, g.moreInfo)) return false;
    double x0, x1, y0, y1;
    if (!Bounds(root, g.moreInfo, g.parent, x0, x1, y0, y1)) return false;
    itemhelplogic::Box mi{x0, y0, x1 - x0, y1 - y0, true}, me;
    std::string f = g.parent + ".ds2Help";
    if (!(Num(root, f + "._x", me.x) && Num(root, f + "._y", me.y) && Num(root, f + "._width", me.w) &&
          Num(root, f + "._height", me.h)))
        return false;
    return itemhelplogic::Overlap(mi, me);
}

void GenericDraw(void* root, GenPanel& g) {
    if (g.windowSerial != g_windowSerial) {  // another window came and went: check the found paths still hold
        g.windowSerial = g_windowSerial;
        if (g.phase == GenPanel::kFound && (g.panelRows.empty() || !IsRowClip(root, g.panelRows[0])))
            g.phase = GenPanel::kIdle;
        g.created = false;
        g.shownSerial = -1;
        g.visible = false;
    }
    if (g.text.empty() && !g.visible) return;  // nothing to show, nothing shown
    if (g.phase == GenPanel::kIdle) StartSearch(g);
    if (g.phase == GenPanel::kSearch) {
        SearchStep(root, g);
        return;
    }
    if (g.phase != GenPanel::kFound || g.failed) return;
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
    if (!g.text.empty() && shown > 0 && (g.shownSerial != g.serial || g.shownRows != shown)) {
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
}

bool SafeInventoryDraw(void* root) {
    __try {
        InventoryDraw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!InventoryOpen()) {
        if (GenPanel* g = GenFor(root, false)) {
            static bool loggedGen = false;
            if (!g->failed && !SafeGenericDraw(root, *g)) {
                g->failed = true;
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
    // A search that found no rows tries again with the next item (rows may not have been shown yet), a few times.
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

// The item details builder: (owner, item, Value* outArray, movie, bool, bool). movie+0x18 is its MovieRoot.
void __fastcall DetailsDetour(void* owner, void* item, Value* out, void* movie, bool a, bool b) {
    g_detailsHook.call<void>(owner, item, out, movie, a, b);
    if (!item || !out || !movie) return;
    if (InventoryOpen()) {
        g_highlighted = item;
        SafeNotePanelItem(item);  // the panel text follows every highlight change
    }
    sacrifice::OnItemDetails(item);                 // sacrifice candidate rows: the carry-over note
    static bool logged = false;
    if (!SafeDropForeignRows(item, out, movie) && !logged) {
        logged = true;
        logger::Write("ItemHelp: exception while filtering comparison rows; panel left as the game built it");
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

const char* NameString(const void* name) { return g_cstr && name ? g_cstr(name) : nullptr; }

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
    if (g_activateHook) {
        framelimiter::AddTickListener(OnTick);
        hud::AddDrawListener(OnDraw);
    }
    logger::Info("ItemHelp: installed (description {}, comparison rows {}, window tracking {})", g_hook ? "on" : "off",
                 g_detailsHook ? "on" : "off", g_activateHook ? "on" : "off");
}
}  // namespace fixes::itemhelp
