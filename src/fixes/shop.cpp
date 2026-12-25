// Shops: the "Random Item" popup only for purchases whose result is rolled ([Shop] SkipFixedPopup).
//
// How a purchase works (exe, docs/development.md "How the shop popup fix works"): the merchant screens' UI control is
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
// Buying several at once was dropped: the quantity could not be shown with the game's own
// UI, the merchant movies are packed in media.upak (OBPK) and not dumped.
//
// Merchant dialogs and the list's focus (reported in play, DLC3 merchant and Vulgrim, mouse: after
// clicking an item in Buy or Sell and answering the "Buy?" / "Sell?" question with No, the list no longer scrolled
// with the wheel). The question is the merchant script's showTransactionPopup (scripts.obsp, ui_merchant/merchantmenu):
// WindowManager.setOverlayWindow("ui_core/genericpopup"); its Yes / No call returnTrue / returnFalse (Esc:
// returnCancel), and the script's setDialogResults clears the overlay, starts setFocusTimer and, only for Yes, invokes
// Callback_TransactionConfirm on the merchant movie, which rebuilds the list and focuses it again. After No the movie
// gets no call. The 2026-12-05 log (this module's focus lines) showed what that leaves: the list is the CLIK
// component _level0.m_PageMC.m_MerchantList and its rows are separate clips m_PageMC.m_Renderer1..N; the mouse press
// on a row puts the keyboard focus on that row clip (m_Renderer2), the question opens, and after No the focus stays on
// the row. Up / Down (DS2Fix's wheel, menuscroll.cpp, and the arrow keys) then go to the row, which does not handle
// them, so CLIK's FocusHandler moves the focus to the next clip in that direction (rows' m_MouseBarrier clips, the
// category arrow m_RightCategoryButton) instead of moving the list's selection: the list never scrolls. A vanilla bug
// with the mouse (Space on a highlighted row leaves the focus on the list). Fix, at run time (the merchant movie is not
// dumped; plain reads, no clip walk):
//   - while a merchant window (ui_merchant/..., ui_vulgrim_menu/..., not the popups) is in front and no dialog is up,
//     its list movie's focus is read every 10 frames: Selection.getFocus() (a native call) and the CLIK FocusHandler's
//     current focus (_global.gfx.managers.FocusHandler._instance.currentFocusLookup[0]._target). A focused clip whose
//     name ends in "List" (m_MerchantList, the inventory side's m_InventoryList) is remembered as the list;
//   - a dialog (the WindowManager's overlay window) over the merchant is logged when it opens and when it closes, with
//     the answer its buttons sent (returnTrue = Yes, returnFalse = No, returnCancel = Esc / Back);
//   - 0.3 s after it closed (or at the first wheel notch before that), if the focus is not on a list (a row, a row's
//     mouse barrier, a category button, nothing) the remembered list gets it back: Selection.setFocus(list path), which
//     CLIK's FocusHandler hears (onSetFocus); FocusHandler.setFocus(list, 0) when only CLIK lost it. Retried up to 2 s.
//     After Yes the game has refocused the list already and nothing is done;
//   - the same at any wheel notch in the merchant with the focus off the list (a row clicked without a question).
// Nothing else in the merchant movie is read or written (see above: a clip walk there crashed), but for the shop
// keys below.
//
// Shop keys (requested: the keyboard could not switch Buy / Sell or the item categories; the pad's LB / RB and LT /
// RT do). The merchant screens (merchant, Vulgrim, the trainer: all ui_merchant/MerchantMenu.swf, dumped 2026-12-10,
// decompiled in <dumps>\as2\MerchantMenu) read the pad as com.darksiders.DSNavigationCode values: L1 81 / R1 87 on key
// up switch to Buy / Sell (_root.handleInput -> setMode, only when not already there and m_Merchant is visible), L2
// 69 / R2 82 on key up step the category list (the SH_CLIK_Library Inventory component m_PageMC.m_Merchant.m_Inventory,
// its handleInputEvent -> onCategoryButtonClick, wrapping; not while its selection popup is open); handleInput's key
// down of L2 / R2 sets g_CategoryChange as the pad does. No keyboard key reaches them (session 2026-12-10: Q, E, A, D,
// W, R, Left / Right, Page Down changed neither the mode nor the category). Q / E / A / D (shopkeyslogic.h) are not
// bound in the menus' input context by default (controls.dcon), so DS2Fix gives them those four pad events: at the
// list movie's next draw (game thread, no dialog up) one key event object (an empty clip _root.ds2fixKeyEvt whose
// .details is itself, with .code and .value "keyDown" / "keyUp") goes to both handlers, as a pad press reaches them.
// A key the player bound to an action of the menus' context (keybinds::ContextInput, context 1) is left alone; so is
// everything while a dialog is over the shop (the Buy? / Sell? question, an item popup, the trainer's message) or a
// DS2Fix text entry is open, and key repeat. The movie's mode and category are read every 10 frames for the log and
// the probe (ShopShown).

#include "fixes/shop.h"

