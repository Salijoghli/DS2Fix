// Shop probe (see shoptest.h).
//
// Game functions through existing patch specs: getPlayer (kGetPlayer), Player::addCurrency (the call before
// kSellGoldReturn: kAddCurrency's own pattern is gone once fixes::cheats hooked it; the call goes through that hook,
// which passes the amount on as is at the default gilt multiplier), Death::addBoatmanCurrency (vtable slot 0x708,
// kAddBoatmanCoins). Keys go through input::Send as scan codes (what the raw input the game reads gets).
//
// Opening the shop: within reach of one of Vulgrim's spots (kVulgrim, from media/worlds.bin: his spawn points), the
// probe does what the interact key does (fixes::gun::test::Interact: the player's context manager acts on its target)
// every 3 s until the conversation opens. The conversation movie (ui_hud/NPCDialog, decompiled in <dumps>\as2)
// asks the game for its options with ("A", "this", "getDialogOptions", "this", "CallbackUpdateOptions"); the probe
// makes that call itself (gfx::CallGame), reads the answer the game sends back (objects { label, index, merchant }),
// and selects the merchant option the way the movie's ActivateOption does ("selectDialogOption", index): the shop
// opens as from a click. The highlighted row's name is read from the game's CallbackItemDetails answer to the shop
// movie (the call's own arguments; nothing in the movie is read), and Up / Down presses move the highlight.

#include "shoptest.h"

#include <windows.h>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <string>

#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "fixes/savebackup.h"
#include "fixes/shop.h"
#include "config.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "probelogic.h"
#include "timing.h"

namespace shoptest {
namespace {
namespace shop = fixes::shop;
using GetPlayer_t = void*(__fastcall*)(void*);
using AddCurrency_t = uintptr_t(__fastcall*)(void*, int, bool);
using AddInt_t = void(__fastcall*)(void*, int);
using Value = gfx::Value;

GetPlayer_t g_getPlayer = nullptr;
AddCurrency_t g_addCurrency = nullptr;
uintptr_t g_addBoatmanFn = 0;
double g_wait = 600;
bool g_talk = true, g_skipOn = true;
std::string g_fixedText = "artifact", g_rolledText = "gilded";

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

enum class Step { WaitShop, FindFixed, BuyFixed, CheckFixed, FindRolled, BuyRolled, CheckRolled, CloseRolled, Done };
Step g_step = Step::WaitShop;
double g_start = -1, g_stepAt = 0, g_talkAt = -100, g_closeStart = 0;
bool g_inWorld = false, g_funded = false, g_wantShop = false, g_inOptions = false, g_asked = false;
int g_talks = 0, g_navPresses = 0, g_serial = 0, g_spaces = 0, g_merchantOption = -1;
std::string g_merchantLabel, g_focusName, g_failures, g_notes;
int g_focusSerial = 0, g_seenFocusSerial = 0;
bool g_fail = false;
bool g_keyDown = false, g_keyExt = false;
double g_keyAt = 0;
WORD g_keyScan = 0;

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
    g_wantShop = false;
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
        if (now - g_keyAt < 0.35) return false;
        if (!SendKey(scan, extended, false)) return false;
        g_keyDown = true;
        g_keyScan = scan;
        g_keyExt = extended;
        g_keyAt = now;
        return false;
    }
    if (now - g_keyAt < 0.1) return false;
    SendKey(g_keyScan, g_keyExt, true);
    g_keyDown = false;
    g_keyAt = now;
    return true;
}
constexpr WORD kSpace = 0x39, kUp = 0x48, kDown = 0x50;

