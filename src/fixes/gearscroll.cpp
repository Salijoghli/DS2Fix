// Switch the active gear with the mouse wheel or controller buttons during gameplay.
//
// The active gear is the item middle click uses (Redemption, Deathgrip, Voidwalker, ...; shown top right on the
// HUD). Scrolling (or the configured controller buttons) steps through every gear item you own, in inventory
// order, in a loop. Holdable gear is made active through the game's own setter, so the HUD icon follows.
//
// Instant-use gear (Soul Splitter) can't be held: the game's setter uses it on the spot. When the loop reaches it,
// DS2Fix selects it itself: the real active gear stays as it was, the top-right icon shows the instant item
// (HudActiveGear's setGearIcon), and middle click triggers it through the setter instead of using the real gear.
// Moving on restores the real gear (re-activated so the HUD redraws its icon). While split, the game controls a
// different gear owner (each split body has its own copy of the gear); the selection follows the body you control.
//
// The game's gear hotkey slots are empty on PC, so the owned gear is read from the inventory the same way the
// game's getGearByHotKey does. The gear owner (`this`) is captured from the game's own getActiveGear calls.

#include "fixes/gearscroll.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <string>
#include <xinput.h>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "fixes/radialmenu.h"
#include "fixes/worldmap.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::gearscroll {
namespace {
constexpr const wchar_t* kSection = L"Gear";
constexpr int kMaxGear = 16;
constexpr const char* kInstantIcon = "ui_icons_small/ui_hudicon_splitter";  // the only instant-use gear

struct Handle {  // the game's intrusive ref-counted pointer (refcount at +8)
    void* p = nullptr;
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { Release(); }
    void Release() {
        if (!p) return;
        auto* rc = reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8);
        if (_InterlockedDecrement(rc) == 0) {
            *rc = static_cast<long>(0xdeaddead);
            (*reinterpret_cast<void (***)(void*, int)>(p))[0](p, 1);
        }
        p = nullptr;
    }
};
void AddRef(void* p) { _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(p) + 8)); }

using GetGearByHotKey_t = Handle*(__fastcall*)(void*, Handle*, int);
using SetActiveGear_t = bool(__fastcall*)(void*, Handle*, int);
using CanSetActiveGear_t = bool(__fastcall*)(void*);
using InventoryGet_t = Handle*(__fastcall*)(void*, Handle*);
using ContainerGet_t = Handle*(__fastcall*)(void*, Handle*, void*);

SafetyHookInline g_getActiveHook;
GetGearByHotKey_t g_getByHotKey = nullptr;
SetActiveGear_t g_setActive = nullptr;
CanSetActiveGear_t g_canSet = nullptr;
InventoryGet_t g_invGet = nullptr;
ContainerGet_t g_containerGet = nullptr;
void** g_gearClass = nullptr;  // global holding the gear item class
void* g_gearName = nullptr;    // cached Name("Gear") used by getGearByHotKey
bool g_nameReady = false;

std::atomic<void*> g_owner{nullptr};
std::atomic<bool> g_wheelOn{true};
std::atomic<WORD> g_padNext{XINPUT_GAMEPAD_DPAD_RIGHT}, g_padPrev{XINPUT_GAMEPAD_DPAD_LEFT};
std::atomic<int> g_padSteps{0};  // pending controller steps (+ = next)
WORD g_padLast = 0;              // XInput thread
long g_lastWheel = 0;            // game thread
int g_logged = 0;

// DS2Fix-selected instant gear (Soul Splitter): the item, and the real active gear underneath it.
std::atomic<void*> g_virtual{nullptr};
void* g_virtualOver = nullptr;    // game thread
std::atomic<void*> g_virtualOwner{nullptr};  // the gear owner it belongs to (Soul Splitter's split bodies are others)
void* g_lastOwner = nullptr;      // game thread: owner seen last tick
uint64_t g_iconUntil = 0;         // game thread: keep re-applying the icon until then (the HUD redraws late)
std::atomic<int> g_useQueued{0};  // middle clicks to turn into "use the instant gear"

struct PadButton {
    const wchar_t* name;
    WORD bit;
};
constexpr PadButton kPadButtons[] = {
    {L"None", 0},
    {L"DPadUp", XINPUT_GAMEPAD_DPAD_UP},
    {L"DPadDown", XINPUT_GAMEPAD_DPAD_DOWN},
    {L"DPadLeft", XINPUT_GAMEPAD_DPAD_LEFT},
    {L"DPadRight", XINPUT_GAMEPAD_DPAD_RIGHT},
    {L"LB", XINPUT_GAMEPAD_LEFT_SHOULDER},
    {L"RB", XINPUT_GAMEPAD_RIGHT_SHOULDER},
    {L"LeftStick", XINPUT_GAMEPAD_LEFT_THUMB},
    {L"RightStick", XINPUT_GAMEPAD_RIGHT_THUMB},
    {L"Back", XINPUT_GAMEPAD_BACK},
    {L"A", XINPUT_GAMEPAD_A},
    {L"B", XINPUT_GAMEPAD_B},
    {L"X", XINPUT_GAMEPAD_X},
    {L"Y", XINPUT_GAMEPAD_Y},
};

