// Choosing armor and weapon looks in the inventory (the game's own catalog: the item grid with the item icons, per
// slot category, next to the 3D Death).
//
// Accept on an armor piece or weapon opens the game's item popup (Equip / Drop / ... / Cancel). DS2Fix adds rows
// there, before Cancel:
//   "Use this look"  on an item that isn't equipped: the equipped item of that slot takes this item's look, at once
//                    (Death in the inventory changes) and saved to DS2Fix.ini ([Appearance], through the settings
//                    registry, as the menus write it).
//   "Default look"   on the equipped item, when its slot shows another look: back to the item's own look (saved).
//   "All looks"      the catalog (below). The popup list has five row clips; more rows get copies (gfx::EnsureListRows).
//   The junk row (fixes/junk.cpp) comes in front of these.
// Weapons only offer looks of the class of the weapon equipped in that slot (appearancelist::Fits). Mouse, keyboard
// and pad all work: it is the game's own popup. (There is no separate preview: equipping an item already shows it.)
//
// How (CharacterMenu_Inventory, decompiled in <dumps>\as2): the Inventory component (SH_CLIK_Library
// com.darksiders.components.Inventory) dispatches "showSelectionPopup"; the movie's handler
// (onShowInventorySelectionPopup) fills a new array of { label, id, color, allow } and stores it in the component
// (selectionPopupDataProvider -> m_SelectionPopupDataProvider), then calls fixPopupColors, whose first line asks the
// game ExternalInterface "Platform.isJapaneseBuild"; after the handler returns the component hands that array to the
// popup list and shows the popup if the array isn't empty. DS2Fix's external filter sees that isJapaneseBuild call
// while _root.g_SelectionPopupRecentlyOpened is set and the popup isn't shown yet, and adds its rows to the array
// (Cancel moved to the end). A click on a row goes to the game as ExternalInterface "parent.doItemAction(...,
// container, index, id)"; DS2Fix takes the calls with its own ids and drops them. The popup's item is the inventory's
// highlighted item (itemhelp::HighlightedItem: the item of the last details build), checked against the player's
// inventory.
//
// The catalog: every look of a slot as inventory tiles, in the inventory itself (Death stays visible next to the grid).
// While it is on, the six slot categories (Shoulders, Body Armor, Gauntlets, Boots, Primary, Secondary; Death has no
// head armor in this game) show, instead of the items:
//   "Default look"   first (the equipped item's own icon): the slot shows the equipped item's own look;
//   one tile per look with the item's icon (appearanceicons_list.h, generated from scripts.obsp by
//                    tools/appearanceicons.py: the template's HudIcon, what the game's own entries show) and the look's
//                    name; looks of items the player doesn't hold have a grey name and say so in the description
//                    (More Info). Only looks of held items unless [Appearance] AnyLook ("Offer every look") is on;
//                    weapons only of the equipped weapon's class. The look the slot shows has the "E" corner mark;
//   the look sets    after "Default look" (fixes/lookset.cpp): "Default look, everything", Set 1 to 5, Unsaved look, Save look;
//   "Show my items"  last: back to the inventory's own items.
// Accept (pad A, Enter, Space) or a double click on a tile applies it at once, saved like the popup rows; there is no
// popup and no preview step. The catalog ends when the inventory closes (or with "Show my items").
// Ways in: the popup row "All looks"; the "Appearance..." button (Mod Settings, General tab, Appearance
// section, OpenCatalog): it closes the menus as the camera editor does (menu/menuclose.h: the Mod Settings page and the
// pause menu get their own Back, called in the movies, and the pause menu coming back is never drawn; always on (the probe
// camedtest switches it off for its reference run). Fallback and switched off: Esc presses held 0.1 s while the
// game is paused, each once the menu before reacted, esctap.h; a request while one is under way is ignored), opens the
// game's tabbed menu (map / inventory / skills / ...) with its key and switches it to the Inventory page, where the
// catalog shows at once. The key is the player's binding of the Chronicle Menu command (GAMEPLAY_CHRONICLEMENU, O by
// default): that one opens the tabbed menu, on the page it was last on. The Character Menu command
// (GAMEPLAY_CHARACTERMENU, I) opens the pause menu in this version (first in-game test: I brought up '$UI.Paused').
// The page switch is the tab row's own click path: the tab row is the movie SH_CategoryHeader (decompiled in
// <dumps>\as2), a separate movie in each tabbed window; a click on a tab dispatches "categoryChange" to the movie's
// OnCategoryClick(target), which calls ExternalInterface "parent.selectCategory(target.item.category or .item)", and
// the game's menu script swaps the window (CharacterMenu.SelectCategory("inventory") -> swapWindow). DS2Fix finds that
// movie while it draws (_root.m_CategoryHeader), and on the next tick (same window, see itemhelp::WindowSerial) calls
// _root.OnCategoryClick({item: the tab's entry}) with the entry of m_CategoryHeader.m_DataProvider whose category /
// item is "inventory" (the second tab if none is named so). If the inventory still isn't in front, the player can pick
// it: the catalog stays armed until the menu closes.
//
// How: the movie asks the game for a category's items with ExternalInterface "parent.updateInventoryItems(this,
// 'CallbackUpdateInventoryItems', itemType)" (itemType: the category's item type, e.g. PrimaryWeapon; refreshItemInventory
// in frame 2) and the game answers with Invoke(CallbackUpdateInventoryItems, array of item entries built by the item list
// entry builder: { image, name, description, rarity, container, containerIndex, equipped, isEquipment, canEquip, ... }).
// While the catalog is on, DS2Fix's Invoke filter empties that array (ObjectInterface SetArraySize, GFx 4.1 slot 0x58) and
// fills it with its own entries (container "ds2fix_look", containerIndex = look index, -1 Default, -2 Show my items), so
// the movie draws them like items. The calls the movie makes for an entry (getItemDetails / updateStats with that
// container on a highlight, doItemAction from a popup) are kept from the game: getItemDetails is answered with no rows
// (CallbackItemDetails() hides them) and the level requirement line is hidden, updateStats goes to the game as "no
// item" ("", -1, as the movie asks for an empty category). Accept on a catalog tile runs the popup path above; at
// isJapaneseBuild the filter sees that the highlighted entry (m_InventoryList.selectedIndex in
// m_InventoryListDataProvider) is a catalog tile, applies it and empties the popup array, so no popup shows. After a
// change the grid is asked again (_root.refreshItemInventory(), at the inventory movie's next draw) so the "E" mark
// moves.
//
// Pairing a request with its answer: the game answers updateInventoryItems inside the call (handler 0x1401A2548 builds
// the array and calls MovieRoot::Invoke before it returns), so DS2Fix forwards the request itself (gfx::CallGame) with
// the request's slot noted for the answer, and drops the original; nothing is left pending afterwards. DS2Fix's own
// calls into the inventory movie (refreshItemInventory, ShowItemInventory, showSelectedInventoryPopup) go through
// gfx::ForwardInvoke: with gfx::Invoke the game's answer, made while that call runs, skips the Invoke filters, and the
// grid got the items back (first in-game test: the catalog was filled once, 37 tiles, and the refresh right after it
// put the 10 owned scythes back on screen while DS2Fix still counted the catalog as shown).
//
// The inventory page asks for its start category (PrimaryWeapon) twice more once its open animation ends (OnPageLoop,
// from timeline frames of the page sprite and of the possessed-weapon panel, ~0.2 s after the window opens; it sets
// _root.g_AllowSound at its end): a category switch made before that is overruled. PageSettled() is true 1 s after
// g_AllowSound is seen set in this window.

