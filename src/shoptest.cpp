// Shop probe (see shoptest.h).
//
// Game functions through existing patch specs: getPlayer (kGetPlayer), Player::addCurrency (the call before
// kSellGoldReturn: kAddCurrency's own pattern is gone once fixes::cheats hooked it; the call goes through that hook,
// which passes the amount on as is at the default gilt multiplier), Death::addBoatmanCurrency (vtable slot 0x708,
// kAddBoatmanCoins). Keys go through input::Send as scan codes (what the raw input the game reads gets).
//
// Opening the shop (default, open=1): the game's own Shop path without the conversation or a merchant in the world.
// The conversation's Shop option (a DialogShowMerchant action) calls the dialog manager's showMerchant(manager,
// merchant, camera name) with one of the game's merchant script objects (the actor globals' merchant list, patches.h
// kMerchantList); the probe makes that call itself with Vulgrim's merchant object (class *vulgrim*, else the first
// merchant): the merchant camera, his stock (genInventory) and the hud script's onShowMerchant, which opens
// ui_merchant/merchantmenu. Before the session's first conversation the manager has no player (+0x48, which the camera
// needs): the probe puts the player there, as NPCHelper.beginNPC would.
// go=1 (the fallback): travel to Vulgrim's Z1_OS_05 spot and talk to him. Within reach of one of Vulgrim's spots
// (kSpots, from media/worlds.bin: his spawn points), the probe does what the interact key does
// (fixes::gun::test::Interact: the player's context manager acts on its target) every 3 s until the conversation
// opens. The conversation movie (ui_hud/NPCDialog, decompiled in <dumps>\as2) asks the game for its options with ("A",
// "this", "getDialogOptions", "this", "CallbackUpdateOptions"); the probe makes that call itself (gfx::CallGame), reads
// the answer the game sends back (objects { label, index, merchant }), and selects the merchant option the way the
// movie's ActivateOption does ("selectDialogOption", index): the shop opens as from a click. The highlighted row's name
// is read from the game's CallbackItemDetails answer to the shop movie (the call's own arguments; nothing in the movie
// is read), and Up / Down presses move the highlight.

#include "shoptest.h"

#include <windows.h>
#include <xinput.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <iterator>
#include <string>
#include <vector>

#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gun.h"
#include "fixes/itemhelp.h"
#include "fixes/menutext.h"
#include "fixes/savebackup.h"
#include "fixes/shop.h"
#include "config.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "probedelay.h"
#include "probelogic.h"
#include "scriptvm.h"
#include "shopnamelogic.h"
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
double g_wait = 600, g_delay = 0;
bool g_talk = true, g_skipOn = true, g_buy = true, g_trace = false, g_keys = false, g_go = false, g_travelled = false;
bool g_direct = true;
int g_opens = 0, g_directTries = 0;
double g_directAt = -100;
using ShowMerchant_t = void(__fastcall*)(void*, void*, const void*);
using Globals_t = void*(__fastcall*)();
using GetList_t = void**(__fastcall*)(void*, void**);
ShowMerchant_t g_showMerchant = nullptr;
Globals_t g_globals = nullptr;
GetList_t g_getList = nullptr;
void** g_managerRef = nullptr;
const void* g_talkSpot = nullptr;
std::string g_fixedText = "artifact", g_rolledText = "gilded";

// Merchants' spots (spawn points in media/worlds.bin; docs/test-recipes.md has a goto= for each). Which one is there
// depends on the save's story.
struct Spot {
    const char* world;
    const char* label;
    float pos[3];
};
constexpr Spot kSpots[] = {
    {"World", "Z1_OS_05_Vulgrim_SpwnPnt", {-15424.5f, -19716.5f, 12682.9f}},
    {"World", "Z1_OS_06_Vulgrim_SpwnPnt", {18795.3f, 992.4f, 13084.1f}},
    {"Z2_World", "Z2_05_Vulgrim_SpwnPt", {-18452.2f, -7304.5f, 2945.7f}},
    {"Z2_World", "Z2_OS_09_Vulgrim_SpwnPnt", {26884.7f, -20524.6f, -1756.9f}},
    {"Z3_World", "Z3_AO_01_Vulgrim_SpwnPnt", {2710.1f, -42424.3f, -741.0f}},
    // Tri-Stone (Z1_Twn): Alya (maker_forge_sister: ui_merchant/merchantmenu) at the forge later in the story, in the
    // street before; Muria (maker_shaman) in her garden; Thane (maker_warrior_quest, the trainer)
    {"World", "Z1_Twn_Rm04_forge_sis (Alya)", {3022.0f, -23482.0f, 13950.0f}},
    {"World", "Z1_Twn_Rm02_forge_sister_spawner (Alya)", {5904.0f, -18945.0f, 14469.0f}},
    {"World", "Z1_Twn_Rm02_maker_shaman_spawn (Muria)", {622.0f, -19085.0f, 14469.0f}},
    {"World", "Z1_Twn_Rm01_makermale_warrior_quest_spawn (Thane)", {3199.0f, -14944.0f, 14081.0f}},
    {"World", "Z1_Twn_Rm01_makermale_warrior_quest_spawn_01 (Thane)", {3483.0f, -13571.0f, 14335.0f}},
    {"Z2_World", "Z2_Town_Hld_NPC_Ostegoth_Spawn (Ostegoth)", {-25936.0f, 13344.0f, 5123.0f}},
};
constexpr double kReach = 700, kTalkEvery = 3;
constexpr int kMaxTalks = 6, kMaxNav = 10;

