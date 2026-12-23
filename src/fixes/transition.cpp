// Menu-close transition handshake (known bugs #17 / #33: "freeze / white overlay after leaving a menu" at high FPS).
//
// Closing a character / Chronicle menu swaps in ui_core/transitionscreenOut (travel: ...teleportout, Vulgrim:
// ...vulgrimout), all with the movie ui_core/MenuTransitionOut (scripts.obsp, class ui_core/transitionscreenbase).
// The window waits for the UI category it loads (onEnterUICategory) and for the movie's ANIMATIONDONE (fscommand
// uievent 0,80085), then changeWindow. On the category it calls the movie's onDesiredUICategoryLoaded, which plays the
// 15-frame wipe ending in ANIMATIONDONE. MenuTransitionOut.swf (30 fps, 2 root frames) defines that function in its
// root's frame 2 actions, so for the first 1/30 s after the movie starts it does not exist and the call is lost: no
// wipe, no ANIMATIONDONE, the window never leaves (the wipe's first frame, a white brush stroke over most of the
// screen, stays; the input goes to the transition window). The other transition movies (MenuTransition,
// Menu_BG_Loading) define their handlers in frame 1. The category load takes a few frames, so the higher the frame
// rate, the likelier it lands inside those 33 ms: the high-FPS "white overlay / freeze after leaving a menu".
//
// Fix (always on; test only: dev transfix=0): the game's call is held while the function is missing and the movie's
// root still has frames to come (transitionlogic::Decide), and made again from the frame tick once it exists (at most
// 1 s, then passed as the game made it). Logged: every lost / held call; a transition window up 5 s ("still up").
// Flag file DS2Fix_transtest (test sessions): every handshake and transition window logged with its time and frames;
// content "rescue=1" also makes the call again on a window still up after 5 s (proof of the cause, and the session
// goes on).

#include "fixes/transition.h"

#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <format>
#include <string>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "log.h"
#include "timing.h"
#include "transitionlogic.h"