#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>

#include <safetyhook.hpp>

#include "inlinehook.h"

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/keybinds.h"
#include "gamepromptslogic.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "shopkeyslogic.h"
#include "textscroll.h"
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

// ---- Merchant dialogs and the list's focus (see the top of the file) -----------------------------------------------
constexpr double kFocusCheckAfter = 0.3, kFocusGiveUpAfter = 2.0, kWheelLogFor = 10.0;
constexpr int kFocusReadEvery = 10;   // frames, while no dialog is up
constexpr int kMaxDialogLogs = 150;
constexpr int kMaxFocusLogs = 20;     // "list focus" change lines per merchant visit
constexpr int kMaxWheelLogs = 4;      // "wheel ... after a dialog" lines per dialog (focus changes only)
constexpr int kMaxWheelFixLogs = 10;  // give-backs at a wheel notch logged per merchant visit
constexpr const char* kClikHandler = "_global.gfx.managers.FocusHandler._instance";
constexpr const char* kClikFocus = "_global.gfx.managers.FocusHandler._instance.currentFocusLookup.0";
constexpr const char* kMerchantMovies[] = {"merchantmenu", "vendermenu", "blackrootmenu", "trainermenu"};

uint64_t g_frame = 0;

// Shop keys (see the top of the file).
namespace sk = shopkeyslogic;
std::atomic<bool> g_keysOn{true};
std::atomic<bool> g_merchantFront{false};  // the merchant movie is known and its window in front (game thread sets)
std::atomic<bool> g_overlayUp{false};      // a dialog over it
std::atomic<int> g_pendingKey{0};          // sk::Action to pass at the movie's next draw
sk::Keys g_keyState;                       // window thread
int g_keyLogs = 0, g_boundLogs = 0;
Shown g_shown;
constexpr const char* kKeyEvt = "_root.ds2fixKeyEvt";
constexpr double kKeyEvtDepth = 16321;
constexpr int kMaxKeyLogs = 40;
constexpr int kMenuCommands = 56;  // GameplayCommandId 0..55 (table at 0x1402685F8)

struct Focus {
    bool read = false;     // Selection.getFocus could be called
    std::string sel;       // its answer ("" = no focus)
    bool clikUp = false;   // the movie has a CLIK FocusHandler
    std::string clik;      // its current focus (_target, "" = none)
};

struct DialogWatch {
    void* window = nullptr;    // merchant window in front (compared only)
    void* movie = nullptr;     // its list movie's root, once found (compared only)
    bool swf = false;          // the movie is MerchantMenu.swf (the shop keys' handlers are known)
    void* notMovie[8] = {};    // other movies of the window (navigation bar), not asked again
    int notCount = 0;
    Focus focus;               // last read while no dialog was up
    uint64_t focusFrame = 0;
    std::string listSel;       // the list: last focused clip named ...List (Selection path) in this visit
    bool hadClik = false;      // CLIK's FocusHandler had a focus in this visit
    int focusLogs = 0;         // "list focus" change lines in this visit
    int wheelLogs = 0;         // "wheel ... after a dialog" lines since the last dialog
    std::string wheelLogged;   // the focus the last of them showed
    int wheelFixLogs = 0;      // give-backs at a wheel notch logged in this visit
    void* overlay = nullptr;   // dialog up over the merchant
    bool openRead = false;     // the focus was read once with the dialog up
    const char* answer = nullptr;
    double closedAt = -1;      // a dialog closed then: the focus is checked
    int restoreTries = 0;
    double wheelUntil = -1;
    long wheelSeen = 0;
    bool wheelNote = false;
    uint64_t capFrame = 0;     // the key letters on the caps were last updated then
    int capShown[4] = {-1, -1, -1, -1};  // per cap: -1 not yet, 0 hidden, 1 letter shown
    bool leftRevealed = false;           // DS2Fix shows the category bar's left box (RevealLeftCap)
    bool leftRevealFailed = false;       // logged once
    int capPlatform = -2;                // the game's button platform last logged
};
DialogWatch g_dw;
int g_dialogLogs = 0;
const char* g_selGet = nullptr;  // "Selection.getFocus" or "_global.Selection.getFocus", whichever the movie answers
const char* g_selSet = nullptr;

template <class... Args>
void DialogLog(std::format_string<Args...> fmt, Args&&... args) {
    if (g_dialogLogs >= kMaxDialogLogs) return;
    if (++g_dialogLogs == kMaxDialogLogs) {
        logger::Write("Shop: merchant dialog lines no longer logged");
        return;
    }
    logger::Info("{}", logger::detail::VFormat(fmt.get(), std::make_format_args(args...)));
}

const char* NameOr(void* window, const char* none) {
    if (!window) return none;
    const char* n = gamestate::WindowName(window);
    return n ? n : "(window without a known name)";
}


bool IsObject(const Value& v) {
    unsigned t = v.type & 0x8F;
    return t >= 8 && t <= 11;
}

