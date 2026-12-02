// Shops: the "Random Item" popup only for purchases whose result is rolled ([Shop] SkipFixedPopup).
//
// How a purchase works (exe, docs/development.md "How the shop features work"): the merchant screens' UI control is
// the native script class MerchantMenu. Its commitTransaction(menu, index, count) (0x14024FAB0) takes the gilt and
// Boatman coins, gives the item, then fires the merchant script's onItemPurchased(player, item) and
// onTransactionComplete(menu). For a box, Vulgrim's script (merchant_vulgrimex) removes the box in onItemPurchased,
// rolls what it gives with Merchant.generateItemsWithAttributeLevelTable (the Vulgrim_Enchanted / Rare / Elite /
// Possessed loot tables), gives it and keeps it in recentlySoldBoxItem; onTransactionComplete then calls the screen's
// showItemPopup(item): an overlay window ui_merchant/genericitempopup titled "Random Item" ("You received:") that
// shows the item. The Legacy Artifact (item_vulgrim_artifactbox) goes the same way but gives one fixed item
// (item_vulgrim_legacy_artifact) without a roll, so it got the "Random Item" popup too.
//
// commitTransaction is hooked (a purchase: mode +0x180 = 0); a mid hook on generateItemsWithAttributeLevelTable notes
// a roll while it runs. The popup is recognised when the game sends it its item: the movie gets Callback_SetItem (the
// script's updateItem, after setOverlayWindow and initFlash), and the WindowManager's overlay window at that moment is
// the popup's window. Its name is not known to the WindowManager lookups (2026-12-02 session: "window without a known
// name"), and after the shop's "Buy?" confirmation it is set up a frame after the purchase call, so the popup is
// watched from the purchase until 3 s after it. For a purchase that rolled nothing the popup's movie is hidden at once
// (_root._visible = false) and at the next frame it is answered the way its Accept button does (WindowManager
// dialogResult(1), what ui_core/genericpopup's returnTrue calls). The decision is the game's own: a result is random
// when the merchant script rolled it from a loot table for that purchase. Respec and the bone keys use another popup
// (showKeyItemPopup, ui_core/MerchantInfoDialog) and are left alone.
//
// Nothing in the merchant movie itself is read or written (a v1 search of its clips crashed the game, 2026-12-02).
// Buying several at once was dropped (user decision, 2026-12-02): the quantity could not be shown with the game's own
// UI, the merchant movies are packed in media.upak (OBPK) and not dumped.