enum class Step { WaitShop, Open, Keys, Names, CloseShop, FindFixed, BuyFixed, CheckFixed, FindRolled, BuyRolled, CheckRolled, CloseRolled, Done };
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

// A merchant screen in front (ui_merchant/..., ui_vulgrim_menu/...; not the popups over them).
bool ShopOpen() {
    std::string w = fixes::gamestate::ActiveWindowName();
    for (char& c : w) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    bool shop = w.rfind("ui_merchant/", 0) == 0 || w.rfind("ui_vulgrim_menu/", 0) == 0;
    return shop && w.find("popup") == std::string::npos;
}
bool Overlay() { return fixes::gamestate::OverlayWindowNow() != nullptr; }

// ---- Opening the shop ---------------------------------------------------------------------------------------------
// Within reach of a merchant spot: the interact key's action, every kTalkEvery s (at most kMaxTalks).
void TryTalk(double now) {
    if (!g_talk || g_talks >= kMaxTalks || now - g_talkAt < kTalkEvery || !fixes::gamestate::InGameplay()) return;
    std::string world;
    float pos[3];
    if (!fixes::devtools::Where(world, pos)) return;
    const Spot* best = nullptr;
    double dist = 1e18;
    for (const auto& v : kSpots) {
        if (!probelogic::SameName(world, v.world)) continue;  // Where says "world", worlds.bin "World"
        double d = std::sqrt(std::pow(pos[0] - v.pos[0], 2) + std::pow(pos[1] - v.pos[1], 2) +
                             std::pow(pos[2] - v.pos[2], 2));
        if (d < dist) {
            dist = d;
            best = &v;
        }
    }
    if (!best || dist > kReach) return;
    if (best != g_talkSpot) {  // another merchant: its own tries
        g_talkSpot = best;
        g_talks = 0;
    }
    g_talkAt = now;
    ++g_talks;
    bool used = fixes::gun::test::Interact();
    logger::Info("ShopTest: Death {:.0f} units from a merchant spot ({}): interact {} (context type {})", dist, best->label,
                 used ? "used" : "did nothing", fixes::gun::test::ContextType());
}

