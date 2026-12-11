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
// [Gear] ControllerNext / ControllerPrev, D-pad right / left by default) takes its buttons before the game sees them in
// gameplay: those buttons are "reserved", no action can be moved onto one, and the action that sits on one (Gear left /
// right by default) is shown as DS2Fix's gear stepping on the screen.
//
// Old keys: before this [Controller] had one key per button (A, B, ..., DPadRight) naming what the game gets for it (a
// raw remap that never left "being designed"). At load, when none of the action keys is in DS2Fix.ini and the old keys
// form a rearrangement of the action buttons, they are converted once (padbindslogic.h ConvertOld) and written as
// action keys; in every case the old keys are then removed.

#include "fixes/padbinds.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <string>

#include "config.h"
#include "fixes/accessinput.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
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

void OnTick() {
    const bool want = g_on.load(std::memory_order_relaxed) && !gamestate::InMenu();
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
    pb::Layout l = want ? Load() : pb::Layout();
    int n = WriteSlots(map, l);
    g_touched = true;
    g_applied.store(want && n >= 0, std::memory_order_relaxed);
    static unsigned logs = 0;
    if (n > 0 && logs++ < 40)
        logger::Info("PadBinds: game pad map {} ({} slots written: {})", want ? "set to the layout" : "back to the game's buttons",
                     n, want ? Describe(l) : std::string("menus / off"));
    if (n < 0 && logs++ < 40) logger::Info("PadBinds: the game's pad map couldn't be written");
}
}  // namespace

bool On() { return g_on.load(std::memory_order_relaxed); }
pb::Layout Current() { return Load(); }

unsigned Reserved() {
    unsigned short mask = gearscroll::PadStepButtons();
    unsigned r = 0;
    for (int b = 0; b < pr::kCount; ++b)
        if (pr::kBits[b] && (mask & pr::kBits[b])) r |= 1u << b;
    return r;
}

bool Assign(int action, int button) {
    if (!On()) return false;
    pb::Layout l = Load();
    int before = action >= 0 && action < pb::kActions ? l.button[action] : -1;
    if (!pb::Assign(l, action, button, Reserved())) return false;
    Store(l);
    Write(l);
    logger::Info("PadBinds: {} on {} (was {}); layout: {}", pb::kInfo[action].label, pr::kLabels[button],
                 before >= 0 ? pr::kLabels[before] : "?", Describe(l));
    return true;
}

void Reset() {
    Store(pb::Layout());
    for (auto& i : pb::kInfo) config::RemoveKey(kSection, i.key);
    logger::Info("PadBinds: controller buttons reset to the game's defaults");
}

bool Changeable(int action) {
    return On() && action >= 0 && action < pb::kActions && !pb::Shadowed(Load(), action, Reserved());
}

int GearStep(int action) {
    if (action < 0 || action >= pb::kActions) return 0;
    const unsigned short mask = pr::kBits[Load().button[action]];
    if (!mask) return 0;
    if (gearscroll::PadNextButton() & mask) return 1;
    return gearscroll::PadStepButtons() & mask ? -1 : 0;
}

int GearButton() { return pb::ButtonNow(Load(), pb::UseGear, g_applied.load(std::memory_order_relaxed)); }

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
    logger::Info("PadBinds: controller bindings {} ({})", On() ? "on" : "off", Describe(l));
}

void Install() {
    for (auto& a : g_layout) a = 0;
    Store(pb::Layout());
    g_padBuild = memory::Resolve(patches::kPadStateBuild);
    g_getPlayer = reinterpret_cast<GetPlayer_t>(memory::Resolve(patches::kGetPlayer));
    framelimiter::AddTickListener(&OnTick);
    logger::Info("PadBinds: installed (pad map build {})", g_padBuild ? "found" : "NOT found");
    Reload();
}
}  // namespace fixes::padbinds
