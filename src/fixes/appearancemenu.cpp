// Choosing armor and weapon looks in the inventory (the game's own catalog: the item grid with the item icons, per
// slot category, next to the 3D Death).
//
// Accept on an armor piece or weapon opens the game's item popup (Equip / Drop / ... / Cancel). DS2Fix adds its rows
// there, before Cancel:
//   "Preview look"   the highlighted item's look on Death now, in memory only: config::SetOverride for the slot +
//                    appearance::Reload, so Death in the inventory changes at once (the game re-loads the piece).
//   "Keep look"      (while a look is previewed for that slot) writes it to DS2Fix.ini ([Appearance], through the
//                    settings registry, as the menus do).
//   "Cancel preview" (same) drops the preview: the slot shows what the ini says again.
//   "Default look"   (on the equipped item, when the slot has another look) sets the slot back to Default.
// A preview that wasn't kept is dropped when the inventory closes. Weapons only offer looks of the class of the weapon
// equipped in that slot (appearancelist::Fits). Mouse, keyboard and pad all work: it is the game's own popup.
//
// How (CharacterMenu_Inventory, decompiled in D:\dev\re\as2): the Inventory component (SH_CLIK_Library
// com.darksiders.components.Inventory) dispatches "showSelectionPopup"; the movie's handler
// (onShowInventorySelectionPopup) fills a new array of { label, id, color, allow } and stores it in the component
// (selectionPopupDataProvider -> m_SelectionPopupDataProvider), then calls fixPopupColors, whose first line asks the
// game ExternalInterface "Platform.isJapaneseBuild"; after the handler returns the component hands that array to the
// popup list. DS2Fix's external filter sees that isJapaneseBuild call while _root.g_SelectionPopupRecentlyOpened is
// set and the popup isn't shown yet, and adds its rows to the array (Cancel moved to the end). A click on a row goes
// to the game as ExternalInterface "parent.doItemAction(..., container, index, id)"; DS2Fix takes the calls with its
// own ids and drops them. The popup's item is the inventory's highlighted item (itemhelp::HighlightedItem: the item
// of the last details build), checked against the player's inventory.

#include "fixes/appearancemenu.h"

#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

#include "appearancelist.h"
#include "config.h"
#include "fixes/appearance.h"
#include "fixes/framelimiter.h"
#include "fixes/itemhelp.h"
#include "gfx.h"
#include "log.h"
#include "settings.h"

