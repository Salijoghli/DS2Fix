// Inventory size test probe (see invtest.h).
//
// Game functions, all found through existing patch specs (no new addresses): getPlayer (kGetPlayer),
// getInventory (kInventoryFind +7), class->createInstance (class vtable +0x30) and castToItem (kItemCreate +64),
// Inventory::addItem (kInventoryAdd +30), Container::removeItem (kContainerRemove +0xA7), Name -> C string
// (fixes::itemhelp::NameString; resolving kItemListEntry again fails once itemhelp has hooked it). Inventory:
// +0x18 Container**, +0x20 count. Container: see fixes/inventory.cpp. An object's class: vtable +8.

#include "invtest.h"

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/inventory.h"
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

constexpr int kInvContainers = 0x18, kInvCount = 0x20;
constexpr int kName = 0x10, kNumSlots = 0x18, kItems = 0x30, kCount = 0x38;
constexpr int kEquipped = 0x330;  // EquippableItem: Equipped (byte; see fixes/appearance.cpp)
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
constexpr const char* kInv = "_root.m_PageMC.m_ItemSelection.m_Inventory";
constexpr const char* kGrid = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryList";
constexpr const char* kBar = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryScrollIndicator";
constexpr const char* kTile = "_root.m_PageMC.m_ItemSelection.m_Inventory.m_InventoryListRenderer";  // + 1..21
constexpr const char* kStat = "_root.m_PageMC.m_ItemSelection.m_ItemStat";  // + 1..N: the item details rows
constexpr const char* kBags[] = {"PrimaryWeapon", "SecondaryWeapon", "Shoulder", "BodyArmor",
                                 "Gauntlet",      "Boot",            "Talisman"};
constexpr double kUiWait = 180.0;  // seconds to wait for the inventory to be opened

enum class Step { Gameplay, WaitMenu, Settle, Category, Add, Scroll, Wheel, Equip, Restore, Remove, Done };
Step g_step = Step::Gameplay;
timing::Sustain g_steady;
double g_t = 0;
int g_openKey = 0;
char g_core[200] = "";  // gameplay part summary
bool g_coreOk = false;

// UI part state
Info g_info[kMaxContainers];
int g_pick = -1, g_tab = -1;  // the container shown, its index in the movie's category list
void* g_inv = nullptr;
void* g_added[kMaxAdd] = {};
int g_nAdded = 0, g_len0 = 0, g_len1 = 0, g_page = 21, g_cols = 7, g_maxScroll = 0;
bool g_uiOk = true;
void* g_src = nullptr;   // the item the UI part copies: a listed one (the equipped one if it is listed)
void* g_worn = nullptr;  // the category's equipped item before the check (nullptr: none)
void* g_last = nullptr;  // the last copy: the list's last entry, past the game's size
int g_kept = 0;          // copies left in (equipped; see RemoveCopies)
int g_statRows = 0;      // item details rows in the movie
char g_actions[200] = "";  // compare / equip summary for the result line