Focus ReadFocus(void* root) {
    Focus f;
    const char* paths[] = {"Selection.getFocus", "_global.Selection.getFocus"};
    for (const char* p : paths) {
        if (g_selGet && g_selGet != p) continue;
        Value v;
        if (!gfx::InvokeResult(root, p, nullptr, 0, v)) {
            gfx::ReleaseValue(v);
            continue;
        }
        f.read = true;
        if (const char* s = v.Str()) f.sel = s;
        gfx::ReleaseValue(v);
        if (!g_selGet) {
            g_selGet = p;
            g_selSet = p == paths[0] ? "Selection.setFocus" : "_global.Selection.setFocus";
        }
        break;
    }
    Value h;
    f.clikUp = gfx::GetValue(root, kClikHandler, h) && IsObject(h);
    gfx::ReleaseValue(h);
    if (f.clikUp) gfx::GetString(root, (std::string(kClikFocus) + "._target").c_str(), f.clik);
    return f;
}

std::string Describe(const Focus& f) {
    std::string s = !f.read ? "Selection unreadable" : f.sel.empty() ? "no focus" : f.sel;
    if (f.clikUp) s += ", CLIK " + (f.clik.empty() ? std::string("none") : f.clik);
    else s += ", no CLIK FocusHandler";
    return s;
}

// A list component: the focused clip's own name ends in "List" (m_MerchantList, m_InventoryList). Rows
// (m_RendererN), their m_MouseBarrier, category buttons and headers are not.
bool IsList(const std::string& path) {
    size_t dot = path.rfind('.');
    std::string name = textscroll::UrlKey(dot == std::string::npos ? path : path.substr(dot + 1));
    return name.size() > 4 && name.compare(name.size() - 4, 4, "list") == 0;
}

// The focus is off the list the movie had focused before (Selection on a row / nothing, or CLIK lost it).
bool OffList(const Focus& f) {
    if (g_dw.listSel.empty()) return false;
    if (f.read && !IsList(f.sel)) return true;
    return f.clikUp && f.clik.empty() && g_dw.hadClik;
}

// The remembered list gets the focus again. True if the focus is on a list afterwards.
bool GiveBack(void* root, Focus& now) {
    const std::string& target = g_dw.listSel;
    if (target.empty()) return false;
    if (now.read && !IsList(now.sel) && g_selSet) {
        Value arg = Value::String(target.c_str());
        gfx::Invoke(root, g_selSet, &arg, 1);  // CLIK's FocusHandler listens (onSetFocus)
    }
    now = ReadFocus(root);
    if (now.clikUp && now.clik.empty() && g_dw.hadClik) {  // Selection has it, CLIK doesn't: tell CLIK directly
        Value clip;
        if (gfx::GetValue(root, target.c_str(), clip) && IsObject(clip)) {
            Value args[2] = {clip, Value::Number(0)};
            gfx::Invoke(root, (std::string(kClikHandler) + ".setFocus").c_str(), args, 2);
        }
        gfx::ReleaseValue(clip);
        now = ReadFocus(root);
    }
    return !OffList(now);
}

bool IsMerchantMovie(void* root) {
    for (int i = 0; i < g_dw.notCount; ++i)
        if (g_dw.notMovie[i] == root) return false;
    std::string url;
    gfx::GetString(root, "_root._url", url);
    std::string key = textscroll::UrlKey(url);
    for (const char* m : kMerchantMovies)
        if (key.find(m) != std::string::npos) {
            g_dw.swf = key.find("merchantmenu") != std::string::npos;
            DialogLog("Shop: merchant list movie {} (window {})", key, NameOr(g_dw.window, "?"));
            return true;
        }
    if (g_dw.notCount < 8) g_dw.notMovie[g_dw.notCount++] = root;
    return false;
}

// What the merchant movie shows now (mode, category). Game thread, in its draw.
void ReadShown(void* root) {
    Shown s = g_shown;
    s.valid = gfx::GetString(root, "_root.g_Mode", s.mode);
    double n = -1;
    if (gfx::GetNumber(root, "_root.m_PageMC.m_Merchant.m_Inventory.selectedCategory", n)) s.category = static_cast<int>(n);
    n = 0;
    if (gfx::GetNumber(root, "_root.m_PageMC.m_Merchant.m_Inventory.categoryDataProvider.length", n))
        s.categories = static_cast<int>(n);
    g_shown = s;
}

