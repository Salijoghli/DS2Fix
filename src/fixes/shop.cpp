// Shops: the "Random Item" popup only for purchases whose result is rolled, and buying several of a row at once.
//
// How a purchase works (exe, docs/development.md "How the shop features work"): the merchant screens' UI control is
// the native script class MerchantMenu (Vulgrim's window ui_vulgrim_menu/vendermenu holds one, the other merchants'
// ui_merchant/merchantmenu is one). Its movie asks the game through ExternalInterface ("A", "parent", <native>, ...):
// getMerchantItems builds the rows (one object per entry of the control's Item list +0x190, merchantIndex = position),
// getItemDetails(index) runs for the highlighted row, canTransactionCommit(index, count) checks funds / room / the
// merchant script's willSellItemToPlayer, and commitTransaction(index, count) buys: it takes the gilt and Boatman
// coins, gives the item (a clone when the item's DepletesFromMerchant is off), then fires the merchant script's
// onItemPurchased(player, item) and onTransactionComplete(menu). For a box, Vulgrim's script (merchant_vulgrimex)
// removes the box in onItemPurchased, rolls what it gives with Merchant.generateItemsWithAttributeLevelTable (the
// Vulgrim_Enchanted / Rare / Elite / Possessed loot tables), gives it (tryGiveLoot), autosaves and keeps the item in
// recentlySoldBoxItem; onTransactionComplete then calls the screen's showItemPopup(item): an overlay window
// ui_merchant/genericitempopup titled $UI.GenericItemPopup.Title ("Random Item", "You received:") that shows the item.
// The Legacy Artifact (item_vulgrim_artifactbox) goes the same way but gives one fixed item
// (item_vulgrim_legacy_artifact) without a roll, so it got the "Random Item" popup too.
//
// 1. Popup only for rolled results ([Shop] SkipFixedPopup). commitTransaction is hooked; a mid hook on
//    generateItemsWithAttributeLevelTable notes a roll while a purchase runs. When the purchase opened the item popup
//    and nothing was rolled, DS2Fix answers the popup at once the way its Accept button does (WindowManager
//    dialogResult(1), what ui_core/genericpopup's returnTrue calls), before it was ever drawn. The decision is the
//    game's own data: the merchant script either rolled a loot table for this purchase or it didn't. Respec and the
//    bone keys use another popup (showKeyItemPopup, ui_core/MerchantInfoDialog) and are left alone.
// 2. Several at once ([Shop] MultiBuy). The highlighted row (getItemDetails, mid hook: menu and index) takes a
//    quantity when it buys one item at a time from an unlimited stock: not a stacking item (Consumable class: potions
//    keep the game's own count), DepletesFromMerchant off (Vulgrim's boxes, the Legacy Artifact, Respec), the
//    merchant script sells it, and the player can pay for two or more. Left / Right (hidden from the game), the D-pad
//    left / right (hidden), the left stick and the mouse wheel over the row (menuscroll hands the notches over through
//    TakeWheel) change it, between 1 and what gilt and Boatman coins pay for (shoplogic::Affordable, at most 20). On
//    Accept the game's own commitTransaction runs that many times, each for one item; before every further one the
//    checks canTransactionCommit makes are repeated (the same list entry, gilt, coins, willSellItemToPlayer, a free
//    slot in the item's container) and the loop stops at the first that fails, or when a purchase took no money.
//    Item popups in between are answered at once; the last one stays (a rolled result) and its "You received:" line
//    lists everything the purchases gave ("You received: 3x Talisman, 1x Axe"), the names taken from what the game
//    sent each popup (Callback_SetItem's object `name`). Fixed results get no popup (1.). The quantity goes back to 1
//    after Accept, on another row and when the shop closes.
// 3. The row shows it. The movies are not dumped, so the highlighted row is found at run time in the merchant movie
//    (the root that made the getItemDetails call): a breadth-first walk over its clips finds the row clip (its CLIK
//    `data.merchantIndex` is the highlighted index, else the clip whose text field shows the item's name); its text
//    fields are read and the leftmost number left of the name is the quantity, the number equal to the gold price the
//    price, the one equal to the Boatman price the coins (shoplogic::PickRowFields). While the quantity is above 1
//    they show N, price x N and coins x N (in the movie's number format), checked every draw; back to the movie's own
//    text at 1. The wheel counts as "over the row" when the row clip's hitTest has the pointer. The quantity only
//    changes while those fields are found and show the highlighted row, so it is never chosen without being seen; if
//    the row is not found the shop stays one at a time (logged).
// Every decision is logged ("Shop: ..."); the first calls of the merchant movie are logged with their arguments.

#include "fixes/shop.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "shoplogic.h"
#include "textscroll.h"
#include "timing.h"

