// Radial menu (Tab: skills and items wheel) mouse and close key.
//
// The wheel is the RadialSelection Flash movie. The game drives it with `_root.UpdateGamePad(x, y)`, which picks
// the item in that direction (UpdateRadialIndicator). For the mouse the game doesn't pass the mouse position:
// every mouse event adds a fixed +-40 per axis to its own vector, whatever the real movement, so the selection
// jumps between items. While the mouse is in use we replace those calls with our own every frame: a virtual
// cursor from the real mouse movement (clamped to a circle), and the item is picked by its angle, like
// Witcher 3's wheel. Gamepad input still goes through the game's calls.
//
// The wheel only closes with Escape (the movie's BACK input). While it's open, a new Tab press is turned into
// Escape. The release of the Tab press that opened it is left alone, or the wheel would close at once.
//
// Open = the game called OnInit on the wheel movie and the game has been paused since (it pauses while the
// wheel is up; closing unpauses).

#include "fixes/radialmenu.h"

#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstring>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::radialmenu {
namespace {
struct GfxValue {  // Scaleform GFx::Value (32 bytes)
    void* objif = nullptr;
    uint32_t type = 0;  // 5 = number
    uint32_t pad = 0;
    double n = 0;
    uintptr_t aux = 0;
};
using Invoke_t = bool(__fastcall*)(void*, const char*, GfxValue*, const GfxValue*, unsigned);

constexpr double kRadius = 200;    // mouse counts: the cursor is clamped to this circle
constexpr double kDeadzone = 35;   // below this the selection doesn't change
constexpr int64_t kMouseHoldMs = 400;  // the mouse "owns" the wheel this long after it last moved

SafetyHookInline g_invokeHook;
std::atomic<void*> g_root{nullptr};  // the wheel's movie root
std::atomic<bool> g_initSeen{false};
bool g_wasOpen = false;                 // game thread
double g_cx = 0, g_cy = 0;              // virtual cursor, game thread
long g_lastX = 0, g_lastY = 0;          // mouse totals at the last frame, game thread
std::atomic<int64_t> g_mouseAt{0};      // GetTickCount64 of the last mouse movement while open
bool g_selfCall = false;                // game thread: our own Invoke
bool g_tabRemap = false;                // window thread

bool Open() { return g_initSeen && framelimiter::Paused(); }

bool __fastcall InvokeDetour(void* root, const char* path, GfxValue* result, const GfxValue* args, unsigned n) {
    if (path && !g_selfCall) {
        if (std::strcmp(path, "_root.UpdateRadialSelectionOptions") == 0) g_root = root;
        if (root == g_root) {
            if (std::strcmp(path, "OnInit") == 0) {
                g_initSeen = true;
            } else if (std::strcmp(path, "UpdateGamePad") == 0 &&
                       GetTickCount64() - g_mouseAt < static_cast<uint64_t>(kMouseHoldMs)) {
                return true;  // the mouse is driving the wheel; drop the game's quantized mouse vector
            }
        }
    }
    return g_invokeHook.call<bool>(root, path, result, args, n);
}

void SendDirection(void* root, double x, double y) {
    GfxValue args[2];
    args[0].type = args[1].type = 5;
    args[0].n = x;
    args[1].n = y;
    GfxValue result;
    g_selfCall = true;
    g_invokeHook.call<bool>(root, "UpdateGamePad", &result, args, 2u);
    g_selfCall = false;
}

// Game thread, start of every frame.
void OnTick() {
    long tx, ty;
    input::MouseTotal(tx, ty);
    long dx = tx - g_lastX, dy = ty - g_lastY;
    g_lastX = tx;
    g_lastY = ty;

    bool open = Open();
    if (!open) {
        if (g_wasOpen) g_initSeen = false;  // closed: wait for the next OnInit
        g_wasOpen = false;
        return;
    }
    if (!g_wasOpen) {
        g_wasOpen = true;
        g_cx = g_cy = 0;
        return;  // ignore movement from before it opened
    }
    void* root = g_root;
    if (!root || (dx == 0 && dy == 0)) return;
    g_mouseAt = GetTickCount64();
    g_cx += dx;
    g_cy += dy;
    double len = std::sqrt(g_cx * g_cx + g_cy * g_cy);
    if (len > kRadius) {
        g_cx *= kRadius / len;
        g_cy *= kRadius / len;
        len = kRadius;
    }
    if (len < kDeadzone) return;
    SendDirection(root, g_cx / len, g_cy / len);  // unit vector: the movie needs length >= 0.9 to select
}

// Game window thread, every raw keyboard event.
void OnKey(RAWKEYBOARD& k) {
    if (k.VKey != VK_TAB) return;
    bool up = (k.Flags & RI_KEY_BREAK) != 0;
    if (!up && Open()) g_tabRemap = true;
    if (!g_tabRemap) return;
    k.VKey = VK_ESCAPE;
    k.MakeCode = 0x01;
    if (up) g_tabRemap = false;
}
}  // namespace

void Install() {
    uintptr_t at = memory::Resolve(patches::kGfxInvoke);
    if (!at) {
        logger::Write("RadialMenu: NOT applied");
        return;
    }
    g_invokeHook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&InvokeDetour));
    if (!g_invokeHook) {
        logger::Info("RadialMenu: failed to hook {:#x}", at);
        return;
    }
    framelimiter::SetTickListener(OnTick);
    input::SetKeyFilter(OnKey);
    logger::Write("RadialMenu: installed (free mouse, Tab closes)");
}
}  // namespace fixes::radialmenu