// ---- The shop keys' letters on the tab / category caps -------------------------------------------------------------
// Beside the Buy / Sell tabs (m_Merchant.m_LeftCategoryButton / m_RightCategoryButton, a click on them is setMode) and
// the category bar (m_Inventory.m_LeftCategoryButton / m_RightCategoryButton) sit button pictures the game swaps per
// platform (SH_CLIK_Library images !button_catleft / catright / subcatleft / subcatright: PlatformButtonReplacement
// in scripts.obsp, UI_CAT_LEFT / RIGHT and UI_CAT_SUB_LEFT / RIGHT = LB / RB / LT / RT). With keyboard prompts the game
// draws a key cap with the key bound to that UI action, and on PC none is: the four caps are empty. While the shop
// keys are on and the game itself shows keyboard prompts (input::GameButtonPlatform, the game's prompt mode, not the
// device used last), DS2Fix puts the key that really switches there (Q / E / A / D; none for a key the player bound
// in the menus, which the shop keys leave alone) as a text field on the cap: the
// movie's small sans font ($MenuFontSmall, as the game's own key caps), centred on the cap's face. The category bar
// hides its left box on PC (Inventory, PLATFORM_PC): DS2Fix shows it for A (RevealLeftCap). With pad prompts the
// field is hidden and the game's LB / RB / LT / RT show as before.
struct Cap {
    const char* clip;
    int vk;
    double faceMid;  // the letter's centre / cap height: the category bar's caps are cut off at the bottom by the
                     // item list (user screenshot 2026-12-11), so their letter sits higher, in the visible part
};
constexpr Cap kCaps[] = {{"_root.m_PageMC.m_Merchant.m_LeftCategoryButton", 'Q', 0.46},
                         {"_root.m_PageMC.m_Merchant.m_RightCategoryButton", 'E', 0.46},
                         {"_root.m_PageMC.m_Merchant.m_Inventory.m_LeftCategoryButton", 'A', 0.36},
                         {"_root.m_PageMC.m_Merchant.m_Inventory.m_RightCategoryButton", 'D', 0.36}};
constexpr const char* kCapField = "ds2fixKey";
constexpr double kCapFieldDepth = 16300;
constexpr const char* kCapFormat = "_root.m_PageMC.m_Merchant.m_BuyHeader.textField";  // a format to start from
constexpr const char* kCapFont = "$MenuFontSmall";  // the movie's sans font (list levels), as the key caps' text
constexpr const char* kCapTmp = "_root.ds2fixCapTmp";
constexpr double kCapTextShare = 0.45;  // font size / cap height
constexpr uint32_t kCapColor = 0xE0E0E0;
constexpr int kCapEvery = 10;           // frames

// The player bound vk to a command of the menus' input context (the shop keys leave such a key alone).
bool BoundInMenus(int vk) {
    for (int cmd = 0; cmd < kMenuCommands; ++cmd)
        if (keybinds::ContextInput(cmd, 1) == vk) return true;
    return false;
}

bool CapNum(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }

// The cap's text field (made once per movie): the movie's small sans font, centred on the cap's face.
bool MakeCapField(void* root, const Cap& c) {
    std::string clip = c.clip, f = clip + "." + kCapField;
    Value self;
    bool ok = gfx::GetValue(root, c.clip, self) && IsObject(self);
    Value box;
    ok = ok && gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &self, 1, box) && IsObject(box) &&
         gfx::SetValue(root, kCapTmp, box);
    gfx::ReleaseValue(box);
    gfx::ReleaseValue(self);
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::string t = kCapTmp;
    if (!ok || !CapNum(root, t + ".xMin", x0) || !CapNum(root, t + ".yMin", y0) || !CapNum(root, t + ".xMax", x1) ||
        !CapNum(root, t + ".yMax", y1) || x1 - x0 < 4 || y1 - y0 < 4)
        return false;
    Value a[6] = {Value::String(kCapField), Value::Number(kCapFieldDepth), Value::Number(x0), Value::Number(y0),
                  Value::Number(x1 - x0), Value::Number(y1 - y0)};
    double probe = 0;
    if (!gfx::Invoke(root, (clip + ".createTextField").c_str(), a, 6) || !CapNum(root, f + "._x", probe)) return false;
    Value fmt;
    ok = gfx::InvokeResult(root, (std::string(kCapFormat) + ".getTextFormat").c_str(), nullptr, 0, fmt) &&
         IsObject(fmt) && gfx::SetValue(root, kCapTmp, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    gfx::SetString(root, (t + ".align").c_str(), "center");
    gfx::SetString(root, (t + ".font").c_str(), kCapFont);
    gfx::SetNumber(root, (t + ".size").c_str(), std::max(8.0, (y1 - y0) * kCapTextShare));
    gfx::SetNumber(root, (t + ".color").c_str(), kCapColor);
    double embed = 1;
    gfx::GetNumber(root, (std::string(kCapFormat) + ".embedFonts").c_str(), embed);
    gfx::SetBool(root, (f + ".embedFonts").c_str(), embed != 0);
    gfx::SetBool(root, (f + ".selectable").c_str(), false);
    gfx::SetBool(root, (f + ".multiline").c_str(), false);
    gfx::SetBool(root, (f + ".wordWrap").c_str(), false);
    gfx::SetBool(root, (f + ".html").c_str(), false);
    Value fv;
    if (gfx::GetValue(root, kCapTmp, fv)) gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fv, 1);
    gfx::ReleaseValue(fv);
    char letter[2] = {static_cast<char>(c.vk), 0};
    gfx::SetString(root, (f + ".text").c_str(), letter);
    double th = 0;  // the line's centre on the cap's face
    if (CapNum(root, f + ".textHeight", th) && th > 0)
        gfx::SetNumber(root, (f + "._y").c_str(), y0 + (y1 - y0) * c.faceMid - th / 2 - 2);
    return true;
}

