// Mouse wheel scrolling in the game's menus.
//
// The menus are Scaleform (GFx 4, AS2) movies built with CLIK, whose lists and scroll bars already scroll on the
// mouse wheel: each one is a Mouse listener with an onMouseWheel(delta) handler that scrolls when the pointer is
// over it. The game just never passes the wheel to its movies, so the scroll bars have to be dragged.
//
// DS2Fix delivers it: every live movie is advanced once per frame (GFx::MovieImpl::Advance), and when the wheel
// has moved since the last frame, the movie's own Mouse object broadcasts onMouseWheel to its listeners right at
// the start of that Advance (so the movie is certainly alive). CLIK then hit-tests the pointer and scrolls the
// list or scroll bar under it, exactly as with real wheel support.
//
// The radial menu is skipped while open (DS2Fix steps through it with the wheel itself).

#include "fixes/menuscroll.h"

#include <windows.h>
#include <atomic>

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
std::atomic<int> g_notches{0};     // + = away from the user (scroll up)
long g_lastWheel = 0;              // game thread

struct Delivered {
    void* movie;
    uint32_t frame;
};
Delivered g_delivered[kMaxMovies] = {};  // game thread
int g_logged = 0;

// Game thread, start of every frame: turn wheel movement into notches for this frame's Advance calls.
void OnTick() {
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    if (dw > -120 && dw < 120) {
        g_notches = 0;
        return;
    }
    g_lastWheel = wheel - dw % 120;
    g_notches = (input::Blocked() || radialmenu::Open()) ? 0 : static_cast<int>(dw / 120);
    if (g_notches) ++g_frame;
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

// Start of GFx::MovieImpl::Advance(dt, frameCatchUp, capture): rcx = the movie.
void OnAdvance(safetyhook::Context& ctx) {
    int notches = g_notches;
    if (!notches) return;
    void* movie = reinterpret_cast<void*>(ctx.rcx);
    if (!movie || !TakeDelivery(movie, g_frame)) return;
    void* root = *reinterpret_cast<void**>(static_cast<char*>(movie) + 0x18);  // AS2::MovieRoot
    if (!root) return;
    gfx::Value args[2] = {gfx::Value::String("onMouseWheel"), gfx::Value::Number(notches > 0 ? 1 : -1)};
    bool ok = true;
    for (int k = notches > 0 ? notches : -notches; k > 0; --k)
        ok = gfx::Invoke(root, "Mouse.broadcastMessage", args, 2) && ok;
    if (g_logged < 6) {
        ++g_logged;
        logger::Info("MenuScroll: wheel {} delivered to movie {} ({})", notches, movie, ok ? "ok" : "Invoke failed");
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
    logger::Write("MenuScroll: installed (mouse wheel scrolls menus)");
}
}  // namespace fixes::menuscroll
