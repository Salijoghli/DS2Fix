// Controller bindings: one controller button per game action ([Controller] Jump, Attack, ...; the Controller tab's
// action rows, menu/modpage.cpp). Decisions in padbindslogic.h (unit tested).
//
// The remap is the game's own: the pad input map (the input owner's +0x60, vtable slot 0x68 = its controller state
// build, patches::kPadStateBuild) holds one XInput device button id per action (padbindslogic.h kInfo slots). Every
// game tick DS2Fix makes those slots hold the player's layout while remapping is on and the game is outside its menus
// (gameplay, cutscenes, dialogue: !gamestate::InMenu), and the game's defaults in the menus: the pad map's other query
// (vtable +0x138) reads the same slots by a navigation code, so the menus keep A to confirm and B to go back whatever
// the layout. Nothing is written while remapping is off and the slots were never changed. The raw pad is not touched:
// DS2Fix's own pad readers that stand for a game action follow it through GearButton (the Soul Splitter gear button).
//
// Start and Back are never given to an action (the pause menu, the map). DS2Fix's gear stepping (gearscroll,
// [Gear] ControllerNext / ControllerPrev; none by default, chosen with the tab's "Gear buttons" row:
// SetGear, "D-pad": on D-pad right / left, the game's potions) takes its buttons before the game sees them in
// gameplay: the action that sits on one (the potions at first) is shown as DS2Fix's gear stepping on the
// screen ("DS2Fix: next gear"), and choosing that row moves the gear stepping and its hidden action together
// (padbindslogic.h Assign: the action on the new button gets the old one). Those two rows can be changed with
// remapping off too (gear stepping is DS2Fix's own): then the game's map gets the game's buttons with only the gear
// moves (padbindslogic.h GearOnly), so the action that had the new gear button moves to D-pad right / left.
//
// The default choice of that row ([Gear] ControllerHold) keeps the potions on their buttons: while the Wrath button (LB)
// is held they step gear (gearscroll OnPadCombo, gearcombologic.h), by action, so it follows the layout too.
//
// The game's prompts name a button by a fixed icon per action, whatever the map says. Two hooks put in the icon of the
// button the action is on: kButtonTextIcon for icons in texts ("Switch Forms", the Move List), everywhere: these tokens
// stand for gameplay actions (on a keyboard the game shows the action's key), a menu's own buttons are pictures; and
// kButtonPicture for the HUD's pictures ("B" over Talk). The HUD asks for both when it loads: at a level load and each time a
// menu closes, so a change in Mod Settings shows once back in the game.
//
// Old keys: before this [Controller] had one key per button (A, B, ..., DPadRight) naming what the game gets for it (a
// raw remap that never left "being designed"). At load, when none of the action keys is in DS2Fix.ini and the old keys
// form a rearrangement of the action buttons, they are converted once (padbindslogic.h ConvertOld) and written as
// action keys; in every case the old keys are then removed.

#include "fixes/padbinds.h"

#include <windows.h>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

#include "config.h"
#include "fixes/accessinput.h"
#include "fixes/cutsceneskip.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/itemhelp.h"
#include "fixes/keybinds.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "testinput.h"