// clip.getBounds(space) into x0..y1. False if not readable.
bool CapBounds(void* root, const std::string& clip, const char* space, double& x0, double& y0, double& x1, double& y1) {
    Value target, box;
    bool ok = gfx::GetValue(root, space, target) && IsObject(target) &&
              gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &target, 1, box) && IsObject(box) &&
              gfx::SetValue(root, kCapTmp, box);
    gfx::ReleaseValue(box);
    gfx::ReleaseValue(target);
    std::string t = kCapTmp;
    return ok && CapNum(root, t + ".xMin", x0) && CapNum(root, t + ".yMin", y0) && CapNum(root, t + ".xMax", x1) &&
           CapNum(root, t + ".yMax", y1) && x1 > x0 && y1 > y0;
}

// The category bar's left box (A): on PC the Inventory component hides it (its own code means both boxes, but hides
// the left one twice). DS2Fix shows it while A goes on it, placed as the mirror image of the right box (D) about the
// category icons' centre, and hides it again (the game's PC state) when the letter goes. Only a box the game hid is
// shown; one the game shows (pad prompts when the movie opened) is left as it is.
constexpr int kRevealCap = 2;
constexpr const char* kInventory = "_root.m_PageMC.m_Merchant.m_Inventory";
constexpr const char* kCategoryIcon = "_root.m_PageMC.m_Merchant.m_Inventory.m_CategoryListRenderer";  // 1..9

// The category icons' extent (their renderers' bounds; the CategoryList clip itself has none).
bool IconsBounds(void* root, double& x0, double& x1) {
    bool any = false;
    for (int i = 1; i <= 9; ++i) {
        double a, b, c, d, v = 0;
        std::string r = kCategoryIcon + std::to_string(i);
        if (!CapNum(root, r + "._visible", v) || v == 0 || !CapBounds(root, r, kInventory, a, b, c, d)) continue;
        x0 = any ? std::min(x0, a) : a;
        x1 = any ? std::max(x1, c) : c;
        any = true;
    }
    return any;
}

bool RevealLeftCap(void* root) {
    std::string left = kCaps[kRevealCap].clip, right = kCaps[kRevealCap + 1].clip;
    double lx0, ly0, lx1, ly1, rx0, ry0, rx1, ry1, cx0 = 0, cx1 = 0, x = 0, y = 0;
    gfx::SetBool(root, (left + "._visible").c_str(), true);  // a hidden clip has no bounds
    bool l = CapBounds(root, left, kInventory, lx0, ly0, lx1, ly1);
    bool r = CapBounds(root, right, kInventory, rx0, ry0, rx1, ry1);
    bool c = IconsBounds(root, cx0, cx1);
    if (!l || !r || !c || !CapNum(root, left + "._x", x) || !CapNum(root, left + "._y", y)) {
        gfx::SetBool(root, (left + "._visible").c_str(), false);
        if (!g_dw.leftRevealFailed) {
            g_dw.leftRevealFailed = true;
            DialogLog("Shop: category bar's left box could not be placed (bounds: left {}, right {}, icons {})",
                      l ? "ok" : "no", r ? "ok" : "no", c ? "ok" : "no");
        }
        return false;
    }
    double mid = (cx0 + cx1) / 2;
    gfx::SetNumber(root, (left + "._x").c_str(), x + (2 * mid - rx1) - lx0);
    gfx::SetNumber(root, (left + "._y").c_str(), y + ry0 - ly0);
    DialogLog("Shop: category bar's left box shown for A (at {:.0f},{:.0f}; the right box at {:.0f},{:.0f}; icons "
              "{:.0f}..{:.0f})",
              2 * mid - rx1, ry0, rx0, ry0, cx0, cx1);
    return true;
}

