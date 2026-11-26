// Mouse wheel scrolling in the game's menus.
//
// The menus are Scaleform (GFx 4, AS2) movies built with CLIK, whose lists and scroll bars already scroll on the
// mouse wheel: each one is a Mouse listener with an onMouseWheel(delta) handler that scrolls when the pointer is
// over it. The game just never passes the wheel to its movies, so the scroll bars have to be dragged.
//
// DS2Fix delivers it: every live movie is advanced once per frame (GFx::MovieImpl::Advance), and when the wheel
// has moved since the last frame, DS2Fix does at the start of that Advance (so the movie is certainly alive) what a
// real wheel event would: it finds the element under the pointer (Mouse.getTopMostEntity, turned into its path
// with String()) and calls onMouseWheel(delta) on it and each parent. Each CLIK component there checks that the
// pointer is over it and scrolls itself, as its Mouse listener would. (Mouse.broadcastMessage doesn't reach the
// native Mouse listeners in GFx 4, so that simpler route does nothing.)
//
// On a controller, the right stick up/down scrolls too (one notch on a push, then repeating while held, faster
// when pushed all the way). A controller has no pointer for CLIK to hit-test, so the stick scrolls the focused
// element instead: Selection.getFocus() names it, and its scrollWheel (or its parent's, for a list's item
// renderer) is called. The stick isn't taken from the game: in gameplay it still turns the camera.
//
// The radial menu is skipped while open (DS2Fix steps through it with the wheel itself).

#include "fixes/menuscroll.h"

#include <windows.h>
#include <atomic>
#include <string>
#include <xinput.h>

#include <safetyhook.hpp>

#include "fixes/framelimiter.h"
#include "fixes/radialmenu.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"