namespace fixes::padbinds {
namespace {
namespace pb = ::padbinds;
namespace pr = ::accessinput::padremap;
constexpr const wchar_t* kSection = L"Controller";
constexpr int kOwnerPadMap = 0x60;  // the input owner's pad input map
constexpr int kBuildSlot = 0x68;    // input map vtable: build the controller state

std::atomic<bool> g_on{false};
constexpr const wchar_t* kGearSection = L"Gear";
std::atomic<int> g_layout[pb::kActions];  // the layout as set
std::atomic<bool> g_applied{false};       // the game's map holds the layout now
bool g_touched = false;                   // game thread: DS2Fix wrote the map at least once
uintptr_t g_padBuild = 0;
using GetPlayer_t = void*(__fastcall*)(void*);
GetPlayer_t g_getPlayer = nullptr;

pb::Layout Load() {
    pb::Layout l;
    for (int a = 0; a < pb::kActions; ++a) l.button[a] = g_layout[a].load(std::memory_order_relaxed);
    return l;
}

void Store(const pb::Layout& l) {
    for (int a = 0; a < pb::kActions; ++a) g_layout[a].store(l.button[a], std::memory_order_relaxed);
}

void Write(const pb::Layout& l) {
    for (int a = 0; a < pb::kActions; ++a) config::SetString(kSection, pb::kInfo[a].key, pr::kNames[l.button[a]]);
}

std::string Describe(const pb::Layout& l) {
    std::string s;
    for (int a = 0; a < pb::kActions; ++a)
        if (l.button[a] != pb::kInfo[a].def) s += std::string(s.empty() ? "" : ", ") + pb::kInfo[a].label + " " + pr::kLabels[l.button[a]];
    return s.empty() ? std::string("defaults") : s;
}

// The old per-button keys: converted when sensible, removed in every case.
void ConvertOldKeys() {
    int target[pr::kCount];
    bool present = false;
    for (int b = 0; b < pr::kCount; ++b) {
        std::wstring v = config::GetString(kSection, pr::kNames[b]);
        present |= !v.empty();
        target[b] = pr::Parse(v.c_str());
    }
    if (!present) return;
    bool haveNew = false;
    for (auto& i : pb::kInfo) haveNew |= !config::GetString(kSection, i.key).empty();
    pb::Layout l;
    if (!haveNew && pb::ConvertOld(target, l)) {
        Write(l);
        logger::Info("PadBinds: the old per-button [Controller] keys were converted: {}", Describe(l));
    } else {
        logger::Info("PadBinds: the old per-button [Controller] keys were removed ({})",
                     haveNew ? "action keys already set" : "nothing to convert, or not a swap of buttons");
    }
    for (int b = 0; b < pr::kCount; ++b) config::RemoveKey(kSection, pr::kNames[b]);
}

void* PadMap() {
    __try {
        void* owner = keybinds::InputOwner();
        if (!owner || !g_padBuild) return nullptr;
        void* map = *reinterpret_cast<void**>(static_cast<char*>(owner) + kOwnerPadMap);
        if (!map) return nullptr;
        auto vt = *reinterpret_cast<uintptr_t**>(map);
        return vt && vt[kBuildSlot / 8] == g_padBuild ? map : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}

// Makes the map's slots hold `l`; returns how many changed (-1 if not writable).
int WriteSlots(void* map, const pb::Layout& l) {
    int changed = 0;
    __try {
        for (int a = 0; a < pb::kActions; ++a) {
            auto* slot = reinterpret_cast<volatile int*>(static_cast<char*>(map) + pb::kInfo[a].slot);
            int id = pb::kGameId[l.button[a]];
            if (*slot != id) {
                *slot = id;
                ++changed;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return changed;
}

// Test sessions: the player's jump / attack / interact "down" bytes (controller state +0xA00: +0x82, +0x89, +0x84)
// as they change, so a test can see which action a pad button triggers.
bool ReadActions(uint8_t* out) {
    __try {
        void* p = g_getPlayer ? g_getPlayer(nullptr) : nullptr;
        if (!p) return false;
        constexpr int kOff[3] = {0xA82, 0xA89, 0xA84};
        for (int i = 0; i < 3; ++i) out[i] = *(static_cast<uint8_t*>(p) + kOff[i]);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void LogActions() {
    static uint8_t last[3] = {};
    static unsigned logged = 0;
    constexpr const char* kName[3] = {"jump", "attack", "interact"};
    uint8_t now[3];
    if (logged > 200 || !ReadActions(now)) return;
    for (int i = 0; i < 3; ++i)
        if (now[i] != last[i]) {
            last[i] = now[i];
            ++logged;
            logger::Info("PadBinds: (test) {} {}", kName[i], now[i] ? "down" : "up");
        }
}

// The gear stepping buttons as gearscroll has them (its XInput bits back to pr::Button).
int ButtonOfBit(unsigned short bit) {
    if (!bit) return pb::kNoButton;
    for (int b = 0; b < pr::kCount; ++b)
        if (pr::kBits[b] == bit) return b;
    return pb::kNoButton;
}
pb::Gear GearNow() { return {ButtonOfBit(gearscroll::PadNextButton()), ButtonOfBit(gearscroll::PadPrevButton())}; }

void WriteGear(const pb::Gear& g) {
    auto name = [](int b) { return b >= 0 ? pr::kNames[b] : L"None"; };
    config::SetString(kGearSection, L"ControllerNext", name(g.next));
    config::SetString(kGearSection, L"ControllerPrev", name(g.prev));
    gearscroll::Reload();
}

void OnTick() {
    // Remapping off: the game's buttons, unless the gear stepping was moved (its hidden actions move with it).
    const pb::Layout cur = Current();
    const bool want = (g_on.load(std::memory_order_relaxed) || !cur.IsDefault()) && !gamestate::InMenu();
    if (testinput::Active() && gamestate::InGameplay()) LogActions();
    if (!want && !g_touched) return;
    void* map = PadMap();
    static int found = -1;
    if ((map != nullptr) != (found == 1)) {
        found = map ? 1 : 0;
        logger::Info("PadBinds: the game's pad map {}", map ? "found" : "not found (no controller layout yet)");
    }
    if (!map) {
        g_applied.store(false, std::memory_order_relaxed);
        return;
    }
    pb::Layout l = want ? cur : pb::Layout();
    int n = WriteSlots(map, l);
    g_touched = true;
    g_applied.store(want && n >= 0, std::memory_order_relaxed);
    static unsigned logs = 0;
    if (n > 0 && logs++ < 40)
        logger::Info("PadBinds: game pad map {} ({} slots written: {})", want ? "set to the layout" : "back to the game's buttons",
                     n, want ? Describe(l) : std::string("menus / off"));
    if (n < 0 && logs++ < 40) logger::Info("PadBinds: the game's pad map couldn't be written");
}

// ---- the game's button prompts (see the top)
constexpr int kItemAction = 0x20;  // both replacement items: the GameplayAction's Name (0 = none)
using NameCtor_t = void*(__fastcall*)(void* out, const char* text, bool add);
SafetyHookMid g_textHook, g_pictureHook;
uint64_t g_pictureNames[pr::kCount] = {};  // the pictures' Names; made at first use, kept
bool g_pictureNamesMade = false;
std::atomic<unsigned> g_iconLogs{0};

void OnTextIcon(safetyhook::Context& ctx) {
    if (!ctx.rbx || !*reinterpret_cast<const uint64_t*>(ctx.rdi + kItemAction)) return;
    const char* icon = reinterpret_cast<const char*>(ctx.rbx);
    const int d = pb::IconButton(icon, std::strlen(icon));
    const int b = pb::ShownFor(Current(), d);
    if (b == d) return;
    ctx.rbx = reinterpret_cast<uintptr_t>(pr::kIcons[b]);
    if (g_iconLogs.fetch_add(1) < 20) logger::Info("PadBinds: prompt shows {} instead of {}", pr::kLabels[b], pr::kLabels[d]);
}

void OnPicture(safetyhook::Context& ctx) {
    if (Current().IsDefault()) return;
    char file[128] = "";
    if (!cutsceneskip::ImageFileOnStack(ctx.rsp, file, sizeof file)) return;
    static thread_local pb::HudPictures hud;
    if (!hud.Follows(file, *reinterpret_cast<const uint64_t*>(ctx.rdi + kItemAction) != 0)) return;  // a menu's button
    static const auto ctor = reinterpret_cast<NameCtor_t>(memory::Resolve(patches::kNameCtor));
    if (!ctor) return;
    const int d = pb::ImageButton(itemhelp::NameString(reinterpret_cast<const void*>(ctx.r8)));
    const int b = pb::ShownFor(Current(), d);
    if (b == d) return;
    if (!g_pictureNamesMade) {
        for (int i = 0; i < pr::kCount; ++i) ctor(&g_pictureNames[i], pb::kImageNames[i], true);
        g_pictureNamesMade = true;
    }
    ctx.r8 = reinterpret_cast<uintptr_t>(&g_pictureNames[b]);
    if (g_iconLogs.fetch_add(1) < 20) logger::Info("PadBinds: {} shows {} instead of {}", file, pr::kLabels[b], pr::kLabels[d]);
}
}  // namespace

bool On() { return g_on.load(std::memory_order_relaxed); }
pb::Layout Current() { return pb::Shown(Load(), On(), GearNow()); }
pb::Gear GearButtons() { return GearNow(); }

bool Assign(int action, int button) {
    const bool on = On();
    const pb::Gear g = GearNow();
    const pb::Layout shown = pb::Shown(Load(), on, g);
    if (!pb::Changeable(shown, g, on, action)) return false;
    const int before = shown.button[action], step = pb::StepOf(shown, g, action);
    pb::Layout l = shown, stored = Load();
    pb::Gear ng = g;
    if (!pb::Assign(l, ng, action, button)) return false;
    if (on) stored = l;
    else pb::FollowInStored(stored, g, shown, action, button);  // the same move in the player's own layout
    Store(stored);
    Write(stored);
    if (!(ng == g)) WriteGear(ng);
    logger::Info("PadBinds: {} on {} (was {}){}; layout: {}{}", step ? (step > 0 ? "DS2Fix next gear" : "DS2Fix previous gear")
                 : pb::kInfo[action].label, pr::kLabels[button], before >= 0 ? pr::kLabels[before] : "?",
                 on ? "" : " (remapping off: gear stepping only)", Describe(Current()),
                 ng == g ? std::string() : std::string("; gear next ") + (ng.next >= 0 ? pr::kLabels[ng.next] : "none") +
                     ", previous " + (ng.prev >= 0 ? pr::kLabels[ng.prev] : "none"));
    return true;
}

void Reset() {
    Store(pb::Layout());
    for (auto& i : pb::kInfo) config::RemoveKey(kSection, i.key);
    config::SetBool(kGearSection, L"ControllerHold", true);
    WriteGear(pb::Gear());
    logger::Info("PadBinds: controller buttons and gear stepping (Wrath held) reset to the defaults");
}

pb::GearMode GearModeNow() { return pb::ModeOf(GearNow(), gearscroll::PadHold()); }

void SetGear(pb::GearMode mode) {
    const pb::Gear g = GearNow();
    if (mode == GearModeNow()) return;
    const bool want = mode == pb::GearMode::Buttons;
    config::SetBool(kGearSection, L"ControllerHold", mode == pb::GearMode::Hold);
    if (want == g.On()) {  // off <-> hold: no button moves
        gearscroll::Reload();
        logger::Info("PadBinds: gear buttons {}", pb::kGearModeNames[static_cast<int>(mode)]);
        return;
    }
    pb::Layout stored = Load();
    const pb::Layout before = stored;
    const pb::Gear ng = want ? pb::TurnGearOn(stored, On()) : pb::TurnGearOff(stored, g, On());
    if (!(stored == before)) {
        Store(stored);
        Write(stored);
    }
    WriteGear(ng);
    logger::Info("PadBinds: gear buttons {}: next {}, previous {}; layout: {}", pb::kGearModeNames[static_cast<int>(mode)],
                 ng.next >= 0 ? pr::kLabels[ng.next] : "none", ng.prev >= 0 ? pr::kLabels[ng.prev] : "none",
                 Describe(Current()));
}

namespace {
bool StateByte(int offset) {  // a "down" byte of the player's controller state (+0xA00)
    __try {
        void* p = g_getPlayer ? g_getPlayer(nullptr) : nullptr;
        return p && *(static_cast<uint8_t*>(p) + 0xA00 + offset) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
}  // namespace
bool PotionDown(bool health) { return StateByte(health ? 0xA3 : 0xA7); }
bool WrathDown() { return StateByte(0x9B); }

bool Changeable(int action) {
    const pb::Gear g = GearNow();
    return pb::Changeable(Current(), g, On(), action);
}

int GearStep(int action) { return pb::StepOf(Current(), GearNow(), action); }

int ButtonOf(int action) { return pb::ButtonNow(Current(), action, g_applied.load(std::memory_order_relaxed)); }
int GearButton() { return ButtonOf(pb::UseGear); }

int SlotNow(int action) {
    void* map = PadMap();
    if (!map || action < 0 || action >= pb::kActions) return -1;
    __try {
        return *reinterpret_cast<int*>(static_cast<char*>(map) + pb::kInfo[action].slot);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void Reload() {
    g_on = accessinput::RemapAvailable() && config::GetBool(kSection, L"Remap", false);
    ConvertOldKeys();
    bool bad = false;
    pb::Layout l = pb::Load([](const wchar_t* key) {
        static std::wstring v;
        v = config::GetString(kSection, key);
        return v.c_str();
    }, &bad);
    if (bad) logger::Info("PadBinds: [Controller] puts two actions on one button (or on Start / Back): the defaults are used");
    Store(l);
    logger::Info("PadBinds: controller bindings {} ({}); in use: {}", On() ? "on" : "off", Describe(l), Describe(Current()));
}

void Install() {
    for (auto& a : g_layout) a = 0;
    Store(pb::Layout());
    g_padBuild = memory::Resolve(patches::kPadStateBuild);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    framelimiter::AddTickListener(&OnTick);
    if (uintptr_t at = memory::Resolve(patches::kButtonTextIcon))
        g_textHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnTextIcon);
    if (uintptr_t at = memory::Resolve(patches::kButtonPicture))
        g_pictureHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnPicture);
    logger::Info("PadBinds: installed (pad map build {}, prompt icons {}, HUD pictures {})", g_padBuild ? "found" : "NOT found",
                 g_textHook ? "hooked" : "NOT hooked", g_pictureHook ? "hooked" : "NOT hooked");
    Reload();
}
}  // namespace fixes::padbinds