void UpdateCaps(void* root) {
    // The game's own prompt mode, not DS2Fix's last-device tracking: the caps are the game's pictures (2026-12-11:
    // with a pad plugged in at start the game kept LB / RB / LT / RT while test keys counted as the keyboard).
    int platform = input::GameButtonPlatform();
    bool keyboard = !gamepromptslogic::PadPrompts(platform, input::PadUsedLast());
    std::string caps;
    if (platform != g_dw.capPlatform) {
        g_dw.capPlatform = platform;
        DialogLog("Shop: the game shows {} prompts (button platform {})", keyboard ? "keyboard" : "controller", platform);
    }
    for (int i = 0; i < 4; ++i) {
        const Cap& c = kCaps[i];
        std::string clip = c.clip, f = clip + "." + kCapField;
        double visible = 0;
        bool there = CapNum(root, clip + "._visible", visible);
        bool letter = shopkeyslogic::CapLetter(g_keysOn, !keyboard, BoundInMenus(c.vk));
        if (i == kRevealCap && there) {
            if (letter && visible == 0 && !g_dw.leftRevealed && !g_dw.leftRevealFailed && RevealLeftCap(root)) {
                g_dw.leftRevealed = true;
                visible = 1;
            } else if (!letter && g_dw.leftRevealed) {
                gfx::SetBool(root, (clip + "._visible").c_str(), false);
                g_dw.leftRevealed = false;
                visible = 0;
            } else if (letter && visible == 0 && g_dw.leftRevealed) {
                gfx::SetBool(root, (clip + "._visible").c_str(), true);  // the game hid it again
                visible = 1;
            }
        }
        bool want = there && visible != 0 && letter;
        double probe = 0;
        bool have = CapNum(root, f + "._x", probe);
        if (want && !have) {
            have = MakeCapField(root, c);
            if (!have && g_dw.capShown[i] != 0) {
                g_dw.capShown[i] = 0;
                DialogLog("Shop: key {} could not be put on its cap ({})", static_cast<char>(c.vk), c.clip);
                caps += i ? " -" : "-";
                continue;
            }
        }
        if (have) gfx::SetBool(root, (f + "._visible").c_str(), want);
        std::string text;  // read back from the movie (the probe checks what is drawn)
        double fieldVisible = 0;
        if (!have || !CapNum(root, f + "._visible", fieldVisible) || fieldVisible == 0 ||
            !gfx::GetString(root, (f + ".text").c_str(), text) || text.empty())
            text = "-";
        caps += (i ? " " : "") + text;
        int shown = want && have ? 1 : 0;
        if (shown != g_dw.capShown[i]) {
            g_dw.capShown[i] = shown;
            DialogLog("Shop: key {} on its cap {} ({})", static_cast<char>(c.vk), shown ? "shown" : "hidden",
                      !there      ? "no cap"
                      : !visible  ? "cap hidden"
                      : !g_keysOn ? "shop keys off"
                      : !keyboard ? "pad prompts"
                      : shown     ? "keyboard prompts"
                                  : "the key is bound in the menus");
        }
    }
    g_shown.platform = platform;
    g_shown.caps = caps;
}

// A shop key: the pad button's key down and key up, to the two handlers that read it (see the top of the file).
void PassKey(void* root, sk::Action a) {
    Value evt;
    bool have = gfx::GetValue(root, kKeyEvt, evt) && IsObject(evt);
    if (!have) {
        gfx::ReleaseValue(evt);
        gfx::Call(root, "_root.createEmptyMovieClip", {Value::String("ds2fixKeyEvt"), Value::Number(kKeyEvtDepth)});
        have = gfx::GetValue(root, kKeyEvt, evt) && IsObject(evt);
    }
    if (!have) {
        gfx::ReleaseValue(evt);
        if (g_keyLogs < kMaxKeyLogs) {
            ++g_keyLogs;
            logger::Write("Shop: key event object could not be made; shop key not passed");
        }
        return;
    }
    ReadShown(root);
    Shown before = g_shown;
    std::string path = std::string(kKeyEvt);
    gfx::SetValue(root, (path + ".details").c_str(), evt);  // the Inventory's handler reads e.details
    gfx::SetNumber(root, (path + ".code").c_str(), sk::NavCode(a));
    for (const char* v : {"keyDown", "keyUp"}) {
        gfx::SetString(root, (path + ".value").c_str(), v);
        gfx::Invoke(root, "_root.handleInput", &evt, 1);
        gfx::Invoke(root, "_root.m_PageMC.m_Merchant.m_Inventory.handleInputEvent", &evt, 1);
    }
    gfx::ReleaseValue(evt);
    ReadShown(root);
    ++g_shown.keyActions;
    if (g_keyLogs < kMaxKeyLogs) {
        ++g_keyLogs;
        logger::Info("Shop: key {}: mode {} -> {}, category {} -> {} (of {})", sk::Name(a), before.mode, g_shown.mode,
                     before.category, g_shown.category, g_shown.categories);
    }
}