namespace fixes::menuscroll {
namespace {
constexpr int kMaxMovies = 32;

SafetyHookMid g_advanceHook;
std::atomic<uint32_t> g_frame{0};  // bumped each game frame that has wheel notches to deliver
std::atomic<int> g_notches{0};     // mouse wheel, + = away from the user (scroll up)
std::atomic<int> g_padNotches{0};  // right stick, + = up
long g_lastWheel = 0;              // game thread

struct Delivered {
    void* movie;
    uint32_t frame;
};
Delivered g_delivered[kMaxMovies] = {};  // game thread
int g_logged = 0;

// Right stick up/down on the first controller as wheel notches. Reads XInput directly (the game's own reads are
// unchanged); a disconnected controller is only re-checked every 2 s, since polling an empty slot is slow.
int PadNotches() {
    using GetState_t = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    static GetState_t getState = [] {
        HMODULE m = LoadLibraryW(L"xinput1_3.dll");
        return m ? reinterpret_cast<GetState_t>(GetProcAddress(m, MAKEINTRESOURCEA(2))) : nullptr;
    }();
    static ULONGLONG retryAt = 0, nextRepeat = 0;
    static int held = 0;  // -1 / 0 / +1
    if (!getState) return 0;
    ULONGLONG now = GetTickCount64();
    if (now < retryAt) return 0;
    XINPUT_STATE st = {};
    if (getState(0, &st) != ERROR_SUCCESS) {
        retryAt = now + 2000;
        held = 0;
        return 0;
    }
    int y = st.Gamepad.sThumbRY;  // + = up
    int dir = y > 16000 ? 1 : y < -16000 ? -1 : 0;
    if (dir == 0) {
        held = 0;
        return 0;
    }
    bool full = y > 30000 || y < -30000;
    if (dir != held) {  // fresh push: one notch now, repeat after a pause
        held = dir;
        nextRepeat = now + 350;
        return dir;
    }
    if (now < nextRepeat) return 0;
    nextRepeat = now + (full ? 70 : 140);
    return dir;
}

// Game thread, start of every frame: turn wheel movement (and the right stick) into notches for this frame's
// Advance calls.
void OnTick() {
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    int notches = 0;
    int pad = PadNotches();
    if (dw <= -120 || dw >= 120) {
        g_lastWheel = wheel - dw % 120;
        notches = static_cast<int>(dw / 120);
    }
    bool off = input::Blocked() || radialmenu::Open();
    g_notches = off ? 0 : notches;
    g_padNotches = off ? 0 : pad;
    if (g_notches || g_padNotches) ++g_frame;
}

bool TakeDelivery(void* movie, uint32_t frame) {
    Delivered* slot = nullptr;
    for (auto& d : g_delivered) {
        if (d.movie == movie) {
            if (d.frame == frame) return false;
            slot = &d;
            break;
        }
        if (!slot && !d.movie) slot = &d;
    }
    if (!slot) slot = &g_delivered[frame % kMaxMovies];  // table full: reuse one
    slot->movie = movie;
    slot->frame = frame;
    return true;
}

// Mouse wheel: onMouseWheel(delta) on the element under the pointer and its parents (CLIK's listener logic).
bool WheelAtPointer(void* root, int dir) {
    gfx::Value entity;
    if (!gfx::InvokeValue(root, "Mouse.getTopMostEntity", nullptr, 0, entity)) return false;
    std::string path;
    bool named = (entity.type & 0x8F) >= 7 && gfx::InvokeString(root, "String", &entity, 1, path);  // object types
    gfx::Release(entity);
    if (!named || path.empty()) return false;
    gfx::Value arg = gfx::Value::Number(dir);
    bool any = false;
    for (int up = 0; up < 12 && !path.empty(); ++up) {
        any = gfx::Invoke(root, (path + ".onMouseWheel").c_str(), &arg, 1) || any;
        size_t dot = path.rfind('.');
        if (dot == std::string::npos) break;
        path.resize(dot);
    }
    return any;
}

// Scrolls the focused element of a movie (controller): its own scrollWheel, else its parent's (an item renderer's
// parent chain leads to its list).
bool ScrollFocused(void* root, int dir) {
    std::string path;
    if (!gfx::InvokeString(root, "Selection.getFocus", nullptr, 0, path) || path.empty()) return false;
    gfx::Value arg = gfx::Value::Number(dir);
    for (int up = 0; up < 4 && !path.empty(); ++up) {
        if (gfx::Invoke(root, (path + ".scrollWheel").c_str(), &arg, 1)) return true;
        size_t dot = path.rfind('.');
        if (dot == std::string::npos) break;
        path.resize(dot);
    }
    return false;
}

// Start of GFx::MovieImpl::Advance(dt, frameCatchUp, capture): rcx = the movie.
void OnAdvance(safetyhook::Context& ctx) {
    int notches = g_notches, pad = g_padNotches;
    if (!notches && !pad) return;
    void* movie = reinterpret_cast<void*>(ctx.rcx);
    if (!movie || !TakeDelivery(movie, g_frame)) return;
    void* root = *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18);  // AS2::MovieRoot
    if (!root) return;
    bool ok = true;
    if (notches) {
        for (int k = notches > 0 ? notches : -notches; k > 0; --k) ok = WheelAtPointer(root, notches > 0 ? 1 : -1) && ok;
    }
    if (pad) {
        for (int k = pad > 0 ? pad : -pad; k > 0; --k) ok = ScrollFocused(root, pad > 0 ? 1 : -1) && ok;
    }
    if (g_logged < 8) {
        ++g_logged;
        logger::Info("MenuScroll: {} {} delivered to movie {} ({})", notches ? "wheel" : "stick", notches ? notches : pad,
                     movie, ok ? "ok" : "nothing to scroll / Invoke failed");
    }
}
}  // namespace

void Install() {
    uintptr_t at = memory::Resolve(patches::kGfxAdvance);
    if (!at || !gfx::Install()) {
        logger::Write("MenuScroll: NOT applied");
        return;
    }
    g_advanceHook = safetyhook::create_mid(reinterpret_cast<void*>(at), OnAdvance);
    if (!g_advanceHook) {
        logger::Write("MenuScroll: failed to hook Advance");
        return;
    }
    g_lastWheel = input::WheelTotal();
    framelimiter::AddTickListener(OnTick);
    logger::Write("MenuScroll: installed (mouse wheel and right stick scroll menus)");
}
}  // namespace fixes::menuscroll