#include "fixes/appearancemenu.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "appearanceicons_list.h"
#include "appearancelist.h"
#include "config.h"
#include "esctap.h"
#include "fixes/appearance.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/junk.h"
#include "fixes/lookset.h"
#include "fixes/keybinds.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "menu/menuclose.h"
#include "menu/modpage.h"
#include "navprompts.h"
#include "settings.h"
#include "timing.h"

namespace fixes::appearancemenu {
namespace {
namespace al = appearancelist;
using Value = gfx::Value;

#define DS2_INV "_root.m_PageMC.m_ItemSelection.m_Inventory"
constexpr const char* kProvider = DS2_INV ".m_SelectionPopupDataProvider";
constexpr const char* kPopupVisible = DS2_INV ".m_SelectionPopup._visible";
constexpr const char* kPopupList = DS2_INV ".m_SelectionPopup.m_PopupList";
constexpr const char* kGridProvider = DS2_INV ".m_InventoryListDataProvider";
constexpr const char* kGridIndex = DS2_INV ".m_InventoryList.selectedIndex";
constexpr const char* kShowPopup = DS2_INV ".showSelectedInventoryPopup";
constexpr const char* kRenderer = DS2_INV ".m_InventoryListRenderer";  // + 1..N: the grid's tiles
constexpr const char* kLevelReq = "_root.m_PageMC.m_ItemSelection.m_LevelRequirement._visible";
constexpr const char* kIdUse = "ds2fix_use", *kIdDefault = "ds2fix_default", *kIdCatalog = "ds2fix_catalog";
constexpr const char* kCatalog = "ds2fix_look";  // container of the catalog's entries
constexpr int kBackIndex = -2, kDefaultIndex = -1;
constexpr int kSetIndex = -10;  // a look set's tile: kSetIndex - its choice (Save look, -1: -9)
constexpr unsigned kPopupRows = 5;  // InventorySelectionPopupMC has five InventoryPopupListItemRenderer clips
constexpr double kDim = 0xA0A0A0;   // name colour of looks the player doesn't hold

// The popup DS2Fix last added rows to (game thread).
int g_popupSlot = -1, g_popupLook = -1;

// ---- catalog state
std::atomic<bool> g_armed{false};   // shown at the next inventory visit (any thread sets it)
bool g_on = false;                  // game thread: the slot categories show the catalog
int g_pendingSlot = -2;             // slot of the last updateInventoryItems request (-1 another category, -2 none)
int g_shownSlot = -1;               // the slot whose catalog the grid shows (-1: the grid shows items)
bool g_refresh = false;             // ask the grid again at the inventory movie's next draw
bool g_wasOpen = false;             // the inventory was in front at the last tick
int g_catalogPicks = 0;
int g_settledSerial = -1;           // window serial PageSettled measured for
double g_settledSince = -1;         // when g_AllowSound was first seen set in that window (-1 not yet)
std::atomic<DWORD> g_gameThread{0};
char g_itemTypes[al::kSlotCount][32] = {};  // the movie's item type per slot, as seen in its requests
char g_lastRequest[32] = {};                // the item type of the movie's last category request (any category)

// ---- opening from the menus (game thread)
enum class Open { Idle, Closing, KeyDown, WaitMenu };
std::atomic<bool> g_openRequest{false};
Open g_open = Open::Idle;
double g_openT0 = 0, g_keyAt = 0;
int g_keyVk = 0;
esctap::Closer g_esc;  // closing the menus: Esc presses (fallback, switch off)
menu::menuclose::Closer g_close(2, "Appearance...");  // closing the menus directly
std::atomic<bool> g_busy{false};  // g_open != Idle, for other threads
unsigned g_lastSig = 0;
bool g_openedInventory = false;  // the last "Appearance..." reached the Inventory page by itself
// The tabbed menu's tab row (SH_CategoryHeader movie), seen drawn while opening (game thread).
void* g_headerRoot = nullptr;
int g_headerSerial = -1;
double g_headerSeen = -1, g_tabAt = -1;
int g_tabTries = 0;
double g_tabWantedAt = -1;  // a probe asked for a tab (ClickMenuTab): the tab row is looked for for a moment
timing::Sustain g_gameplay;
timing::Sustain g_closedFor;  // the character menu is closed again: an armed catalog is dropped

// ---- Scaleform object access (GFx 4.1 ObjectInterface slots, as itemhelp uses them; SetArraySize 0x58 and SetElement
// 0x68 are the slots after GetArraySize 0x50 and GetElement 0x60 in that layout)
template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }
bool IsDObj(const Value& v) { return (v.type & 0x8F) == 10; }
bool IsArray(const Value& v) { return v.objif && (v.type & 0x8F) == 9; }
// A list entry object (the grid's empty tiles are undefined entries, see inventorygrid.cpp).
bool IsEntry(const Value& v) { return v.objif && (v.type & 0x8F) >= 8; }
void Release(Value& v) {
    if (v.objif && (v.type & 0x40)) Slot<void(__fastcall*)(void*, Value*, void*)>(v, 0x10)(v.objif, &v, Data(v));
    v = Value();
}
bool GetMember(const Value& obj, const char* name, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, Value*, bool)>(obj, 0x20)(obj.objif, Data(obj), name, &out,
                                                                                       IsDObj(obj));
}
bool SetMember(const Value& obj, const char* name, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, const char*, const Value*, bool)>(obj, 0x28)(obj.objif, Data(obj), name,
                                                                                              &v, IsDObj(obj));
}
unsigned ArraySize(const Value& arr) { return Slot<unsigned(__fastcall*)(void*, void*)>(arr, 0x50)(arr.objif, Data(arr)); }
bool SetArraySize(const Value& arr, unsigned n) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned)>(arr, 0x58)(arr.objif, Data(arr), n);
}
bool GetElement(const Value& arr, unsigned i, Value& out) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned, Value*)>(arr, 0x60)(arr.objif, Data(arr), i, &out);
}
bool SetElement(const Value& arr, unsigned i, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, unsigned, const Value*)>(arr, 0x68)(arr.objif, Data(arr), i, &v);
}
bool PushBack(const Value& arr, const Value& v) {
    return Slot<bool(__fastcall*)(void*, void*, const Value*)>(arr, 0x78)(arr.objif, Data(arr), &v);
}
// MovieRoot::CreateObject (vtable 0x108), as the item list entry builder calls it: (root, out, class, args, n).
bool CreateObject(void* root, Value& out) {
    using Fn = void(__fastcall*)(void*, Value*, const char*, const Value*, unsigned);
    reinterpret_cast<Fn>((*reinterpret_cast<void***>(root))[0x108 / 8])(root, &out, nullptr, nullptr, 0);
    return out.objif != nullptr;
}
// A string member copied into `out` ("" if missing).
void MemberText(const Value& obj, const char* name, char* out, size_t cap) {
    out[0] = 0;
    Value v;
    if (GetMember(obj, name, v) && v.Str()) std::snprintf(out, cap, "%s", v.Str());
    Release(v);
}
bool MemberNumber(const Value& obj, const char* name, double& out) {
    Value v;
    bool ok = GetMember(obj, name, v) && v.Num(out);
    Release(v);
    return ok;
}
bool MemberTrue(const Value& obj, const char* name) {
    Value v;
    bool t = GetMember(obj, name, v) && (v.type & 0x8F) == 2 && v.b;
    Release(v);
    return t;
}

struct Row {
    const char* label;
    const char* id;
};