void Finish(const char* verdict, const char* why) {
    logger::Info("InvTest: RESULT {} {}", verdict, why);
    g_step = Step::Done;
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
    char why[600];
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
    if (!fixes::inventory::Installed()) {
        Release(inv);
        return Finish("FAIL", "inventory hooks not installed");
    }
    if (g_logOnly) {
        Release(inv);
        return Finish("PASS", "log only (flag file says logonly); nothing added");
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

void AddAction(const char* text) {
    std::strncat(g_actions, text, sizeof g_actions - std::strlen(g_actions) - 1);
}

// Takes the copies out (an equipped one stays, see RemoveCopies), refreshes the list and goes on to check it.
void StartRemove(void* root) {
    gfx::SetNumber(root, P(kGrid, "selectedIndex").c_str(), 0);
    int removed = RemoveCopies(g_info[g_pick], g_added, g_nAdded, &g_kept);
    gfx::Call(root, "_root.refreshItemInventory");
    logger::Info("InvTest: UI: removed {} copies{}", removed,
                 g_kept ? std::format(" ({} equipped copy left in the inventory)", g_kept) : std::string());
    Go(Step::Remove);
}

// Part 2, in the inventory (the game is paused there, so no autosave): shows the fullest gear category, adds copies
// of a listed item until its list holds 2 entries past one screen, checks the list length, the last entry being the
// last copy (past the game's size), the scroll to it, its details rows (compare), the scroll indicator and a wheel
// step, equips that copy and then the previous item again, removes the copies and checks the list is back.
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
            static char tabs[16][32];
            int nTabs = fixes::appearancemenu::ReadCategories(tabs, 16);
            std::string list;
            for (int k = 0; k < nTabs; ++k) list += std::format("{}{} '{}'", k ? ", " : "", k, tabs[k]);
            logger::Info("InvTest: UI: category tabs ({}): {}", nTabs, nTabs > 0 ? list : std::string("unreadable"));
            if (nTabs <= 0) {
                UiFail("the inventory's category list is unreadable");
                return FinishAll("FAIL", "category list unreadable");
            }
            for (int i = 0; i < n; ++i) {
                bool bag = false;
                for (const char* b : kBags) bag |= std::strcmp(g_info[i].name, b) == 0;
                if (!bag || !g_info[i].sample || (g_pick >= 0 && g_info[i].count <= g_info[g_pick].count)) continue;
                for (int k = 0; k < nTabs; ++k)
                    if (_stricmp(tabs[k], g_info[i].name) == 0) {
                        g_pick = i, g_tab = k;
                        break;
                    }
            }
            if (g_pick < 0) return FinishAll("SKIP", "no gear category with an item to copy among the tabs");
            fixes::appearancemenu::ShowCategory(tabs[g_tab]);  // the movie selects the tab by its itemType
            logger::Info("InvTest: UI: showing category '{}' (tab {}, {} items)", tabs[g_tab], g_tab,
                         g_info[g_pick].count);
            Go(Step::Category);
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
            g_len0 = static_cast<int>(Num(root, P(kGrid, "dataProvider.length")));
            double rows = Num(root, P(kGrid, "totalRows")), cols = Num(root, P(kGrid, "totalColumns"));
            if (rows > 0 && cols > 0) g_page = static_cast<int>(rows * cols), g_cols = static_cast<int>(cols);
            const Info& t = g_info[g_pick];
            int hidden = t.count - g_len0;  // the armor categories hide their base item
            logger::Info("InvTest: UI: list {} entries for {} items, {} per screen ({} columns), indicator _visible {}",
                         g_len0, t.count, g_page, g_cols, Num(root, P(kBar, "_visible")));
            if (g_len0 < 1 || hidden < 0 || hidden > 1) {
                UiFail("the list doesn't match the category (wrong category shown?)");
                return FinishAll("FAIL", "list doesn't match the chosen category");
            }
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
            if (!g_src) {
                UiFail("no listed item to copy (list entries unreadable)");
                return FinishAll("FAIL", "list entries unreadable");
            }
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
            gfx::Call(root, "_root.refreshItemInventory");  // no argument: the category shown (g_LastItemType)
            Go(Step::Add);
            return;
        }
        case Step::Add: {
            if (now - g_t < 0.5) return;
            const Info& t = g_info[g_pick];
            g_len1 = static_cast<int>(Num(root, P(kGrid, "dataProvider.length")));
            g_maxScroll = (g_len1 + g_cols - 1) / g_cols - g_page / g_cols;
            double bar = Num(root, P(kBar, "_visible"));
            logger::Info("InvTest: UI: added {} -> list {} entries (was {}), max scroll {} rows, indicator _visible {}",
                         g_nAdded, g_len1, g_len0, g_maxScroll, bar);
            if (g_len1 != g_len0 + g_nAdded) UiFail("the list did not grow by the added items");
            if (g_len1 <= g_page) UiFail("the list is not longer than one screen");
            if (bar != 1) UiFail("scroll indicator not shown");
            // The last entry is the last copy, held past the game's own size (container index >= NumSlots).
            static int listed[64];
            int nListed = fixes::appearancemenu::GridContainerIndices(listed, 64);
            int lastIndex = IndexOf(t.container, g_last);
            int shownIndex = nListed > 0 ? listed[nListed - 1] : -1;
            logger::Info("InvTest: UI: last entry: container index {} (the last copy: {}; game NumSlots {}, {} items)",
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
            gfx::SetNumber(root, P(kGrid, "selectedIndex").c_str(), g_len1 - 1);  // scrolls to the last entry
            Go(Step::Scroll);
            return;
        }
        case Step::Scroll: {
            if (now - g_t < 0.3) return;
            double pos = Num(root, P(kGrid, "scrollPosition")), sel = Num(root, P(kGrid, "selectedIndex"));
            double barPos = Num(root, P(kBar, "position")), barMax = Num(root, P(kBar, "maxPosition"));
            logger::Info("InvTest: UI: last entry selected ({}), scroll position {} of {}, indicator position {} of {}",
                         sel, pos, g_maxScroll, barPos, barMax);
            if (sel != g_len1 - 1 || pos != g_maxScroll || g_maxScroll < 1) UiFail("did not scroll to the last entry");
            // The last entry lies past slot 21 (one screen): it must be on one of the grid's tiles now.
            int tile = -1;
            for (int k = 1; k <= g_page && tile < 0; ++k)
                if (Num(root, std::string(kTile) + std::to_string(k) + ".index") == g_len1 - 1) tile = k;
            double tileVis = tile > 0 ? Num(root, std::string(kTile) + std::to_string(tile) + "._visible") : -1;
            logger::Info("InvTest: UI: entry {} (past slot {}) on tile {} of {} (row {}), tile _visible {}", g_len1,
                         g_page, tile, g_page, tile > 0 ? (tile - 1) / g_cols + 1 : -1, tileVis);
            if (g_len1 <= g_page) UiFail("the last entry is not past one screen");
            if (tile < 0 || tileVis != 1) UiFail("the entry past slot 21 is not shown on a tile");
            else if ((tile - 1) / g_cols != g_page / g_cols - 1) UiFail("the entry past slot 21 is not on the last row");
            if (barMax != g_maxScroll || barPos != pos) UiFail("scroll indicator doesn't follow the list");
            int shownRows = 0;
            for (int k = 1; k <= g_statRows; ++k)
                shownRows += Num(root, std::string(kStat) + std::to_string(k) + "._visible") == 1;
            logger::Info("InvTest: UI: compare: {} of {} item details rows shown for the entry past the game's size",
                         shownRows, g_statRows);
            if (g_statRows > 0 && shownRows == 0) UiFail("no item details (compare) for the entry past the game's size");
            std::snprintf(g_actions, sizeof g_actions, "compare %d rows", shownRows);
            gfx::Call(root, P(kGrid, "scrollWheel"), {gfx::Value::Number(1)});  // what the wheel calls: one row up
            Go(Step::Wheel);
            return;
        }
        case Step::Wheel: {
            if (now - g_t < 0.3) return;
            double pos = Num(root, P(kGrid, "scrollPosition"));
            logger::Info("InvTest: UI: wheel one notch up -> scroll position {} (expected {})", pos, g_maxScroll - 1);
            if (pos != g_maxScroll - 1) UiFail("scrollWheel did not scroll one row");
            if (!g_worn) {
                logger::Info("InvTest: UI: equip check skipped: nothing equipped in this category");
                AddAction(", equip not checked (nothing equipped)");
                return StartRemove(root);
            }
            // Equip: the popup's Equip row on the last entry (doItemAction with its container index).
            bool sent = fixes::appearancemenu::ItemAction(g_len1 - 1, "equip");
            logger::Info("InvTest: UI: equip on entry {} (the copy past the game's size) {}", g_len1,
                         sent ? "sent" : "NOT sent");
            if (!sent) {
                UiFail("the equip action could not be sent");
                AddAction(", equip NOT sent");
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
            AddAction(ok ? ", equip ok" : ", equip FAILED");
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
            AddAction(ok ? ", previous item back on" : ", previous item NOT back on");
            return StartRemove(root);
        }
        case Step::Remove: {
            if (now - g_t < 0.5) return;
            int len = static_cast<int>(Num(root, P(kGrid, "dataProvider.length")));
            double bar = Num(root, P(kBar, "_visible"));
            int count = Count(g_info[g_pick].container);
            logger::Info("InvTest: UI: after removing: list {} entries (was {}), {} items, indicator _visible {}", len,
                         g_len0, count, bar);
            if (len != g_len0 + g_kept) UiFail("the list did not go back to its length");
            if (count != g_info[g_pick].count + g_kept) UiFail("item count not restored");
            if (g_len0 + g_kept <= g_page && bar != 0) UiFail("scroll indicator still shown with one screen of items");
            char why[400];
            std::snprintf(why, sizeof why, "%s list %d -> %d -> %d entries, %d per screen, scrolled to row %d; %s",
                          g_info[g_pick].name, g_len0, g_len1, len, g_page, g_maxScroll, g_actions);
            return FinishAll(g_uiOk ? "PASS" : "FAIL", why);
        }
        default:
            return;
    }
}

void OnTick() {
    if (g_step == Step::Done) return;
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
    char buf[64]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_logOnly = std::strstr(buf, "logonly") != nullptr;
    if (const char* k = std::strstr(buf, "openkey=")) g_openKey = static_cast<int>(std::strtol(k + 8, nullptr, 16));
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t s = memory::Resolve(patches::kInventoryFind)) g_getInventory = reinterpret_cast<HandleOut_t>(call(s + 7));
    if (uintptr_t s = memory::Resolve(patches::kItemCreate)) g_castItem = reinterpret_cast<CastItem_t>(call(s + 64));
    if (uintptr_t s = memory::Resolve(patches::kInventoryAdd)) g_invAdd = reinterpret_cast<ItemOp_t>(call(s + 30));
    if (uintptr_t s = memory::Resolve(patches::kContainerRemove)) g_containerRemove = reinterpret_cast<ItemOp_t>(call(s + 0xA7));
    if (!g_getPlayer || !g_getInventory || (!g_logOnly && (!g_castItem || !g_invAdd || !g_containerRemove))) {
        logger::Info("InvTest: game functions missing (player {}, inventory {}, cast {}, add {}, remove {}); not run",
                     g_getPlayer != nullptr, g_getInventory != nullptr, g_castItem != nullptr, g_invAdd != nullptr,
                     g_containerRemove != nullptr);
        return;
    }
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("InvTest: probe on{}", g_logOnly ? " (log only)" : "");
}
}  // namespace invtest