WORD ReadPadButton(const wchar_t* key, const wchar_t* def) {
    std::wstring v = config::GetString(kSection, key);
    if (v.empty()) v = def;
    for (auto& b : kPadButtons)
        if (_wcsicmp(v.c_str(), b.name) == 0) return b.bit;
    logger::Write("Config: [Gear] controller button name not valid, using the default");
    for (auto& b : kPadButtons)
        if (_wcsicmp(def, b.name) == 0) return b.bit;
    return 0;
}

Handle* __fastcall GetActiveGearDetour(void* self, Handle* out) {
    g_owner = self;
    return g_getActiveHook.call<Handle*>(self, out);
}

bool InGameplay() { return !framelimiter::Paused() && !radialmenu::Open() && !worldmap::IsOpen() && !input::Blocked(); }

void* CanActivateFn(void* item) { return (*reinterpret_cast<void***>(item))[0x5A8 / 8]; }

// Owned gear in inventory order: the player's "Gear" container, filtered like the game's own getGearByHotKey
// (gear class, and available), without the hotkey check.
int OwnedGear(void* owner, Handle (&out)[kMaxGear]) {
    if (!g_nameReady) {  // getGearByHotKey initializes the cached "Gear" name on its first call
        Handle unused;
        g_getByHotKey(owner, &unused, 0);
        g_nameReady = true;
    }
    Handle inv, gear;
    g_invGet(owner, &inv);
    if (!inv.p) return 0;
    g_containerGet(inv.p, &gear, g_gearName);
    if (!gear.p) return 0;
    auto* base = static_cast<char*>(gear.p);
    int count = *reinterpret_cast<int32_t*>(base + 0x38);
    void** items = count > 0 ? *reinterpret_cast<void***>(base + 0x30) : nullptr;
    int n = 0;
    for (int i = 0; i < count && n < kMaxGear; ++i) {
        void* item = items[i];
        if (!item) continue;
        auto vt = *reinterpret_cast<void***>(item);
        void* cls = reinterpret_cast<void*(__fastcall*)(void*)>(vt[1])(item);
        auto isA = reinterpret_cast<bool(__fastcall*)(void*, void*)>((*reinterpret_cast<void***>(cls))[4]);
        if (!isA(cls, *g_gearClass)) continue;
        if (!reinterpret_cast<bool(__fastcall*)(void*)>(vt[0x5B0 / 8])(item)) continue;
        out[n].p = item;
        AddRef(item);
        ++n;
    }
    return n;
}

// The setter takes its handle argument by value: it consumes one reference (the game's own callers add one for
// it and never release it).
void CallSetter(void* owner, void* item) {
    Handle arg;
    arg.p = item;
    AddRef(item);
    g_setActive(owner, &arg, 0);
    arg.p = nullptr;  // consumed
}

// setGearIcon(iconName, rarity, init) on the top-right gear display: rarity undefined keeps the frame, init false
// plays the same flash as a real gear change.
void ShowIcon(const char* icon, bool flash = true) {
    void* root = hud::ActiveGearRoot();
    gfx::Value args[3] = {gfx::Value::String(icon), gfx::Value(), gfx::Value::Bool(!flash)};
    if (root) gfx::Invoke(root, "_root.setGearIcon", args, 3);
}

void Step(void* owner, int dir) {
    if (!g_canSet(owner)) return;
    Handle gear[kMaxGear];
    int n = OwnedGear(owner, gear);
    Handle active;
    g_getActiveHook.call<Handle*>(owner, &active);
    if (n == 0) return;
    void* holdable = active.p ? CanActivateFn(active.p) : nullptr;
    bool mine = g_virtual && g_virtualOwner == owner;
    void* selected = mine ? g_virtual.load() : active.p;
    int current = -1;
    for (int i = 0; i < n; ++i)
        if (gear[i].p == selected) current = i;
    int next = current < 0 ? (dir > 0 ? 0 : n - 1) : (current + dir + n) % n;
    if (next == current) return;
    void* item = gear[next].p;
    bool instant = holdable && CanActivateFn(item) != holdable;
    if (instant) {
        g_virtual = item;
        g_virtualOver = active.p;
        g_virtualOwner = owner;
        ShowIcon(kInstantIcon);
    } else {
        if (mine) g_virtual = nullptr;
        CallSetter(owner, item);  // also redraws the HUD icon when coming back to the same gear
    }
    if (g_logged++ < 8)
        logger::Info("GearScroll: gear {} of {}{}", next + 1, n, instant ? " (instant-use, middle click uses it)" : "");
}

// The controlled body changed (Soul Splitter's split bodies are separate gear owners, each with its own copy of
// the gear): carry the instant-gear selection over, so middle click still uses it (and rejoins the split).
void FollowOwner(void* owner) {
    g_virtual = nullptr;
    Handle gear[kMaxGear];
    int n = OwnedGear(owner, gear);
    Handle active;
    g_getActiveHook.call<Handle*>(owner, &active);
    if (!active.p) return;
    void* holdable = CanActivateFn(active.p);
    for (int i = 0; i < n; ++i)
        if (CanActivateFn(gear[i].p) != holdable) {
            g_virtualOver = active.p;
            g_virtualOwner = owner;
            g_virtual = gear[i].p;
            ShowIcon(kInstantIcon);
            g_iconUntil = GetTickCount64() + 2000;
            logger::Write("GearScroll: Soul Splitter stays selected on the body you control");
            return;
        }
}

