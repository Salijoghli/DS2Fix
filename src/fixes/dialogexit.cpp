// Right click leaves an NPC conversation.
//
// The conversation's topic choice is the HUD movie ui_hud/NPCDialog (control NPCDialogMenu in scripts.obsp). Its
// script listens to the movie's CLIK InputDelegate: a release of NavigationCode.BACK (Flash key code 8, which the game
// sends for its UI cancel: the interact command, E on the keyboard in gameplay, B on the pad) calls
// ExternalInterface "onExit", once the options have been shown for 0.5 s (g_allowExitAfter), and NPCDialogMenu.onExit
// ends the conversation (not while the NPC still shows its early options). The mouse only picks topics.
//
// DS2Fix: every draw of that movie (hud::AddDrawListener; it is the one with _root.g_allowExitAfter set, which only
// it has) marks a conversation as up while its option wheel is visible. A right button press then is hidden from the
// game (input::AddMouseFilter; the release goes through) and, at the movie's next draw, DS2Fix makes the movie's own
// InputDelegate report a key code 8 release (handleKeyPress("keyUp", 8)), so the movie's own Back path runs with all
// its checks. Not while a menu is up over it (pause menu, Vulgrim's shop, ...) or the DS2Fix menu is open. Right
// click everywhere else (aiming, menus) is untouched.

#include "fixes/dialogexit.h"

#include <windows.h>
#include <atomic>
#include <cstdint>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "probeskiplogic.h"
#include "timing.h"

namespace fixes::dialogexit {
namespace {
constexpr uint64_t kSeenMaxAgeMs = 150;  // the conversation movie was drawn this recently: it is up

std::atomic<DWORD> g_gameThread{0};
std::atomic<bool> g_free{false};         // game thread: no menu over the game, DS2Fix menu closed
std::atomic<uint64_t> g_seenMs{0};       // last draw of the conversation with its options shown
std::atomic<bool> g_request{false};      // a right click waits for the movie's next draw
bool g_loggedFail = false;
std::atomic<unsigned> g_backs{0};

// The conversation movie (game thread, inside its draw): its options are up.
probeskip::MissCache g_notDialog;  // movies without g_allowExitAfter (game thread)
bool OptionsUp(void* root) {
    double after = 0, visible = 0;
    if (!hud::TestNoProbeSkip() && !g_notDialog.Probe(root, framelimiter::Frame())) return false;
    bool has = gfx::GetNumber(root, "_root.g_allowExitAfter", after);
    g_notDialog.Result(root, has);
    return has && after > 0 &&
           gfx::GetNumber(root, "_root.m_PageMC.m_RadialIndicator._visible", visible) && visible != 0;
}

bool IsClip(const gfx::Value& v) { return (v.type & 0x8F) == 10; }

// Fallback: the script's own handler, with an empty clip as the input details {value "keyUp", navEquivalent "back"}.
bool BackDirect(void* root) {
    gfx::Value clip;
    if (!gfx::GetValue(root, "_root.ds2Back", clip) || !IsClip(clip)) {
        gfx::ReleaseValue(clip);
        gfx::Value args[2] = {gfx::Value::String("ds2Back"), gfx::Value::Number(16000)};
        gfx::Invoke(root, "_root.createEmptyMovieClip", args, 2);
        if (!gfx::GetValue(root, "_root.ds2Back", clip) || !IsClip(clip)) {
            gfx::ReleaseValue(clip);
            return false;
        }
    }
    bool ok = gfx::SetString(root, "_root.ds2Back.value", "keyUp") &&
              gfx::SetString(root, "_root.ds2Back.navEquivalent", "back") && gfx::Invoke(root, "handleInput2", &clip, 1);
    gfx::ReleaseValue(clip);
    return ok;
}

void Back(void* root) {
    gfx::Value args[3] = {gfx::Value::String("keyUp"), gfx::Value::Number(8), gfx::Value::Number(0)};
    const char* how = nullptr;
    if (gfx::Invoke(root, "_global.gfx.managers.InputDelegate.instance.handleKeyPress", args, 3)) how = "input delegate";
    else if (BackDirect(root)) how = "handler";
    if (how) {
        ++g_backs;
        logger::Info("DialogExit: right click: conversation Back ({})", how);
        return;
    }
    if (!g_loggedFail) logger::Write("DialogExit: the conversation's input could not be called");
    g_loggedFail = true;
}

void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!OptionsUp(root)) return;
    g_seenMs.store(timing::Ms(), std::memory_order_relaxed);
    if (g_request.exchange(false) && g_free.load(std::memory_order_relaxed)) Back(root);
}

void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    g_free.store(!gamestate::InMenu() && !input::Blocked(), std::memory_order_relaxed);
    if (timing::Ms() - g_seenMs.load(std::memory_order_relaxed) > kSeenMaxAgeMs) g_request = false;
}

// Window thread, every raw mouse event.
void OnMouse(RAWMOUSE& m) {
    if (!(m.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)) return;
    if (!g_free.load(std::memory_order_relaxed) ||
        timing::Ms() - g_seenMs.load(std::memory_order_relaxed) > kSeenMaxAgeMs)
        return;
    m.usButtonFlags &= static_cast<USHORT>(~RI_MOUSE_RIGHT_BUTTON_DOWN);  // the game never sees this press
    g_request = true;
}
}  // namespace

bool ConversationUp() { return timing::Ms() - g_seenMs.load(std::memory_order_relaxed) <= kSeenMaxAgeMs; }
unsigned Backs() { return g_backs.load(); }

void Install() {
    if (!gfx::Install()) {
        logger::Write("DialogExit: NOT applied (no Scaleform hook)");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    input::AddMouseFilter(OnMouse);
    logger::Write("DialogExit: installed (right click leaves a conversation)");
}
}  // namespace fixes::dialogexit