#include "fixes/shop.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "gfx.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::shop {
namespace {
using Value = gfx::Value;
constexpr int kMenuMode = 0x180;  // MerchantMenu: 0 = the player buys
constexpr double kWatchSeconds = 3.0;

using DialogResult_t = void(__fastcall*)(void* wm, void** valueRef);  // the reference is consumed

SafetyHookInline g_commitHook;
SafetyHookMid g_rollHook;
DialogResult_t g_dialogResult = nullptr;
std::atomic<bool> g_skipFixed{true};
std::atomic<DWORD> g_gameThread{0};

// The purchase being watched (game thread).
bool g_inCommit = false;
bool g_rolled = false;      // the running / last purchase rolled its result
double g_watchUntil = -1;   // the item popup of the last purchase is expected until then
void* g_popupWindow = nullptr;  // the last item popup's window (the overlay when it got its item)
void* g_closeWindow = nullptr;  // an item popup to answer at the next frame
LastBuy g_last;
int g_logs = 0;

int Mode(void* menu) {
    if (!menu) return -1;
    __try {
        return *reinterpret_cast<int*>(static_cast<char*>(menu) + kMenuMode);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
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

// Answers the item popup `window` as its Accept button does, if it is the overlay now. True when it is gone.
bool ClosePopup(void* window) {
    void* wm = gamestate::WindowManager();
    if (!wm || !g_dialogResult || !window || gamestate::OverlayWindowNow() != window) return false;
    if (!CallDialogResult(wm)) return false;
    return gamestate::OverlayWindowNow() != window;
}

uintptr_t __fastcall CommitDetour(void* menu, int index, int count) {
    if (g_inCommit || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed) || Mode(menu) != 0)
        return g_commitHook.call<uintptr_t>(menu, index, count);
    g_inCommit = true;
    g_rolled = false;
    g_popupWindow = nullptr;
    g_last = LastBuy{g_last.serial + 1};
    g_watchUntil = timing::Seconds() + kWatchSeconds;
    uintptr_t result = g_commitHook.call<uintptr_t>(menu, index, count);
    g_inCommit = false;
    g_last.rolled = g_rolled;
    g_watchUntil = timing::Seconds() + kWatchSeconds;  // the popup may come after the call (confirmation first)
    return result;
}

void OnRoll(safetyhook::Context&) {
    if (g_inCommit) g_rolled = true;
}

const char* StripRoot(const char* path) { return std::strncmp(path, "_root.", 6) == 0 ? path + 6 : path; }

// The game sending a movie its item: in the watch after a purchase that is the item popup (ui_merchant/
// genericitempopup's updateItem). Only the call is looked at; the popup's own _root is hidden when it is skipped.
bool OnInvoke(void* root, const char* path, const Value*, unsigned) {
    if (g_watchUntil < 0 || std::strcmp(StripRoot(path), "Callback_SetItem") != 0) return false;
    if (!g_inCommit && timing::Seconds() > g_watchUntil) return false;
    void* window = gamestate::OverlayWindowNow();
    g_watchUntil = -1;  // one popup per purchase
    g_popupWindow = window;
    g_last.popupSeen = window != nullptr;
    bool fixed = g_inCommit ? !g_rolled : !g_last.rolled;
    if (g_logs < 40) {
        ++g_logs;
        logger::Info("Shop: item popup for a {} result{}", fixed ? "fixed" : "rolled",
                     fixed && g_skipFixed ? ": skipped" : "");
    }
    if (!fixed || !g_skipFixed || !window) return false;
    gfx::SetBool(root, "_root._visible", false);  // not drawn before it is answered
    g_closeWindow = window;
    return false;
}

// Game thread, start of every frame.
void Tick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    if (g_watchUntil >= 0 && !g_inCommit && timing::Seconds() > g_watchUntil) {
        if (g_logs < 40) {
            ++g_logs;
            logger::Info("Shop: no item popup after the purchase ({} result)", g_last.rolled ? "rolled" : "fixed");
        }
        g_watchUntil = -1;
    }
    if (!g_closeWindow) return;
    void* window = g_closeWindow;
    g_closeWindow = nullptr;
    bool closed = ClosePopup(window);
    if (closed) g_last.popupSkipped = true;
    logger::Info("Shop: item popup {}", closed ? "answered (fixed result: the item is in the inventory)"
                                               : "could not be answered (left to the player)");
}
}  // namespace

void Reload() { g_skipFixed = config::GetBool(L"Shop", L"SkipFixedPopup", true); }

LastBuy Last() { return g_last; }
bool ItemPopupOpen() { return g_popupWindow && gamestate::OverlayWindowNow() == g_popupWindow; }

void Install() {
    Reload();
    for (auto& s : g_fakeValueVtbl) s = reinterpret_cast<void*>(&FakeValueSlot);
    uintptr_t commit = memory::Resolve(patches::kMerchantCommit);
    uintptr_t roll = memory::Resolve(patches::kMerchantLootRoll);
    g_dialogResult = reinterpret_cast<DialogResult_t>(memory::Resolve(patches::kDialogResult));
    if (!commit || !roll || !g_dialogResult) {
        logger::Info("Shop: not installed (commitTransaction {}, loot roll {}, dialogResult {})", commit != 0,
                     roll != 0, g_dialogResult != nullptr);
        return;
    }
    g_commitHook = safetyhook::create_inline(reinterpret_cast<void*>(commit), reinterpret_cast<void*>(&CommitDetour));
    g_rollHook = safetyhook::create_mid(reinterpret_cast<void*>(roll), &OnRoll);
    if (!g_commitHook || !g_rollHook || !gfx::Install()) {
        logger::Write("Shop: not installed: a hook could not be placed");
        g_commitHook = {};
        g_rollHook = {};
        return;
    }
    gfx::AddInvokeFilter(&OnInvoke);
    framelimiter::AddTickListener(&Tick);
    logger::Info("Shop: installed (item popup only for rolled results {})", g_skipFixed ? "on" : "off");
}
}  // namespace fixes::shop
