// Direct closing of the Mod Settings page and the pause menu (see menuclose.h, menucloselogic.h).

#include "menu/menuclose.h"

#include <windows.h>
#include <xinput.h>

#include <mutex>

#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "timing.h"

namespace menu::menuclose {
namespace {
std::mutex g_mx;                     // g_owner, g_holder
::menuclose::Owner g_owner;
std::atomic<Closer*> g_holder{nullptr};  // the Closer holding the closing (hooks: Who, NoteMenu)
std::atomic<bool> g_hide{false}, g_back{false};
std::atomic<double> g_menuSeenAt{-1};

// Takes the closing for `c` (switch on, nobody else closing); hiding starts.
bool Take(Closer* c, int id, bool on) {
    std::lock_guard lock(g_mx);
    if (!g_owner.Take(id, on)) return false;
    g_holder = c;
    g_hide = true;
    return true;
}
}  // namespace

Do Now() {
    if (!g_hide.load()) return Do::None;
    return g_back.load() ? Do::HideAndBack : Do::Hide;
}

const char* Who() {
    Closer* c = g_holder.load();
    return c ? c->who_ : "nobody";
}

void NoteMenu(int kind, bool backSent) {
    g_menuSeenAt = timing::Seconds();
    if (!backSent) return;
    if (Closer* c = g_holder.load()) ++(kind == 0 ? c->pageBacks_ : c->listBacks_);
}

void Closer::Arm() { Take(this, id_, on_.load()); }

void Closer::Begin(double now) {
    t0_ = now;
    pageBacks_ = 0;
    listBacks_ = 0;
    direct_ = Take(this, id_, on_.load());
    if (direct_) {
        g_back = false;
        g_menuSeenAt = -1;
    } else {
        End();  // the switch went off since Arm
    }
    if (on_.load() && !direct_)
        logger::Info("Menus: {} closes them with Esc presses ({} is closing the menus already)", who_, Who());
}

bool Closer::PadA(double now) {
    XINPUT_STATE p{};
    if (!padConnected_ && now < padRetry_) return false;  // XInput is slow on an empty slot: asked once a second
    padConnected_ = input::ReadPad(0, &p) == ERROR_SUCCESS;
    if (!padConnected_) padRetry_ = now + 1.0;
    return padConnected_ && (p.Gamepad.wButtons & XINPUT_GAMEPAD_A);
}

::menuclose::Out Closer::Step(double now, bool gameplay) {
    ::menuclose::In in;
    in.direct = direct_;
    in.sinceRequest = now - t0_;
    in.acceptHeld = input::KeyDown(VK_RETURN) || input::KeyDown(VK_SPACE) || input::KeyDown(VK_LBUTTON) || PadA(now);
    in.f2Open = menu::IsOpen();
    in.blocked = input::Blocked();
    double seen = g_menuSeenAt.load();
    in.sinceMenuSeen = seen < 0 ? 1e9 : now - seen;
    const ::menuclose::Out plan = ::menuclose::Decide(in);
    if (direct_) g_back = plan.back && !gameplay;
    return plan;
}

void Closer::End() {
    std::lock_guard lock(g_mx);
    if (!g_owner.Release(id_)) return;
    g_hide = false;
    g_back = false;
    g_holder = nullptr;
}
}  // namespace menu::menuclose