void DialogDraw(void* root) {
    if (!g_dw.window) return;
    if (!g_dw.movie) {
        if (!IsMerchantMovie(root)) return;
        g_dw.movie = root;
        if (g_dw.swf) ReadShown(root);
    }
    if (root != g_dw.movie) return;
    double now = timing::Seconds();
    int key = g_pendingKey.exchange(0);
    if (key && !g_dw.overlay && g_dw.swf && g_keysOn) PassKey(root, static_cast<sk::Action>(key));
    if (g_dw.swf && (g_dw.capFrame == 0 || g_frame - g_dw.capFrame >= static_cast<uint64_t>(kCapEvery))) {
        g_dw.capFrame = g_frame;
        UpdateCaps(root);
    }
    if (g_dw.overlay) {
        if (!g_dw.openRead) {  // the first draw with the dialog up
            g_dw.openRead = true;
            DialogLog("Shop: list focus with the dialog up: {}", Describe(ReadFocus(root)));
        }
        return;
    }
    bool wheel = g_dw.wheelNote;
    g_dw.wheelNote = false;
    if (g_dw.closedAt >= 0 && (wheel || now >= g_dw.closedAt + kFocusCheckAfter)) {
        Focus f = ReadFocus(root);
        bool done = true;
        if (!OffList(f)) {
            DialogLog("Shop: list focus after the dialog: {} (before it: {})", Describe(f), Describe(g_dw.focus));
        } else {
            Focus was = f;
            bool ok = GiveBack(root, f);
            ++g_dw.restoreTries;
            done = ok || now >= g_dw.closedAt + kFocusGiveUpAfter;
            if (ok || done || g_dw.restoreTries == 1)
                DialogLog("Shop: list focus OFF the list after the dialog ({}); given back to {}: {} ({}try {}{})",
                          Describe(was), g_dw.listSel, Describe(f), ok ? "" : done ? "giving up, " : "retrying, ",
                          g_dw.restoreTries, wheel ? ", at a wheel notch" : "");
        }
        if (done) {
            g_dw.closedAt = -1;
            g_dw.restoreTries = 0;
            g_dw.focusFrame = 0;  // read again at once
        }
        return;
    }
    if (wheel) {
        Focus f = ReadFocus(root);
        if (OffList(f)) {
            Focus was = f;
            bool ok = GiveBack(root, f);
            if (g_dw.wheelFixLogs < kMaxWheelFixLogs) {
                ++g_dw.wheelFixLogs;
                DialogLog("Shop: wheel with the focus off the list ({}); given back to {}: {}", Describe(was),
                          g_dw.listSel, ok ? Describe(f) : "FAILED, " + Describe(f));
            }
        } else if (now < g_dw.wheelUntil && g_dw.wheelLogs < kMaxWheelLogs) {
            std::string d = Describe(f);
            if (d != g_dw.wheelLogged) {
                ++g_dw.wheelLogs;
                g_dw.wheelLogged = d;
                DialogLog("Shop: wheel in the merchant after a dialog: list focus {}", d);
            }
        }
    }
    bool due = g_dw.focusFrame == 0 || g_frame - g_dw.focusFrame >= static_cast<uint64_t>(kFocusReadEvery);
    if (due) {
        g_dw.focusFrame = g_frame;
        Focus f = ReadFocus(root);
        bool changed = f.sel != g_dw.focus.sel || f.clik != g_dw.focus.clik || f.read != g_dw.focus.read;
        if (changed && g_dw.focusLogs < kMaxFocusLogs) {
            ++g_dw.focusLogs;
            DialogLog("Shop: list focus {}", Describe(f));
        }
        g_dw.focus = f;
        if (g_dw.swf) ReadShown(root);
        if (IsList(f.sel)) g_dw.listSel = f.sel;
        if (!f.clik.empty()) g_dw.hadClik = true;
    }
}