namespace fixes::shop {
namespace {
using Value = gfx::Value;
namespace sl = shoplogic;

// ---- Game layout (see patches.h, kMerchantCommit and the funds check) -----------------------------------------------
constexpr int kMenuMode = 0x180;    // 0 = the player buys
constexpr int kMenuList = 0x190;    // Item** shown list
constexpr int kMenuCount = 0x198;   // its count
constexpr int kItemDesc = 0x168;    // the item's description (getDescription's cache)
constexpr int kItemBoatman = 0x318; // Boatman price override (> 0), else the description's BoatmanCost
constexpr int kDescContainer = 0x1D8;  // ItemDesc: Container (Name)
constexpr int kDescDepletes = 0x260;   // ItemDesc: DepletesFromMerchant (byte)
constexpr int kPlayerCoinHolder = 0xE18, kCoinCount = 0x30;  // Death: Boatman coins
constexpr int kContainerSlots = 0x18, kContainerCount = 0x38;
constexpr int kSlotGetClass = 0x08, kSlotIsA = 0x20, kSlotDisplayName = 0x4F0;

using Price_t = int(__fastcall*)(void* menu, void* item);
using Gilt_t = int(__fastcall*)(void* unused);
using Boatman_t = int(__fastcall*)(void* item);
using WillSell_t = bool(__fastcall*)(void* menu, void** itemRef);  // the reference is consumed
using DialogResult_t = void(__fastcall*)(void* wm, void** valueRef);  // the reference is consumed
using GetPlayer_t = void*(__fastcall*)(void*);
using HandleOut_t = void**(__fastcall*)(void*, void**);
using GetContainer_t = void**(__fastcall*)(void* inventory, void** out, const void* name);
using Localize_t = bool(__fastcall*)(const char* key, void** entry);
using VName_t = void*(__fastcall*)(void*, void*);
using NameDtor_t = void(__fastcall*)(void*);
using GetClass_t = void*(__fastcall*)(void*);
using IsA_t = bool(__fastcall*)(void*, void*);

SafetyHookInline g_commitHook;
SafetyHookMid g_detailsHook, g_rollHook;
Price_t g_price = nullptr;
Gilt_t g_gilt = nullptr;
Boatman_t g_boatman = nullptr;
WillSell_t g_willSell = nullptr;
DialogResult_t g_dialogResult = nullptr;
GetPlayer_t g_getPlayer = nullptr;
HandleOut_t g_getInventory = nullptr;
GetContainer_t g_getContainer = nullptr;
Localize_t g_localize = nullptr;
NameDtor_t g_nameDtor = nullptr;
void* const* g_consumableClass = nullptr;  // the global holding the Consumable class

std::atomic<bool> g_multi{true}, g_skipFixed{true};
std::atomic<DWORD> g_gameThread{0};
uint64_t g_frame = 0;  // game thread

template <class T>
T At(const void* p, int off) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(p) + off);
}
template <class Fn>
Fn VFunc(void* obj, int off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(obj))[off / 8]);
}