// One popup row object { label, id, color: white, allow: 1 }.
bool MakeRow(void* root, const Row& r, Value& out) {
    if (!CreateObject(root, out)) return false;
    SetMember(out, "label", Value::String(r.label));
    SetMember(out, "id", Value::String(r.id));
    SetMember(out, "color", Value::Number(16777215));
    SetMember(out, "allow", Value::Number(1));
    return true;
}

// Rows in the popup array now (-1: not readable). SEH.
int PopupSize(void* root) {
    Value arr;
    int n = -1;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) n = static_cast<int>(ArraySize(arr));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        n = -1;
    }
    gfx::ReleaseValue(arr);
    return n;
}

// Adds `rows` to the popup array, keeping its last row (Cancel) last. SEH: the caller holds no C++ objects.
int AddRows(void* root, const Row* rows, int count) {
    Value arr;
    int added = 0;
    __try {
        if (!gfx::GetValue(root, kProvider, arr) || !IsArray(arr)) {
            gfx::ReleaseValue(arr);
            return -1;
        }
        unsigned n = ArraySize(arr);
        Value last;
        bool haveLast = n > 0 && GetElement(arr, n - 1, last);
        for (int i = 0; i < count; ++i) {
            Value row;
            if (!MakeRow(root, rows[i], row)) break;
            bool ok = (i == 0 && haveLast) ? SetElement(arr, n - 1, row) : PushBack(arr, row);
            Release(row);
            if (!ok) break;
            ++added;
        }
        if (haveLast && added > 0) PushBack(arr, last);
        Release(last);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        added = -1;
    }
    gfx::ReleaseValue(arr);
    return added;
}

// Empties the popup array: the component then doesn't show the popup (SEH).
bool ClearPopup(void* root) {
    Value arr;
    bool ok = false;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) ok = SetArraySize(arr, 0) && ArraySize(arr) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    gfx::ReleaseValue(arr);
    return ok;
}

// Whether the popup array has a row whose id is `id`, or starts with it (SEH).
bool HasRow(void* root, const char* id, bool prefix = false);
bool HasOurRows(void* root) { return HasRow(root, "ds2fix_", true); }
bool HasRow(void* root, const char* want, bool prefix) {
    Value arr;
    bool ours = false;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            for (unsigned i = 0; i < n && i < 16 && !ours; ++i) {
                Value e;
                if (GetElement(arr, i, e)) {
                    Value id;
                    if (GetMember(e, "id", id) && id.Str() &&
                        (prefix ? std::strncmp(id.Str(), want, std::strlen(want)) : std::strcmp(id.Str(), want)) == 0)
                        ours = true;
                    Release(id);
                }
                Release(e);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ours = true;  // don't touch it
    }
    gfx::ReleaseValue(arr);
    return ours;
}

std::string Narrow(const wchar_t* w) {
    std::string s;
    for (; w && *w; ++w) s += *w < 128 ? static_cast<char>(*w) : '?';
    return s;
}

// The looks' labels as plain char strings (static, so they can go into Scaleform values).
const char* Label(int look) {
    struct Labels {
        char text[al::kLookCount][40];
    };
    static const Labels labels = [] {
        Labels l{};
        for (int i = 0; i < al::kLookCount; ++i) {
            int k = 0;
            for (const wchar_t* w = al::kLooks[i].label; *w && k < 39; ++w)
                l.text[i][k++] = *w < 128 ? static_cast<char>(*w) : '?';
        }
        return l;
    }();
    return look >= 0 && look < al::kLookCount ? labels.text[look] : "";
}

// The inventory icon of a look's piece for a slot (appearanceicons_list.h), and its rarity.
struct IconInfo {
    const char* icon = "";
    int rarity = 0;
};
const IconInfo& Icon(int look, int slot) {
    struct Table {
        IconInfo at[al::kLookCount][al::kSlotCount];
    };
    static const Table table = [] {
        Table t{};
        for (int i = 0; i < al::kLookCount; ++i)
            for (int s = 0; s < al::kSlotCount; ++s) {
                const char* vis = al::kLooks[i].visual[s];
                if (!vis) continue;
                for (auto& li : appearanceicons::kIcons)
                    if (_stricmp(li.visual, vis) == 0) {
                        t.at[i][s] = {li.icon, li.rarity};
                        break;
                    }
            }
        return t;
    }();
    static const IconInfo none;
    return look >= 0 && look < al::kLookCount && slot >= 0 && slot < al::kSlotCount ? table.at[look][slot] : none;
}

const settings::Setting* SlotSetting(int slot) {
    for (auto& s : settings::All())
        if (_wcsicmp(s.section, L"Appearance") == 0 && _wcsicmp(s.key, al::kSlots[slot].key) == 0) return &s;
    return nullptr;
}

void Store(int slot, const wchar_t* label) {
    if (const settings::Setting* s = SlotSetting(slot)) {
        settings::Value v;
        v.text = label;
        settings::Write(*s, v);  // ini + appearance::Reload
    }
    logger::Info("AppearanceMenu: {} = {} (written to DS2Fix.ini)", al::kSlots[slot].label, Narrow(label));
}

void Sound(const char* name) {  // only from inside an external filter
    Value a[3] = {Value::String("Sound"), Value::String("playUISoundByName"), Value::String(name)};
    gfx::CallGame("A", a, 3);
}

bool IsStr(const Value& v, const char* s) { return v.Str() && std::strcmp(v.Str(), s) == 0; }

// The slot of the movie's item type (the category), -1 for the other categories (overview, talismans, ...).
int SlotOfItemType(const char* type) {
    if (!type) return -1;
    static const char* const kAliases[al::kSlotCount][3] = {
        {"Shoulders", "Shoulder", "shoulders"}, {"Body", "BodyArmor", "Chest"},  {"Gauntlets", "Gloves", "Gauntlet"},
        {"Boots", "Boot", "boots"},             {"Primary", "PrimaryWeapon", ""}, {"Secondary", "SecondaryWeapon", ""}};
    for (int s = 0; s < al::kSlotCount; ++s) {
        if (_stricmp(type, std::string(al::kSlots[s].container).c_str()) == 0) return s;
        for (const char* a : kAliases[s])
            if (*a && _stricmp(type, a) == 0) return s;
    }
    return -1;
}

// ---- the catalog's entries

// One inventory entry for a catalog tile (fields as the item list entry builder sets them).
bool MakeEntry(void* root, Value& out, const char* name, const char* desc, const char* image, int index, int rarity,
               bool current, bool dim, const char* mark = "") {
    if (!CreateObject(root, out)) return false;
    SetMember(out, "name", Value::String(name));
    SetMember(out, "description", Value::String(desc));
    SetMember(out, "image", Value::String(image));
    SetMember(out, "rarity", Value::Number(rarity));
    SetMember(out, "container", Value::String(kCatalog));
    SetMember(out, "containerIndex", Value::Number(index));
    SetMember(out, "levelRequirement", Value::Number(0));
    SetMember(out, "isNew", Value::Bool(false));
    SetMember(out, "isEquipment", Value::Bool(true));
    SetMember(out, "canEquip", Value::Bool(true));
    SetMember(out, "canDrop", Value::Bool(false));
    SetMember(out, "canFeed", Value::Bool(false));
    SetMember(out, "equipped", Value::Bool(current));
    if (current || *mark) SetMember(out, "text", Value::String(*mark ? mark : "E"));  // the corner mark (E: as itemhelp marks equipped items)
    if (dim) SetMember(out, "color", Value::Number(kDim));
    return true;
}

