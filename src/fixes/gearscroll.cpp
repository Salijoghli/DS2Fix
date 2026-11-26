// Mouse wheel (and controller D-pad left/right) switch the active gear during gameplay.
//
// The active gear is the item middle click uses (Deathgrip, Redemption, ...; shown top right on the HUD).
// Scrolling activates the next (scroll down) or previous gear item you own, in inventory order, through the game's
// own getActiveGear / setActiveGear / canSetActiveGear, so the HUD icon follows. On a controller D-pad right/left
// do the same; during gameplay those two buttons are taken from the game (menus still get them). (The game's gear hotkey slots
// are empty on PC, so the owned gear is read from the inventory the same way getGearByHotKey does.)
//
// The gear owner (`this` for those functions) is captured from the game's own getActiveGear calls (the HUD asks
// for the active gear regularly).

#include "fixes/gearscroll.h"

#include <windows.h>
#include <atomic>
#include <xinput.h>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/radialmenu.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::gearscroll {
namespace {
constexpr const wchar_t* kSection = L"Gear";
constexpr int kMaxGear = 16;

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
void* g_refused[kMaxGear] = {};  // item vtables the setter used instead of activating
int g_refusedCount = 0;
std::atomic<void*> g_owner{nullptr};
std::atomic<bool> g_enabled{true};
std::atomic<bool> g_padEnabled{true};
std::atomic<int> g_padSteps{0};  // pending D-pad steps (+ = next)
WORD g_padPrev = 0;               // XInput thread
long g_lastWheel = 0;  // game thread
int g_logged = 0;

Handle* __fastcall GetActiveGearDetour(void* self, Handle* out) {
    g_owner = self;
    return g_getActiveHook.call<Handle*>(self, out);
}

// Owned gear in inventory order: the player's "Gear" container, filtered like the game's own getGearByHotKey
// (gear class, and available), without the hotkey check.
int OwnedGear(void* owner, Handle (&out)[kMaxGear]) {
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
        _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(item) + 8));
        ++n;
    }
    return n;
}

void* CanActivateFn(void* item) { return (*reinterpret_cast<void***>(item))[0x5A8 / 8]; }

void Step(void* owner, int dir) {
    if (!g_canSet(owner)) return;
    if (!g_nameReady) {  // getGearByHotKey initializes the cached "Gear" name on its first call
        Handle unused;
        g_getByHotKey(owner, &unused, 0);
        g_nameReady = true;
    }
    Handle all[kMaxGear];
    int total = OwnedGear(owner, all);
    Handle active;
    g_getActiveHook.call<Handle*>(owner, &active);
    // Only gear that can be held active. Instant-use gear (Soul Splitter) has its own "can activate" virtual and
    // would be used on the spot by the setter, so keep the items that share the active gear's implementation,
    // minus any item type the setter has already refused to make active.
    void* holdable = active.p ? CanActivateFn(active.p) : nullptr;
    void* list[kMaxGear];
    int n = 0, current = -1;
    for (int i = 0; i < total; ++i) {
        void* item = all[i].p;
        void* vt = *reinterpret_cast<void**>(item);
        bool refused = false;
        for (int k = 0; k < g_refusedCount; ++k) refused |= g_refused[k] == vt;
        if (item != active.p && (refused || (holdable && CanActivateFn(item) != holdable))) continue;
        if (item == active.p) current = n;
        list[n++] = item;
    }
    if (n == 0 || (n == 1 && current == 0)) return;
    int next = current < 0 ? (dir > 0 ? 0 : n - 1) : (current + dir + n) % n;
    // The setter takes its handle argument by value: it consumes one reference (the game's own callers add one
    // for it and never release it). Give it a fresh reference to the item.
    Handle arg;
    arg.p = list[next];
    _InterlockedIncrement(reinterpret_cast<volatile long*>(static_cast<char*>(arg.p) + 8));
    g_setActive(owner, &arg, 0);
    arg.p = nullptr;  // consumed
    Handle now;
    g_getActiveHook.call<Handle*>(owner, &now);
    if (now.p != list[next] && g_refusedCount < kMaxGear) {
        g_refused[g_refusedCount++] = *reinterpret_cast<void**>(list[next]);
        logger::Write("GearScroll: the game didn't make that gear active; skipping it from now on");
    } else if (g_logged++ < 5) {
        logger::Info("GearScroll: active gear -> {} of {}", next + 1, n);
    }
}

bool InGameplay() { return !framelimiter::Paused() && !radialmenu::Open() && !input::Blocked(); }

// XInput: D-pad right/left during gameplay = next/previous gear. The buttons are hidden from the game then.
void OnPad(DWORD user, WORD& buttons) {
    if (user != 0 || !g_padEnabled || !g_owner || !InGameplay()) {
        if (user == 0) g_padPrev = buttons;
        return;
    }
    WORD pressed = buttons & ~g_padPrev;
    g_padPrev = buttons;
    if (pressed & XINPUT_GAMEPAD_DPAD_RIGHT) ++g_padSteps;
    if (pressed & XINPUT_GAMEPAD_DPAD_LEFT) --g_padSteps;
    buttons &= static_cast<WORD>(~(XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT));
}

// Game thread, start of every frame.
void OnTick() {
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    void* owner = g_owner;
    int pad = g_padSteps.exchange(0);
    if (!owner || !InGameplay()) {
        g_lastWheel = wheel;
        return;
    }
    for (; pad != 0; pad += pad > 0 ? -1 : 1) Step(owner, pad > 0 ? 1 : -1);
    if (!g_enabled || (dw > -120 && dw < 120)) return;
    g_lastWheel = wheel - dw % 120;
    for (long n = dw / 120; n != 0; n += n > 0 ? -1 : 1) Step(owner, n > 0 ? -1 : 1);  // scroll down = next
}
}  // namespace

void Reload() {
    g_enabled = config::GetBool(kSection, L"ScrollWheel", true);
    g_padEnabled = config::GetBool(kSection, L"ControllerDpad", true);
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
    if (!get || !g_getByHotKey || !g_setActive || !g_canSet || !g_invGet) {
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
    logger::Info("GearScroll: installed (mouse wheel {}, D-pad {})", g_enabled ? "on" : "off", g_padEnabled ? "on" : "off");
}
}  // namespace fixes::gearscroll
