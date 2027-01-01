// The way to the boss rematch's list (see bosslist.h). The page's Back and the hidden pause list: menuclose.h.
#include "menu/bosslist.h"

#include <atomic>

#include "esctap.h"
#include "fixes/camera.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/rematch.h"
#include "input.h"
#include "log.h"
#include "menu/menu.h"
#include "menu/menuclose.h"
#include "menu/native.h"
#include "timing.h"

namespace menu::bosslist {
namespace {
constexpr double kOpenTimeout = 12;
std::atomic<bool> g_request{false}, g_opening{false};
// Present thread.
double g_t0 = 0;
esctap::Closer g_esc;
menuclose::Closer g_close(3, "the boss list");

void Done() {
    g_esc.Release();
    native::WantBossList(false);
    g_close.End();
    g_opening = false;
}
}  // namespace

bool Available() {  // not during a rematch: giving it up is in the pause menu (menu/native.cpp)
    return fixes::camera::GameplayCameraActive() && !fixes::framelimiter::Loading() && !fixes::rematch::Active();
}
bool Busy() { return g_opening; }

void Open() {
    if (!g_opening && Available()) g_close.Arm();
    g_request = true;
}

void Update() {
    const double now = timing::Seconds();
    if (!g_opening) {
        if (!g_request.exchange(false)) return;
        if (!Available()) {
            g_close.End();
            return;
        }
        if (menu::IsOpen()) menu::Close();
        g_t0 = now;
        g_esc.Reset(now, 0.3);
        native::WantBossList(true);
        g_close.Begin(now);
        g_opening = true;
        return;
    }
    g_request = false;
    if (native::BossListUp()) return Done();
    if (now - g_t0 > kOpenTimeout) {
        logger::Write("BossList: not opened, the pause menu did not come up");
        return Done();
    }
    const bool gameplay = fixes::gamestate::InGameplay();
    g_close.Step(now, gameplay);
    g_esc.Update(now, gameplay ? 1u : 0u, gameplay && !fixes::framelimiter::Paused() && input::IsGameActive() && !input::Blocked(), 3);
}
}  // namespace menu::bosslist
