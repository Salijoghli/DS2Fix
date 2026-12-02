// Shop probe (see shoptest.h).
//
// Game functions through existing patch specs: getPlayer (kGetPlayer), Player::addCurrency (the call before
// kSellGoldReturn: kAddCurrency's own pattern is gone once fixes::cheats hooked it; the call goes through that hook,
// which passes the amount on as is at the default gilt multiplier), Death::addBoatmanCurrency (vtable slot 0x708,
// kAddBoatmanCoins). Keys go through input::Send as scan codes (what the raw input the game and DS2Fix's
// key filter read gets).
//
// Opening the shop: within reach of one of Vulgrim's spots (kVulgrim, from media/worlds.bin: his spawn points), the
// probe does what the interact key does (fixes::gun::test::Interact: the player's context manager acts on its target)
// every 3 s until the conversation opens. The conversation movie (ui_hud/NPCDialog, decompiled in D:\dev\re\as2)
// asks the game for its options with ("A", "this", "getDialogOptions", "this", "CallbackUpdateOptions"); the probe
// makes that call itself (gfx::CallGame), reads the answer the game sends back (objects { label, index, merchant }),
// and selects the merchant option the way the movie's ActivateOption does ("selectDialogOption", index): the shop
// opens as from a click. Then Up / Down presses move the highlight to the row whose name has `row` (default "box"),
// and later to `other` (default "artifact").

#include "shoptest.h"

#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cmath>
#include <cstring>
#include <format>
#include <string>

#include "config.h"
#include "gfx.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "fixes/savebackup.h"
#include "fixes/shop.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "shoplogic.h"
#include "timing.h"

