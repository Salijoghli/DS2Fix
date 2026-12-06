// Inventory size test probe (see invtest.h).
//
// Game functions, all found through existing patch specs (no new addresses): getPlayer (kGetPlayer),
// getInventory (kInventoryFind +7), class->createInstance (class vtable +0x30) and castToItem (kItemCreate +64),
// Inventory::addItem (kInventoryAdd +30), Container::removeItem (kContainerRemove +0xA7), Name -> C string
// (fixes::itemhelp::NameString; resolving kItemListEntry again fails once itemhelp has hooked it). Inventory:
// +0x18 Container**, +0x20 count. Container: see fixes/inventory.cpp. An object's class: vtable +8.

#include "invtest.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/borderless.h"
#include "fixes/gamestate.h"
#include "fixes/inventory.h"
#include "fixes/inventorygrid.h"
#include "fixes/itemhelp.h"
#include "gfx.h"
#include "input.h"
#include "inventorylogic.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace invtest {
namespace {
using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using CastItem_t = void**(__fastcall*)(void**, void**);
using CreateInstance_t = void**(__fastcall*)(void*, void**, void*);
using GetClass_t = void*(__fastcall*)(void*);
using ItemOp_t = void(__fastcall*)(void*, void**);  // (inventory or container, Handle* item), reference consumed

GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
CastItem_t g_castItem = nullptr;
ItemOp_t g_invAdd = nullptr, g_containerRemove = nullptr;
bool g_logOnly = false;
bool g_items = false;  // flag file "items=1": the parts that add copies of an item run

constexpr int kInvContainers = 0x18, kInvCount = 0x20;
constexpr int kName = 0x10, kNumSlots = 0x18, kItems = 0x30, kCount = 0x38;
constexpr int kSeen = 0x302;  // Item: byte; 0 = new (the list entry builder 0x1402BD550 sets isNew = (+0x302 == 0))
constexpr int kEquipped = 0x330;  // EquippableItem: Equipped (byte; see fixes/appearance.cpp)
constexpr int kNotSaved1 = 0x314, kNotSaved2 = 0x318;  // Item: the save writer leaves an item out if either is set
constexpr int kMaxContainers = 64, kMaxAdd = 32;

struct Info {
    void* container;
    char name[48];
    int numSlots, count;
    void* sample;  // last item: the class the gameplay part copies (the first one is often the armor
                   // categories' hidden base item, whose copies the inventory list hides as well)
};

template <class T>
T VFunc(void* obj, int offset) {
    return reinterpret_cast<T>((*reinterpret_cast<void***>(obj))[offset / 8]);
}

// ---- SEH-only helpers (no C++ objects with destructors in here)
void Release(void* p) {  // the game's intrusive ref-counted handle (refcount at +8)
    if (!p) return;
    __try {
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void* Inventory() {
    __try {
        void* player = g_getPlayer(nullptr);
        if (!player) return nullptr;
        void* inv = nullptr;
        g_getInventory(player, &inv);
        return inv;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int ReadContainers(void* inventory, Info* out) {
    int n = 0;
    __try {
        auto* inv = static_cast<char*>(inventory);
        int total = *reinterpret_cast<int*>(inv + kInvCount);
        void** list = total > 0 ? *reinterpret_cast<void***>(inv + kInvContainers) : nullptr;
        for (int i = 0; i < total && n < kMaxContainers; ++i) {
            auto* c = static_cast<char*>(list[i]);
            if (!c) continue;
            Info& x = out[n++];
            x.container = c;
            const char* name = fixes::itemhelp::NameString(c + kName);
            strncpy_s(x.name, name ? name : "?", _TRUNCATE);
            x.numSlots = *reinterpret_cast<int*>(c + kNumSlots);
            x.count = *reinterpret_cast<int*>(c + kCount);
            void** items = *reinterpret_cast<void***>(c + kItems);
            x.sample = x.count > 0 && items ? items[x.count - 1] : nullptr;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

int Count(void* container) {
    __try {
        return *reinterpret_cast<int*>(static_cast<char*>(container) + kCount);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void* ItemAt(void* container, int i) {
    __try {
        auto* c = static_cast<char*>(container);
        int count = *reinterpret_cast<int*>(c + kCount);
        void** items = *reinterpret_cast<void***>(c + kItems);
        return i >= 0 && i < count && items ? items[i] : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

int IndexOf(void* container, void* item) {
    int n = Count(container);
    for (int i = 0; i < n; ++i)
        if (ItemAt(container, i) == item) return i;
    return -1;
}

int Equipped(void* item) {  // 1 / 0, -1 unreadable
    __try {
        return item ? *reinterpret_cast<uint8_t*>(static_cast<char*>(item) + kEquipped) != 0 : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// A fresh instance of `item`'s class, with one reference held by the caller (nullptr on failure).
void* CreateLike(void* item) {
    __try {
        void* cls = VFunc<GetClass_t>(item, 8)(item);
        if (!cls) return nullptr;
        void* created = nullptr;
        VFunc<CreateInstance_t>(cls, 0x30)(cls, &created, nullptr);
        void* out = nullptr;
        g_castItem(&out, &created);
        Release(created);
        return out;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Marks an item as already seen, so the game's "new item" markers (isNew in the list entries) don't show for it.
void MarkSeen(void* item) {
    __try {
        *(static_cast<uint8_t*>(item) + kSeen) = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

bool Apply(ItemOp_t fn, void* target, void* item) {
    __try {
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));  // consumed
        void* arg = item;
        fn(target, &arg);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Takes `item` out of whichever container holds it (the safety net when an add didn't land where expected).
// Returns the number of containers it was removed from.
int RemoveEverywhere(void* inventory, void* item) {
    int removed = 0;
    __try {
        auto* inv = static_cast<char*>(inventory);
        int total = *reinterpret_cast<int*>(inv + kInvCount);
        void** list = total > 0 ? *reinterpret_cast<void***>(inv + kInvContainers) : nullptr;
        for (int i = 0; i < total && i < kMaxContainers; ++i) {
            auto* c = static_cast<char*>(list[i]);
            if (!c) continue;
            int count = *reinterpret_cast<int*>(c + kCount);
            void** items = *reinterpret_cast<void***>(c + kItems);
            for (int k = 0; k < count && items; ++k)
                if (items[k] == item) {
                    if (Apply(g_containerRemove, c, item)) ++removed;
                    break;
                }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    return removed;
}

// Adds fresh copies of `source` through Inventory::addItem until `t.container` holds `target` items (at most
// kMaxAdd). Each copy that went in is kept in `added` (one reference held). False if creating / adding failed.
bool AddCopies(void* inv, const Info& t, void* source, int target, void** added, int& nAdded, int& refused) {
    while (Count(t.container) < target && nAdded < kMaxAdd) {
        int before = Count(t.container);
        void* item = CreateLike(source);
        if (!item) return false;
        MarkSeen(item);  // before and after the add (addItem may reset it)
        if (!Apply(g_invAdd, inv, item)) {
            Release(item);
            return false;
        }
        if (Count(t.container) != before + 1) {  // refused, or landed in another container: take it out again
            ++refused;
            if (int k = RemoveEverywhere(inv, item))
                logger::Info("InvTest: an added copy went to another container; removed it ({})", k);
            Release(item);
            return true;
        }
        MarkSeen(item);
        added[nAdded++] = item;
    }
    return true;
}

// Takes the copies out again. A copy that is equipped (the UI part's equip check could not put the previous item
// back) stays in the inventory, counted in `kept`: taking out an equipped item is not something the game does.
int RemoveCopies(const Info& t, void** added, int& nAdded, int* kept = nullptr) {
    int removed = 0;
    for (int i = nAdded - 1; i >= 0; --i) {
        if (Equipped(added[i]) == 1) {
            if (kept) ++*kept;
        } else if (Apply(g_containerRemove, t.container, added[i])) {
            ++removed;
        }
        Release(added[i]);
        added[i] = nullptr;
    }
    nAdded = 0;
    return removed;
}

// ---- the check (game thread, start of a frame)
namespace ig = fixes::inventorygrid;
constexpr const char* kInv = "_root.m_PageMC.m_ItemSelection.m_Inventory";
constexpr const char* kGrid = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryList";
constexpr const char* kBar = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryScrollIndicator";
constexpr const char* kTile = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryListRenderer";  // + 1..21
constexpr const char* kStat = "_root.m_PageMC.m_ItemSelection.m_ItemStat";  // + 1..N: the item details rows
constexpr const char* kHeader = "_root.m_PageMC.m_ItemSelection.m_ItemHeader.text";
constexpr const char* kPopupVisible = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_SelectionPopup._visible";
constexpr const char* kBags[] = {"PrimaryWeapon", "SecondaryWeapon", "Shoulder", "BodyArmor",
                                 "Gauntlet",      "Boot",            "Talisman"};
constexpr double kUiWait = 180.0;  // seconds to wait for the inventory to be opened

enum class Step {
    Gameplay, WaitMenu, Settle, Tabs, Sparse, SparseWheel, SparseArrow, SparseThumb, Category, EmptyScroll, EmptySelect, EmptyAccept, EmptyCheck, Add, Scroll, Wheel,
    Equip, Restore, Remove, Done
};
Step g_step = Step::Gameplay;
timing::Sustain g_steady;
double g_t = 0;
int g_openKey = 0;
char g_core[200] = "";  // gameplay part summary
bool g_coreOk = false;
double g_watch = 600;   // seconds after the UI part to re-log the layout when the resolution changes ("watch=<s>")
double g_watchUntil = -1;

// UI part state
Info g_info[kMaxContainers];
int g_pick = -1, g_tab = -1;  // the container shown, its index in the movie's category list
char g_tabs[16][32];
int g_nTabs = 0, g_tabAt = -1, g_tabsChecked = 0;
int g_tabReal[16];                 // item entries per tab (-1 not a gear tab / not shown)
int g_sparse = -1;                 // the gear tab with the fewest items (the wheel check)
bool g_wheelSent = false;
void* g_inv = nullptr;
void* g_added[kMaxAdd] = {};
int g_nAdded = 0, g_len0 = 0, g_len1 = 0, g_page = 21, g_cols = 7, g_expScroll = 0;
bool g_uiOk = true;
void* g_src = nullptr;   // the item the UI part copies: a listed one (the equipped one if it is listed)
void* g_worn = nullptr;  // the category's equipped item before the check (nullptr: none)
void* g_last = nullptr;  // the last copy: the list's last item entry, past the game's size
int g_kept = 0;          // copies left in (equipped; see RemoveCopies)
int g_statRows = 0;      // item details rows in the movie
char g_actions[300] = "";  // layout / empty tiles / compare / equip summary for the result line
ig::Stats g_stats0;      // inventorygrid's counters before an empty-tile step

void Finish(const char* verdict, const char* why) {
    logger::Info("InvTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
    g_watchUntil = g_watch > 0 ? timing::Seconds() + g_watch : -1;
    if (g_watchUntil > 0)
        logger::Info("InvTest: the grid layout is logged again for {:.0f} s whenever the inventory shows at another "
                     "window size or resolution",
                     g_watch);
}

void Go(Step s) {
    g_step = s;
    g_t = timing::Seconds();
}

std::string P(const char* base, const char* member) { return std::string(base) + "." + member; }
double Num(void* root, const std::string& path) {
    double v = -1;
    return gfx::GetNumber(root, path.c_str(), v) ? v : -1;
}

void UiFail(const char* what) {
    g_uiOk = false;
    logger::Info("InvTest: UI FAIL: {}", what);
}

void AddAction(const char* text) {
    if (g_actions[0]) std::strncat(g_actions, ", ", sizeof g_actions - std::strlen(g_actions) - 1);
    std::strncat(g_actions, text, sizeof g_actions - std::strlen(g_actions) - 1);
}

// The list's item entries and its length (with the empty tiles); -1 / -1 if unreadable.
void List(int& real, int& length) {
    if (!ig::ReadList(real, length)) real = length = -1;
}

// ---- screen geometry: the movie's stage on the game window
HWND g_found = nullptr;
BOOL CALLBACK FindWindowCb(HWND w, LPARAM) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return TRUE;
    RECT r{}, best{};
    GetClientRect(w, &r);
    if (g_found) GetClientRect(g_found, &best);
    if (!g_found || r.right * r.bottom > best.right * best.bottom) g_found = w;
    return TRUE;
}
bool ClientSize(int& w, int& h) {
    if (fixes::borderless::GameClientSize(w, h)) return w > 0 && h > 0;  // the back buffer: what the stage fills
    HWND wnd = reinterpret_cast<HWND>(fixes::borderless::Window());
    if (!wnd) {
        g_found = nullptr;
        EnumWindows(FindWindowCb, 0);
        wnd = g_found;
    }
    RECT r{};
    if (!wnd || !GetClientRect(wnd, &r)) return false;
    w = r.right - r.left;
    h = r.bottom - r.top;
    return w > 0 && h > 0;
}

struct StageMap {
    int cw = 0, ch = 0;      // window client size
    double sw = 0, sh = 0;   // Stage.width / height
    std::string mode, align;
    double vx = 0, vy = 0, vw = 0, vh = 0;  // Stage.visibleRect (Scaleform), if readable
    double sx = 1, sy = 1, ox = 0, oy = 0;  // stage -> client pixels
    const char* how = "unknown";
    double X(double x) const { return ox + x * sx; }
    double Y(double y) const { return oy + y * sy; }
};

bool StageNum(void* root, const char* member, double& v) {
    return gfx::GetNumber(root, (std::string("Stage.") + member).c_str(), v) ||
           gfx::GetNumber(root, (std::string("_global.Stage.") + member).c_str(), v);
}
bool StageStr(void* root, const char* member, std::string& v) {
    return gfx::GetString(root, (std::string("Stage.") + member).c_str(), v) ||
           gfx::GetString(root, (std::string("_global.Stage.") + member).c_str(), v);
}

StageMap ReadStage(void* root) {
    StageMap m;
    ClientSize(m.cw, m.ch);
    StageNum(root, "width", m.sw);
    StageNum(root, "height", m.sh);
    StageStr(root, "scaleMode", m.mode);
    StageStr(root, "align", m.align);
    bool vr = StageNum(root, "visibleRect.width", m.vw) && StageNum(root, "visibleRect.height", m.vh) &&
              StageNum(root, "visibleRect.x", m.vx) && StageNum(root, "visibleRect.y", m.vy) && m.vw > 0 && m.vh > 0;
    if (m.cw <= 0 || m.ch <= 0) return m;
    if (vr) {  // the visible part of the stage fills the window
        m.sx = m.cw / m.vw, m.sy = m.ch / m.vh, m.ox = -m.vx * m.sx, m.oy = -m.vy * m.sy;
        m.how = "Stage.visibleRect";
    } else {  // assume showAll: the whole 1280 x 720 stage (the SWF's), centred, uniform scale
        double w = 1280, h = 720;
        double s = std::min(m.cw / w, m.ch / h);
        m.sx = m.sy = s, m.ox = (m.cw - w * s) / 2, m.oy = (m.ch - h * s) / 2;
        m.how = "assumed showAll";
    }
    return m;
}

std::string R(const ig::Rect& r) {
    return r.ok ? std::format("x {:.1f}..{:.1f} y {:.1f}..{:.1f}", r.l, r.r, r.t, r.b) : std::string("unreadable");
}
std::string Rs(const StageMap& m, const ig::Rect& r) {
    return r.ok ? std::format("x {:.0f}..{:.0f} y {:.0f}..{:.0f}", m.X(r.l), m.X(r.r), m.Y(r.t), m.Y(r.b))
                : std::string("unreadable");
}

int g_lastCw = -1, g_lastCh = -1;
double g_lastSw = -1, g_lastSh = -1;

// Logs (and with `check`, checks) the grid layout: the indicator right of the grid with the gap, the panel moved left
// by what the indicator adds, and the screen rectangles (indicator, grid, panel, header, Death's picture). False if
// the layout is unreadable.
bool LogLayout(void* root, const char* when, bool check) {
    ig::Layout L;
    if (!ig::ReadLayout(L)) return false;
    StageMap m = ReadStage(root);
    g_lastCw = m.cw, g_lastCh = m.ch, g_lastSw = m.sw, g_lastSh = m.sh;
    double gap = L.columnInv.ok && L.gridInv.ok ? L.columnInv.l - L.gridInv.r : -999;
    double past = L.barRoot.ok && L.gridRoot.ok ? L.barRoot.r - L.gridRoot.r : -999;  // indicator past the grid now
    double gameGridR = L.gridRoot.r + L.shift;  // the grid's right edge where the game has it (page scale 1)
    logger::Info("InvTest: UI: layout ({}): grid {} | indicator bar column {} (gap {:.1f}, want {:.1f}) | whole "
                 "indicator {} (m_Inventory units); indicator _visible {}",
                 when, R(L.gridInv), R(L.columnInv), gap, L.gap, R(L.barInv), L.barVisible);
    logger::Info("InvTest: UI: layout ({}): panel moved left by {:.1f} (m_ItemSelection x {:.1f} -> {:.1f}, category list "
                 "{:.1f} -> {:.1f}, header backdrop {}); indicator reaches {:.1f} past the grid, ends at stage x {:.1f} "
                 "(the game's grid ended at {:.1f})",
                 when, L.shift, L.panelBase, L.panelX, L.categoriesBase, L.categoriesX,
                 L.headerFound ? std::format("{:.1f} -> {:.1f}", L.headerBase, L.headerX) : std::string("not found"),
                 past, L.barRoot.r, gameGridR);
    logger::Info("InvTest: UI: screen ({}): client {}x{}, Stage {}x{} scaleMode '{}' align '{}' visibleRect {:.0f},{:.0f} "
                 "{:.0f}x{:.0f}; stage -> screen by {} (x * {:.3f} + {:.0f}, y * {:.3f} + {:.0f})",
                 when, m.cw, m.ch, m.sw, m.sh, m.mode, m.align, m.vx, m.vy, m.vw, m.vh, m.how, m.sx, m.ox, m.sy, m.oy);
    logger::Info("InvTest: UI: screen ({}): indicator {} | grid {} | panel {} | header {} | Death's picture (paper doll "
                 "quad, from the SWF) {}; indicator right edge to the picture's left edge {:.0f} px (negative: inside "
                 "the picture's transparent margin; the game's grid edge was at {:.0f} px)",
                 when, Rs(m, L.barRoot), Rs(m, L.gridRoot), Rs(m, L.panelRoot), Rs(m, L.headerRoot), Rs(m, L.dollRoot),
                 L.dollRoot.ok && L.barRoot.ok ? m.X(L.dollRoot.l) - m.X(L.barRoot.r) : 0.0,
                 L.dollRoot.ok ? m.X(L.dollRoot.l) - m.X(gameGridR) : 0.0);
    if (!check) return true;
    bool ok = true;
    auto need = [&](bool c, const char* what) {
        if (!c) {
            UiFail(what);
            ok = false;
        }
    };
    need(L.placed, "the indicator / panel layout was not applied");
    need(L.gridInv.ok && L.columnInv.ok && L.barRoot.ok && L.gridRoot.ok, "grid or indicator bounds unreadable");
    need(std::fabs(gap - L.gap) < 0.5, "the indicator's bar is not the gap right of the grid");
    need(L.columnInv.l > L.gridInv.r, "the indicator is not right of the grid");
    need(L.barVisible, "scroll indicator not shown");
    need(L.shift > 0 && std::fabs(L.panelX - (L.panelBase - L.shift)) < 0.1, "the panel was not moved left by the shift");
    need(!L.headerFound || std::fabs(L.headerX - (L.headerBase - L.shift)) < 0.1, "the header backdrop did not move");
    need(std::fabs(past - L.shift) < 0.5, "the indicator does not end where the game's grid ended");
    need(!L.panelRoot.ok || m.cw <= 0 || m.X(L.panelRoot.l) >= -0.5, "the panel runs off the screen's left edge");
    AddAction(ok ? "layout ok" : "layout FAILED");
    return true;
}

void LogItems(void* inv, const char* when);

// Ends the test with the gameplay part's verdict combined with the UI part's. The UI part's SKIP (inventory not
// opened) keeps the gameplay verdict but is named in the line.
void FinishAll(const char* uiVerdict, const char* uiWhy) {
    if (g_nAdded) {  // never leave copies behind
        int kept = 0;
        int removed = RemoveCopies(g_info[g_pick], g_added, g_nAdded, &kept);
        logger::Info("InvTest: removed {} added copies before finishing{}", removed,
                     kept ? std::format(" ({} equipped copy left in the inventory)", kept) : std::string());
    }
    if (g_inv) {
        Release(g_inv);
        g_inv = nullptr;
    }
    if (void* inv = Inventory()) {
        LogItems(inv, "at the end");
        Release(inv);
    }
    char why[900];
    std::snprintf(why, sizeof why, "gameplay: %s; UI %s: %s", g_core, uiVerdict, uiWhy);
    Finish(g_coreOk && std::strcmp(uiVerdict, "FAIL") != 0 ? "PASS" : "FAIL", why);
}

void PressOpenKey() {
    UINT scan = MapVirtualKeyW(static_cast<UINT>(g_openKey), MAPVK_VK_TO_VSC_EX);
    for (int up = 0; up < 2; ++up) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(scan & 0xFF);
        in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
        input::Send(in);
    }
}

void ReadItemBytes(void* item, int& seen, int& f314, int& f318) {  // SEH only
    __try {
        auto* b = static_cast<const uint8_t*>(item);
        seen = b[kSeen];
        f314 = *reinterpret_cast<const int32_t*>(b + kNotSaved1);  // width not known: read 4 bytes
        f318 = *reinterpret_cast<const int32_t*>(b + kNotSaved2);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Every item of every container, one line each: container, index, script class, equipped, new, and the two fields the
// save writer checks (+0x314 / +0x318: an item with either set is left out of the save, see tools/saveinventory.py).
// So a report of missing items can be checked against what the containers really hold. `when` names the moment.
void LogItems(void* inv, const char* when) {
    static Info info[kMaxContainers];
    int n = ReadContainers(inv, info);
    if (n < 0) {
        logger::Info("InvTest: items ({}): inventory unreadable", when);
        return;
    }
    int total = 0;
    for (int i = 0; i < n; ++i) {
        const Info& x = info[i];
        int count = Count(x.container);
        for (int k = 0; k < count && k < 512; ++k) {
            void* item = ItemAt(x.container, k);
            if (!item) {
                logger::Info("InvTest:   item {}[{}] (null)", x.name, k);
                continue;
            }
            bool bag = x.numSlots > 0 && x.numSlots < inventorylogic::kUnlimited;  // gear: Equipped is readable
            int eq = bag ? Equipped(item) : -1;
            int seen = -1, f314 = 0, f318 = 0;
            ReadItemBytes(item, seen, f314, f318);
            std::string cls = fixes::itemhelp::ItemClassName(item);
            logger::Info("InvTest:   item {}[{}] {}{}{}{}", x.name, k, cls.empty() ? "?" : cls, eq == 1 ? " equipped" : "",
                         seen == 0 ? " new" : "",
                         (f314 != 0 || f318 != 0) ? std::format(" NOT SAVED (+0x314 {:#x}, +0x318 {:#x})", f314, f318)
                                                : std::string());
            ++total;
        }
    }
    logger::Info("InvTest: items ({}): {} in {} containers", when, total, n);
}

// Part 1, in gameplay: lists the containers and adds / removes copies past the game's size in one frame.
void RunGameplay() {
    void* inv = Inventory();
    if (!inv) return Finish("FAIL", "no inventory found");
    static Info info[kMaxContainers];
    int n = ReadContainers(inv, info);
    if (n < 0) {
        Release(inv);
        return Finish("FAIL", "inventory unreadable");
    }
    logger::Info("InvTest: {} slots per gear category (NumSlots + {}), hooks {}, {} containers",
                 fixes::inventory::Slots(), inventorylogic::kExtraSlots,
                 fixes::inventory::Installed() ? "in" : "MISSING", n);
    int pick = -1;
    for (int i = 0; i < n; ++i) {
        const Info& x = info[i];
        int eff = fixes::inventory::EffectiveSlots(x.numSlots);
        bool bag = x.numSlots > 0 && x.numSlots < inventorylogic::kUnlimited;
        logger::Info("InvTest:   {:<16} NumSlots {:>4}  items {:>3}{}", x.name, x.numSlots, x.count,
                     bag ? std::format("  -> DS2Fix allows {}", eff) : std::string());
        if (bag && x.sample && (pick < 0 || x.count > info[pick].count)) pick = i;
    }
    LogItems(inv, "at the start");
    if (!fixes::inventory::Installed()) {
        Release(inv);
        return Finish("FAIL", "inventory hooks not installed");
    }
    if (g_logOnly) {
        Release(inv);
        return Finish("PASS", "log only (flag file says logonly); nothing added");
    }
    if (!g_items) {
        Release(inv);
        g_coreOk = true;
        std::snprintf(g_core, sizeof g_core, "ok, capacity check skipped (items=0)");
        logger::Info("InvTest: gameplay part: capacity check skipped (items=0: no item is added); waiting up to {:.0f} s "
                     "for the inventory to be opened{}",
                     kUiWait, g_openKey ? std::format(" (pressing key {:#x})", g_openKey) : std::string());
        if (g_openKey) PressOpenKey();
        Go(Step::WaitMenu);
        return;
    }
    if (pick < 0) {
        Release(inv);
        return Finish("SKIP", "no gear category with an item to copy");
    }
    Info& t = info[pick];
    int eff = fixes::inventory::EffectiveSlots(t.numSlots);
    int target = (t.count > t.numSlots ? t.count : t.numSlots) + 2;
    if (eff < target) {
        Release(inv);
        char why[160];
        std::snprintf(why, sizeof why, "%s is full (%d of %d)", t.name, t.count, eff);
        return Finish("SKIP", why);
    }
    unsigned raisedBefore = fixes::inventory::RaisedCount();
    int start = t.count;
    void* added[kMaxAdd] = {};
    int nAdded = 0, refused = 0;
    bool ok = AddCopies(inv, t, t.sample, target, added, nAdded, refused);
    int peak = Count(t.container);
    int removed = RemoveCopies(t, added, nAdded);
    int end = Count(t.container);
    unsigned raised = fixes::inventory::RaisedCount() - raisedBefore;
    Release(inv);
    logger::Info("InvTest: {}: {} items (game NumSlots {}), copies -> {} (DS2Fix accepted {} past the game's size), "
                 "{} refused, removed {} -> {}",
                 t.name, start, t.numSlots, peak, raised, refused, removed, end);
    g_coreOk = ok && peak >= t.numSlots + 2 && refused == 0 && end == start && raised > 0;
    std::snprintf(g_core, sizeof g_core, "%s %s %d -> %d -> %d items (game size %d)%s", g_coreOk ? "ok" : "FAILED",
                  t.name, start, peak, end, t.numSlots, ok ? "" : ", creating / adding an item failed");
    logger::Info("InvTest: gameplay part {}; waiting up to {:.0f} s for the inventory to be opened{}",
                 g_coreOk ? "ok" : "FAILED", kUiWait,
                 g_openKey ? std::format(" (pressing key {:#x})", g_openKey) : std::string());
    if (g_openKey) PressOpenKey();
    Go(Step::WaitMenu);
}

// Takes the copies out (an equipped one stays, see RemoveCopies), refreshes the list and goes on to check it.
void StartRemove(void* root) {
    gfx::SetNumber(root, P(kGrid, "selectedIndex").c_str(), 0);
    int removed = RemoveCopies(g_info[g_pick], g_added, g_nAdded, &g_kept);
    gfx::ForwardInvoke(root, "_root.refreshItemInventory", nullptr, 0);  // the answer must reach the Invoke filters
    logger::Info("InvTest: UI: removed {} copies{}", removed,
                 g_kept ? std::format(" ({} equipped copy left in the inventory)", g_kept) : std::string());
    Go(Step::Remove);
}

// The container a category tab shows (its itemType is the container's name), or -1.
int InfoOf(const char* type) {
    for (int i = 0; i < kMaxContainers && g_info[i].container; ++i)
        if (_stricmp(g_info[i].name, type) == 0) return i;
    return -1;
}

// Shows the next category tab to check (all but the overview, which swaps the grid for the category buttons); false
// when all were shown.
bool NextTab() {
    while (++g_tabAt < g_nTabs) {
        const char* t = g_tabs[g_tabAt];
        if (!t[0] || _stricmp(t, "overview") == 0) {
            logger::Info("InvTest: UI: category tab {} '{}' not shown (the overview's buttons replace the grid)", g_tabAt,
                         t);
            continue;
        }
        fixes::appearancemenu::ShowCategory(t);
        Go(Step::Tabs);
        return true;
    }
    return false;
}

// Checks the shown category's list: gear categories hold 42 slots (items + empty tiles) and show the indicator; the
// others are not padded.
void CheckTab(void* root) {
    const char* t = g_tabs[g_tabAt];
    int real = -1, len = -1;
    List(real, len);
    const char* shown = fixes::appearancemenu::LastCategoryRequest();
    double bar = Num(root, P(kBar, "_visible"));
    bool gear = inventorylogic::IsGearCategory(t);
    int info = InfoOf(t);
    int items = info >= 0 ? g_info[info].count : -1;
    logger::Info("InvTest: UI: category '{}' ({}): {} item entries ({} items in its container), list {} slots, "
                 "indicator _visible {}{}",
                 t, gear ? "gear" : "not gear", real, items, len, bar,
                 _stricmp(shown, t) == 0 ? "" : std::format(" (the movie asked for '{}')", shown));
    ++g_tabsChecked;
    g_tabReal[g_tabAt] = gear && _stricmp(shown, t) == 0 ? real : -1;
    if (_stricmp(shown, t) != 0) return UiFail("a category tab did not show its category");
    if (gear) {
        if (len != inventorylogic::PaddedLength(real)) UiFail("a gear category does not show its full capacity");
        if (len > g_page && bar != 1) UiFail("scroll indicator not shown for a gear category");
        if (items >= 0 && (real > items || real < items - 1)) UiFail("a gear category's entries don't match its items");
    } else if (len != real) {
        UiFail("a category that is not gear got empty tiles");
    }
}

// Adds the copies to the chosen category (2 entries past one screen) and refreshes the list.
void StartAdd(void* root) {
    const Info& t = g_info[g_pick];
    int want = (g_len0 > g_page ? g_len0 : g_page) + 2 - g_len0;  // entries to add: 2 past one screen
    int room = fixes::inventory::EffectiveSlots(t.numSlots) - t.count;
    if (want > room || want > kMaxAdd) return FinishAll("SKIP", "no room for 2 entries past one screen");
    int refused = 0;
    bool ok = AddCopies(g_inv, t, g_src, t.count + want, g_added, g_nAdded, refused);
    if (!ok || refused || g_nAdded != want) {
        UiFail("adding the copies failed");
        return FinishAll("FAIL", "adding copies failed (removed)");
    }
    g_last = g_added[g_nAdded - 1];
    gfx::ForwardInvoke(root, "_root.refreshItemInventory", nullptr, 0);  // the category shown (g_LastItemType)
    Go(Step::Add);
}

void Conclude(void* root);

// After the layout / empty tile checks: the copies part (items=1), else the end.
void AfterEmpty(void* root) {
    if (g_items) return StartAdd(root);
    Conclude(root);
}

// Shows the category the copies go to.
void ShowPick() {
    fixes::appearancemenu::ShowCategory(g_tabs[g_tab]);  // the movie selects the tab by its itemType
    logger::Info("InvTest: UI: {} category tabs checked; showing category '{}' (tab {}, {} items)", g_tabsChecked,
                 g_tabs[g_tab], g_tab, g_info[g_pick].count);
    Go(Step::Category);
}

// items=0: the end of the UI part, nothing was added.
void Conclude(void*) {
    ig::Stats s = ig::GetStats();
    int real = -1, len = -1;
    List(real, len);
    char why[600];
    std::snprintf(why, sizeof why,
                  "%d tabs checked; %s items %d (list %d slots), %d per screen; %s; capacity part skipped (items=0); "
                  "grid: %d lists padded, %d selections moved off empty tiles, %d popups kept",
                  g_tabsChecked, g_info[g_pick].name, real, len, g_page, g_actions, s.padded, s.clamped,
                  s.popupsBlocked);
    FinishAll(g_uiOk ? "PASS" : "FAIL", why);
}

// Part 2, in the inventory (the game is paused there, so no autosave): every category tab (gear: 42 slots, the
// indicator shown), the layout (indicator right of the grid, the panel moved left), the empty tiles (no clicks, a
// selection there sticks at the last item, Accept there opens nothing); then in the fullest gear category copies of a
// listed item until 2 item entries are past one screen: list, last entry past the game's size, scroll, compare,
// indicator, wheel, equip and re-equip, remove, list back.
void RunUi() {
    void* root = fixes::itemhelp::InventoryRoot();
    double now = timing::Seconds();
    if (g_step == Step::WaitMenu) {
        if (root) Go(Step::Settle);
        else if (now - g_t > kUiWait) FinishAll("SKIP", "the inventory was not opened");
        return;
    }
    if (!root) {  // closed (or the movie replaced) during the check: take the copies out right away
        UiFail("the inventory closed during the check");
        return FinishAll("FAIL", "inventory closed during the check (copies removed)");
    }
    switch (g_step) {
        case Step::Settle: {
            if (now - g_t < 1.0) return;
            g_inv = Inventory();
            int n = g_inv ? ReadContainers(g_inv, g_info) : -1;
            g_pick = g_tab = -1;
            // The tabs as the movie lists them (itemType per entry): the gear category is picked by name, never by
            // a guessed position.
            g_nTabs = fixes::appearancemenu::ReadCategories(g_tabs, 16);
            std::string list;
            for (int k = 0; k < g_nTabs; ++k) list += std::format("{}{} '{}'", k ? ", " : "", k, g_tabs[k]);
            logger::Info("InvTest: UI: category tabs ({}): {}", g_nTabs, g_nTabs > 0 ? list : std::string("unreadable"));
            if (g_nTabs <= 0) {
                UiFail("the inventory's category list is unreadable");
                return FinishAll("FAIL", "category list unreadable");
            }
            for (int i = 0; i < n; ++i) {
                bool bag = false;
                for (const char* b : kBags) bag |= std::strcmp(g_info[i].name, b) == 0;
                if (!bag || !g_info[i].sample || (g_pick >= 0 && g_info[i].count <= g_info[g_pick].count)) continue;
                for (int k = 0; k < g_nTabs; ++k)
                    if (_stricmp(g_tabs[k], g_info[i].name) == 0) {
                        g_pick = i, g_tab = k;
                        break;
                    }
            }
            if (g_pick < 0) return FinishAll("SKIP", "no gear category with an item to copy among the tabs");
            g_tabAt = -1;
            for (int& r : g_tabReal) r = -1;
            if (!NextTab()) {
                UiFail("no category tab to show");
                return FinishAll("FAIL", "no category tab to show");
            }
            return;
        }
        case Step::Tabs: {
            if (now - g_t < 0.5) return;
            CheckTab(root);
            if (NextTab()) return;
            // The wheel in the gear category with the fewest items: it must scroll the view to the last row even though
            // every row past the items is empty (the selection must not hold it back).
            g_sparse = -1;
            for (int k = 0; k < g_nTabs && k < 16; ++k)
                if (g_tabReal[k] >= 0 && g_tabReal[k] < inventorylogic::kSlots - g_cols &&
                    (g_sparse < 0 || g_tabReal[k] < g_tabReal[g_sparse]))
                    g_sparse = k;
            if (g_sparse >= 0) {
                fixes::appearancemenu::ShowCategory(g_tabs[g_sparse]);
                Go(Step::Sparse);
                return;
            }
            logger::Info("InvTest: UI: wheel check skipped: no gear category with an empty last row");
            AddAction("wheel in a sparse category not checked");
            ShowPick();
            return;
        }
        case Step::Sparse: {
            if (now - g_t < 0.5) return;
            gfx::SetNumber(root, P(kGrid, "selectedIndex").c_str(), 0);
            gfx::SetNumber(root, P(kGrid, "scrollPosition").c_str(), 0);
            // Three notches down through the game's own raw input (itemhelp turns the wheel into the list's scrollWheel).
            g_wheelSent = true;
            for (int i = 0; i < 3; ++i) {
                INPUT in{};
                in.type = INPUT_MOUSE;
                in.mi.dwFlags = MOUSEEVENTF_WHEEL;
                in.mi.mouseData = static_cast<DWORD>(-WHEEL_DELTA);
                g_wheelSent = input::Send(in) && g_wheelSent;
            }
            if (!g_wheelSent) gfx::Call(root, P(kGrid, "scrollWheel"), {gfx::Value::Number(-3)});
            logger::Info("InvTest: UI: wheel: category '{}' ({} items), 3 notches down {}", g_tabs[g_sparse],
                         g_tabReal[g_sparse],
                         g_wheelSent ? "sent as mouse input"
                                     : "NOT sent (the game is not the active window): the list's scrollWheel called");
            Go(Step::SparseWheel);
            return;
        }
        case Step::SparseWheel: {
            if (now - g_t < 0.6) return;
            int real = -1, len = -1;
            List(real, len);
            int maxScroll = (len + g_cols - 1) / g_cols - g_page / g_cols;
            double pos = Num(root, P(kGrid, "scrollPosition")), sel = Num(root, P(kGrid, "selectedIndex"));
            double barPos = Num(root, P(kBar, "position"));
            logger::Info("InvTest: UI: wheel: scroll position {} (want {}, the last row), selected {} (want 1), indicator "
                         "position {}",
                         pos, maxScroll, sel + 1, barPos);
            bool ok = pos == maxScroll && sel == 0 && barPos == pos;
            if (!ok) UiFail("the wheel did not scroll a sparse category to its last row");
            AddAction(ok ? (g_wheelSent ? "wheel to the last row ok" : "wheel (scrollWheel) to the last row ok")
                         : "wheel FAILED");
            gfx::Call(root, P(kBar, "scrollUp"));  // what the indicator's up arrow calls
            Go(Step::SparseArrow);
            return;
        }
        case Step::SparseArrow: {
            if (now - g_t < 0.3) return;
            int real = -1, len = -1;
            List(real, len);
            int maxScroll = (len + g_cols - 1) / g_cols - g_page / g_cols;
            double pos = Num(root, P(kGrid, "scrollPosition"));
            logger::Info("InvTest: UI: indicator up arrow: scroll position {} (want {})", pos, maxScroll - 1);
            if (pos != maxScroll - 1) UiFail("the indicator's arrow did not scroll the grid");
            gfx::SetNumber(root, P(kBar, "position").c_str(), 0);  // what dragging the thumb to the top sets
            Go(Step::SparseThumb);
            return;
        }
        case Step::SparseThumb: {
            if (now - g_t < 0.3) return;
            double pos = Num(root, P(kGrid, "scrollPosition")), sel = Num(root, P(kGrid, "selectedIndex"));
            logger::Info("InvTest: UI: indicator thumb to the top: scroll position {} (want 0), selected {} (want 1)", pos,
                         sel + 1);
            bool ok = pos == 0 && sel == 0;
            if (!ok) UiFail("the indicator's thumb did not scroll the grid");
            AddAction(ok ? "indicator arrow / thumb ok" : "indicator arrow / thumb FAILED");
            ShowPick();
            return;
        }
        case Step::Category: {
            if (now - g_t < 0.5) return;
            const char* shown = fixes::appearancemenu::LastCategoryRequest();
            double tab = Num(root, P(kInv, "m_SelectedCategoryIndex"));
            logger::Info("InvTest: UI: the movie asked for category '{}', tab {} selected", shown, tab);
            if (_stricmp(shown, g_info[g_pick].name) != 0 || tab != g_tab) {
                UiFail("the inventory shows another category than the one chosen");
                return FinishAll("FAIL", std::format("shows '{}' (tab {}) instead of '{}' (tab {})", shown, tab,
                                                     g_info[g_pick].name, g_tab).c_str());
            }
            int len = -1;
            List(g_len0, len);
            double rows = Num(root, P(kGrid, "totalRows")), cols = Num(root, P(kGrid, "totalColumns"));
            if (rows > 0 && cols > 0) g_page = static_cast<int>(rows * cols), g_cols = static_cast<int>(cols);
            const Info& t = g_info[g_pick];
            int hidden = t.count - g_len0;  // the armor categories hide their base item
            logger::Info("InvTest: UI: {} item entries for {} items, list {} slots ({} expected), {} per screen ({} "
                         "columns), indicator _visible {}",
                         g_len0, t.count, len, inventorylogic::PaddedLength(g_len0), g_page, g_cols,
                         Num(root, P(kBar, "_visible")));
            if (g_len0 < 1 || hidden < 0 || hidden > 1) {
                UiFail("the list doesn't match the category (wrong category shown?)");
                return FinishAll("FAIL", "list doesn't match the chosen category");
            }
            if (len != inventorylogic::PaddedLength(g_len0)) UiFail("the list is not padded to the category's capacity");
            LogLayout(root, "inventory", true);
            // The copies' class must be one the list shows: the list builder (updateInventoryItems, 0x1401A2548)
            // leaves out every item of the category's base class (the armor categories' hidden base item, mapped by
            // container name in Death's description), so copies of that one never show. The equipped item is
            // copied when it is listed (it can be equipped, which the equip check needs), else the last listed one.
            static int listed[64];
            int nListed = fixes::appearancemenu::GridContainerIndices(listed, 64);
            g_worn = nullptr;
            for (int i = 0; i < t.count && !g_worn; ++i)
                if (Equipped(ItemAt(t.container, i)) == 1) g_worn = ItemAt(t.container, i);
            int wornIndex = g_worn ? IndexOf(t.container, g_worn) : -1;
            bool wornListed = false;
            for (int k = 0; k < nListed; ++k) wornListed |= wornIndex >= 0 && listed[k] == wornIndex;
            g_src = wornListed ? g_worn : nListed > 0 ? ItemAt(t.container, listed[nListed - 1]) : nullptr;
            logger::Info("InvTest: UI: {} list entries read; copying container item {} ({}); equipped item: {}",
                         nListed, g_src ? IndexOf(t.container, g_src) : -1,
                         wornListed ? "the equipped one" : "the last listed one",
                         g_worn ? std::format("index {}{}", wornIndex, wornListed ? "" : " (not listed)")
                                : std::string("none"));
            if (g_items && !g_src) {
                UiFail("no listed item to copy (list entries unreadable)");
                return FinishAll("FAIL", "list entries unreadable");
            }
            if (nListed != g_len0) UiFail("the item entries read don't match the list's items");
            if (g_len0 >= len) {
                AddAction("empty tiles not checked (category full)");
                return AfterEmpty(root);
            }
            // Empty tiles: scroll to the last rows (empty tiles on screen) first.
            gfx::SetNumber(root, P(kGrid, "scrollPosition").c_str(), (len - g_page + g_cols - 1) / g_cols);
            Go(Step::EmptyScroll);
            return;
        }
        case Step::EmptyScroll: {
            if (now - g_t < 0.3) return;
            int emptyClickable = 0, itemBlocked = 0, real = -1, len = -1;
            int tiles = ig::TileClickState(emptyClickable, itemBlocked);
            List(real, len);
            double pos = Num(root, P(kGrid, "scrollPosition"));
            logger::Info("InvTest: UI: empty tiles: scrolled to row {} of {}: {} tiles, empty ones taking clicks {}, item "
                         "ones not taking clicks {}",
                         pos, (len - g_page) / g_cols, tiles, emptyClickable, itemBlocked);
            if (tiles <= 0 || emptyClickable || itemBlocked) UiFail("empty tiles take mouse clicks (or item tiles don't)");
            // Keys onto an empty tile: the selection sticks at the last item, as on the game's own grid.
            g_stats0 = ig::GetStats();
            gfx::SetNumber(root, P(kGrid, "selectedIndex").c_str(), len - 1);
            Go(Step::EmptySelect);
            return;
        }
        case Step::EmptySelect: {
            if (now - g_t < 0.3) return;
            int real = -1, len = -1;
            List(real, len);
            double sel = Num(root, P(kGrid, "selectedIndex"));
            std::string header, name;
            gfx::GetString(root, kHeader, header);
            gfx::GetString(root, P(kInv, "selectedInventoryItem.name").c_str(), name);
            int clamped = ig::GetStats().clamped - g_stats0.clamped;
            logger::Info("InvTest: UI: empty tiles: selecting slot {} (empty) -> selected {} (want {}, the last item), "
                         "panel shows '{}' (the entry: '{}'), {} selection(s) moved off an empty tile",
                         len, sel + 1, real, header, name, clamped);
            bool ok = sel == real - 1 && clamped > 0 && !header.empty() && header == name;
            if (!ok) UiFail("a selection on an empty tile did not stick at the last item");
            // Accept on an empty tile (its own renderer, as a press there would hand it): the highlight is put on an
            // empty entry without the list's events, then the component's Accept runs.
            int empty = real;
            gfx::SetNumber(root, P(kGrid, "scrollPosition").c_str(), empty / g_cols);
            gfx::SetNumber(root, P(kGrid, "_selectedIndex").c_str(), empty);  // the field: no change event
            g_stats0 = ig::GetStats();
            Go(Step::EmptyAccept);
            return;
        }
        case Step::EmptyAccept: {
            if (now - g_t < 0.2) return;
            double sel = Num(root, P(kGrid, "selectedIndex"));
            bool sent = gfx::ForwardInvoke(root, P(kInv, "showSelectedInventoryPopup").c_str(), nullptr, 0);
            logger::Info("InvTest: UI: empty tiles: Accept on empty slot {} {}", sel + 1, sent ? "sent" : "NOT sent");
            if (!sent) UiFail("Accept could not be sent");
            Go(Step::EmptyCheck);
            return;
        }
        case Step::EmptyCheck: {
            if (now - g_t < 0.5) return;
            double popup = Num(root, kPopupVisible);
            int blocked = ig::GetStats().popupsBlocked - g_stats0.popupsBlocked;
            int real = -1, len = -1;
            List(real, len);
            logger::Info("InvTest: UI: empty tiles: after Accept on an empty slot: item popup _visible {}, {} popup(s) "
                         "kept from an empty tile, list {} items / {} slots (unchanged: {})",
                         popup, blocked, real, len, real == g_len0 ? "yes" : "NO");
            bool ok = popup == 0 && blocked > 0 && real == g_len0;
            if (!ok) UiFail("Accept on an empty tile opened the item popup (or changed the list)");
            if (popup == 1) gfx::ForwardInvoke(root, P(kInv, "hideInventoryPopup").c_str(), nullptr, 0);
            AddAction(ok ? "empty tiles ok" : "empty tiles FAILED");
            gfx::SetNumber(root, P(kGrid, "selectedIndex").c_str(), 0);
            gfx::SetNumber(root, P(kGrid, "scrollPosition").c_str(), 0);
            return AfterEmpty(root);
        }
        case Step::Add: {
            if (now - g_t < 0.5) return;
            const Info& t = g_info[g_pick];
            int len = -1;
            List(g_len1, len);
            int rows = g_page / g_cols;
            g_expScroll = (g_len1 - 1) / g_cols - rows + 1;  // the TileList scrolls the last item onto the last row
            if (g_expScroll < 0) g_expScroll = 0;
            double bar = Num(root, P(kBar, "_visible"));
            logger::Info("InvTest: UI: added {} -> {} item entries (was {}), list {} slots ({} expected), indicator "
                         "_visible {}",
                         g_nAdded, g_len1, g_len0, len, inventorylogic::PaddedLength(g_len1), bar);
            if (g_len1 != g_len0 + g_nAdded) UiFail("the list did not grow by the added items");
            if (g_len1 <= g_page) UiFail("the items are not more than one screen");
            if (len != inventorylogic::PaddedLength(g_len1)) UiFail("the list is not padded to the category's capacity");
            if (bar != 1) UiFail("scroll indicator not shown");
            // The last item entry is the last copy, held past the game's own size (container index >= NumSlots).
            static int listed[64];
            int nListed = fixes::appearancemenu::GridContainerIndices(listed, 64);
            int lastIndex = IndexOf(t.container, g_last);
            int shownIndex = nListed > 0 ? listed[nListed - 1] : -1;
            logger::Info("InvTest: UI: last item entry: container index {} (the last copy: {}; game NumSlots {}, {} items)",
                         shownIndex, lastIndex, t.numSlots, Count(t.container));
            if (shownIndex != lastIndex) UiFail("the last entry is not the last copy");
            if (lastIndex < t.numSlots) UiFail("the last copy is not past the game's size");
            // Compare: the details rows are hidden here; selecting the entry must bring them back (getItemDetails
            // with its container index, answered by the game's details builder with the comparison to the equipped
            // item).
            g_statRows = 0;
            for (int k = 1; k <= 32; ++k) {
                std::string row = std::string(kStat) + std::to_string(k) + "._visible";
                double v = -1;
                if (!gfx::GetNumber(root, row.c_str(), v)) break;
                gfx::SetBool(root, row.c_str(), false);
                ++g_statRows;
            }
            gfx::SetNumber(root, P(kGrid, "selectedIndex").c_str(), g_len1 - 1);  // scrolls to the last item
            Go(Step::Scroll);
            return;
        }
        case Step::Scroll: {
            if (now - g_t < 0.3) return;
            int real = -1, len = -1;
            List(real, len);
            double pos = Num(root, P(kGrid, "scrollPosition")), sel = Num(root, P(kGrid, "selectedIndex"));
            double barPos = Num(root, P(kBar, "position")), barMax = Num(root, P(kBar, "maxPosition"));
            int maxScroll = (len + g_cols - 1) / g_cols - g_page / g_cols;
            logger::Info("InvTest: UI: last item selected ({}), scroll position {} (expected {}) of {}, indicator "
                         "position {} of {}",
                         sel, pos, g_expScroll, maxScroll, barPos, barMax);
            if (sel != g_len1 - 1 || pos != g_expScroll || g_expScroll < 1) UiFail("did not scroll to the last item");
            // The last item lies past slot 21 (one screen): it must be on one of the grid's tiles now, on the last row.
            int tile = -1;
            for (int k = 1; k <= g_page && tile < 0; ++k)
                if (Num(root, std::string(kTile) + std::to_string(k) + ".index") == g_len1 - 1) tile = k;
            double tileVis = tile > 0 ? Num(root, std::string(kTile) + std::to_string(tile) + "._visible") : -1;
            logger::Info("InvTest: UI: entry {} (past slot {}) on tile {} of {} (row {}), tile _visible {}", g_len1,
                         g_page, tile, g_page, tile > 0 ? (tile - 1) / g_cols + 1 : -1, tileVis);
            if (g_len1 <= g_page) UiFail("the last entry is not past one screen");
            if (tile < 0 || tileVis != 1) UiFail("the entry past slot 21 is not shown on a tile");
            else if ((tile - 1) / g_cols != g_page / g_cols - 1) UiFail("the entry past slot 21 is not on the last row");
            if (barMax != maxScroll || barPos != pos) UiFail("scroll indicator doesn't follow the list");
            int shownRows = 0;
            for (int k = 1; k <= g_statRows; ++k)
                shownRows += Num(root, std::string(kStat) + std::to_string(k) + "._visible") == 1;
            logger::Info("InvTest: UI: compare: {} of {} item details rows shown for the entry past the game's size",
                         shownRows, g_statRows);
            if (g_statRows > 0 && shownRows == 0) UiFail("no item details (compare) for the entry past the game's size");
            AddAction(std::format("compare {} rows", shownRows).c_str());
            gfx::Call(root, P(kGrid, "scrollWheel"), {gfx::Value::Number(1)});  // what the wheel calls: one row up
            Go(Step::Wheel);
            return;
        }
        case Step::Wheel: {
            if (now - g_t < 0.3) return;
            double pos = Num(root, P(kGrid, "scrollPosition"));
            logger::Info("InvTest: UI: wheel one notch up -> scroll position {} (expected {})", pos, g_expScroll - 1);
            if (pos != g_expScroll - 1) UiFail("scrollWheel did not scroll one row");
            if (!g_worn) {
                logger::Info("InvTest: UI: equip check skipped: nothing equipped in this category");
                AddAction("equip not checked (nothing equipped)");
                return StartRemove(root);
            }
            // Equip: the popup's Equip row on the last item (doItemAction with its container index).
            bool sent = fixes::appearancemenu::ItemAction(g_len1 - 1, "equip");
            logger::Info("InvTest: UI: equip on entry {} (the copy past the game's size) {}", g_len1,
                         sent ? "sent" : "NOT sent");
            if (!sent) {
                UiFail("the equip action could not be sent");
                AddAction("equip NOT sent");
                return StartRemove(root);
            }
            Go(Step::Equip);
            return;
        }
        case Step::Equip: {
            if (now - g_t < 0.6) return;
            int copy = Equipped(g_last), worn = Equipped(g_worn);
            logger::Info("InvTest: UI: after equip: the copy past the game's size equipped {}, the previous item {}",
                         copy, worn);
            bool ok = copy == 1 && worn == 0;
            if (!ok) UiFail("equipping the entry past the game's size did not equip it");
            AddAction(ok ? "equip ok" : "equip FAILED");
            if (worn == 1) return StartRemove(root);  // still on: nothing to put back
            // Put the previous item back on through its own list entry.
            static int listed[64];
            int nListed = fixes::appearancemenu::GridContainerIndices(listed, 64);
            int wornIndex = IndexOf(g_info[g_pick].container, g_worn), entry = -1;
            for (int k = 0; k < nListed && entry < 0; ++k)
                if (listed[k] == wornIndex) entry = k;
            bool sent = entry >= 0 && fixes::appearancemenu::ItemAction(entry, "equip");
            logger::Info("InvTest: UI: equipping the previous item again (entry {}) {}", entry + 1,
                         sent ? "sent" : "NOT sent");
            Go(Step::Restore);
            return;
        }
        case Step::Restore: {
            if (now - g_t < 0.6) return;
            int copy = Equipped(g_last), worn = Equipped(g_worn);
            logger::Info("InvTest: UI: after re-equip: the previous item equipped {}, the copy {}", worn, copy);
            bool ok = worn == 1 && copy == 0;
            if (!ok) UiFail("the previous item could not be equipped again");
            AddAction(ok ? "previous item back on" : "previous item NOT back on");
            return StartRemove(root);
        }
        case Step::Remove: {
            if (now - g_t < 0.5) return;
            int real = -1, len = -1;
            List(real, len);
            double bar = Num(root, P(kBar, "_visible"));
            int count = Count(g_info[g_pick].container);
            logger::Info("InvTest: UI: after removing: {} item entries (was {}), list {} slots, {} items, indicator "
                         "_visible {}",
                         real, g_len0, len, count, bar);
            if (real != g_len0 + g_kept) UiFail("the list did not go back to its items");
            if (len != inventorylogic::PaddedLength(real)) UiFail("the list is not padded to the category's capacity");
            if (count != g_info[g_pick].count + g_kept) UiFail("item count not restored");
            if (len > g_page && bar != 1) UiFail("scroll indicator hidden although the grid scrolls");
            ig::Stats s = ig::GetStats();
            char why[600];
            std::snprintf(why, sizeof why,
                          "%d tabs checked; %s items %d -> %d -> %d (list %d slots), %d per screen, scrolled to row "
                          "%d; %s; grid: %d lists padded, %d selections moved off empty tiles, %d popups kept",
                          g_tabsChecked, g_info[g_pick].name, g_len0, g_len1, real, len, g_page,
                          g_expScroll, g_actions, s.padded, s.clamped, s.popupsBlocked);
            return FinishAll(g_uiOk ? "PASS" : "FAIL", why);
        }
        default:
            return;
    }
}

// After the check: the layout again whenever the inventory shows at another window size / stage size (a test session
// can switch the resolution in the options and open the inventory again).
void Watch() {
    if (g_watchUntil < 0 || timing::Seconds() > g_watchUntil) return;
    void* root = fixes::itemhelp::InventoryRoot();
    if (!root) return;
    int cw = 0, ch = 0;
    double sw = -1, sh = -1;
    ClientSize(cw, ch);
    StageNum(root, "width", sw);
    StageNum(root, "height", sh);
    if (cw == g_lastCw && ch == g_lastCh && sw == g_lastSw && sh == g_lastSh) return;
    ig::Layout L;
    if (!ig::ReadLayout(L) || !L.placed) return;  // the layout of a newly opened inventory comes on its first draws
    LogLayout(root, std::format("{}x{}", cw, ch).c_str(), false);
}

void OnTick() {
    if (g_step == Step::Done) return Watch();
    if (g_step == Step::Gameplay) {
        if (!g_steady.Update(fixes::gamestate::InGameplay(), timing::Seconds(), 30, 2.0)) return;
        RunGameplay();
        return;
    }
    RunUi();
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_invtest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[128]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_logOnly = std::strstr(buf, "logonly") != nullptr;
    if (const char* k = std::strstr(buf, "items=")) g_items = std::strtol(k + 6, nullptr, 10) != 0;
    if (const char* k = std::strstr(buf, "openkey=")) g_openKey = static_cast<int>(std::strtol(k + 8, nullptr, 16));
    if (const char* k = std::strstr(buf, "watch=")) g_watch = std::strtod(k + 6, nullptr);
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t s = memory::Resolve(patches::kInventoryFind)) g_getInventory = reinterpret_cast<HandleOut_t>(call(s + 7));
    if (uintptr_t s = memory::Resolve(patches::kItemCreate)) g_castItem = reinterpret_cast<CastItem_t>(call(s + 64));
    if (uintptr_t s = memory::Resolve(patches::kInventoryAdd)) g_invAdd = reinterpret_cast<ItemOp_t>(call(s + 30));
    if (uintptr_t s = memory::Resolve(patches::kContainerRemove)) g_containerRemove = reinterpret_cast<ItemOp_t>(call(s + 0xA7));
    if (!g_getPlayer || !g_getInventory || (!g_logOnly && g_items && (!g_castItem || !g_invAdd || !g_containerRemove))) {
        logger::Info("InvTest: game functions missing (player {}, inventory {}, cast {}, add {}, remove {}); not run",
                     g_getPlayer != nullptr, g_getInventory != nullptr, g_castItem != nullptr, g_invAdd != nullptr,
                     g_containerRemove != nullptr);
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("InvTest: probe on{}{}", g_logOnly ? " (log only)" : "", g_items ? " (items=1: copies are added)" : " (items=0)");
}
}  // namespace invtest