void ReleaseRef(void* p) {  // the game's intrusive reference count at +8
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

// ---- Reads and game calls (game thread, all guarded) ---------------------------------------------------------------
void* Player() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

long long ReadGilt() {
    if (!g_gilt) return -1;
    __try {
        return g_gilt(nullptr);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

long long ReadCoins() {
    void* p = Player();
    if (!p) return -1;
    __try {
        void* holder = At<void*>(p, kPlayerCoinHolder);
        return holder ? At<int>(holder, kCoinCount) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

int Mode(void* menu) {
    if (!menu) return -1;
    __try {
        return At<int>(menu, kMenuMode);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void* ItemAt(void* menu, int index) {
    if (!menu || index < 0) return nullptr;
    __try {
        int n = At<int>(menu, kMenuCount);
        if (index >= n || n > 4096) return nullptr;
        void** list = At<void**>(menu, kMenuList);
        return list ? list[index] : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

long long Price(void* menu, void* item) {
    if (!g_price) return -1;
    __try {
        return g_price(menu, item);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

long long BoatmanPrice(void* item) {
    __try {
        int own = At<int>(item, kItemBoatman);
        if (own > 0) return own;
        return g_boatman ? g_boatman(item) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// 1 = stacks (Consumable), 0 = one item, -1 unknown.
int Stacks(void* item) {
    if (!g_consumableClass) return -1;
    __try {
        void* consumable = *g_consumableClass;
        void* cls = VFunc<GetClass_t>(item, kSlotGetClass)(item);
        if (!consumable || !cls) return -1;
        return VFunc<IsA_t>(cls, kSlotIsA)(cls, consumable) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// 1 = the merchant's stock goes down (one of it), 0 = unlimited, -1 unknown.
int Depletes(void* item) {
    __try {
        void* desc = At<void*>(item, kItemDesc);
        return desc ? (At<uint8_t>(desc, kDescDepletes) ? 1 : 0) : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

bool WillSell(void* menu, void* item) {
    if (!g_willSell) return false;
    __try {
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));
        void* ref = item;
        return g_willSell(menu, &ref);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Free slots in the container the item goes to, as canTransactionCommit counts them (slots - items; it buys only
// while that is above 0). False if unknown.
bool FreeSlots(void* item, int& freeSlots) {
    void* player = Player();
    if (!player || !g_getInventory || !g_getContainer) return false;
    void* inv = nullptr;
    void* cont = nullptr;
    bool ok = false;
    __try {
        void* desc = At<void*>(item, kItemDesc);
        if (desc) {
            g_getInventory(player, &inv);
            if (inv) g_getContainer(inv, &cont, static_cast<char*>(desc) + kDescContainer);
            if (cont) {
                freeSlots = At<int>(cont, kContainerSlots) - At<int>(cont, kContainerCount);
                ok = true;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    ReleaseRef(cont);
    ReleaseRef(inv);
    return ok;
}

const char* TranslateRaw(const char* key) {
    if (!g_localize || !key) return nullptr;
    __try {
        void* entry = nullptr;
        if (!g_localize(key, &entry) || !entry) return nullptr;
        return *reinterpret_cast<const char* const*>(static_cast<char*>(entry) + 8);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
std::string Translate(const std::string& s) {
    if (s.empty() || s[0] != '$') return s;
    const char* t = TranslateRaw(s.c_str());
    return t && *t ? std::string(t) : s;
}

bool DisplayNameRaw(void* item, char* out, size_t cap) {
    out[0] = 0;
    if (!g_nameDtor) return false;
    __try {
        uint64_t name = 0;
        VFunc<VName_t>(item, kSlotDisplayName)(item, &name);
        const char* s = itemhelp::NameString(&name);
        if (s) strncpy_s(out, cap, s, _TRUNCATE);
        g_nameDtor(&name);
        return out[0] != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out[0] = 0;
        return false;
    }
}
std::string DisplayName(void* item) {
    char buf[160];
    return DisplayNameRaw(item, buf, sizeof buf) ? Translate(buf) : std::string();
}

// A stand-in for the script value WindowManager.dialogResult reads (vtable slot 0x48: the value as an int). Every
// slot answers 1; only 0x48 is called (and the reference count at +8 is dropped, never to 0).
int __fastcall FakeValueSlot(void*) { return 1; }
void* g_fakeValueVtbl[32];
struct FakeValue {
    void* const* vtbl;
    volatile long refs;
    long pad;
};

bool CallDialogResult(void* wm) {
    FakeValue v{g_fakeValueVtbl, 0x10000, 0};
    void* ref = &v;
    __try {
        g_dialogResult(wm, &ref);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ItemPopupOpen(void** window = nullptr) {
    void* ov = gamestate::OverlayWindowNow();
    if (window) *window = ov;
    return ov && sl::IsItemPopup(gamestate::WindowName(ov));
}

// Answers the open item popup as its Accept button does. True when it is gone.
bool ClosePopup() {
    void* wm = gamestate::WindowManager();
    if (!wm || !g_dialogResult || !ItemPopupOpen()) return false;
    if (!CallDialogResult(wm)) return false;
    return !ItemPopupOpen();
}

// ---- State (game thread unless atomic) -----------------------------------------------------------------------------
struct Row {
    int index = -1;
    void* item = nullptr;
    std::string name;
    long long price = 0, boatman = 0;
    int max = 1;
    bool eligible = false;
    std::string why;  // why not ("" when eligible)
};

void* g_menu = nullptr;        // MerchantMenu of the open shop
void* g_menuWindow = nullptr;  // the shop window it belongs to
bool g_open = false, g_overlay = false;
int g_focus = -1;
bool g_rowDirty = false;
Row g_row;
int g_quantity = 1;
std::atomic<int> g_pendingDelta{0};
std::atomic<bool> g_eligibleNow{false};
uint64_t g_overRowFrame = 0;
void* g_merchantRoot = nullptr;  // the merchant movie (the root of its getItemDetails / getMerchantItems calls)
int g_rowLogs = 0, g_qtyLogs = 0, g_extLogs = 0, g_overlayLogs = 0;
// The highlighted row's number fields are found and show this row (draw listener). The quantity only changes while
// they are, so it is never chosen without being shown.
std::atomic<bool> g_displayReady{false};
LastBuy g_last;

// The purchase running now (inside commitTransaction).
struct Iter {
    bool rolled = false;
    void* popupRoot = nullptr;
    std::string itemName, descPath, descLine;
};
bool g_inCommit = false;
Iter g_iter;

// The summary set in the last popup (kept while that popup is open).
struct Summary {
    void* root = nullptr;
    void* window = nullptr;
    std::string path, text;
} g_summary;

// ---- Row -----------------------------------------------------------------------------------------------------------
Row ComputeRow(void* menu, int index) {
    Row r;
    r.index = index;
    r.item = ItemAt(menu, index);
    if (!r.item) {
        r.why = "no item";
        return r;
    }
    r.name = DisplayName(r.item);
    if (Mode(menu) != 0) {
        r.why = "selling";
        return r;
    }
    r.price = Price(menu, r.item);
    r.boatman = BoatmanPrice(r.item);
    int stacks = Stacks(r.item), depletes = Depletes(r.item);
    long long gilt = ReadGilt(), coins = ReadCoins();
    if (r.price < 0 || r.boatman < 0 || gilt < 0) r.why = "price or funds unknown";
    else if (stacks != 0) r.why = stacks > 0 ? "stacking item (the game's own count)" : "item class unknown";
    else if (depletes != 0) r.why = depletes > 0 ? "limited stock" : "stock unknown";
    else if (!WillSell(menu, r.item)) r.why = "the merchant doesn't sell it now";
    else {
        r.max = sl::Affordable(gilt, coins < 0 ? 0 : coins, r.price, r.boatman);
        if (r.max < 2) r.why = "funds for one";
        else r.eligible = true;
    }
    if (!r.eligible) r.max = 1;
    if (g_rowLogs < 40) {
        ++g_rowLogs;
        logger::Info("Shop: row {} \"{}\": {} gilt, {} Boatman coins; {}", index, r.name, r.price, r.boatman,
                     r.eligible ? std::format("quantity up to {}", r.max) : "one at a time (" + r.why + ")");
    }
    return r;
}

// Why one more of the same entry can't be bought now ("" = it can): canTransactionCommit's checks.
std::string CantBuyMore(void* menu, int index, void* item, long long price, long long boatman) {
    if (ItemAt(menu, index) != item) return "the shop's list changed";
    if (Mode(menu) != 0) return "the shop left Buy";
    long long gilt = ReadGilt(), coins = ReadCoins();
    if (gilt < 0 || price > gilt) return "not enough gilt";
    if (boatman > 0 && (coins < 0 || boatman > coins)) return "not enough Boatman coins";
    if (!WillSell(menu, item)) return "the merchant doesn't sell more";
    int freeSlots = 0;
    if (!FreeSlots(item, freeSlots)) return "inventory room unknown";
    if (freeSlots <= 0) return "no room in the inventory";
    return "";
}

// ---- Purchase ------------------------------------------------------------------------------------------------------
uintptr_t __fastcall CommitDetour(void* menu, int index, int count) {
    if (g_inCommit || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed))
        return g_commitHook.call<uintptr_t>(menu, index, count);
    void* item = ItemAt(menu, index);
    bool buying = item && Mode(menu) == 0;
    int n = 1;
    if (buying && g_multi && menu == g_menu && index == g_row.index && g_row.eligible && item == g_row.item)
        n = std::clamp(g_quantity, 1, g_row.max);
    LastBuy last;
    last.serial = g_last.serial + 1;
    last.asked = n;
    long long gilt0 = ReadGilt(), coins0 = ReadCoins();
    std::vector<std::string> names;
    void* finalRoot = nullptr;
    void* finalWindow = nullptr;
    std::string finalDescPath, finalDescLine;
    uintptr_t result = 0;
    for (int k = 0; k < n; ++k) {
        long long g0 = ReadGilt(), c0 = ReadCoins();
        g_iter = Iter();
        g_inCommit = true;
        result = g_commitHook.call<uintptr_t>(menu, index, n > 1 ? 1 : count);
        g_inCommit = false;
        long long g1 = ReadGilt(), c1 = ReadCoins();
        bool paid = (g0 >= 0 && g1 >= 0 && g1 < g0) || (c0 >= 0 && c1 >= 0 && c1 < c0) ||
                    (g_row.item == item && g_row.price == 0 && g_row.boatman == 0);
        if (n > 1 && !paid) {
            last.stopReason = "a purchase took no gilt";
            break;
        }
        ++last.bought;
        last.rolled = g_iter.rolled;
        if (g_iter.rolled) names.push_back(g_iter.itemName);
        std::string stop;
        bool more = k + 1 < n;
        if (more) {
            stop = CantBuyMore(menu, index, item, g_row.price, g_row.boatman);
            more = stop.empty();
        }
        void* popup = nullptr;
        bool itemPopup = buying && ItemPopupOpen(&popup);
        if (buying && !itemPopup && popup && g_overlayLogs < 8) {
            ++g_overlayLogs;
            const char* name = gamestate::WindowName(popup);
            logger::Info("Shop: after purchase {} the overlay window {} is open (not the item popup; left alone)",
                         k + 1, name ? name : "(unnamed)");
        }
        if (itemPopup) {
            bool close = more || (!g_iter.rolled && g_skipFixed);
            if (close) {
                if (ClosePopup()) {
                    ++last.popupsClosed;
                    if (!g_iter.rolled) last.popupSkipped = true;
                } else {
                    stop = "the item popup did not close";
                    more = false;
                    finalWindow = popup;
                    finalRoot = g_iter.popupRoot;
                }
            } else {
                finalWindow = popup;
                finalRoot = g_iter.popupRoot;
                finalDescPath = g_iter.descPath;
                finalDescLine = g_iter.descLine;
            }
        } else if (g_iter.rolled) {
            logger::Info("Shop: purchase {} rolled its result but no item popup was open after it", k + 1);
        }
        if (!more) {
            if (!stop.empty()) last.stopReason = stop;
            break;
        }
    }
    long long gilt1 = ReadGilt(), coins1 = ReadCoins();
    if (gilt0 >= 0 && gilt1 >= 0) last.giltSpent = gilt0 - gilt1;
    if (coins0 >= 0 && coins1 >= 0) last.coinsSpent = coins0 - coins1;
    if (last.bought >= 2 && finalRoot && !names.empty()) {
        std::string line = sl::SummaryLine(Translate(finalDescLine), names, true);
        std::string path = finalDescPath.empty() ? std::string("Callback_SetDescriptionText") : finalDescPath;
        Value a = Value::String(line.c_str());
        if (gfx::Invoke(finalRoot, path.c_str(), &a, 1)) {
            g_summary = {finalRoot, finalWindow, path, line};
            last.summary = line;
        } else {
            logger::Info("Shop: the item popup took no summary line ({})", path);
        }
    }
    if (buying && (n > 1 || g_iter.rolled || last.popupSkipped || last.popupsClosed))
        logger::Info("Shop: bought {} of {} x \"{}\" ({} gilt, {} Boatman coins){}{}{}{}", last.bought, n,
                     item == g_row.item ? g_row.name : DisplayName(item), last.giltSpent, last.coinsSpent,
                     last.rolled ? "; rolled" : "; fixed result",
                     last.popupSkipped ? "; item popup skipped" : "",
                     last.popupsClosed > (last.popupSkipped ? 1 : 0) ? std::format("; {} popup(s) closed in between",
                                                                                   last.popupsClosed)
                                                                     : "",
                     last.stopReason.empty() ? "" : "; stopped: " + last.stopReason);
    if (!last.summary.empty()) logger::Info("Shop: summary: {}", last.summary);
    g_last = last;
    g_quantity = 1;
    g_rowDirty = true;  // funds changed
    return result;
}

void OnRoll(safetyhook::Context&) {
    if (!g_inCommit) return;
    g_iter.rolled = true;
}

void OnItemDetails(safetyhook::Context& ctx) {
    void* menu = reinterpret_cast<void*>(ctx.rcx);
    int index = static_cast<int>(ctx.r9 & 0xFFFFFFFF);
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (menu != g_menu) {
        g_menu = menu;
        g_menuWindow = nullptr;  // taken from the active window at the next frame
        g_focus = -1;
    }
    if (index != g_focus) {
        g_focus = index;
        g_quantity = 1;
        g_displayReady = false;
    }
    g_rowDirty = true;
}

// ---- Movie calls ---------------------------------------------------------------------------------------------------
const char* StripRoot(const char* path) { return std::strncmp(path, "_root.", 6) == 0 ? path + 6 : path; }

template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }
bool IsObject(const Value& v) { return v.objif && (v.type & 0x8F) >= 8; }
bool GetMemberRaw(const Value& obj, const char* name, Value& out) {
    __try {
        return Slot<bool(__fastcall*)(void*, void*, const char*, Value*, bool)>(obj, 0x20)(
            obj.objif, Data(obj), name, &out, (obj.type & 0x8F) == 10);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void ReleaseVal(Value& v) {
    if (v.objif && (v.type & 0x40)) {
        __try {
            Slot<void(__fastcall*)(void*, Value*, void*)>(v, 0x10)(v.objif, &v, Data(v));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }
    v = Value();
}
std::string MemberString(const Value& obj, const char* name) {
    std::string s;
    Value v;
    if (IsObject(obj) && GetMemberRaw(obj, name, v))
        if (const char* t = v.Str()) s = t;
    ReleaseVal(v);
    return s;
}

std::string ArgText(const Value& v) {
    if (const char* s = v.Str()) return std::string("\"") + s + "\"";
    double d;
    if (v.Num(d)) return std::format("{}", d);
    if ((v.type & 0x8F) == 2) return v.b ? "true" : "false";
    return std::format("<type {}>", v.type & 0x8F);
}

bool OnInvoke(void* root, const char* path, const Value* args, unsigned n) {
    if (!g_inCommit && root != g_summary.root) return false;
    const char* fn = StripRoot(path);
    if (g_inCommit) {
        if (!std::strcmp(fn, "Callback_SetTitleText")) {
            g_iter.popupRoot = root;
        } else if (!std::strcmp(fn, "Callback_SetDescriptionText")) {
            g_iter.popupRoot = root;
            g_iter.descPath = path;
            if (n >= 1 && args[0].Str()) g_iter.descLine = args[0].Str();
        } else if (!std::strcmp(fn, "Callback_SetItem") && g_iter.popupRoot && root == g_iter.popupRoot) {
            for (unsigned i = 0; i < n && g_iter.itemName.empty(); ++i)
                g_iter.itemName = Translate(MemberString(args[i], "name"));
        }
        return false;
    }
    // The popup holding the summary sets its description again: keep the summary.
    if (!std::strcmp(fn, "Callback_SetDescriptionText") && g_summary.root == root) {
        Value a = Value::String(g_summary.text.c_str());
        gfx::ForwardInvoke(root, path, &a, 1);
        return true;
    }
    return false;
}

bool IsMerchantNative(const char* fn) {
    static const char* const kNames[] = {"getItemDetails",       "getMerchantItems", "canTransactionCommit",
                                         "commitTransaction",    "setTransactionMode", "changeCategory",
                                         "getMerchantInfo",      "getMerchantCategories", "willMerchantTradeItem"};
    for (const char* k : kNames)
        if (!std::strcmp(fn, k)) return true;
    return false;
}

bool OnExternal(void* root, const char* method, Value* args, unsigned n) {
    if (std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = args[0].Str();
    const char* fn = args[1].Str();
    if (!target || !fn || std::strcmp(target, "parent") != 0 || !IsMerchantNative(fn)) return false;
    if (root != g_merchantRoot) {
        g_merchantRoot = root;
        logger::Write("Shop: merchant movie found (its calls to the shop)");
    }
    if (g_extLogs < 24) {
        ++g_extLogs;
        std::string a;
        for (unsigned i = 2; i < n && i < 8; ++i) a += (i > 2 ? ", " : "") + ArgText(args[i]);
        logger::Info("Shop: movie calls {}({})", fn, a);
    }
    return false;
}

// ---- The row in the movie (draw listener, merchant movie, game thread) ---------------------------------------------
constexpr int kMaxClips = 400;
constexpr int kBudget = 3000;
constexpr int kTimelineDepths = 256, kDynamicDepths = 48;

struct RowField {
    std::string path, original, set;  // set = what DS2Fix wrote last ("" = nothing)
    long long value = -1;
};
struct Display {
    int index = -1;  // the row the fields belong to (-1 none)
    std::string renderer;
    bool byIndex = false;
    std::string nameField;
    RowField qty, price, coins;
    bool searching = false, failed = false;
    std::vector<std::string> queue, seen;
    size_t next = 0;
    int clips = 0;
    std::string candidate;  // a clip whose text field shows the item's name
    int logs = 0;
    std::string hint;  // the clip holding the last row found (its siblings are the other rows): searched first
} g_disp;

// Clears the row state, keeping the log count and the search hint.
void ResetDisplay() {
    int logs = g_disp.logs;
    std::string hint = g_disp.hint;
    g_disp = Display();
    g_disp.logs = logs;
    g_disp.hint = hint;
}

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
bool Str(void* root, const std::string& path, std::string& out) { return gfx::GetString(root, path.c_str(), out); }

std::string Trimmed(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}
bool SameText(const std::string& a, const std::string& b) {
    std::string x = Trimmed(a), y = Trimmed(b);
    return !x.empty() && x.size() == y.size() &&
           std::equal(x.begin(), x.end(), y.begin(), [](char c, char d) { return std::tolower((unsigned char)c) ==
                                                                                     std::tolower((unsigned char)d); });
}

// Children of clip `p` (timeline and first dynamic depths): clips go to `clips`, text fields to `fields`.
int Children(void* root, const std::string& p, std::vector<std::string>& clips, std::vector<std::string>* fields) {
    std::string fn = p + ".getInstanceAtDepth";
    int calls = 0;
    auto visit = [&](int depth) {
        Value d = Value::Number(depth), child;
        ++calls;
        if (gfx::InvokeResult(root, fn.c_str(), &d, 1, child) && (child.type & 0x8F) == 10) {
            std::string path = textscroll::TargetToPath(MemberString(child, "_target"));
            if (path.empty()) {  // no _target (a text field?): its name under the parent
                std::string name = MemberString(child, "_name");
                if (!name.empty() && name.find_first_of(". /:") == std::string::npos) path = p + "." + name;
            }
            if (!path.empty() && path != p) {
                double f;
                if (Num(root, path + "._currentframe", f)) clips.push_back(path);
                else if (fields) fields->push_back(path);
                calls += 2;
            }
        }
        gfx::ReleaseValue(child);
    };
    for (int i = 1; i <= kTimelineDepths; ++i) visit(-16384 + i);
    for (int i = 0; i < kDynamicDepths; ++i) visit(i);
    return calls;
}

void RestoreField(void* root, RowField& f) {
    if (f.path.empty() || f.set.empty()) return;
    std::string now;
    if (Str(root, f.path + ".text", now) && now == f.set) gfx::SetString(root, (f.path + ".text").c_str(), f.original.c_str());
    f.set.clear();
}

void ClearDisplay(void* root) {
    if (root) {
        RestoreField(root, g_disp.qty);
        RestoreField(root, g_disp.price);
        RestoreField(root, g_disp.coins);
    }
    ResetDisplay();
}

// Reads the row clip's text fields (two levels of sub-clips) and picks the number fields.
bool ScanRow(void* root, const std::string& renderer) {
    struct F {
        std::string path, text;
        double x;
    };
    std::vector<F> found;
    std::vector<std::pair<std::string, double>> level = {{renderer, 0.0}};
    for (int depth = 0; depth < 3 && !level.empty(); ++depth) {
        std::vector<std::pair<std::string, double>> nextLevel;
        for (const auto& [clip, baseX] : level) {
            std::vector<std::string> clips, fields;
            Children(root, clip, clips, &fields);
            for (const auto& f : fields) {
                std::string text;
                double x = 0;
                if (!Str(root, f + ".text", text)) continue;
                Num(root, f + "._x", x);
                found.push_back({f, text, baseX + x});
            }
            for (const auto& c : clips) {
                double x = 0;
                Num(root, c + "._x", x);
                nextLevel.emplace_back(c, baseX + x);
            }
        }
        level.swap(nextLevel);
    }
    std::vector<sl::Field> fields;
    for (const auto& f : found) fields.push_back({f.x, sl::ParseCount(f.text), SameText(f.text, g_row.name)});
    sl::RowFields pick = sl::PickRowFields(fields, g_row.price, g_row.boatman);
    if (pick.quantity < 0 && pick.price < 0) return false;
    auto take = [&](int i, RowField& out) {
        if (i < 0) return;
        out.path = found[i].path;
        out.original = found[i].text;
        out.value = fields[i].value;
    };
    take(pick.quantity, g_disp.qty);
    take(pick.price, g_disp.price);
    take(pick.coins, g_disp.coins);
    g_disp.renderer = renderer;
    size_t dot = renderer.rfind('.');
    if (dot != std::string::npos) g_disp.hint = renderer.substr(0, dot);
    g_disp.nameField.clear();
    for (size_t i = 0; i < found.size(); ++i)
        if (fields[i].name) g_disp.nameField = found[i].path;
    if (g_disp.logs < 12) {
        ++g_disp.logs;
        std::string all;
        for (const auto& f : found) all += std::format(" [{} \"{}\" x {:.0f}]", f.path, f.text, f.x);
        logger::Info("Shop: row {} shown by {} (found by {}): quantity {}, price {}, coins {}; text fields:{}",
                     g_row.index, renderer, g_disp.byIndex ? "data.merchantIndex" : "the item's name",
                     g_disp.qty.path.empty() ? "-" : g_disp.qty.path, g_disp.price.path.empty() ? "-" : g_disp.price.path,
                     g_disp.coins.path.empty() ? "-" : g_disp.coins.path, all);
    }
    return true;
}

void StartSearch() {
    g_disp.index = g_row.index;
    g_disp.searching = true;
    g_disp.failed = false;
    g_disp.queue.assign(1, "_root");
    g_disp.seen.assign(1, "_root");
    if (!g_disp.hint.empty()) {  // the rows' clip first: the highlighted row is one of its children
        g_disp.queue.insert(g_disp.queue.begin(), g_disp.hint);
        g_disp.seen.push_back(g_disp.hint);
    }
    g_disp.next = 0;
    g_disp.clips = 0;
    g_disp.candidate.clear();
    g_disp.renderer.clear();
    g_disp.byIndex = false;
}

void SearchStep(void* root) {
    int budget = kBudget;
    std::string found;
    while (budget > 0 && g_disp.next < g_disp.queue.size() && g_disp.clips < kMaxClips && found.empty()) {
        std::string p = g_disp.queue[g_disp.next++];
        ++g_disp.clips;
        double mi;
        if (Num(root, p + ".data.merchantIndex", mi) && static_cast<int>(mi) == g_row.index) {
            found = p;
            g_disp.byIndex = true;
            break;
        }
        std::vector<std::string> clips, fields;
        budget -= Children(root, p, clips, &fields) + 1;
        for (const auto& f : fields) {
            std::string text;
            if (g_disp.candidate.empty() && Str(root, f + ".text", text) && SameText(text, g_row.name))
                g_disp.candidate = p;
            --budget;
        }
        for (auto& c : clips)
            if (std::find(g_disp.seen.begin(), g_disp.seen.end(), c) == g_disp.seen.end()) {
                g_disp.seen.push_back(c);
                g_disp.queue.push_back(c);
            }
    }
    bool done = !found.empty() || g_disp.next >= g_disp.queue.size() || g_disp.clips >= kMaxClips;
    if (!done) return;
    g_disp.searching = false;
    g_disp.queue.clear();
    g_disp.seen.clear();
    bool ok = false;
    if (!found.empty()) {
        ok = ScanRow(root, found);
    } else if (!g_disp.candidate.empty()) {
        // The name's clip, or the clip around it that also holds the price.
        std::string c = g_disp.candidate;
        for (int up = 0; up < 3 && !ok; ++up) {
            ok = ScanRow(root, c) && (g_row.price <= 0 || !g_disp.price.path.empty());
            size_t dot = c.rfind('.');
            if (dot == std::string::npos) break;
            c = c.substr(0, dot);
        }
    }
    if (!ok) {
        g_disp.failed = true;
        if (g_disp.logs < 12) {
            ++g_disp.logs;
            logger::Info("Shop: row {} \"{}\" not found in the merchant movie ({} clips searched); the quantity "
                         "works, the row doesn't show it",
                         g_row.index, g_row.name, g_disp.clips);
        }
    }
}

// The row clip still shows the highlighted row.
bool RowStillShown(void* root) {
    if (g_disp.renderer.empty()) return false;
    if (g_disp.byIndex) {
        double mi;
        return Num(root, g_disp.renderer + ".data.merchantIndex", mi) && static_cast<int>(mi) == g_row.index;
    }
    std::string text;
    return !g_disp.nameField.empty() && Str(root, g_disp.nameField + ".text", text) && SameText(text, g_row.name);
}

void ApplyField(void* root, RowField& f, long long value) {
    if (f.path.empty()) return;
    std::string want = sl::FormatLike(f.original, value);
    std::string now;
    if (!Str(root, f.path + ".text", now)) return;
    if (now != want && (now == f.original || now == f.set))
        gfx::SetString(root, (f.path + ".text").c_str(), want.c_str());
    f.set = want;
}

void OnDraw(void* root) {
    if (root != g_merchantRoot || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    bool want = g_multi && g_open && !g_overlay && g_row.eligible;
    if (!want || g_disp.index != g_row.index) {
        g_displayReady = false;
        if (g_disp.index >= 0) ClearDisplay(root);
        if (!want) return;
    }
    if (g_disp.index < 0) StartSearch();
    if (g_disp.searching) {
        SearchStep(root);
        if (g_disp.searching) return;
    }
    if (g_disp.failed) return;
    if (!RowStillShown(root)) {  // the list scrolled / was rebuilt: find it again
        g_displayReady = false;
        ClearDisplay(root);
        return;
    }
    g_displayReady = !g_disp.qty.path.empty() || !g_disp.price.path.empty();
    int n = g_quantity;
    if (n > 1) {
        ApplyField(root, g_disp.qty, n);
        ApplyField(root, g_disp.price, sl::Total(g_disp.price.value, n));
        ApplyField(root, g_disp.coins, sl::Total(g_disp.coins.value, n));
    } else {
        RestoreField(root, g_disp.qty);
        RestoreField(root, g_disp.price);
        RestoreField(root, g_disp.coins);
    }
    double mx = 0, my = 0;
    Value hit;
    if (Num(root, "_root._xmouse", mx) && Num(root, "_root._ymouse", my)) {
        Value a[3] = {Value::Number(mx), Value::Number(my), Value::Bool(false)};
        if (gfx::InvokeResult(root, (g_disp.renderer + ".hitTest").c_str(), a, 3, hit) && (hit.type & 0x8F) == 2 && hit.b)
            g_overRowFrame = g_frame;
        gfx::ReleaseValue(hit);
    }
}

// ---- Input ---------------------------------------------------------------------------------------------------------
bool g_keyHeld[2] = {};  // window thread: Left / Right presses DS2Fix took (their releases are hidden too)

void OnKey(RAWKEYBOARD& k) {
    if (k.VKey != VK_LEFT && k.VKey != VK_RIGHT) return;
    int i = k.VKey == VK_RIGHT ? 1 : 0;
    if (k.Flags & RI_KEY_BREAK) {
        if (g_keyHeld[i]) {
            g_keyHeld[i] = false;
            k.VKey = 0xFF;
        }
        return;
    }
    if (!g_keyHeld[i] && (!g_eligibleNow || input::Blocked())) return;
    g_keyHeld[i] = true;  // key repeat: every repeated press steps again
    k.VKey = 0xFF;
    g_pendingDelta += i ? 1 : -1;
}

constexpr double kRepeatDelay = 0.4, kRepeatEvery = 0.1;
struct Repeat {
    bool held = false;
    double since = 0, last = 0;
    // True on a press and on each repeat while held.
    bool Update(bool down, double now) {
        if (!down) {
            held = false;
            return false;
        }
        if (!held) {
            held = true;
            since = last = now;
            return true;
        }
        if (now - since >= kRepeatDelay && now - last >= kRepeatEvery) {
            last = now;
            return true;
        }
        return false;
    }
};
Repeat g_padRepeat[4][2];  // pad filter thread (the game's XInputGetState calls)

void OnPad(DWORD user, WORD& buttons) {
    if (user >= 4) return;
    double now = timing::Seconds();
    const WORD bits[2] = {XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT};
    for (int i = 0; i < 2; ++i) {
        Repeat& r = g_padRepeat[user][i];
        bool down = (buttons & bits[i]) != 0;
        if (!r.held && !(down && g_eligibleNow)) {
            r.Update(false, now);
            continue;  // not ours: the game gets it
        }
        if (r.Update(down, now)) g_pendingDelta += i ? 1 : -1;
        buttons &= static_cast<WORD>(~bits[i]);
    }
}

Repeat g_stick[2];  // game thread
int StickDelta(double now) {
    if (!g_eligibleNow || !input::IsGameActive()) {
        g_stick[0].Update(false, now);
        g_stick[1].Update(false, now);
        return 0;
    }
    XINPUT_STATE st{};
    short x = 0;
    for (DWORD u = 0; u < 4; ++u)
        if (input::ReadPad(u, &st) == ERROR_SUCCESS) {
            x = st.Gamepad.sThumbLX;
            if (std::abs(x) > 8000) break;
        }
    constexpr short kPush = 22000;
    int d = 0;
    if (g_stick[0].Update(x < -kPush, now)) --d;
    if (g_stick[1].Update(x > kPush, now)) ++d;
    return d;
}

// ---- Frame ---------------------------------------------------------------------------------------------------------
void ResetShop(const char* why) {
    if (g_open) logger::Info("Shop: {}", why);
    g_open = false;
    g_menu = nullptr;
    g_menuWindow = nullptr;
    g_focus = -1;
    g_row = Row();
    g_quantity = 1;
    g_rowDirty = false;
    g_eligibleNow = false;
    g_displayReady = false;
    g_summary = Summary();
    ResetDisplay();  // the movie's clips go with the shop; nothing to restore
}

void Tick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    ++g_frame;
    double now = timing::Seconds();
    void* active = gamestate::ActiveWindowNow();
    if (g_menu && !g_menuWindow && active && sl::IsShopWindow(gamestate::WindowName(active))) g_menuWindow = active;
    if (!g_menu || !g_menuWindow || active != g_menuWindow) {
        if (g_open || (g_menu && g_menuWindow)) ResetShop("shop closed");
        g_pendingDelta = 0;
        StickDelta(now);
        return;
    }
    if (!g_open) logger::Info("Shop: {} open", gamestate::WindowName(active));
    g_open = true;
    void* overlay = gamestate::OverlayWindowNow();
    g_overlay = overlay != nullptr;
    if (g_summary.root && overlay != g_summary.window) g_summary = Summary();
    if (Mode(g_menu) != 0 && g_row.eligible) g_rowDirty = true;
    if (g_rowDirty && !g_overlay) {
        g_rowDirty = false;
        g_row = ComputeRow(g_menu, g_focus);
        g_quantity = g_row.eligible ? std::clamp(g_quantity, 1, g_row.max) : 1;
    }
    g_eligibleNow = g_multi && g_row.eligible && !g_overlay && g_row.index == g_focus && g_displayReady;
    int d = g_pendingDelta.exchange(0) + StickDelta(now);
    if (d != 0 && g_eligibleNow) {
        int q = sl::Step(g_quantity, d, g_row.max);
        if (q != g_quantity && g_qtyLogs < 60) {
            ++g_qtyLogs;
            logger::Info("Shop: quantity {} for \"{}\" ({} gilt, {} Boatman coins)", q, g_row.name,
                         sl::Total(g_row.price, q), sl::Total(g_row.boatman, q));
        }
        g_quantity = q;
    }
}
}  // namespace

bool TakeWheel(int notches) {
    if (notches == 0 || !g_eligibleNow || g_frame - g_overRowFrame > 2) return false;
    g_pendingDelta += notches;
    return true;
}

void Reload() {
    g_multi = config::GetBool(L"Shop", L"MultiBuy", true);
    g_skipFixed = config::GetBool(L"Shop", L"SkipFixedPopup", true);
}

TestState Test() {
    TestState t;
    t.open = g_open && Mode(g_menu) == 0;
    t.overlay = g_overlay;
    t.focus = g_focus;
    t.name = g_row.name;
    t.eligible = g_row.eligible;
    t.quantity = g_quantity;
    t.max = g_row.max;
    t.price = g_row.price;
    t.boatman = g_row.boatman;
    t.display = !g_disp.renderer.empty() && !g_disp.failed;
    if (g_merchantRoot && t.display) {
        auto read = [](const RowField& f) {
            std::string s;
            if (!f.path.empty()) gfx::GetString(g_merchantRoot, (f.path + ".text").c_str(), s);
            return s;
        };
        t.shownQuantity = read(g_disp.qty);
        t.shownPrice = read(g_disp.price);
        t.shownCoins = read(g_disp.coins);
    }
    return t;
}
long long Gilt() { return ReadGilt(); }
long long Coins() { return ReadCoins(); }
LastBuy Last() { return g_last; }
void TestStep(int delta) { g_pendingDelta += delta; }
void TestRefresh() { g_rowDirty = true; }

void Install() {
    Reload();
    for (auto& s : g_fakeValueVtbl) s = reinterpret_cast<void*>(&FakeValueSlot);
    auto call = [](uintptr_t insn) -> uintptr_t {
        return insn && *reinterpret_cast<const uint8_t*>(insn) == 0xE8 ? memory::RelTarget(insn, 1, 5) : 0;
    };
    uintptr_t commit = memory::Resolve(patches::kMerchantCommit);
    uintptr_t details = memory::Resolve(patches::kMerchantItemDetails);
    uintptr_t roll = memory::Resolve(patches::kMerchantLootRoll);
    uintptr_t funds = memory::Resolve(patches::kMerchantFundsCheck);
    uintptr_t consumable = memory::Resolve(patches::kMerchantConsumableRef);
    uintptr_t find = memory::Resolve(patches::kInventoryFind);
    g_dialogResult = reinterpret_cast<DialogResult_t>(memory::Resolve(patches::kDialogResult));
    g_willSell = reinterpret_cast<WillSell_t>(memory::Resolve(patches::kMerchantWillTrade));
    g_getContainer = reinterpret_cast<GetContainer_t>(memory::Resolve(patches::kInventoryGetContainer));
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    g_localize = reinterpret_cast<Localize_t>(memory::Resolve(patches::kLocalize));
    if (funds) {
        g_price = reinterpret_cast<Price_t>(call(funds + patches::kFundsPriceCall));
        g_gilt = reinterpret_cast<Gilt_t>(call(funds + patches::kFundsGiltCall));
        g_boatman = reinterpret_cast<Boatman_t>(call(funds + patches::kFundsBoatmanCall));
    }
    if (consumable) g_consumableClass = reinterpret_cast<void* const*>(memory::RelTarget(consumable, 3, 7));
    if (find) {
        g_getInventory = reinterpret_cast<HandleOut_t>(call(find + 7));
        g_nameDtor = reinterpret_cast<NameDtor_t>(call(find + 0xB9));
    }
    struct Need {
        const char* what;
        bool ok;
    } const need[] = {
        {"commitTransaction", commit != 0},     {"getItemDetails", details != 0},
        {"loot roll", roll != 0},               {"dialogResult", g_dialogResult != nullptr},
        {"price / gilt", g_price && g_gilt && g_boatman}, {"willSellItemToPlayer", g_willSell != nullptr},
        {"Consumable class", g_consumableClass != nullptr}, {"inventory", g_getInventory && g_getContainer},
        {"player", g_getPlayer != nullptr},     {"item names", g_nameDtor != nullptr},
    };
    std::string missing;
    for (const auto& n : need)
        if (!n.ok) missing += (missing.empty() ? "" : ", ") + std::string(n.what);
    if (!missing.empty()) {
        logger::Info("Shop: not installed, missing: {}", missing);
        return;
    }
    g_commitHook = safetyhook::create_inline(reinterpret_cast<void*>(commit), reinterpret_cast<void*>(&CommitDetour));
    g_detailsHook = safetyhook::create_mid(reinterpret_cast<void*>(details), &OnItemDetails);
    g_rollHook = safetyhook::create_mid(reinterpret_cast<void*>(roll), &OnRoll);
    if (!g_commitHook || !g_detailsHook || !g_rollHook) {
        logger::Write("Shop: not installed: a hook could not be placed");
        g_commitHook = {};
        g_detailsHook = {};
        g_rollHook = {};
        return;
    }
    if (gfx::Install()) gfx::AddInvokeFilter(&OnInvoke);
    if (gfx::InstallExternal()) gfx::AddExternalFilter(&OnExternal);
    input::AddKeyFilter(&OnKey);
    input::AddPadFilter(&OnPad);
    framelimiter::AddTickListener(&Tick);
    hud::AddDrawListener(&OnDraw);
    logger::Info("Shop: installed (buy several at once {}, item popup only for rolled results {})",
                 g_multi ? "on" : "off", g_skipFixed ? "on" : "off");
}
}  // namespace fixes::shop