namespace shoptest {
namespace {
namespace shop = fixes::shop;
using GetPlayer_t = void*(__fastcall*)(void*);
using AddCurrency_t = uintptr_t(__fastcall*)(void*, int, bool);
using AddInt_t = void(__fastcall*)(void*, int);

GetPlayer_t g_getPlayer = nullptr;
AddCurrency_t g_addCurrency = nullptr;
uintptr_t g_addBoatmanFn = 0;
double g_wait = 600;
int g_qty = 3;
bool g_fixed = true;
bool g_multiOn = true, g_skipOn = true;  // [Shop] at launch
bool g_talk = true;                      // open the shop by talking to Vulgrim when in reach
std::string g_rowText = "box", g_otherText = "artifact";

// Vulgrim's spots (spawn points in media/worlds.bin; docs/development.md "Shop check" has a goto= for each).
struct Spot {
    const char* world;
    const char* label;
    float pos[3];
};
constexpr Spot kVulgrim[] = {
    {"World", "Z1_OS_05_Vulgrim_SpwnPnt", {-15424.5f, -19716.5f, 12682.9f}},
    {"World", "Z1_OS_06_Vulgrim_SpwnPnt", {18795.3f, 992.4f, 13084.1f}},
    {"Z2_World", "Z2_05_Vulgrim_SpwnPt", {-18452.2f, -7304.5f, 2945.7f}},
    {"Z2_World", "Z2_OS_09_Vulgrim_SpwnPnt", {26884.7f, -20524.6f, -1756.9f}},
    {"Z3_World", "Z3_AO_01_Vulgrim_SpwnPnt", {2710.1f, -42424.3f, -741.0f}},
};
constexpr double kReach = 700, kTalkEvery = 3;
constexpr int kMaxTalks = 6, kMaxNav = 10;
double g_talkAt = -100;
int g_talks = 0, g_navPresses = 0;
bool g_navKey = false;
WORD g_navScan = 0;
bool g_wantShop = false;      // the probe waits for the shop: the conversation's merchant option is selected
bool g_inOptions = false;     // the probe's own getDialogOptions call runs
int g_merchantOption = -1;    // its merchant option's index (-1 none)
std::string g_merchantLabel;

enum class Step { WaitRow, Keys, CheckQty, Buy, CheckBuy, ClosePopup, WaitOther, BuyOther, CheckOther, CloseOther, Done };
Step g_step = Step::WaitRow;
double g_start = -1, g_stepAt = 0, g_stableSince = -1;
int g_keysLeft = 0, g_lastFocus = -1, g_firstFocus = -1, g_serial = 0, g_spaces = 0;
bool g_keyDown = false;
double g_keyAt = 0;
WORD g_keyScan = 0;
shop::TestState g_row;
long long g_gilt0 = 0, g_coins0 = 0;
std::string g_failures, g_notes;
bool g_fail = false, g_asked = false;
int g_fundedFocus = -1;
double g_closeStart = 0;
bool g_inWorld = false, g_checked = false;

void Fail(const std::string& what) {
    g_fail = true;
    g_failures += (g_failures.empty() ? "" : "; ") + what;
    logger::Info("ShopTest: FAIL: {}", what);
}
void Note(const std::string& what) {
    g_notes += (g_notes.empty() ? "" : "; ") + what;
    logger::Info("ShopTest: {}", what);
}

void Finish(const char* result, const std::string& why) {
    g_step = Step::Done;
    logger::Info("ShopTest: RESULT {} {}", result, why);
}

bool SendKey(WORD scan, bool extended, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = scan;
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (extended ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    return input::Send(in);
}
// One tap, held 0.1 s (the game reads keys once a frame). Call every frame until it returns true.
bool Tap(WORD scan, bool extended, double now) {
    if (!g_keyDown) {
        if (now - g_keyAt < 0.35) return false;  // gap after the last tap
        if (!SendKey(scan, extended, false)) return false;
        g_keyDown = true;
        g_keyScan = scan;
        g_keyAt = now;
        return false;
    }
    if (now - g_keyAt < 0.1) return false;
    SendKey(g_keyScan, extended, true);
    g_keyDown = false;
    g_keyAt = now;
    return true;
}
constexpr WORD kRight = 0x4D, kSpace = 0x39, kUp = 0x48, kDown = 0x50;

bool Contains(const std::string& text, const std::string& part) {
    if (part.empty()) return true;
    auto low = [](std::string x) {
        for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return x;
    };
    return low(text).find(low(part)) != std::string::npos;
}

// ---- Opening the shop ---------------------------------------------------------------------------------------------
// Within reach of a Vulgrim spot: the interact key's action, every kTalkEvery s (at most kMaxTalks).
void TryTalk(double now) {
    if (!g_talk || g_talks >= kMaxTalks || now - g_talkAt < kTalkEvery || !fixes::gamestate::InGameplay()) return;
    std::string world;
    float pos[3];
    if (!fixes::devtools::Where(world, pos)) return;
    const Spot* best = nullptr;
    double dist = 1e18;
    for (const auto& v : kVulgrim) {
        if (world != v.world) continue;
        double d = std::sqrt(std::pow(pos[0] - v.pos[0], 2) + std::pow(pos[1] - v.pos[1], 2) +
                             std::pow(pos[2] - v.pos[2], 2));
        if (d < dist) {
            dist = d;
            best = &v;
        }
    }
    if (!best || dist > kReach) return;
    g_talkAt = now;
    ++g_talks;
    bool used = fixes::gun::test::Interact();
    logger::Info("ShopTest: Death {:.0f} units from Vulgrim ({}): interact {} (context type {})", dist, best->label,
                 used ? "used" : "did nothing", fixes::gun::test::ContextType());
}

using Value = gfx::Value;
template <class Fn>
Fn Slot(const Value& v, size_t off) {
    return reinterpret_cast<Fn>((*reinterpret_cast<void***>(v.objif))[off / 8]);
}
void* Data(const Value& v) { return *reinterpret_cast<void* const*>(&v.n); }
bool IsObj(const Value& v) { return v.objif && (v.type & 0x8F) >= 8; }
void ReleaseVal(Value& v) {
    if (v.objif && (v.type & 0x40)) Slot<void(__fastcall*)(void*, Value*, void*)>(v, 0x10)(v.objif, &v, Data(v));
    v = Value();
}
bool Member(const Value& obj, const char* name, Value& out) {
    return IsObj(obj) && Slot<bool(__fastcall*)(void*, void*, const char*, Value*, bool)>(obj, 0x20)(
                             obj.objif, Data(obj), name, &out, (obj.type & 0x8F) == 10);
}

// The game answering the probe's getDialogOptions: the options array (GFx 4.1 array slots as in itemhelp.cpp).
bool OnInvoke(void*, const char* path, const Value* args, unsigned n) {
    if (!g_inOptions || n < 1 || (args[0].type & 0x8F) != 9 || !args[0].objif) return false;
    if (!std::strstr(path, "CallbackUpdateOptions")) return false;
    const Value& arr = args[0];
    unsigned count = Slot<unsigned(__fastcall*)(void*, void*)>(arr, 0x50)(arr.objif, Data(arr));
    std::string all;
    for (unsigned i = 0; i < count && i < 16; ++i) {
        Value e, merchant, index, label;
        if (!Slot<bool(__fastcall*)(void*, void*, unsigned, Value*)>(arr, 0x60)(arr.objif, Data(arr), i, &e)) continue;
        bool isMerchant = Member(e, "merchant", merchant) && (merchant.type & 0x8F) == 2 && merchant.b;
        double idx = -1;
        if (Member(e, "index", index)) index.Num(idx);
        std::string text = Member(e, "label", label) && label.Str() ? label.Str() : "";
        all += std::format(" [{} \"{}\"{}]", idx, text, isMerchant ? " merchant" : "");
        if (isMerchant && g_merchantOption < 0 && idx >= 0) {
            g_merchantOption = static_cast<int>(idx);
            g_merchantLabel = text;
        }
        ReleaseVal(label);
        ReleaseVal(index);
        ReleaseVal(merchant);
        ReleaseVal(e);
    }
    logger::Info("ShopTest: conversation options:{}", all);
    return false;
}

// The conversation asks for its options: the probe asks itself and picks the merchant option, as a click on it would.
bool OnExternal(void*, const char* method, Value* args, unsigned n) {
    if (!g_wantShop || std::strcmp(method, "A") != 0 || n < 2) return false;
    const char* target = args[0].Str();
    const char* fn = args[1].Str();
    if (!target || !fn || std::strcmp(target, "this") != 0 || std::strcmp(fn, "getDialogOptions") != 0) return false;
    g_merchantOption = -1;
    g_merchantLabel.clear();
    g_inOptions = true;
    bool asked = gfx::CallGame("A", args, n);
    g_inOptions = false;
    if (!asked) return false;  // the movie asks the game itself
    if (g_merchantOption < 0) {
        logger::Write("ShopTest: the conversation has no merchant option; open the shop by hand");
        return true;
    }
    Value sel[3] = {Value::String("this"), Value::String("selectDialogOption"),
                    Value::Number(static_cast<double>(g_merchantOption))};
    bool ok = gfx::CallGame("A", sel, 3);
    logger::Info("ShopTest: selected the conversation's merchant option {} \"{}\": {}", g_merchantOption,
                 g_merchantLabel, ok ? "ok" : "not possible");
    return true;
}

void* Player() {
    __try {
        return g_getPlayer ? g_getPlayer(nullptr) : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
bool GiveGilt(int n) {
    void* p = Player();
    if (!p || !g_addCurrency) return false;
    __try {
        g_addCurrency(p, n, false);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool GiveCoins(int n) {
    void* p = Player();
    if (!p || !g_addBoatmanFn) return false;
    __try {
        void* fn = (*reinterpret_cast<void***>(p))[0x708 / 8];
        if (reinterpret_cast<uintptr_t>(fn) != g_addBoatmanFn) return false;  // not Death
        reinterpret_cast<AddInt_t>(fn)(p, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Death can pay for `n` of the row: else give what is missing (and a margin).
void Fund(const shop::TestState& r, int n) {
    long long gilt = shop::Gilt(), coins = shop::Coins();
    long long needG = shoplogic::Total(r.price, n) - gilt, needC = shoplogic::Total(r.boatman, n) - coins;
    if (needG > 0) Note(std::format("gave {} gilt: {}", needG + 1000, GiveGilt(static_cast<int>(needG + 1000)) ? "ok" : "not possible"));
    if (needC > 0) Note(std::format("gave {} Boatman coins: {}", needC, GiveCoins(static_cast<int>(needC)) ? "ok" : "not possible"));
    shop::TestRefresh();
}

std::string Shown(const shop::TestState& r) {
    return std::format("quantity \"{}\", price \"{}\", coins \"{}\"", r.shownQuantity, r.shownPrice, r.shownCoins);
}

bool ItemPopupOpen() {
    void* ov = fixes::gamestate::OverlayWindowNow();
    return ov && shoplogic::IsItemPopup(fixes::gamestate::WindowName(ov));
}

void CheckBuy(const shop::LastBuy& b, const shop::TestState& row, int asked, const char* what) {
    long long gilt = shop::Gilt(), coins = shop::Coins();
    Note(std::format("{}: asked {}, bought {}, {} gilt and {} coins spent (Death now {} gilt, {} coins), {}{}{}{}", what,
                     b.asked, b.bought, b.giltSpent, b.coinsSpent, gilt, coins, b.rolled ? "rolled" : "fixed result",
                     b.popupSkipped ? ", popup skipped" : "", b.summary.empty() ? "" : ", summary \"" + b.summary + "\"",
                     b.stopReason.empty() ? "" : ", stopped: " + b.stopReason));
    if (b.asked != asked) Fail(std::format("{}: the purchase asked for {} (expected {})", what, b.asked, asked));
    if (b.bought != asked) Fail(std::format("{}: {} bought (expected {})", what, b.bought, asked));
    if (b.giltSpent != shoplogic::Total(row.price, b.bought))
        Fail(std::format("{}: {} gilt spent for {} x {}", what, b.giltSpent, b.bought, row.price));
    if (b.coinsSpent != shoplogic::Total(row.boatman, b.bought))
        Fail(std::format("{}: {} coins spent for {} x {}", what, b.coinsSpent, b.bought, row.boatman));
    if (gilt != g_gilt0 - b.giltSpent) Fail(std::format("{}: gilt {} -> {} does not match", what, g_gilt0, gilt));
    bool popup = ItemPopupOpen();
    if (b.rolled) {
        if (!popup) Fail(std::format("{}: rolled result but no item popup open", what));
        if (asked >= 2 && b.summary.empty()) Fail(std::format("{}: no summary line in the popup", what));
    } else if (popup && g_skipOn) {
        Fail(std::format("{}: fixed result but the item popup is open", what));
    }
}

void OnTick() {
    double now = timing::Seconds();
    if (g_step == Step::Done) return;
    if (g_start < 0) {
        g_start = now;
        // On the game thread (its first switch-on hooks the Steam write), at the first frame: before any save.
        fixes::savebackup::SetDevGuard(true, "shoptest: box purchases autosave");
    }
    if (!g_inWorld) {  // the wait counts from the first gameplay (after the title and the load)
        if (!fixes::gamestate::InGameplay()) return;
        g_inWorld = true;
        g_start = now;
    }
    shop::TestState r = shop::Test();
    double inStep = now - g_stepAt;
    auto go = [&](Step s) {
        g_step = s;
        g_stepAt = now;
    };
    switch (g_step) {
        case Step::WaitRow: {
            if (!g_multiOn) return Finish("SKIP", "[Shop] MultiBuy is off");
            if (!g_asked) {
                g_asked = true;
                logger::Info("ShopTest: open Vulgrim's shop (Buy) and highlight the Gilded Box (up to {:.0f} s)", g_wait);
            }
            if (now - g_start > g_wait) return Finish("SKIP", "no shop row that takes a quantity was highlighted");
            g_wantShop = !r.open;
            if (!r.open) {
                TryTalk(now);
                g_lastFocus = -1;
                return;
            }
            if (g_navKey) {  // an Up / Down press under way
                if (Tap(g_navScan, true, now)) g_navKey = false;
                return;
            }
            bool ok = !r.overlay && r.focus >= 0;
            if (!ok || r.focus != g_lastFocus) {
                g_lastFocus = ok ? r.focus : -1;
                g_stableSince = now;
                return;
            }
            if (now - g_stableSince < 1.5) return;
            if (!Contains(r.name, g_rowText) && g_navPresses < kMaxNav) {  // move the highlight down to the row
                ++g_navPresses;
                g_navKey = true;
                g_navScan = kDown;
                return;
            }
            if (!r.eligible || r.max < g_qty) {
                // With too little gilt / coins a row takes no quantity: give them once per row.
                if (g_fundedFocus != r.focus) {
                    g_fundedFocus = r.focus;
                    Fund(r, g_qty);
                    g_stableSince = now;
                }
                return;
            }
            if (!r.display && now - g_stableSince < 10) return;  // the row's fields are being searched
            g_row = r;
            g_firstFocus = r.focus;
            Note(std::format("row {} \"{}\": {} gilt, {} coins, quantity up to {}; display {} ({})", r.focus, r.name,
                             r.price, r.boatman, r.max, r.display ? "found" : "not found", Shown(r)));
            g_keysLeft = g_qty - 1;
            go(Step::Keys);
            return;
        }
        case Step::Keys:
            if (g_keysLeft > 0 && Tap(kRight, true, now)) --g_keysLeft;
            if (g_keysLeft == 0 && !g_keyDown) go(Step::CheckQty);
            return;
        case Step::CheckQty: {
            if (inStep < 0.6) return;
            if (g_checked) {
                if (inStep < 2.0) return;  // time for the screenshot
                g_serial = shop::Last().serial;
                g_gilt0 = shop::Gilt();
                g_coins0 = shop::Coins();
                g_spaces = 0;
                go(Step::Buy);
                return;
            }
            g_checked = true;
            if (r.quantity != g_qty) Fail(std::format("quantity {} after {} Right presses", r.quantity, g_qty - 1));
            if (!r.display) {
                Fail("the row's number fields were not found in the movie");
            } else {
                if (!r.shownQuantity.empty() && shoplogic::ParseCount(r.shownQuantity) != g_qty)
                    Fail("the row shows quantity \"" + r.shownQuantity + "\"");
                if (r.shownQuantity.empty()) Fail("no quantity field in the row");
                if (!r.shownPrice.empty() && shoplogic::ParseCount(r.shownPrice) != shoplogic::Total(r.price, g_qty))
                    Fail("the row shows price \"" + r.shownPrice + "\"");
                if (r.boatman > 0 && !r.shownCoins.empty() &&
                    shoplogic::ParseCount(r.shownCoins) != shoplogic::Total(r.boatman, g_qty))
                    Fail("the row shows coins \"" + r.shownCoins + "\"");
            }
            Note("row with quantity " + std::to_string(r.quantity) + ": " + Shown(r));
            logger::Info("ShopTest: SHOT shop_quantity");
            return;
        }
        case Step::Buy:
            if (Tap(kSpace, false, now)) {
                ++g_spaces;
                go(Step::CheckBuy);
            }
            return;
        case Step::CheckBuy: {
            shop::LastBuy b = shop::Last();
            if (b.serial == g_serial) {
                // a confirmation popup (not the item popup) waits for Accept: press it once more
                if (inStep > 1.5 && g_spaces < 2 && r.overlay && !ItemPopupOpen()) go(Step::Buy);
                else if (inStep > 6) {
                    Fail("Accept bought nothing");
                    return Finish("FAIL", g_failures);
                }
                return;
            }
            if (inStep < 1.0) return;
            CheckBuy(b, g_row, g_qty, "multi-buy");
            if (r.quantity != 1) Fail(std::format("quantity {} after the purchase (expected 1)", r.quantity));
            logger::Info("ShopTest: SHOT shop_summary");
            g_closeStart = now;
            go(Step::ClosePopup);
            return;
        }
        case Step::ClosePopup:
            if (inStep < 1.5) return;
            if (ItemPopupOpen()) {
                if (now - g_closeStart < 8) {
                    if (Tap(kSpace, false, now)) g_stepAt = now - 1.0;  // look again in 0.5 s
                    return;
                }
                Fail("the item popup did not close with Accept");
            }
            if (!g_fixed) return Finish(g_fail ? "FAIL" : "PASS", g_fail ? g_failures : g_notes);
            logger::Info("ShopTest: now the row with \"{}\" (the Legacy Artifact; highlighted by the probe, or by hand, up "
                         "to {:.0f} s)",
                         g_otherText, g_wait);
            g_lastFocus = -1;
            g_navPresses = 0;
            go(Step::WaitOther);
            return;
        case Step::WaitOther: {
            if (inStep > g_wait) return Finish(g_fail ? "FAIL" : "PASS", (g_fail ? g_failures : g_notes) +
                                                                          "; part 2 skipped: no other row highlighted");
            if (g_navKey) {
                if (Tap(g_navScan, true, now)) g_navKey = false;
                return;
            }
            bool ok = r.open && !r.overlay && r.focus >= 0;
            if (!ok || r.focus != g_lastFocus) {
                g_lastFocus = ok ? r.focus : -1;
                g_stableSince = now;
                return;
            }
            if (now - g_stableSince < 1.5) return;
            if (!Contains(r.name, g_otherText) && g_navPresses < 2 * kMaxNav) {  // up first, then down
                g_navScan = g_navPresses < kMaxNav ? kUp : kDown;
                ++g_navPresses;
                g_navKey = true;
                return;
            }
            if (r.focus == g_firstFocus) return;  // still on the first row: wait for the tester
            if (shop::Gilt() < r.price || shop::Coins() < r.boatman) Fund(r, 1);
            g_row = r;
            Note(std::format("second row {} \"{}\": {} gilt, {} coins", r.focus, r.name, r.price, r.boatman));
            g_serial = shop::Last().serial;
            g_gilt0 = shop::Gilt();
            g_coins0 = shop::Coins();
            g_spaces = 0;
            go(Step::BuyOther);
            return;
        }
        case Step::BuyOther:
            if (Tap(kSpace, false, now)) {
                ++g_spaces;
                go(Step::CheckOther);
            }
            return;
        case Step::CheckOther: {
            shop::LastBuy b = shop::Last();
            if (b.serial == g_serial) {
                if (inStep > 1.5 && g_spaces < 2 && r.overlay && !ItemPopupOpen()) go(Step::BuyOther);
                else if (inStep > 6) {
                    Fail("Accept bought nothing on the second row");
                    return Finish("FAIL", g_failures);
                }
                return;
            }
            if (inStep < 1.0) return;
            CheckBuy(b, g_row, 1, "single purchase");
            if (!b.rolled && !b.popupSkipped)
                Note("fixed result without an item popup to skip (this shop opens none for it)");
            logger::Info("ShopTest: SHOT shop_fixed");
            g_closeStart = now;
            go(Step::CloseOther);
            return;
        }
        case Step::CloseOther:
            if (inStep < 1.5) return;
            if (ItemPopupOpen()) {
                if (now - g_closeStart < 8) {
                    if (Tap(kSpace, false, now)) g_stepAt = now - 1.0;
                    return;
                }
                Fail("the item popup did not close with Accept");
            }
            return Finish(g_fail ? "FAIL" : "PASS", g_fail ? g_failures : g_notes);
        case Step::Done:
            return;
    }
}

double Option(const char* buf, const char* key, double lo, double hi, double def) {
    const char* s = std::strstr(buf, key);
    if (!s) return def;
    double n = std::atof(s + std::strlen(key));
    return n >= lo && n <= hi ? n : def;
}
}  // namespace

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_shoptest";
    if (GetFileAttributesW(flag.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    char buf[256]{};
    if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
        size_t n = std::fread(buf, 1, sizeof buf - 1, f);
        buf[n] = 0;
        std::fclose(f);
    }
    DeleteFileW(flag.c_str());
    g_wait = Option(buf, "wait=", 30, 3600, 600);
    g_qty = static_cast<int>(Option(buf, "qty=", 2, 5, 3));
    g_fixed = Option(buf, "fixed=", 0, 1, 1) != 0;
    g_talk = Option(buf, "talk=", 0, 1, 1) != 0;
    auto text = [&](const char* key, std::string& out) {
        if (const char* p = std::strstr(buf, key)) {
            p += std::strlen(key);
            size_t len = std::strcspn(p, ";\r\n");
            out.assign(p, len);
        }
    };
    text("row=", g_rowText);
    text("other=", g_otherText);
    g_multiOn = config::GetBool(L"Shop", L"MultiBuy", true);
    g_skipOn = config::GetBool(L"Shop", L"SkipFixedPopup", true);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t ret = memory::Resolve(patches::kSellGoldReturn))
        g_addCurrency = reinterpret_cast<AddCurrency_t>(memory::RelTarget(ret - 5, 1, 5));
    g_addBoatmanFn = memory::Resolve(patches::kAddBoatmanCoins);
    if (gfx::Install()) gfx::AddInvokeFilter(&OnInvoke);
    if (gfx::InstallExternal()) gfx::AddExternalFilter(&OnExternal);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ShopTest: probe on: wait {:.0f} s, quantity {}, row \"{}\", fixed-result part {} (row \"{}\"), "
                 "talk to Vulgrim {}; this session's saves go to a temp folder",
                 g_wait, g_qty, g_rowText, g_fixed ? "on" : "off", g_otherText, g_talk ? "on" : "off");
}
}  // namespace shoptest