// Game thread, start of every frame.
void OnTick() {
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    void* owner = g_owner;
    int pad = g_padSteps.exchange(0);
    int use = g_useQueued.exchange(0);
    if (!owner || !InGameplay()) {
        g_lastWheel = wheel;
        return;
    }
    if (owner != g_lastOwner) {
        g_lastOwner = owner;
        if (g_virtual && owner != g_virtualOwner) FollowOwner(owner);
    }
    if (void* v = g_virtual; v && owner == g_virtualOwner) {
        if (g_iconUntil && GetTickCount64() < g_iconUntil) ShowIcon(kInstantIcon, false);
        else g_iconUntil = 0;
        Handle active;
        g_getActiveHook.call<Handle*>(owner, &active);
        if (active.p != g_virtualOver) {
            g_virtual = nullptr;  // the gear was changed some other way (the wheel); drop our selection
        } else if (use > 0 && g_canSet(owner)) {
            CallSetter(owner, v);  // instant gear: the setter uses it
        }
    }
    for (; pad != 0; pad += pad > 0 ? -1 : 1) Step(owner, pad > 0 ? 1 : -1);
    if (!g_wheelOn || (dw > -120 && dw < 120)) return;
    g_lastWheel = wheel - dw % 120;
    for (long k = dw / 120; k != 0; k += k > 0 ? -1 : 1) Step(owner, k > 0 ? -1 : 1);  // scroll down = next
}

// XInput thread: the configured next/previous buttons during gameplay. They're hidden from the game then.
void OnPad(DWORD user, WORD& buttons) {
    if (user != 0) return;
    WORD next = g_padNext, prev = g_padPrev, mask = next | prev;
    WORD pressed = buttons & ~g_padLast;
    g_padLast = buttons;
    if (!mask || !g_owner || !InGameplay()) return;
    if (pressed & next) ++g_padSteps;
    if (pressed & prev) --g_padSteps;
    buttons &= static_cast<WORD>(~mask);
}

// Window thread: while instant gear is selected, middle click uses it instead of the real gear.
void OnMouse(RAWMOUSE& m) {
    if (!g_virtual || g_owner != g_virtualOwner || !InGameplay()) return;
    if (m.usButtonFlags & RI_MOUSE_MIDDLE_BUTTON_DOWN) ++g_useQueued;
    m.usButtonFlags &= static_cast<USHORT>(~(RI_MOUSE_MIDDLE_BUTTON_DOWN | RI_MOUSE_MIDDLE_BUTTON_UP));
}
}  // namespace

void Reload() {
    g_wheelOn = config::GetBool(kSection, L"ScrollWheel", true);
    g_padNext = ReadPadButton(L"ControllerNext", L"DPadRight");
    g_padPrev = ReadPadButton(L"ControllerPrev", L"DPadLeft");
}

void Install() {
    Reload();
    uintptr_t get = memory::Resolve(patches::kGetActiveGear);
    g_getByHotKey = reinterpret_cast<GetGearByHotKey_t>(memory::Resolve(patches::kGetGearByHotKey));
    g_setActive = reinterpret_cast<SetActiveGear_t>(memory::Resolve(patches::kSetActiveGear));
    g_canSet = reinterpret_cast<CanSetActiveGear_t>(memory::Resolve(patches::kCanSetActiveGear));
    uintptr_t lookup = memory::Resolve(patches::kGearLookup), find = memory::Resolve(patches::kGearFind);
    if (lookup && find && g_getByHotKey) {
        g_invGet = reinterpret_cast<InventoryGet_t>(memory::RelTarget(lookup + 0x39, 1, 5));
        g_containerGet = reinterpret_cast<ContainerGet_t>(memory::RelTarget(lookup + 0x8B, 1, 5));
        g_gearClass = reinterpret_cast<void**>(memory::RelTarget(find + 0x53, 3, 7));
        g_gearName = reinterpret_cast<void*>(memory::RelTarget(reinterpret_cast<uintptr_t>(g_getByHotKey) + 0x62, 3, 7));
    }
    if (!get || !g_getByHotKey || !g_setActive || !g_canSet || !g_invGet || !gfx::Install()) {
        logger::Write("GearScroll: NOT applied");
        return;
    }
    g_getActiveHook = safetyhook::create_inline(reinterpret_cast<void*>(get), reinterpret_cast<void*>(&GetActiveGearDetour));
    if (!g_getActiveHook) {
        logger::Info("GearScroll: failed to hook {:#x}", get);
        return;
    }
    framelimiter::AddTickListener(OnTick);
    input::SetPadFilter(OnPad);
    input::SetMouseFilter(OnMouse);
    logger::Info("GearScroll: installed (mouse wheel {})", g_wheelOn ? "on" : "off");
}
}  // namespace fixes::gearscroll