bool Offered(int slot, int look, int wanted) {
    if (!al::kLooks[look].visual[slot]) return false;
    if (al::IsWeaponSlot(slot) && !al::Fits(look, slot, appearance::EquippedLook(slot))) return false;
    return look == wanted || appearance::AnyLook() || appearance::Owned(slot, look);
}

// Replaces the game's entries in `arr` (the category's items) with the catalog of `slot`. Returns the entry count, -1
// on failure. SEH: no C++ objects here.
int FillCatalog(void* root, const Value& arr, int slot) {
    int count = -1;
    static lookset::Tile sets[lookset::kMaxTiles];
    const int setCount = lookset::Tiles(slot, sets);
    __try {
        char ownImage[128] = "", ownName[96] = "";
        double ownRarity = 0;
        unsigned n = ArraySize(arr);
        for (unsigned i = 0; i < n && i < 512 && !ownImage[0]; ++i) {
            Value e;
            if (GetElement(arr, i, e) && MemberTrue(e, "equipped")) {
                MemberText(e, "image", ownImage, sizeof ownImage);
                MemberText(e, "name", ownName, sizeof ownName);
                MemberNumber(e, "rarity", ownRarity);
            }
            Release(e);
        }
        if (!SetArraySize(arr, 0) || ArraySize(arr) != 0) return -1;
        int wanted = appearance::Wanted(slot);
        int equipped = appearance::EquippedLook(slot);
        const char* slotName = al::kSlots[slot].label;
        char desc[320];
        count = 0;
        Value e;
        std::snprintf(desc, sizeof desc,
                      "%s only: shows the item you wear%s%s.", slotName, ownName[0] ? ", " : "", ownName);
        const char* defImage = ownImage[0] ? ownImage : equipped >= 0 ? Icon(equipped, slot).icon : "";
        if (MakeEntry(root, e, "Default look", desc, defImage, kDefaultIndex, static_cast<int>(ownRarity), wanted < 0,
                      false) &&
            PushBack(arr, e))
            ++count;
        Release(e);
        for (int i = 0; i < setCount; ++i) {
            const lookset::Tile& t = sets[i];
            const char* image = t.look >= 0 && Icon(t.look, slot).icon[0] ? Icon(t.look, slot).icon : defImage;
            if (MakeEntry(root, e, t.name, t.desc, image, kSetIndex - t.choice, 0, t.current, false, t.mark) && PushBack(arr, e)) ++count;
            Release(e);
        }
        for (int look = 0; look < al::kLookCount; ++look) {
            if (!Offered(slot, look, wanted)) continue;
            bool owned = appearance::Owned(slot, look);
            const IconInfo& ic = Icon(look, slot);
            std::snprintf(desc, sizeof desc,
                          "%s only: looks like this. The item you wear keeps its stats.%s", slotName,
                          owned ? "" : " You don't have this one (\"Offer every look\" is on).");
            if (MakeEntry(root, e, Label(look), desc, ic.icon, look, ic.rarity, look == wanted, !owned) &&
                PushBack(arr, e))
                ++count;
            Release(e);
        }
        const char* backImage = appearanceicons::kSlotIcons[slot][0] ? appearanceicons::kSlotIcons[slot] : defImage;
        if (MakeEntry(root, e, "Show my items", "Back to your items. The looks stay on.",
                      backImage, kBackIndex, 0, false, false) &&
            PushBack(arr, e))
            ++count;
        Release(e);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = -1;
    }
    return count;
}