namespace fixes::appearancemenu {
namespace {
namespace al = appearancelist;
using Value = gfx::Value;

constexpr const char* kProvider = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_SelectionPopupDataProvider";
constexpr const char* kPopupVisible = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_SelectionPopup._visible";
constexpr const char* kIdPreview = "ds2fix_preview", *kIdKeep = "ds2fix_keep", *kIdCancel = "ds2fix_cancel",
                      *kIdDefault = "ds2fix_default";

// The popup DS2Fix last added rows to (game thread).
int g_popupSlot = -1, g_popupLook = -1;
// The preview in place (game thread): slot, look; -1 = none.
int g_previewSlot = -1, g_previewLook = -1;
bool g_wasOpen = false;

// ---- Scaleform object access (GFx 4.1 ObjectInterface slots, as itemhelp uses them; SetElement is the slot between
// GetElement 0x60 and PushBack 0x78 in that layout)
template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }
bool IsDObj(const Value& v) { return (v.type & 0x8F) == 10; }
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
std::string MemberString(const Value& obj, const char* name) {
    Value v;
    std::string s;
    if (GetMember(obj, name, v) && v.Str()) s = v.Str();
    Release(v);
    return s;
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

// Adds `rows` to the popup array, keeping its last row (Cancel) last. SEH: the caller holds no C++ objects.
int AddRows(void* root, const Row* rows, int count) {
    Value arr;
    int added = 0;
    __try {
        if (!gfx::GetValue(root, kProvider, arr) || !arr.objif || (arr.type & 0x8F) != 9) {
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

// Whether the popup array already has a DS2Fix row (SEH).
bool HasOurRows(void* root) {
    Value arr;
    bool ours = false;
    __try {
        if (gfx::GetValue(root, kProvider, arr) && arr.objif && (arr.type & 0x8F) == 9) {
            unsigned n = ArraySize(arr);
            for (unsigned i = 0; i < n && i < 16 && !ours; ++i) {
                Value e;
                if (GetElement(arr, i, e)) {
                    Value id;
                    if (GetMember(e, "id", id) && id.Str() && std::strncmp(id.Str(), "ds2fix_", 7) == 0) ours = true;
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

const settings::Setting* SlotSetting(int slot) {
    for (auto& s : settings::All())
        if (_wcsicmp(s.section, L"Appearance") == 0 && _wcsicmp(s.key, al::kSlots[slot].key) == 0) return &s;
    return nullptr;
}

void EndPreview(const char* why) {
    if (g_previewSlot < 0) return;
    config::ClearOverride(L"Appearance", al::kSlots[g_previewSlot].key);
    appearance::Reload();
    logger::Info("AppearanceMenu: {} preview of {} {}", al::kSlots[g_previewSlot].label,
                 Narrow(al::kLooks[g_previewLook].label), why);
    g_previewSlot = g_previewLook = -1;
}

void SetPreview(int slot, int look) {
    if (g_previewSlot >= 0 && g_previewSlot != slot) EndPreview("dropped (another slot previewed)");
    g_previewSlot = slot;
    g_previewLook = look;
    config::SetOverride(L"Appearance", al::kSlots[slot].key, al::kLooks[look].label);  // memory only
    appearance::Reload();
    logger::Info("AppearanceMenu: previewing {} on {}", Narrow(al::kLooks[look].label), al::kSlots[slot].label);
}

void Store(int slot, const wchar_t* label) {
    if (g_previewSlot == slot) {
        config::ClearOverride(L"Appearance", al::kSlots[slot].key);
        g_previewSlot = g_previewLook = -1;
    }
    if (const settings::Setting* s = SlotSetting(slot)) {
        settings::Value v;
        v.text = label;
        settings::Write(*s, v);  // ini + appearance::Reload
    }
    logger::Info("AppearanceMenu: {} = {} (written to DS2Fix.ini)", al::kSlots[slot].label, Narrow(label));
}

// The popup is being built for the highlighted item: add DS2Fix's rows (game thread, inside the movie's handler).
void OnPopupBuilt(void* root) {
    void* item = itemhelp::HighlightedItem();
    int own = -1;
    int slot = appearance::ItemSlot(item, own);
    g_popupSlot = g_popupLook = -1;
    if (slot < 0 || own < 0) return;
    if (al::IsWeaponSlot(slot) && !al::Fits(own, slot, appearance::EquippedLook(slot))) return;  // another class
    bool equipped = own == appearance::EquippedLook(slot);
    int wanted = appearance::Wanted(slot);
    Row rows[3];
    int n = 0;
    if (g_previewSlot == slot) {
        rows[n++] = {"Keep look", kIdKeep};
        rows[n++] = {"Cancel preview", kIdCancel};
    }
    if (!equipped && g_previewLook != own) rows[n++] = {"Preview look", kIdPreview};
    if (equipped && wanted >= 0 && wanted != own && g_previewSlot != slot) rows[n++] = {"Default look", kIdDefault};
    if (n == 0) return;
    g_popupSlot = slot;
    g_popupLook = own;
    int added = AddRows(root, rows, n);
    logger::Info("AppearanceMenu: item popup for {} ({}): {} look row(s) added{}", al::kSlots[slot].label,
                 Narrow(al::kLooks[own].label), added < 0 ? 0 : added, added == n ? "" : " (FAILED to add all)");
}

bool IsStr(const Value& v, const char* s) { return v.Str() && std::strcmp(v.Str(), s) == 0; }

bool OnExternal(void* root, const char* method, Value* args, unsigned n) {
    if (!method || std::strcmp(method, "A") != 0 || n < 2 || root != itemhelp::InventoryRoot() || !root) return false;
    if (IsStr(args[0], "Platform") && IsStr(args[1], "isJapaneseBuild")) {
        double recent = 0, visible = 1;
        if (gfx::GetNumber(root, "_root.g_SelectionPopupRecentlyOpened", recent) && recent != 0 &&
            gfx::GetNumber(root, kPopupVisible, visible) && visible == 0 && !HasOurRows(root))
            OnPopupBuilt(root);
        return false;
    }
    if (IsStr(args[0], "parent") && IsStr(args[1], "doItemAction")) {
        const char* id = args[n - 1].Str();
        if (!id || std::strncmp(id, "ds2fix_", 7) != 0) return false;
        int slot = g_popupSlot, look = g_popupLook;
        if (slot < 0) return true;
        if (std::strcmp(id, kIdPreview) == 0 && look >= 0) SetPreview(slot, look);
        else if (std::strcmp(id, kIdKeep) == 0 && g_previewSlot == slot) Store(slot, al::kLooks[g_previewLook].label);
        else if (std::strcmp(id, kIdCancel) == 0) EndPreview("cancelled");
        else if (std::strcmp(id, kIdDefault) == 0) Store(slot, al::kDefault);
        return true;  // ours: the game never sees it
    }
    return false;
}

void OnTick() {
    bool open = itemhelp::InventoryOpen();
    if (g_wasOpen && !open) EndPreview("dropped (inventory closed without Keep look)");
    g_wasOpen = open;
}
}  // namespace

bool PreviewFor(int slot, int look) {
    if (slot < 0 || slot >= al::kSlotCount || look < 0 || look >= al::kLookCount || !al::kLooks[look].visual[slot])
        return false;
    SetPreview(slot, look);
    return true;
}
void CancelPreview() { EndPreview("cancelled"); }
int PreviewSlot() { return g_previewSlot; }

void Install() {
    if (!gfx::Install() || !gfx::InstallExternal()) {
        logger::Write("AppearanceMenu: Scaleform hooks missing, the inventory's look rows are off");
        return;
    }
    gfx::AddExternalFilter(OnExternal);
    framelimiter::AddTickListener(OnTick);
    logger::Write("AppearanceMenu: installed (Preview / Keep / Default look in the inventory's item popup)");
}
}  // namespace fixes::appearancemenu