// ---- Opening the shop directly (default) ---------------------------------------------------------------------------
// The game's merchant script objects (the list the Shop option picks from). Count, or < 0 when not readable.
int MerchantObjects(void** out, int max) {
    if (!g_globals || !g_getList) return -1;
    __try {
        void* globals = g_globals();
        if (!globals) return -2;
        void* list = nullptr;
        g_getList(globals, &list);
        if (!list) return -3;
        int n = *reinterpret_cast<int*>(static_cast<char*>(list) + 0x18);
        void** objs = n > 0 ? *reinterpret_cast<void***>(static_cast<char*>(list) + 0x10) : nullptr;
        int k = 0;
        for (int i = 0; objs && i < n && k < max; ++i)
            if (objs[i]) out[k++] = objs[i];
        scriptvm::Release(list);
        return k;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -4;
    }
}
// showMerchant as the Shop option calls it (an empty camera name: the default merchant camera). 0 = called, 1 = no
// dialog manager yet, 2 = called with the player put in the manager first, -1 = exception.
int CallShowMerchant(void* merchant, void* player) {
    __try {
        void* mgr = *g_managerRef;
        if (!mgr) return 1;
        void** playerSlot = reinterpret_cast<void**>(static_cast<char*>(mgr) + 0x48);
        bool set = !*playerSlot;
        if (set) *playerSlot = player;
        uint64_t camera[2] = {};
        g_showMerchant(mgr, merchant, camera);
        return set ? 2 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
void FindDirect() {
    scriptvm::Init();
    if (uintptr_t at = memory::Resolve(patches::kShowMerchantCall))
        g_showMerchant = reinterpret_cast<ShowMerchant_t>(memory::RelTarget(at, 1, 5));
    if (uintptr_t at = memory::Resolve(patches::kMerchantList)) {
        g_globals = reinterpret_cast<Globals_t>(memory::RelTarget(at, 1, 5));
        g_getList = reinterpret_cast<GetList_t>(memory::RelTarget(at + 13, 1, 5));
    }
    if (uintptr_t at = memory::Resolve(patches::kDialogManagerRef))
        g_managerRef = reinterpret_cast<void**>(memory::RelTarget(at, 3, 7));
}
// Every 10 s (at most 3 tries) until the shop is in front (its transition takes ~1 s).
void TryDirect(double now) {
    if (g_directTries >= 3 || now - g_directAt < 10 || !fixes::gamestate::InGameplay()) return;
    g_directAt = now;
    ++g_directTries;
    if (!g_showMerchant || !g_managerRef || !scriptvm::Ready()) {
        g_directTries = 3;
        return Finish("FAIL", "direct open: showMerchant / the merchant list / the script VM not found (go=1 travels)");
    }
    void* objs[32];
    int n = MerchantObjects(objs, 32);
    void* pick = nullptr;
    std::string all, picked;
    for (int i = 0; i < n; ++i) {
        std::string cls = scriptvm::ClassName(objs[i]);
        all += (all.empty() ? "" : ", ") + cls;
        if (!pick && Contains(cls, "vulgrim")) {
            pick = objs[i];
            picked = cls;
        }
    }
    if (!pick && n > 0) {
        pick = objs[0];
        picked = scriptvm::ClassName(objs[0]);
    }
    logger::Info("ShopTest: the game's merchants ({}): {}", n, all.empty() ? "none" : all);
    void* player = Player();
    if (!pick || !player) {
        if (g_directTries >= 3) Finish("FAIL", !pick ? "direct open: no merchant object" : "direct open: no player");
        return;
    }
    int r = CallShowMerchant(pick, player);
    logger::Info("ShopTest: direct open: showMerchant({}) {}", picked,
                 r == 0   ? "called"
                 : r == 2 ? "called (the player put in the dialog manager first)"
                 : r == 1 ? "not possible: no dialog manager yet"
                          : "EXCEPTION");
    if (r < 0) {
        g_directTries = 3;
        Finish("FAIL", "direct open: showMerchant raised an exception");
    }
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
// trace=1: what the merchant screen and the game say to each other while it is in front (names and plain values).
std::string Arg(const Value& v) {
    uint32_t t = v.type & 0x8F;
    double d = 0;
    if (t == 2) return v.b ? "true" : "false";
    if ((t == 3 || t == 4 || t == 5) && v.Num(d)) return std::format("{}", d);
    if (t == 6) return std::format("\"{}\"", v.Str() ? v.Str() : "");
    return std::format("<t{}>", t);
}
std::string Args(const Value* args, unsigned n, unsigned from) {
    std::string a;
    for (unsigned i = from; i < n && i < from + 6; ++i) a += (i > from ? ", " : "") + Arg(args[i]);
    return a;
}
int g_traceLines = 0;
struct Seen {
    std::string path;
    int count;
};
Seen g_seen[64];
int g_seenCount = 0;
bool TraceOnce(const char* path) {  // first 3 calls of each function name
    for (int i = 0; i < g_seenCount; ++i)
        if (g_seen[i].path == path) return ++g_seen[i].count <= 3;
    if (g_seenCount < 64) g_seen[g_seenCount++] = {path, 1};
    return true;
}

bool OnInvoke(void* root, const char* path, const Value* args, unsigned n) {
    if (g_trace && g_traceLines < 600 && ShopOpen() && TraceOnce(path)) {
        ++g_traceLines;
        logger::Info("ShopTest: game -> movie {}: {}({})", root, path, Args(args, n, 0));
    }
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
bool OnExternal(void* root, const char* method, Value* args, unsigned n) {
    if (g_trace && g_traceLines < 600 && ShopOpen()) {
        ++g_traceLines;
        logger::Info("ShopTest: movie {} -> game: {}({})", root, method, Args(args, n, 0));
    }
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

// ---- prompts=1 (with keys=1): the key letters follow the game's own prompt mode ---------------------------------
// Needs the virtual pad (DS2Fix_padtest at launch). Before the key checks: untouched, a pad press (LB: Buy, harmless),
// a keyboard key (Q: Buy) plus a mouse move, a pad press again. After each: the game's button platform
// (input::GameButtonPlatform), DS2Fix's device used last and the four caps' letters as the movie holds them
// (fixes::shop::ShopShown().caps). Letters must be there exactly when the game shows keyboard prompts (platform 1).
bool g_prompts = false;
int g_promptPhase = 0, g_promptChecks = 0;
bool g_padDown = false;
void PadButtons(WORD buttons) {
    XINPUT_GAMEPAD g{};
    g.wButtons = buttons;
    input::SetFakePad(&g);
}
struct PromptPhase {
    const char* what;
    const char* shot;
};
constexpr PromptPhase kPromptPhases[] = {{"untouched (virtual pad plugged in at start)", "shop_prompts_start"},
                                         {"after a pad press (LB)", "shop_prompts_pad"},
                                         {"after a keyboard key (Q) and a mouse move", "shop_prompts_key"},
                                         {"after a pad press again (LB)", "shop_prompts_pad2"}};

void PromptCheck(const PromptPhase& p) {
    fixes::shop::Shown s = fixes::shop::ShopShown();
    bool keyboardPrompts = s.platform == 1;
    bool letters = s.caps.find_first_not_of("- ") != std::string::npos;
    bool ok = !s.caps.empty() && s.platform != -2 && letters == keyboardPrompts &&
              (!keyboardPrompts || (s.caps.size() >= 3 && s.caps[0] == 'Q' && s.caps[2] == 'E'));
    std::string line = std::format("prompts {}: game button platform {} ({} prompts), DS2Fix device used last {}, caps "
                                   "\"{}\"{}",
                                   p.what, s.platform, keyboardPrompts ? "keyboard" : "controller",
                                   input::PadUsedLast() ? "pad" : "keyboard / mouse", s.caps, ok ? "" : " WRONG");
    ++g_promptChecks;
    if (ok) Note(line);
    else Fail(line);
    logger::Info("ShopTest: SHOT {}", p.shot);
}

// True when every phase ran.
bool PromptsStep(double now, double inStep) {
    constexpr int kPhases = static_cast<int>(std::size(kPromptPhases));
    if (g_promptPhase >= kPhases * 2) return true;
    int phase = g_promptPhase / 2;
    bool acted = g_promptPhase % 2 == 1;
    if (!acted) {  // act
        if (phase == 1 || phase == 3) {
            if (!g_padDown) {
                if (inStep < 1.0) return false;
                PadButtons(XINPUT_GAMEPAD_LEFT_SHOULDER);
                g_padDown = true;
                g_stepAt = now;
                return false;
            }
            if (inStep < 0.15) return false;
            PadButtons(0);
            g_padDown = false;
        } else if (phase == 2) {
            if (inStep < 1.0 || !Tap(0x10, false, now)) return false;  // Q
            INPUT m{};
            m.type = INPUT_MOUSE;
            m.mi.dx = 80;
            m.mi.dy = 30;
            m.mi.dwFlags = MOUSEEVENTF_MOVE;
            input::Send(m);
        } else if (inStep < 1.5) {
            return false;
        }
        ++g_promptPhase;
        g_stepAt = now;
        return false;
    }
    if (inStep < 1.2) return false;  // the caps update every 10 frames
    PromptCheck(kPromptPhases[phase]);
    ++g_promptPhase;
    g_stepAt = now;
    return g_promptPhase >= kPhases * 2;
}

// ---- keys=1: the shop keys (fixes/shop.cpp) --------------------------------------------------------------------
// Q / E / A / D presses (scan codes, as a player's) and what the merchant movie shows after each (fixes::shop::
// ShopShown: its g_Mode and the category list's index). The keys go through input::Send like the probe's other keys.
constexpr WORD kQ = 0x10, kE = 0x12, kA = 0x1E, kD = 0x20, kEsc = 0x01;
struct KeyCheck {
    WORD scan;
    char key;
    const char* expectMode;  // nullptr: unchanged
    int categoryStep;        // expected category change (wrapping), 0 = unchanged
    bool keysOff;            // with the F2 switch off: nothing may change
    const char* shot;
};
constexpr KeyCheck kKeyChecks[] = {
    {kQ, 'Q', "buy", 0, false, nullptr},  // start from Buy (nothing happens when already there)
    {kE, 'E', "sell", 0, false, "shop_keys_sell"},
    {kD, 'D', nullptr, 1, false, nullptr},
    {kD, 'D', nullptr, 1, false, "shop_keys_category"},
    {kA, 'A', nullptr, -1, false, nullptr},
    {kD, 'D', nullptr, 0, true, nullptr},   // switch off: D does nothing (the game's keyboard alone)
    {kE, 'E', nullptr, 0, false, nullptr},  // already on Sell: nothing
    {kQ, 'Q', "buy", 0, false, "shop_keys_buy"},
};
size_t g_keyCheck = 0;
bool g_keyPressed = false;
fixes::shop::Shown g_before;
int g_keyChecks = 0, g_categoryChecks = 0;

// One check per call sequence: press, wait, compare. True when every check ran.
bool KeysStep(double now, double inStep) {
    if (g_keyCheck >= std::size(kKeyChecks)) return true;
    const KeyCheck& c = kKeyChecks[g_keyCheck];
    if (!g_keyPressed) {
        if (inStep < 0.8) return false;
        if (!g_keyDown) {
            g_before = fixes::shop::ShopShown();
            if (!g_before.valid) {
                if (inStep > 5) Fail("the merchant movie's mode / category could not be read");
                return inStep > 5;
            }
            if (c.categoryStep && g_before.categories < 2) {  // nothing to step through on this side
                Note(std::format("{}: skipped (only {} category on the {} side)", c.key, g_before.categories,
                                 g_before.mode));
                ++g_keyCheck;
                g_stepAt = now;
                return false;
            }
            if (c.keysOff && fixes::shop::ShopKeys()) fixes::shop::SetShopKeys(false);
        }
        if (Tap(c.scan, false, now)) {
            g_keyPressed = true;
            g_stepAt = now;
        }
        return false;
    }
    if (inStep < 0.8) return false;
    fixes::shop::Shown after = fixes::shop::ShopShown();
    if (c.keysOff) fixes::shop::SetShopKeys(true);
    std::string wantMode = c.expectMode ? c.expectMode : g_before.mode;
    int n = std::max(1, g_before.categories);
    int wantCat = g_before.mode != wantMode ? -2 : ((g_before.category + c.categoryStep) % n + n) % n;
    bool modeOk = after.mode == wantMode;
    bool catOk = wantCat == -2 || after.category == wantCat;  // a mode change reloads the categories
    bool countOk = c.keysOff ? after.keyActions == g_before.keyActions : after.keyActions == g_before.keyActions + 1;
    std::string line = std::format("{}{}: mode {} -> {}, category {} -> {} (of {}){}", c.key,
                                   c.keysOff ? " with the switch off" : "", g_before.mode, after.mode,
                                   g_before.category, after.category, after.categories,
                                   modeOk && catOk && countOk ? "" : " WRONG");
    ++g_keyChecks;
    if (c.categoryStep) ++g_categoryChecks;
    if (modeOk && catOk && countOk) Note(line);
    else Fail(line + std::format(" (want mode {}, category {}, key actions {} -> {})", wantMode, wantCat,
                                 g_before.keyActions, after.keyActions));
    if (c.shot) logger::Info("ShopTest: SHOT {}", c.shot);
    ++g_keyCheck;
    g_keyPressed = false;
    g_stepAt = now;
    return g_keyCheck >= std::size(kKeyChecks);
}

// ---- names=1: the item names in the merchant fields (fixes/itemhelp.cpp's name fit, Accessibility > Text) -------
// Two passes over the shop's lists, each through the shop keys and the arrows: tags on ([ItemPanel] RarityName and
// LevelMarker on: the longest names) and tags off (the game's names and sizes), set in memory (config overrides,
// menutext::Reload; dropped again at the end). A pass: E (Sell; the list is built again with the setting), per
// category kNameDowns Down presses then D, Q (Buy), kNameDowns Down presses. Every tick the merchant movie's name
// fields as read back after the fit (itemhelp::ShopNameFits: text, textWidth, _width, the first character's size) are
// kept per field and text (the last values win: after the fit). Checks: on, every name within its field's room
// (textWidth <= room + 0.5) and the game's size measured as the SWF's (rows 22, header 20); off, every name at the
// SWF's size. Logged too: shopnamelogic::TextWidth against the game's textWidth (the font table's error).
constexpr int kNameDowns = 8, kMaxNameCategories = 6;
bool g_names = false;
struct NameSeen {
    bool row;
    std::string text;
    double textWidth, room, base, size;
};
std::vector<NameSeen> g_nameSeen;
int g_namePass = 0;           // 0 tags on, 1 tags off, 2 done
std::vector<WORD> g_namePlan;  // keys still to press in this pass
bool g_nameStarted = false, g_nameCatsPlanned = false;
std::string g_namesSummary;
// Pass 1 ends with names longer than the save's items may have, put into the first row and the header
// (itemhelp::SetShopTestName): each must come out at the size shopnamelogic::ShownSize gives and within the room.
const char* const kLongNames[] = {
    "Scepter of the Deposed King (Legendary, level too high)",       // row 20, header 20
    "Juggernaut Pauldron of Health (Uncommon, level too high)",      // row 19, header 20
    "WWWWWWWWWWWWWWWW (Possessed, level too high)",                  // row 17, header 20
};
size_t g_longIdx = 0;
bool g_longSet = false;
int g_longChecks = 0;

// One long name: set it, then (after its draw and fit) check both fields. True when every name was checked.
bool LongNamesStep(double now, double inStep) {
    namespace sn = shopnamelogic;
    if (g_longIdx >= std::size(kLongNames)) return true;
    std::string name = kLongNames[g_longIdx];
    if (!g_longSet) {
        fixes::itemhelp::SetShopTestName(name);
        g_longSet = true;
        g_stepAt = now;
        return false;
    }
    if (inStep < 0.5) return false;
    for (const sn::Field* f : {&sn::kRow, &sn::kHeader}) {
        bool row = f == &sn::kRow;
        const fixes::itemhelp::NameFitReadback* got = nullptr;
        auto fits = fixes::itemhelp::ShopNameFits();
        for (const auto& r : fits)
            if (r.text == name && (r.field.find("m_Renderer") != std::string::npos) == row) got = &r;
        double want = sn::ShownSize(name, *f);
        std::string line =
            got ? std::format("long name in the {}: \"{}\": textWidth {:.1f} of room {:.1f}, size {:.0f} (want {:.0f})",
                              f->name, name, got->textWidth, got->room, got->size, want)
                : std::format("long name in the {}: \"{}\" not read back", f->name, name);
        ++g_longChecks;
        if (got && got->textWidth <= got->room + 0.5 && std::fabs(got->size - want) < 0.5) Note(line);
        else Fail(line);
    }
    ++g_longIdx;
    g_longSet = false;
    g_stepAt = now;
    return g_longIdx >= std::size(kLongNames);
}

void SetTags(bool on) {
    const wchar_t* v = on ? L"true" : L"false";
    config::SetOverride(L"ItemPanel", L"RarityName", v);
    config::SetOverride(L"ItemPanel", L"LevelMarker", v);
    fixes::menutext::Reload();
}

void SampleNames() {
    for (const auto& r : fixes::itemhelp::ShopNameFits()) {
        bool row = r.field.find("m_Renderer") != std::string::npos;
        NameSeen n{row, r.text, r.textWidth, r.room, r.base, r.size};
        auto it = std::find_if(g_nameSeen.begin(), g_nameSeen.end(),
                               [&](const NameSeen& x) { return x.row == row && x.text == r.text; });
        if (it == g_nameSeen.end()) g_nameSeen.push_back(n);
        else *it = n;
    }
}

void NamesPassResult(bool on) {
    namespace sn = shopnamelogic;
    int shrunk = 0, over = 0, wrongSize = 0, lines = 0;
    double worst = -1e9, modelErr = 0;
    std::string worstName;
    for (const auto& n : g_nameSeen) {
        const sn::Field& f = n.row ? sn::kRow : sn::kHeader;
        double model = sn::TextWidth(n.text, n.size);
        modelErr = std::max(modelErr, std::fabs(model - n.textWidth));
        if (n.textWidth - n.room > worst) {
            worst = n.textWidth - n.room;
            worstName = n.text;
        }
        bool small = n.size < f.size - 0.5;
        if (small) ++shrunk;
        if (n.textWidth > n.room + 0.5) ++over;
        if (on ? (n.base > 0 && std::fabs(n.base - f.size) > 0.5) : small) ++wrongSize;
        if (lines++ < 40)
            logger::Info("ShopTest: names {}: {} \"{}\": textWidth {:.1f} of room {:.1f}, size {:.0f} (game's {:.0f}; "
                         "font table {:.1f})",
                         on ? "on" : "off", n.row ? "row" : "header", n.text, n.textWidth, n.room, n.size, f.size, model);
    }
    std::string line = std::format("names {}: {} names, {} at a smaller size, {} wider than their field, widest {:+.1f} "
                                   "px against its room (\"{}\"), font table off by at most {:.1f} px",
                                   on ? "on" : "off", g_nameSeen.size(), shrunk, over, worst, worstName, modelErr);
    g_namesSummary += (g_namesSummary.empty() ? "" : "; ") + line;
    if (g_nameSeen.empty()) Fail(line + " (no name read back)");
    else if (on && over) Fail(line + " (tags on: every name must fit)");
    else if (wrongSize) Fail(line + std::format(" ({} names not at the game's size)", wrongSize));
    else Note(line);
}

// True when both passes ran.
bool NamesStep(double now, double inStep) {
    if (g_namePass >= 2) return true;
    if (g_keyDown) {
        if (Tap(g_keyScan, g_keyExt, now)) g_stepAt = now;
        return false;
    }
    SampleNames();
    if (!g_nameStarted) {
        g_nameStarted = true;
        fixes::itemhelp::WatchShopNames(true);
        SetTags(g_namePass == 0);
        g_nameSeen.clear();
        g_namePlan = {kE};
        g_nameCatsPlanned = false;
        Note(std::format("names pass {}: item name tags {}", g_namePass + 1, g_namePass == 0 ? "on" : "off"));
        g_stepAt = now;
        return false;
    }
    if (inStep < 0.6) return false;
    if (g_namePlan.empty()) {
        if (!g_nameCatsPlanned) {  // after E: the Sell side's categories
            g_nameCatsPlanned = true;
            fixes::shop::Shown sh = fixes::shop::ShopShown();
            int cats = std::clamp(sh.categories, 1, kMaxNameCategories);
            Note(std::format("names: {} side, {} categories", sh.mode, sh.categories));
            for (int c = 0; c < cats; ++c) {
                g_namePlan.insert(g_namePlan.end(), kNameDowns, kDown);
                g_namePlan.push_back(kD);
            }
            g_namePlan.push_back(kQ);
            g_namePlan.insert(g_namePlan.end(), kNameDowns, kDown);
            return false;
        }
        if (inStep < 1.0 && (g_namePass != 0 || g_longIdx == 0)) return false;  // the last press's names measured
        SampleNames();
        if (g_namePass == 0 && !LongNamesStep(now, inStep)) return false;
        NamesPassResult(g_namePass == 0);
        ++g_namePass;
        g_nameStarted = false;
        if (g_namePass >= 2) {
            fixes::itemhelp::WatchShopNames(false);
            config::ClearOverride(L"ItemPanel", L"RarityName");
            config::ClearOverride(L"ItemPanel", L"LevelMarker");
            fixes::menutext::Reload();
            return true;
        }
        return false;
    }
    WORD key = g_namePlan.front();
    Tap(key, key == kDown, now);
    if (g_keyDown) g_namePlan.erase(g_namePlan.begin());  // pressed (Tap waits 0.35 s between taps)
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
    if (now - g_start < g_delay) return;  // delay=: the regression launch's slot
    if (g_go && !g_travelled) {  // go=1: Vulgrim's first-world spot, ~70 units in front of him (interact reach)
        g_travelled = true;
        g_start = now - g_delay;
        bool ok = fixes::devtools::Queue("goto=Z1_OS_RN_5B/-15637,-19585,12720") &&
                  fixes::devtools::Queue("pos=-15490,-19700,12680");
        Note(std::format("travel to Vulgrim (Z1_OS_05) {}", ok ? "queued" : "NOT queued (dev toolkit)"));
    }
    double inStep = now - g_stepAt;
    auto go = [&](Step s) {
        g_step = s;
        g_stepAt = now;
        g_navPresses = 0;
    };
    if (g_step == Step::Open) {  // buy=0: the shop stays open for the session's own steps
        if (ShopOpen()) return;
        logger::Info("ShopTest: shop closed (now {})", fixes::gamestate::ActiveWindowName());
        g_talks = 0;
        g_talkSpot = nullptr;
        g_asked = false;
        return go(Step::WaitShop);
    }
    if (g_step == Step::CloseShop) {  // keys=1: Esc leaves the shop (the next checks run in the world)
        if (!ShopOpen() && !Overlay()) {
            Note("shop closed with Esc");
            return Finish(g_fail ? "FAIL" : "PASS",
                          g_fail ? g_failures
                          : !g_keys ? g_namesSummary
                                 : std::format("{} key checks ({} of them categories){} as expected{}", g_keyChecks,
                                               g_categoryChecks,
                                               g_prompts ? std::format(", {} prompt checks", g_promptChecks)
                                                         : std::string(),
                                               g_names ? "; " + g_namesSummary : std::string()));
        }
        if (g_keyDown || (inStep > 1.0 && inStep < 8)) {
            if (Tap(kEsc, false, now)) g_stepAt = now - 0.5;
            return;
        }
        if (inStep >= 8) return Finish("FAIL", (g_fail ? g_failures + "; " : std::string()) + "Esc left the shop open");
        return;
    }
    if (g_step != Step::WaitShop && !ShopOpen() && g_step != Step::CheckRolled && g_step != Step::CloseRolled)
        return Finish(g_fail ? "FAIL" : "SKIP", (g_fail ? g_failures + "; " : std::string()) + "the shop closed");
    switch (g_step) {
        case Step::WaitShop:
            if (!g_asked) {
                g_asked = true;
                logger::Info("ShopTest: waiting for a merchant's shop (up to {:.0f} s): stand next to one", g_wait);
            }
            if (now - g_start > g_delay + g_wait)
                return g_opens    ? Finish("PASS", std::format("shop opened {} time(s)", g_opens))
                       : g_direct ? Finish("FAIL", "direct open: the shop window never came up")
                                  : Finish("SKIP", "no merchant's shop was opened");
            g_wantShop = !ShopOpen();
            if (g_wantShop) {
                if (g_direct) TryDirect(now);
                else TryTalk(now);
                return;
            }
            if (Overlay() || inStep < 1.0) return;
            if (g_keys || g_names) {
                Note(std::format("shop open: {}", fixes::gamestate::ActiveWindowName()));
                return go(g_keys ? Step::Keys : Step::Names);
            }
            if (!g_funded) {
                g_funded = true;
                Note(std::format("gave 100000 gilt ({}) and 30 Boatman coins ({})", GiveGilt(100000) ? "ok" : "no",
                                 GiveCoins(30) ? "ok" : "no"));
            }
            if (!g_buy) {
                ++g_opens;
                logger::Info("ShopTest: shop open: {} (buy=0: nothing bought; the session drives it)",
                             fixes::gamestate::ActiveWindowName());
                logger::Info("ShopTest: SHOT shop_open{}", g_opens);
                return go(Step::Open);
            }
            go(Step::FindFixed);
            return;
        case Step::Open:
            return;
        case Step::Keys:
            if (Overlay()) {
                if (inStep > 10) return Finish("FAIL", "a dialog stayed over the shop");
                return;
            }
            if (g_prompts && !PromptsStep(now, inStep)) return;
            if (KeysStep(now, inStep)) go(g_names ? Step::Names : Step::CloseShop);
            return;
        case Step::Names:
            if (Overlay()) {
                if (inStep > 10) return Finish("FAIL", "a dialog stayed over the shop");
                return;
            }
            if (NamesStep(now, inStep)) go(Step::CloseShop);
            return;
        case Step::CloseShop:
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
    g_buy = Option(buf, "buy=", 0, 1, 1) != 0;
    g_trace = Option(buf, "trace=", 0, 1, 0) != 0;
    g_keys = Option(buf, "keys=", 0, 1, 0) != 0;
    g_prompts = g_keys && Option(buf, "prompts=", 0, 1, 0) != 0;
    g_names = Option(buf, "names=", 0, 1, 0) != 0;
    g_go = Option(buf, "go=", 0, 1, 0) != 0;
    g_direct = !g_go && Option(buf, "open=", 0, 1, 1) != 0;
    if (!probedelay::Read("ShopTest", buf, g_delay)) return;
    if (g_keys || g_names) g_buy = false;
    g_skipOn = config::GetBool(L"Shop", L"SkipFixedPopup", true);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (uintptr_t ret = memory::Resolve(patches::kSellGoldReturn))
        g_addCurrency = reinterpret_cast<AddCurrency_t>(memory::RelTarget(ret - 5, 1, 5));
    g_addBoatmanFn = memory::Resolve(patches::kAddBoatmanCoins);
    if (g_direct) FindDirect();
    if (gfx::Install()) gfx::AddInvokeFilter(&OnInvoke);
    if (gfx::InstallExternal()) gfx::AddExternalFilter(&OnExternal);
    fixes::framelimiter::AddTickListener(&OnTick);
    logger::Info("ShopTest: probe on: wait {:.0f} s, fixed row \"{}\", rolled row \"{}\", talk to merchants {}, popup "
                 "skip {}, buy {}, trace {}, keys {}{}, names {}, open {}, delay {:.0f} s; this session's saves go to a temp folder",
                 g_wait, g_fixedText, g_rolledText, g_talk ? "on" : "off", g_skipOn ? "on" : "off",
                 g_buy ? "on" : "off (open only)", g_trace ? "on" : "off", g_keys ? "on" : "off",
                 g_prompts ? " (prompts too)" : "", g_names ? "on" : "off",
                 g_direct ? "directly (showMerchant)" : g_go ? "travel to Vulgrim, talk" : "talk to a merchant nearby",
                 g_delay);
}

bool OpenShop(std::string& why) {
    if (!g_getPlayer) g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    if (!g_showMerchant) FindDirect();
    void* objs[32];
    const int n = g_showMerchant && g_managerRef && scriptvm::Ready() ? MerchantObjects(objs, 32) : 0;
    for (int i = 0; i < n; ++i) {
        const std::string cls = scriptvm::ClassName(objs[i]);
        if (!Contains(cls, "vulgrim")) continue;
        void* player = Player();
        const int r = player ? CallShowMerchant(objs[i], player) : 1;
        why = r < 0 ? "exception" : r == 1 ? "no dialog manager or player yet" : cls;
        return r == 0 || r == 2;
    }
    why = "no Vulgrim among the merchants (" + std::to_string(n) + ")";
    return false;
}
}  // namespace shoptest