// The highlighted grid entry's containerIndex if it is a catalog tile (SEH).
bool SelectedCatalogEntry(void* root, int& index, char* desc = nullptr, size_t descSize = 0) {
    double sel = -1;
    if (!gfx::GetNumber(root, kGridIndex, sel) || sel < 0) return false;
    Value arr;
    bool ours = false;
    __try {
        if (gfx::GetValue(root, kGridProvider, arr) && IsArray(arr) && sel < ArraySize(arr)) {
            Value e;
            if (GetElement(arr, static_cast<unsigned>(sel), e) && IsEntry(e)) {
                Value c;
                double idx = 0;
                if (GetMember(e, "container", c) && IsStr(c, kCatalog) && MemberNumber(e, "containerIndex", idx)) {
                    ours = true;
                    index = static_cast<int>(idx);
                    if (desc) MemberText(e, "description", desc, descSize);
                }
                Release(c);
            }
            Release(e);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ours = false;
    }
    gfx::ReleaseValue(arr);
    return ours;
}

void CatalogOff(const char* why) {
    if (g_on || g_armed) logger::Info("AppearanceMenu: catalog off ({})", why);
    g_on = false;
    g_armed = false;
    g_shownSlot = -1;
}

// Accept on a catalog tile (game thread, inside the popup's isJapaneseBuild call).
void PickCatalog(int index) {
    int slot = g_shownSlot;
    ++g_catalogPicks;
    if (index == kBackIndex) {
        CatalogOff("Show my items");
        g_refresh = true;
        Sound("UI_pause_inventory_item_cancel");
        return;
    }
    if (slot < 0) return;
    if (index <= kSetIndex + 1) {
        const bool done = lookset::Pick(kSetIndex - index);
        g_refresh = done;
        Sound(done ? "UI_inventory_item_activation" : "UI_error");
        return;
    }
    if (index == kDefaultIndex) {
        logger::Info("AppearanceMenu: catalog: {}: Default look picked", al::kSlots[slot].label);
        Store(slot, al::kDefault);
    } else if (index >= 0 && index < al::kLookCount && al::kLooks[index].visual[slot]) {
        logger::Info("AppearanceMenu: catalog: {}: {} picked ({}held)", al::kSlots[slot].label, Label(index),
                     appearance::Owned(slot, index) ? "" : "not ");
        Store(slot, al::kLooks[index].label);
    } else {
        logger::Info("AppearanceMenu: catalog: entry {} is no look for {}", index, al::kSlots[slot].label);
        return;
    }
    g_refresh = true;
    Sound("UI_inventory_item_activation");
}

void CatalogOnNow(const char* why) {
    if (g_on) return;
    g_on = true;
    g_refresh = true;
    logger::Info("AppearanceMenu: catalog on ({}; every look{})", why,
                 appearance::AnyLook() ? "" : " of the items you have; \"Offer every look\" is off");
}

// ---- the popup on a real item

// The popup is being built for the highlighted item: add DS2Fix's rows (game thread, inside the movie's handler).
void OnPopupBuilt(void* root) {
    void* item = itemhelp::HighlightedItem();
    int own = -1;
    int slot = appearance::ItemSlot(item, own);
    g_popupSlot = g_popupLook = -1;
    Row rows[3];
    int n = 0;
    for (const auto& r : junk::PopupRows(item, HasRow(root, "drop")))
        if (n < 1) rows[n++] = {r.label, r.id};
    const int junkRows = n;
    if (slot < 0 && n == 0) return;
    bool fits = slot >= 0 && own >= 0 && (!al::IsWeaponSlot(slot) || al::Fits(own, slot, appearance::EquippedLook(slot)));
    if (fits) {
        bool equipped = own == appearance::EquippedLook(slot);
        int wanted = appearance::Wanted(slot);
        if (!equipped && wanted != own) rows[n++] = {"Use this look", kIdUse};
        if (equipped && wanted >= 0 && wanted != own) rows[n++] = {"Default look", kIdDefault};
    }
    int have = PopupSize(root);
    if (have < 0) return;
    if (slot >= 0) rows[n++] = {"All looks", kIdCatalog};
    // The list has kPopupRows row clips: more are copies of the last one; without them the list scrolls.
    if (have + n > static_cast<int>(kPopupRows)) {
        const std::string popup = DS2_INV ".m_SelectionPopup";
        const int made = gfx::EnsureListRows(root, popup, "m_Renderer", kPopupList, have + n, 9);
        double x = 0;
        if (made > 0 && gfx::GetNumber(root, (popup + ".m_Renderer1._x").c_str(), x))
            for (int i = kPopupRows + 1; i <= have + n; ++i)
                gfx::SetNumber(root, (popup + ".m_Renderer" + std::to_string(i) + "._x").c_str(), x);
        if (made) logger::Info("AppearanceMenu: item popup: {} more row clip(s) for {} rows", made, have + n);
    }
    g_popupSlot = slot;
    g_popupLook = own;
    int added = AddRows(root, rows, n);
    logger::Info("AppearanceMenu: item popup for {} ({}): {} row(s) added, {} of them junk{}", slot >= 0 ? al::kSlots[slot].label : "an item",
                 own >= 0 ? Label(own) : "look not in DS2Fix's list", added < 0 ? 0 : added, junkRows,
                 added == n ? "" : " (FAILED to add all)");
}

// A call the movie makes for one of the catalog's entries (its container is ours): kept from the game.
bool CatalogEntryCall(void* root, const Value* args, unsigned n) {
    if (n < 4) return true;
    if (IsStr(args[1], "getItemDetails")) {
        // No property rows, no level requirement for a look.
        std::string cb = std::string("_root.") + (args[3].Str() ? args[3].Str() : "CallbackItemDetails");
        gfx::Invoke(root, cb.c_str(), nullptr, 0);
        gfx::SetBool(root, kLevelReq, false);
        return true;
    }
    if (IsStr(args[1], "updateStats")) {  // as for an empty category: the stats without a compared item
        Value a[6] = {Value::String("parent"), Value::String("updateStats"), Value::String("this"),
                      Value::String(args[3].Str() ? args[3].Str() : "CallbackUpdateStats"), Value::String(""),
                      Value::Number(-1)};
        gfx::CallGame("A", a, 6);
        return true;
    }
    logger::Info("AppearanceMenu: catalog entry: '{}' kept from the game", args[1].Str() ? args[1].Str() : "?");
    return true;
}

bool OnExternal(void* root, const char* method, Value* args, unsigned n) {
    if (!method || std::strcmp(method, "A") != 0 || n < 2 || !root || !itemhelp::InventoryOpen()) return false;
    if (IsStr(args[0], "parent")) {
        if (IsStr(args[1], "updateInventoryItems") && n >= 5) {
            const char* type = args[4].Str();
            std::snprintf(g_lastRequest, sizeof g_lastRequest, "%s", type ? type : "");
            int slot = SlotOfItemType(type);
            g_pendingSlot = slot;
            if (slot >= 0 && type && std::strcmp(g_itemTypes[slot], type) != 0) {
                std::snprintf(g_itemTypes[slot], sizeof g_itemTypes[slot], "%s", type);
                logger::Info("AppearanceMenu: inventory category '{}' = {}", type, al::kSlots[slot].label);
            }
            // The game answers inside the call: forward it now, so the answer (OnInvoke) is this request's, then
            // drop the original. If it can't be forwarded, the slot stays noted for the answer as before.
            bool forwarded = gfx::CallGame(method, args, n);
            if (forwarded) g_pendingSlot = -2;
            return forwarded;
        }
        for (unsigned i = 2; i < n; ++i)
            if (IsStr(args[i], kCatalog)) return CatalogEntryCall(root, args, n);
    }
    if (root != itemhelp::InventoryRoot()) return false;
    if (IsStr(args[0], "Platform") && IsStr(args[1], "isJapaneseBuild")) {
        double recent = 0, visible = 1;
        if (gfx::GetNumber(root, "_root.g_SelectionPopupRecentlyOpened", recent) && recent != 0 &&
            gfx::GetNumber(root, kPopupVisible, visible) && visible == 0 && !HasOurRows(root)) {
            int index = 0;
            if (SelectedCatalogEntry(root, index)) {
                bool cleared = ClearPopup(root);
                if (!cleared) logger::Write("AppearanceMenu: catalog: could not empty the item popup");
                PickCatalog(index);
            } else {
                OnPopupBuilt(root);
            }
        }
        return false;
    }
    if (IsStr(args[0], "parent") && IsStr(args[1], "doItemAction")) {
        const char* id = args[n - 1].Str();
        if (!id || std::strncmp(id, "ds2fix_", 7) != 0) return false;
        if (junk::OnPopupRow(id)) return true;
        int slot = g_popupSlot, look = g_popupLook;
        if (std::strcmp(id, kIdCatalog) == 0) {
            g_armed = true;
            CatalogOnNow("item popup");
            return true;
        }
        if (slot < 0) return true;
        if (std::strcmp(id, kIdUse) == 0 && look >= 0) Store(slot, al::kLooks[look].label);
        else if (std::strcmp(id, kIdDefault) == 0) Store(slot, al::kDefault);
        return true;  // ours: the game never sees it
    }
    return false;
}

// The game answers a category request: the catalog's entries instead of the items while it is on.
bool OnInvoke(void* root, const char* path, const Value* args, unsigned n) {
    if (!path) return false;
    size_t len = std::strlen(path);
    constexpr size_t kCbLen = sizeof("CallbackUpdateInventoryItems") - 1;
    if (len < kCbLen || std::strcmp(path + len - kCbLen, "CallbackUpdateInventoryItems") != 0) return false;
    int slot = g_pendingSlot;
    g_pendingSlot = -2;
    g_shownSlot = -1;
    if (!itemhelp::InventoryOpen()) return false;
    if (g_armed && !g_on) CatalogOnNow("inventory opened");
    if (!g_on || slot < 0 || n < 1 || !IsArray(args[0])) return false;
    int count = FillCatalog(root, args[0], slot);
    if (count < 0) {
        logger::Info("AppearanceMenu: catalog: could not fill the {} grid; it shows the items", al::kSlots[slot].label);
        return false;
    }
    g_shownSlot = slot;
    static int logs = 0;
    if (logs++ < 40) logger::Info("AppearanceMenu: catalog: {} grid: {} tiles", al::kSlots[slot].label, count);
    return false;
}

void OnDraw(void* root) {
    if (!root || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    bool probeWants = g_tabWantedAt >= 0 && timing::Seconds() - g_tabWantedAt < 1.0;
    if ((g_open == Open::WaitMenu || probeWants) && root != itemhelp::InventoryRoot()) {
        double index = 0;
        if (gfx::GetNumber(root, "_root.m_CategoryHeader.m_SelectedIndex", index)) {
            g_headerRoot = root;
            g_headerSerial = itemhelp::WindowSerial();
            g_headerSeen = timing::Seconds();
        }
        return;
    }
    if (!g_refresh || root != itemhelp::InventoryRoot()) return;
    g_refresh = false;
    // ForwardInvoke: the game's answer (CallbackUpdateInventoryItems, made while this runs) must reach OnInvoke.
    gfx::ForwardInvoke(root, "_root.refreshItemInventory", nullptr, 0);
}

// ---- the tabbed menu's Inventory tab

// The tab row's entries: the index of the first tab named one of `want` (category, else item; in the order of `want`:
// -1 none), the tab count, and their names for the log. SEH.
int FindTab(void* root, const char* const* want, int wantCount, int& count, char* names, size_t cap) {
    count = 0;
    names[0] = 0;
    int found = -1, foundRank = wantCount;
    Value arr;
    __try {
        if (gfx::GetValue(root, "_root.m_CategoryHeader.m_DataProvider", arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            count = static_cast<int>(n);
            size_t used = 0;
            for (unsigned i = 0; i < n && i < 16; ++i) {
                Value e;
                if (GetElement(arr, i, e)) {
                    char cat[48], item[48];
                    MemberText(e, "category", cat, sizeof cat);
                    MemberText(e, "item", item, sizeof item);
                    const char* id = cat[0] ? cat : item;
                    for (int w = 0; w < foundRank; ++w)
                        if (_stricmp(cat, want[w]) == 0 || _stricmp(item, want[w]) == 0) {
                            found = static_cast<int>(i);
                            foundRank = w;
                            break;
                        }
                    if (used + 1 < cap) {
                        int w = std::snprintf(names + used, cap - used, "%s%s", used ? " " : "", id[0] ? id : "?");
                        if (w > 0) used = used + static_cast<size_t>(w) < cap ? used + static_cast<size_t>(w) : cap - 1;
                    }
                }
                Release(e);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        found = -1;
    }
    gfx::ReleaseValue(arr);
    return found;
}

int FindInventoryTab(void* root, int& count, char* names, size_t cap) {
    static const char* const kInventory[] = {"inventory"};
    return FindTab(root, kInventory, 1, count, names, cap);
}

// Clicks tab `index` the way the tab row does: _root.OnCategoryClick({item: entry}) (-> parent.selectCategory). SEH.
bool ClickTab(void* root, int index) {
    Value arr;
    bool ok = false;
    __try {
        if (gfx::GetValue(root, "_root.m_CategoryHeader.m_DataProvider", arr) && IsArray(arr)) {
            Value e, target;
            if (GetElement(arr, static_cast<unsigned>(index), e) && CreateObject(root, target) &&
                SetMember(target, "item", e)) {
                gfx::SetNumber(root, "_root.m_CategoryHeader.selectedIndex", index);  // the highlight, as a click
                ok = gfx::ForwardInvoke(root, "_root.OnCategoryClick", &target, 1);
            }
            Release(target);
            Release(e);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    gfx::ReleaseValue(arr);
    return ok;
}

// While opening: the tabbed menu is in front on another page; switch it to Inventory (game thread, tick).
void SwitchToInventory(double now) {
    void* root = g_headerRoot;
    if (!root || g_headerSerial != itemhelp::WindowSerial() || now - g_headerSeen > 0.5) return;  // not this window's
    if (g_tabTries >= 3 || (g_tabAt >= 0 && now - g_tabAt < 2.0)) return;
    ++g_tabTries;
    g_tabAt = now;
    int count = 0;
    char names[256];
    int tab = FindInventoryTab(root, count, names, sizeof names);
    bool guessed = tab < 0 && count >= 2;
    if (guessed) tab = 1;  // the Inventory icon is the second tab (map, inventory, ...)
    if (tab < 0) {
        logger::Info("AppearanceMenu: Appearance...: no Inventory tab in the menu's tab row ({} tabs: {})", count, names);
        return;
    }
    bool ok = ClickTab(root, tab);
    logger::Info("AppearanceMenu: Appearance...: {} on {}: Inventory tab {} of {}{} clicked{} (tabs: {})",
                 g_tabTries == 1 ? "menu open" : "still", gamestate::ActiveWindowName(), tab + 1, count,
                 guessed ? " (no tab named inventory: the second)" : "", ok ? "" : " (FAILED)", names);
}

// ---- opening from the menus

void SendKey(int vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

// The key of the tabbed menu (Chronicle Menu command; see the top of the file for why not Character Menu).
int MenuKey() {
    int vk = keybinds::GameplayInput(navprompts::kCmdChronicleMenu);
    if (!vk) vk = keybinds::BoundKey(navprompts::kCmdChronicleMenu);
    return vk > 0 && vk <= 0xFE && !navprompts::IsMouseVk(vk) ? vk : 0;
}

bool TabbedMenuWindow(const char* name) { return name && _strnicmp(name, "ui_inventory/", 13) == 0; }

// What the closing can see of the menus: the Mod Settings page, paused, gameplay.
unsigned MenuSig() {
    return (menu::modpage::Shown() ? 1u : 0u) | (framelimiter::Paused() ? 2u : 0u) | (gamestate::InGameplay() ? 4u : 0u);
}

void RunOpening(double now) {
    bool request = g_openRequest.exchange(false);
    if (request && g_open != Open::Idle) {
        logger::Info("AppearanceMenu: Appearance...: chosen again while opening, ignored");
    } else if (request) {
        g_armed = true;
        g_openedInventory = false;
        if (itemhelp::InventoryOpen()) {
            g_close.End();
            CatalogOnNow("Appearance... over the inventory");
            g_open = Open::Idle;
            g_openedInventory = true;
        } else {
            g_open = Open::Closing;
            g_openT0 = now;
            g_esc.Reset(now, 0.3);  // first press 0.3 s after the request
            g_close.Begin(now);     // direct: from now on the pause list that comes back is never drawn
            g_lastSig = MenuSig();
            g_gameplay.Reset();
            logger::Info("AppearanceMenu: Appearance...: opening the inventory ({}; {})",
                         gamestate::InGameplay() ? "in gameplay" : "closing the menus first",
                         g_close.Direct() ? "direct: the menus' own Back, the pause menu hidden" : "Esc presses");
        }
    }
    g_busy = g_open != Open::Idle;
    switch (g_open) {
        case Open::Idle:
            return;
        case Open::Closing: {
            if (itemhelp::InventoryOpen()) {
                g_esc.Release();
                g_close.End();
                g_open = Open::Idle;
                return;
            }
            if (now - g_openT0 > 15) {
                g_esc.Release();
                g_close.End();
                g_open = Open::Idle;
                logger::Info("AppearanceMenu: Appearance...: did not get back to gameplay within 15 s ({} Esc taps); "
                             "the catalog shows at the next inventory visit",
                             g_esc.count);
                return;
            }
            bool gameplay = gamestate::InGameplay();
            if (!g_esc.held && g_gameplay.Update(gameplay, now, 3, 0.3)) {
                g_close.End();
                logger::Info("AppearanceMenu: Appearance...: back in gameplay after {:.1f} s ({}{} Esc press(es), {} Mod "
                             "Settings page Back(s), {} pause list Back(s))",
                             now - g_openT0, g_close.Direct() ? "direct closing, " : "", g_esc.count,
                             g_close.PageBacks(), g_close.ListBacks());
                g_keyVk = MenuKey();
                if (!g_keyVk || !input::IsGameActive()) {
                    g_open = Open::Idle;
                    logger::Write("AppearanceMenu: Appearance...: no keyboard key bound to the Chronicle Menu command "
                                  "(or the game isn't the active window); open the inventory by hand");
                    return;
                }
                SendKey(g_keyVk, false);
                g_keyAt = now;
                g_open = Open::KeyDown;
                g_headerRoot = nullptr;
                g_headerSeen = g_tabAt = -1;
                g_tabTries = 0;
                logger::Info("AppearanceMenu: Appearance...: opening the game menu (Chronicle Menu key {:#x})", g_keyVk);
                return;
            }
            bool paused = !gameplay && framelimiter::Paused() && !framelimiter::Loading() && !menu::IsOpen();
            const ::menuclose::Out plan = g_close.Step(now, gameplay);
            unsigned sig = MenuSig();
            if (sig != g_lastSig) {
                g_lastSig = sig;
                logger::Info("AppearanceMenu: Appearance...: now Mod Settings page {}, paused {}, gameplay {} ({:.1f} s)",
                             sig & 1, (sig >> 1) & 1, (sig >> 2) & 1, now - g_openT0);
            }
            switch (g_esc.Update(now, sig, plan.esc && paused && input::IsGameActive() && !input::Blocked(), 5)) {
                case esctap::Closer::Step::Pressed:
                    logger::Info("AppearanceMenu: Appearance...: Esc {} down to close the menus", g_esc.count);
                    break;
                case esctap::Closer::Step::Released:
                    logger::Info("AppearanceMenu: Appearance...: Esc {} up", g_esc.count);
                    break;
                default:
                    break;
            }
            return;
        }
        case Open::KeyDown:
            if (now - g_keyAt < 0.1) return;
            SendKey(g_keyVk, true);
            g_open = Open::WaitMenu;
            return;
        case Open::WaitMenu: {
            if (itemhelp::InventoryOpen()) {
                g_open = Open::Idle;
                g_openedInventory = true;
                logger::Info("AppearanceMenu: Appearance...: inventory open after {:.1f} s ({} tab click(s))",
                             now - g_keyAt, g_tabTries);
                return;
            }
            const char* window = gamestate::ActiveWindowName();
            if (TabbedMenuWindow(window)) {
                if (now - g_keyAt >= 0.6) SwitchToInventory(now);  // after the menu's open transition has started
                if (now - g_keyAt > 10) {
                    g_open = Open::Idle;
                    logger::Info("AppearanceMenu: Appearance...: the menu stayed on {} ({} tab click(s)); the catalog "
                                 "shows when you pick Inventory",
                                 window, g_tabTries);
                }
                return;
            }
            if (now - g_keyAt > 3 && gamestate::InMenu()) {
                g_open = Open::Idle;
                logger::Info("AppearanceMenu: Appearance...: the key opened {}, not the tabbed menu; the catalog shows "
                             "at the next inventory visit",
                             window[0] ? window : "another window");
                return;
            }
            if (now - g_keyAt > 8) {
                g_open = Open::Idle;
                logger::Write("AppearanceMenu: Appearance...: the menu did not open; the catalog shows at the next "
                              "inventory visit");
            }
            return;
        }
    }
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    double now = timing::Seconds();
    RunOpening(now);
    bool open = itemhelp::InventoryOpen();
    if (!open && g_wasOpen) CatalogOff("inventory closed");
    g_wasOpen = open;
    if (open) {
        int serial = itemhelp::WindowSerial();
        if (serial != g_settledSerial) {
            g_settledSerial = serial;
            g_settledSince = -1;
        }
        double allow = 0;
        void* root = itemhelp::InventoryRoot();
        if (g_settledSince < 0 && root && gfx::GetNumber(root, "_root.g_AllowSound", allow) && allow != 0)
            g_settledSince = now;
    } else {
        g_settledSince = -1;
    }
    if (!open) g_pendingSlot = -2;
    // Armed from the menus but the inventory never came: dropped once the game is back in gameplay for a while.
    if (g_open == Open::Idle && g_armed && !open && g_closedFor.Update(gamestate::InGameplay(), now, 10, 3.0))
        CatalogOff("the character menu closed without the inventory");
    else if (!gamestate::InGameplay())
        g_closedFor.Reset();
}

// For the in-game check: the grid's entries (SEH).
int ReadGrid(void* root, CatalogEntry* out, int max, bool& catalog) {
    catalog = false;
    Value arr;
    int count = -1;
    __try {
        if (gfx::GetValue(root, kGridProvider, arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            count = 0;
            for (unsigned i = 0; i < n && i < 512; ++i) {
                Value e;
                if (!GetElement(arr, i, e)) continue;
                if (!IsEntry(e)) {  // an empty tile (inventorygrid's padding): the entries end here
                    Release(e);
                    break;
                }
                char container[32];
                MemberText(e, "container", container, sizeof container);
                bool ours = std::strcmp(container, kCatalog) == 0;
                if (i == 0) catalog = ours;
                if (count < max && out) {
                    CatalogEntry& c = out[count];
                    c = CatalogEntry{};
                    double idx = 0;
                    c.look = ours && MemberNumber(e, "containerIndex", idx) ? static_cast<int>(idx) : -3;
                    c.current = MemberTrue(e, "equipped");
                    MemberText(e, "image", c.icon, sizeof c.icon);
                    MemberText(e, "name", c.name, sizeof c.name);
                    double color = 0;
                    c.dim = MemberNumber(e, "color", color) && color == kDim;
                }
                ++count;
                Release(e);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = -1;
    }
    gfx::ReleaseValue(arr);
    return count;
}
}  // namespace

void OpenCatalog() {
    // Direct closing hides the pause list from the click on (as the camera editor's Open); RunOpening undoes it if
    // the request is ignored or the inventory is in front already.
    if (!g_busy.load() && CatalogAvailable() && !itemhelp::InventoryOpen()) g_close.Arm();
    g_openRequest = true;
}

bool DirectClose() { return g_close.Enabled(); }
void SetDirectClose(bool on) {
    g_close.SetEnabled(on);
    logger::Info("AppearanceMenu: Appearance...: {} (probe)",
                 on ? "direct closing: the menus' own Back, the pause menu hidden"
                    : "closing the menus with Esc presses (as before)");
}

OpenStatus GetOpenStatus() {
    OpenStatus s;
    s.busy = g_busy.load();
    s.closing = g_open == Open::Closing;
    s.direct = g_close.Direct();
    s.escTaps = g_esc.count;
    s.pageBacks = g_close.PageBacks();
    s.listBacks = g_close.ListBacks();
    return s;
}

void OpenCatalogAction() {
    if (menu::IsOpen()) menu::Close();  // F2 menu (this runs on its thread): the game gets its input back
    OpenCatalog();
}

bool CatalogAvailable() { return fixes::appearance::StatusChest()[0] != 0; }

bool CatalogShown(int& slot) {
    slot = g_shownSlot;
    return g_on && g_shownSlot >= 0 && itemhelp::InventoryOpen();
}

bool CatalogOn() { return g_on; }

int SelectedSet() {
    int index = 0;
    void* root = itemhelp::InventoryRoot();
    if (!g_on || !root || !SelectedCatalogEntry(root, index) || index >= kSetIndex) return 0;
    return lookset::CanDelete(kSetIndex - index) ? kSetIndex - index : 0;
}
bool TileText(void* root, char* out, size_t size) {
    int index = 0;
    out[0] = 0;
    return g_on && root && SelectedCatalogEntry(root, index, out, size) && out[0];
}
void DeleteSet(int choice) {
    lookset::Delete(choice);
    g_refresh = true;
}

int CatalogPicks() { return g_catalogPicks; }

int ReadCatalog(CatalogEntry* out, int max, bool& catalog) {
    catalog = false;
    void* root = itemhelp::InventoryRoot();
    return root ? ReadGrid(root, out, max, catalog) : -1;
}

int IconsLoaded(int tiles, int& checked) {
    checked = 0;
    void* root = itemhelp::InventoryRoot();
    if (!root) return -1;
    int loaded = 0;
    for (int i = 1; i <= tiles; ++i) {
        char path[160];
        double vis = 0, w = 0;
        std::snprintf(path, sizeof path, "%s%d.m_Slot._visible", kRenderer, i);
        if (!gfx::GetNumber(root, path, vis) || vis == 0) continue;
        ++checked;
        std::snprintf(path, sizeof path, "%s%d.m_Slot.m_DynamicImageClip._width", kRenderer, i);
        if (gfx::GetNumber(root, path, w) && w > 1) ++loaded;
    }
    return loaded;
}

bool PageSettled() {
    return itemhelp::InventoryOpen() && g_settledSince >= 0 && timing::Seconds() - g_settledSince >= 1.0;
}

bool OpenedInventory() { return g_openedInventory; }

int ClickMenuTab(const char* const* names, int count, char* tabs, size_t cap, int* index) {
    if (tabs && cap) tabs[0] = 0;
    if (index) *index = -1;
    double now = timing::Seconds();
    g_tabWantedAt = now;  // OnDraw looks for the tab row for a moment
    void* root = g_headerRoot;
    if (!root || g_headerSerial != itemhelp::WindowSerial() || now - g_headerSeen > 0.5) return 0;
    char local[256];
    char* out = tabs && cap ? tabs : local;
    size_t outCap = tabs && cap ? cap : sizeof local;
    int n = 0;
    int tab = FindTab(root, names, count, n, out, outCap);
    if (index) *index = tab;
    if (tab < 0) return -1;
    double selected = -1;
    if (gfx::GetNumber(root, "_root.m_CategoryHeader.m_SelectedIndex", selected) && static_cast<int>(selected) == tab)
        return 2;
    return ClickTab(root, tab) ? 1 : -2;
}

namespace {
// The selected category's item type (from the component's category list). SEH.
bool SelectedCategoryType(void* root, double index, char* out, size_t cap) {
    out[0] = 0;
    Value arr;
    bool ok = false;
    __try {
        if (index >= 0 && gfx::GetValue(root, DS2_INV ".m_CategoryListDataProvider", arr) && IsArray(arr) &&
            index < ArraySize(arr)) {
            Value e;
            if (GetElement(arr, static_cast<unsigned>(index), e)) {
                MemberText(e, "itemType", out, cap);
                ok = out[0] != 0;
            }
            Release(e);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    gfx::ReleaseValue(arr);
    return ok;
}
}  // namespace

bool ReadGridView(GridView& v) {
    v = GridView{};
    void* root = itemhelp::InventoryRoot();
    if (!root) return false;
    double index = -1, len = -1;
    if (gfx::GetNumber(root, DS2_INV ".m_SelectedCategoryIndex", index) &&
        SelectedCategoryType(root, index, v.categoryType, sizeof v.categoryType))
        v.category = SlotOfItemType(v.categoryType);
    if (gfx::GetNumber(root, DS2_INV ".m_InventoryList.dataProvider.length", len)) v.listed = static_cast<int>(len);
    for (int i = 1; i <= 64; ++i) {
        std::string r = std::string(kRenderer) + std::to_string(i);
        double vis = 0;
        if (!gfx::GetNumber(root, (r + "._visible").c_str(), vis)) break;
        ++v.renderers;
        double slotVis = 0;
        if (vis == 0 || !gfx::GetNumber(root, (r + ".m_Slot._visible").c_str(), slotVis) || slotVis == 0) continue;
        ++v.visible;
        std::string container, name, image, shown;
        gfx::GetString(root, (r + ".data.container").c_str(), container);
        gfx::GetString(root, (r + ".data.name").c_str(), name);
        gfx::GetString(root, (r + ".data.image").c_str(), image);
        gfx::GetString(root, (r + ".m_Slot.m_Image").c_str(), shown);
        if (container == kCatalog) ++v.catalogTiles;
        if (shown != image) ++v.imageMismatch;
        if (v.visible == 1) {
            std::snprintf(v.first, sizeof v.first, "%s", name.c_str());
            std::snprintf(v.firstImage, sizeof v.firstImage, "%s", shown.c_str());
        }
    }
    return v.renderers > 0;
}

bool ShowSlot(int slot) {
    if (!itemhelp::InventoryRoot() || slot < 0 || slot >= al::kSlotCount) return false;
    std::string type = g_itemTypes[slot][0] ? g_itemTypes[slot] : std::string(al::kSlots[slot].container);
    return ShowCategory(type.c_str());
}

int ReadCategories(char (*out)[32], int max) {
    void* root = itemhelp::InventoryRoot();
    if (!root) return -1;
    Value arr;
    int count = -1;
    __try {
        if (gfx::GetValue(root, DS2_INV ".m_CategoryListDataProvider", arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            count = 0;
            for (unsigned i = 0; i < n && count < max; ++i) {
                Value e;
                out[count][0] = 0;
                if (GetElement(arr, i, e)) MemberText(e, "itemType", out[count], sizeof out[count]);
                Release(e);
                ++count;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = -1;
    }
    gfx::ReleaseValue(arr);
    return count;
}

const char* LastCategoryRequest() { return g_lastRequest; }

bool ShowCategory(const char* type) {
    void* root = itemhelp::InventoryRoot();
    if (!root || !type) return false;
    Value arg = Value::String(type);
    return gfx::ForwardInvoke(root, "_root.ShowItemInventory", &arg, 1);  // the answer must reach OnInvoke
}

bool PickEntry(int index) {
    void* root = itemhelp::InventoryRoot();
    if (!root || index < 0) return false;
    if (!gfx::SetNumber(root, kGridIndex, index)) return false;
    double sel = -1;
    if (!gfx::GetNumber(root, kGridIndex, sel) || static_cast<int>(sel) != index) return false;
    return gfx::ForwardInvoke(root, kShowPopup, nullptr, 0);
}

int GridContainerIndices(int* out, int max) {
    void* root = itemhelp::InventoryRoot();
    if (!root || !out) return -1;
    Value arr;
    int count = -1;
    __try {
        if (gfx::GetValue(root, kGridProvider, arr) && IsArray(arr)) {
            unsigned n = ArraySize(arr);
            count = 0;
            for (unsigned i = 0; i < n && count < max; ++i) {
                Value e;
                double idx = -1;
                if (!GetElement(arr, i, e) || !IsEntry(e)) {  // an empty tile (inventorygrid's padding): items end here
                    Release(e);
                    break;
                }
                out[count++] = MemberNumber(e, "containerIndex", idx) ? static_cast<int>(idx) : -1;
                Release(e);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        count = -1;
    }
    gfx::ReleaseValue(arr);
    return count;
}

bool ItemAction(int index, const char* id) {
    void* root = itemhelp::InventoryRoot();
    if (!root || index < 0 || !id) return false;
    if (!gfx::SetNumber(root, kGridIndex, index)) return false;
    double sel = -1;
    if (!gfx::GetNumber(root, kGridIndex, sel) || static_cast<int>(sel) != index) return false;
    Value e, item;
    bool ok = false;
    __try {
        if (CreateObject(root, e) && CreateObject(root, item) && SetMember(item, "id", Value::String(id)) &&
            SetMember(e, "item", item) && SetMember(e, "itemIndex", Value::Number(index)))
            ok = gfx::ForwardInvoke(root, "_root.onSelectionPopupClick", &e, 1);  // the refresh must reach OnInvoke
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    Release(item);
    Release(e);
    return ok;
}

void Install() {
    if (!gfx::Install() || !gfx::InstallExternal()) {
        logger::Write("AppearanceMenu: Scaleform hooks missing, the inventory's look rows and the catalog are off");
        return;
    }
    gfx::AddExternalFilter(OnExternal);
    gfx::AddInvokeFilter(OnInvoke);
    hud::AddDrawListener(OnDraw);
    framelimiter::AddTickListener(OnTick);
    logger::Info("AppearanceMenu: installed (Use this look / Default look / All looks in the inventory's item popup; "
                 "catalog with {} item icons)",
                 appearanceicons::kIconCount);
}
}  // namespace fixes::appearancemenu