bool SafeDialogDraw(void* root) {
    __try {
        DialogDraw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    static bool failed = false;
    if (failed || !g_dw.window) return;
    if (!SafeDialogDraw(root)) {
        failed = true;
        logger::Write("Shop: exception while reading the merchant list's focus; merchant dialog watch off");
    }
}

// The popups' answers (ui_core/genericpopup: returnTrue / returnFalse / returnCancel), while a dialog is up.
bool OnExternal(void*, const char* method, Value* a, unsigned n) {
    if (!g_dw.overlay || std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = a[0].Str();
    const char* fn = a[1].Str();
    if (!target || !fn || std::strcmp(target, "parent") != 0) return false;
    if (std::strcmp(fn, "returnTrue") == 0) g_dw.answer = "Yes (returnTrue)";
    else if (std::strcmp(fn, "returnFalse") == 0) g_dw.answer = "No (returnFalse)";
    else if (std::strcmp(fn, "returnCancel") == 0) g_dw.answer = "Esc / Back (returnCancel)";
    return false;
}

// Game thread, start of every frame: merchant window in front, dialogs over it.
void DialogTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    ++g_frame;
    void* active = gamestate::ActiveWindowNow();
    void* merchant = IsMerchantWindow(gamestate::WindowName(active)) ? active : nullptr;
    if (merchant != g_dw.window) {
        if (g_dw.window && g_dw.overlay)
            DialogLog("Shop: merchant window left with a dialog up ({})", NameOr(g_dw.overlay, "?"));
        if (merchant) DialogLog("Shop: merchant window {} in front", NameOr(merchant, "?"));
        else if (g_dw.window) DialogLog("Shop: merchant window closed (now {})", NameOr(active, "none"));
        g_dw = DialogWatch();
        g_dw.window = merchant;
        g_dw.wheelSeen = input::WheelTotal();
        g_pendingKey.store(0);
        g_shown.valid = false;
    }
    g_merchantFront.store(g_dw.window && g_dw.movie && g_dw.swf, std::memory_order_relaxed);
    g_overlayUp.store(g_dw.window && gamestate::OverlayWindowNow(), std::memory_order_relaxed);
    if (!g_dw.window) return;
    double now = timing::Seconds();
    void* overlay = gamestate::OverlayWindowNow();
    if (overlay != g_dw.overlay) {
        if (g_dw.overlay) {
            DialogLog("Shop: dialog {} closed, answer {}; in front: {}", NameOr(g_dw.overlay, "?"),
                      g_dw.answer ? g_dw.answer : "none seen (closed by the game)", NameOr(active, "none"));
            g_dw.closedAt = now;
            g_dw.restoreTries = 0;
            g_dw.wheelUntil = now + kWheelLogFor;
            g_dw.wheelLogs = 0;
            g_dw.wheelLogged.clear();
        }
        if (overlay) {
            std::string before = g_dw.movie ? Describe(g_dw.focus) : std::string("list movie not found");
            DialogLog("Shop: dialog {} opened over {}; list focus before it: {}", NameOr(overlay, "?"),
                      NameOr(g_dw.window, "?"), before);
            g_dw.answer = nullptr;
            g_dw.openRead = false;
            g_dw.closedAt = -1;
        }
        g_dw.overlay = overlay;
    }
    long w = input::WheelTotal();  // a notch: the focus is checked at the list movie's next draw
    if (w != g_dw.wheelSeen && !g_dw.overlay) g_dw.wheelNote = true;
    g_dw.wheelSeen = w;
}
// Window thread: Q / E / A / D in the merchant screen queue their pad event for the movie's next draw.
void OnKey(RAWKEYBOARD& k) {
    int vk = k.VKey;
    sk::Action a = sk::ForKey(vk);
    if (a == sk::Action::None) return;
    bool pressed = !(k.Flags & RI_KEY_BREAK);
    bool fresh = g_keyState.Event(vk, pressed);
    if (!pressed) return;
    sk::State s;
    s.enabled = g_keysOn.load(std::memory_order_relaxed);
    s.merchantFront = g_merchantFront.load(std::memory_order_relaxed);
    s.overlay = g_overlayUp.load(std::memory_order_relaxed);
    s.textEntry = input::TextEntry();
    s.repeat = !fresh;
    if (!sk::ShouldAct(a, s) || !input::IsGameActive()) return;
    for (int cmd = 0; cmd < kMenuCommands; ++cmd) {  // the player's own binding in the menus wins (BoundInMenus)
        if (keybinds::ContextInput(cmd, 1) != vk) continue;
        if (g_boundLogs < 4) {
            ++g_boundLogs;
            logger::Info("Shop: key {} is bound to menu command {}: not used for the shop tabs", static_cast<char>(vk),
                         cmd);
        }
        return;
    }
    g_pendingKey.store(static_cast<int>(a));
}
}  // namespace

bool IsMerchantWindow(const char* name) {
    if (!name) return false;
    bool shop = _strnicmp(name, "ui_merchant/", 12) == 0 || _strnicmp(name, "ui_vulgrim_menu/", 16) == 0;
    std::string lower = textscroll::UrlKey(name);
    return shop && lower.find("popup") == std::string::npos;
}


bool ShopKeys() { return g_keysOn.load(); }
void SetShopKeys(bool on) {
    g_keysOn.store(on);
    logger::Info("Shop: Q / E (Buy / Sell) and A / D (categories) in the merchant screens {}", on ? "on" : "off");
}
Shown ShopShown() { return g_shown; }

void* MerchantRoot() { return g_dw.window && g_dw.movie && g_dw.swf ? g_dw.movie : nullptr; }

void Reload() { g_skipFixed = config::GetBool(L"Shop", L"SkipFixedPopup", true); }

LastBuy Last() { return g_last; }
bool ItemPopupOpen() { return g_popupWindow && gamestate::OverlayWindowNow() == g_popupWindow; }

void Install() {
    Reload();
    if (gfx::Install() && gfx::InstallExternal()) {
        framelimiter::AddTickListener(&DialogTick);
        hud::AddDrawListener(&OnDraw);
        gfx::AddExternalFilter(&OnExternal);
        input::AddKeyFilter(&OnKey);
        logger::Write("Shop: merchant dialog watch installed (dialogs logged, list focus given back after them); "
                      "Q / E (Buy / Sell) and A / D (categories) in the merchant screens on");
    } else {
        logger::Write("Shop: merchant dialog watch NOT installed (no Scaleform hook)");
    }
    for (auto& s : g_fakeValueVtbl) s = reinterpret_cast<void*>(&FakeValueSlot);
    uintptr_t commit = memory::Resolve(patches::kMerchantCommit);
    uintptr_t roll = memory::Resolve(patches::kMerchantLootRoll);
    g_dialogResult = reinterpret_cast<DialogResult_t>(memory::Resolve(patches::kDialogResult));
    if (!commit || !roll || !g_dialogResult) {
        logger::Info("Shop: not installed (commitTransaction {}, loot roll {}, dialogResult {})", commit != 0,
                     roll != 0, g_dialogResult != nullptr);
        return;
    }
    hooks::Inline(g_commitHook, reinterpret_cast<void*>(commit), reinterpret_cast<void*>(&CommitDetour));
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