bool Contains(const std::string& text, const std::string& part) {
    if (part.empty()) return true;
    auto low = [](std::string x) {
        for (char& c : x) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return x;
    };
    return low(text).find(low(part)) != std::string::npos;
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

bool ShopOpen() {
    std::string w = fixes::gamestate::ActiveWindowName();
    for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return w == "ui_vulgrim_menu/vendermenu" || w == "ui_merchant/merchantmenu";
}
bool Overlay() { return fixes::gamestate::OverlayWindowNow() != nullptr; }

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
        if (!probelogic::SameName(world, v.world)) continue;  // Where says "world", worlds.bin "World"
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

// The game's answers: the conversation's options (to the probe's own getDialogOptions) and the shop's item details
// (the highlighted row's name). Only the call's arguments are read.
bool OnInvoke(void*, const char* path, const Value* args, unsigned n) {
    if (std::strstr(path, "CallbackItemDetails") && g_step != Step::Done) {
        for (unsigned i = 0; i < n; ++i) {
            Value name;
            if (Member(args[i], "name", name) && name.Str()) {
                g_focusName = name.Str();
                ++g_focusSerial;
                ReleaseVal(name);
                break;
            }
            ReleaseVal(name);
        }
        return false;
    }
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
    g_wantShop = false;  // once: choosing the option makes the conversation ask for its options again (endless loop)
    bool ok = gfx::CallGame("A", sel, 3);
    logger::Info("ShopTest: selected the conversation's merchant option {} \"{}\": {}", g_merchantOption,
                 g_merchantLabel, ok ? "ok" : "not possible");
    return true;
}

// Moves the highlight (Up first, then Down) until the row's name has `text`. True once it does.
bool Navigate(const std::string& text, double now) {
    if (g_keyDown) {
        Tap(g_keyScan, g_keyExt, now);
        return false;
    }
    if (g_focusSerial != g_seenFocusSerial) {  // wait for the shop's answer to the last press
        g_seenFocusSerial = g_focusSerial;
        g_stepAt = now;
        return false;
    }
    if (now - g_stepAt < 0.8) return false;
    if (Contains(g_focusName, text)) return true;
    if (g_navPresses >= 2 * kMaxNav) return false;  // the tester may highlight it
    WORD key = g_navPresses < kMaxNav ? kUp : kDown;
    ++g_navPresses;
    Tap(key, true, now);
    return false;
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
    double inStep = now - g_stepAt;
    auto go = [&](Step s) {
        g_step = s;
        g_stepAt = now;
        g_navPresses = 0;
    };
    if (g_step != Step::WaitShop && !ShopOpen() && g_step != Step::CheckRolled && g_step != Step::CloseRolled)
        return Finish(g_fail ? "FAIL" : "SKIP", (g_fail ? g_failures + "; " : std::string()) + "the shop closed");
    switch (g_step) {
        case Step::WaitShop:
            if (!g_asked) {
                g_asked = true;
                logger::Info("ShopTest: waiting for Vulgrim's shop (up to {:.0f} s): stand next to him", g_wait);
            }
            if (now - g_start > g_wait) return Finish("SKIP", "Vulgrim's shop was not opened");
            g_wantShop = !ShopOpen();
            if (g_wantShop) {
                TryTalk(now);
                return;
            }
            if (Overlay() || inStep < 1.0) return;
            if (!g_funded) {
                g_funded = true;
                Note(std::format("gave 100000 gilt ({}) and 30 Boatman coins ({})", GiveGilt(100000) ? "ok" : "no",
                                 GiveCoins(30) ? "ok" : "no"));
            }
            go(Step::FindFixed);
            return;
        case Step::FindFixed:
            if (inStep > 60) return Finish("FAIL", "no row with \"" + g_fixedText + "\" (the Legacy Artifact)");
            if (!Navigate(g_fixedText, now)) return;
            Note("row \"" + g_focusName + "\" highlighted");
            g_serial = shop::Last().serial;
            g_spaces = 0;
            go(Step::BuyFixed);
            return;
        case Step::BuyFixed:
        case Step::BuyRolled:
            if (shop::Last().serial != g_serial) {
                go(g_step == Step::BuyFixed ? Step::CheckFixed : Step::CheckRolled);
                return;
            }
            if (g_keyDown) {
                Tap(g_keyScan, g_keyExt, now);
                return;
            }
            // Accept, and once more for the shop's "Buy?" confirmation
            if (g_spaces < 2 && inStep > (g_spaces == 0 ? 0.5 : 1.5)) {
                Tap(kSpace, false, now);
                ++g_spaces;
            } else if (inStep > 8) {
                return Finish("FAIL", "Accept bought nothing");
            }
            return;
        case Step::CheckFixed: {
            if (inStep < 1.5) return;
            shop::LastBuy b = shop::Last();
            Note(std::format("bought \"{}\": {} result, item popup {}{}", g_focusName, b.rolled ? "rolled" : "fixed",
                             b.popupSeen ? "set up" : "not seen", b.popupSkipped ? ", skipped" : ""));
            if (b.rolled) Fail("the Legacy Artifact counted as rolled");
            if (!b.popupSeen) Fail("no item popup recognised for the Legacy Artifact");
            if (g_skipOn && (!b.popupSkipped || shop::ItemPopupOpen()))
                Fail("the item popup stayed for the Legacy Artifact");
            logger::Info("ShopTest: SHOT shop_fixed");
            if (shop::ItemPopupOpen()) {  // setting off: close it as the player would
                if (Tap(kSpace, false, now)) g_stepAt = now - 1.0;
                return;
            }
            go(Step::FindRolled);
            return;
        }
        case Step::FindRolled:
            if (Overlay() && inStep < 5) return;
            if (inStep > 60) return Finish("FAIL", "no row with \"" + g_rolledText + "\" (the Gilded Box)");
            if (!Navigate(g_rolledText, now)) return;
            Note("row \"" + g_focusName + "\" highlighted");
            g_serial = shop::Last().serial;
            g_spaces = 0;
            go(Step::BuyRolled);
            return;
        case Step::CheckRolled: {
            if (inStep < 1.5) return;
            shop::LastBuy b = shop::Last();
            Note(std::format("bought \"{}\": {} result, item popup {}{}", g_focusName, b.rolled ? "rolled" : "fixed",
                             b.popupSeen ? "set up" : "not seen", b.popupSkipped ? ", skipped" : ""));
            if (!b.rolled) Fail("the Gilded Box did not count as rolled");
            if (b.popupSkipped || !shop::ItemPopupOpen()) Fail("the Gilded Box's item popup is not open");
            logger::Info("ShopTest: SHOT shop_rolled");
            g_closeStart = now;
            go(Step::CloseRolled);
            return;
        }
        case Step::CloseRolled:
            if (inStep < 1.5) return;
            if (shop::ItemPopupOpen()) {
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
    g_talk = Option(buf, "talk=", 0, 1, 1) != 0;
    auto text = [&](const char* key, std::string& out) {
        if (const char* p = std::strstr(buf, key)) {
            p += std::strlen(key);
            out.assign(p, std::strcspn(p, ";\r\n"));
        }
    };
    text("fixed=", g_fixedText);
    text("rolled=", g_rolledText);
    g_skipOn = config::GetBool(L"Shop", L"SkipFixedPopup", true);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t ret = memory::Resolve(patches::kSellGoldReturn))
        g_addCurrency = reinterpret_cast<AddCurrency_t>(memory::RelTarget(ret - 5, 1, 5));
    g_addBoatmanFn = memory::Resolve(patches::kAddBoatmanCoins);
    if (gfx::Install()) gfx::AddInvokeFilter(&OnInvoke);
    if (gfx::InstallExternal()) gfx::AddExternalFilter(&OnExternal);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ShopTest: probe on: wait {:.0f} s, fixed row \"{}\", rolled row \"{}\", talk to Vulgrim {}, popup "
                 "skip {}; this session's saves go to a temp folder",
                 g_wait, g_fixedText, g_rolledText, g_talk ? "on" : "off", g_skipOn ? "on" : "off");
}
}  // namespace shoptest