namespace fixes::transition {
namespace {
namespace tl = transitionlogic;

std::atomic<bool> g_enabled{true};
bool g_trace = false, g_rescue = false;
Counts g_counts;

struct RootInfo {
    bool ok = false;
    bool defined = false;
    double frame = 0, total = 0;
};

void ReadRoot(void* root, RootInfo& out) {
    gfx::Value v;
    if (gfx::GetValue(root, "_root.onDesiredUICategoryLoaded", v)) {
        out.defined = (v.type & 0x8F) != 0;
        gfx::ReleaseValue(v);
    }
    out.ok = gfx::GetNumber(root, "_root._currentframe", out.frame) &&
             gfx::GetNumber(root, "_root._totalframes", out.total);
}
RootInfo ReadRootSafe(void* root) {
    RootInfo r;
    __try {
        ReadRoot(root, r);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        r = RootInfo();
    }
    return r;
}
std::string Url(void* root) {
    std::string u;
    if (!gfx::GetString(root, "_root._url", u)) return "?";
    size_t slash = u.find_last_of("/\\");
    return slash == std::string::npos ? u : u.substr(slash + 1);
}
double BackgroundFrame(void* root) {
    double n = -1;
    if (!gfx::GetNumber(root, "_root.m_Background._currentframe", n) &&
        !gfx::GetNumber(root, "_root.m_BackgroundIn._currentframe", n))
        n = -1;
    return n;
}

bool Drawn(void* root) {
    for (const auto& m : hud::RecentMovies(5))
        if (m.root == root) return true;
    return false;
}

// Test only (dev transearly=1): the race the way a very fast load causes it. When the game makes the call, the movie is put
// back to its first frame without the function; its second frame defines it again 1/30 s later, as at its start.
std::atomic<bool> g_testEarly{false};
void MakeEarly(void* root) {
    __try {
        gfx::Value one = gfx::Value::Number(1), none;
        gfx::Invoke(root, "_root.gotoAndPlay", &one, 1);
        gfx::SetValue(root, "_root.onDesiredUICategoryLoaded", none);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// The held call (game thread).
void* g_heldRoot = nullptr;
double g_heldSince = 0;
uint64_t g_heldFrame = 0;

bool OnInvoke(void* root, const char* path, const gfx::Value*, unsigned n) {
    if (!path) return false;
    if (!tl::IsHandshake(path) || n != 0) {
        if (g_trace && std::strstr(path, "Category")) logger::Info("Transition: game calls {} ({} args)", path, n);
        return false;
    }
    ++g_counts.calls;
    if (g_testEarly.load(std::memory_order_relaxed)) MakeEarly(root);
    RootInfo r = ReadRootSafe(root);
    bool hold = g_enabled.load(std::memory_order_relaxed) && !g_heldRoot &&
                tl::Decide(r.defined, r.frame, r.total, 0) == tl::Action::Hold;
    if (!r.defined) ++g_counts.missing;
    if (!r.defined || g_trace)
        logger::Info("Transition: game calls {} on {} at root frame {:g}/{:g}, function {}{}", path, Url(root),
                     r.frame, r.total, r.defined ? "defined" : "MISSING",
                     hold ? ": held until it exists" : r.defined ? "" : ": the call is lost");
    if (!hold) return false;
    g_heldRoot = root;
    g_heldSince = timing::Seconds();
    g_heldFrame = fixes::framelimiter::Frame();
    return true;
}

void GiveHeld() {
    if (!g_heldRoot) return;
    void* root = g_heldRoot;
    double held = timing::Seconds() - g_heldSince;
    if (!Drawn(root)) {
        logger::Info("Transition: held call dropped, its movie is gone ({:.3f} s)", held);
        g_heldRoot = nullptr;
        return;
    }
    RootInfo r = ReadRootSafe(root);
    if (tl::Decide(r.defined, r.frame, r.total, held) == tl::Action::Hold) return;
    g_heldRoot = nullptr;
    bool ok = gfx::Invoke(root, "onDesiredUICategoryLoaded", nullptr, 0);
    ++g_counts.held;
    logger::Info("Transition: held onDesiredUICategoryLoaded given after {:.3f} s, {} frames (root frame {:g}, function {}){}",
                 held, fixes::framelimiter::Frame() - g_heldFrame, r.frame, r.defined ? "defined" : "still missing",
                 ok ? "" : ", call FAILED");
}

// The active window, for the trace and the "still up" line.
std::string g_window;
double g_windowSince = 0;
uint64_t g_windowFrame = 0;
bool g_stuckLogged = false;

void* TransitionRoot() {
    void* found = nullptr;
    for (const auto& m : hud::RecentMovies(3))
        if (Url(m.root).find("MenuTransition") != std::string::npos) found = m.root;
    return found;
}

void OnTick() {
    GiveHeld();
    void* w = gamestate::ActiveWindowNow();
    const char* name = w ? gamestate::WindowName(w) : nullptr;
    std::string now = name ? name : (w ? "(unnamed)" : "");
    double t = timing::Seconds();
    uint64_t f = fixes::framelimiter::Frame();
    if (now != g_window) {
        if (g_trace && (tl::IsTransitionWindow(g_window) || tl::IsTransitionWindow(now))) {
            double d = t - g_windowSince;
            logger::Info("Transition: window {} -> {} after {:.3f} s, {} frames ({:.0f} fps), paused {}, loading {}",
                         g_window.empty() ? "(none)" : g_window, now.empty() ? "(none)" : now, d, f - g_windowFrame,
                         d > 0 ? (f - g_windowFrame) / d : 0.0, fixes::framelimiter::Paused() ? 1 : 0,
                         fixes::framelimiter::Loading() ? 1 : 0);
        }
        g_window = now;
        g_windowSince = t;
        g_windowFrame = f;
        g_stuckLogged = false;
        return;
    }
    if (g_stuckLogged || !tl::IsTransitionWindow(now) || t - g_windowSince < 5.0 || fixes::framelimiter::Loading())
        return;
    g_stuckLogged = true;
    ++g_counts.stuck;
    void* root = TransitionRoot();
    RootInfo r = root ? ReadRootSafe(root) : RootInfo();
    logger::Info("Transition: {} still up after 5 s ({} frames): movie {} root frame {:g}/{:g}, wipe frame {:g}, "
                 "handshake defined {}; session: {} calls, {} missing, {} held, {} stuck",
                 now, f - g_windowFrame, root ? Url(root) : std::string("none drawn"), r.frame, r.total,
                 root ? BackgroundFrame(root) : -1.0, r.defined ? "yes" : "no", g_counts.calls, g_counts.missing,
                 g_counts.held, g_counts.stuck);
    if (g_rescue && root) {
        bool ok = gfx::Invoke(root, "onDesiredUICategoryLoaded", nullptr, 0);
        logger::Info("Transition: rescue: onDesiredUICategoryLoaded called again {}", ok ? "(ok)" : "(FAILED)");
    }
}
}  // namespace

bool Enabled() { return g_enabled.load(); }
void SetEnabled(bool on) {
    g_enabled = on;
    logger::Info("Transition: hold the menu transition call {}", on ? "on" : "off");
}
void SetTestEarly(bool on) { g_testEarly = on; }
Counts Stats() { return g_counts; }

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_transtest";
    if (GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES) {
        char buf[128]{};
        if (FILE* fp = _wfopen(flag.c_str(), L"rb")) {
            size_t k = std::fread(buf, 1, sizeof buf - 1, fp);
            buf[k] = 0;
            std::fclose(fp);
        }
        DeleteFileW(flag.c_str());
        g_trace = true;
        g_rescue = std::strstr(buf, "rescue=1") != nullptr;
        if (std::strstr(buf, "fix=0")) g_enabled = false;
    }
    if (!gfx::Install()) {
        logger::Write("Transition: NOT installed (no Scaleform Invoke hook)");
        return;
    }
    gfx::AddInvokeFilter(OnInvoke);
    framelimiter::AddTickListener(&OnTick);
    logger::Info("Transition: watching the menu transition call (hold {}{}{})", g_enabled ? "on" : "off",
                 g_trace ? ", trace" : "", g_rescue ? ", rescue" : "");
}
}  // namespace fixes::transition
