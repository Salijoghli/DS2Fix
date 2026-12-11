#pragma once
// Closing the Mod Settings page and the pause menu on the way to gameplay without showing the pause menu (direct
// closing, menucloselogic.h), shared by the camera editor and "Appearance...". Each user has one Closer (always on; the
// probe camedtest switches it off for its reference run); one closes directly at a time. The menu hooks (menu/modpage.cpp, menu/native.cpp) ask Now()
// every draw / tick on the game thread.

#include <atomic>

#include "menucloselogic.h"

namespace menu::menuclose {
// For the menu hooks (game thread): Hide = the pause list is not drawn; HideAndBack = also the page / pause list get
// their own Back now.
enum class Do { None, Hide, HideAndBack };
Do Now();
// Who closes now ("the camera editor", "Appearance..."), for the hooks' log lines.
const char* Who();
// The hook saw its menu while closing (kind 0 the Mod Settings page, 1 a pause list), and whether it sent its Back.
void NoteMenu(int kind, bool backSent);

// One user's closing. Its methods other than Arm / Enabled / SetEnabled run on the user's own thread.
class Closer {
public:
    Closer(int id, const char* who, bool on = true) : id_(id), who_(who), on_(on) {}
    // On by default; off only for the probe camedtest (any thread; not saved).
    bool Enabled() const { return on_.load(); }
    void SetEnabled(bool on) { on_ = on; }
    // At the click (any thread): with the switch on and nobody else closing, the pause list is hidden from now on
    // (the F2 menu's row over the pause menu: a list drawn before the request is taken would show). End undoes it.
    void Arm();
    // The request is taken: direct closing if the switch is on and nobody else closes; Esc presses otherwise.
    void Begin(double now);
    // Every frame while closing, with whether the game is in gameplay. Returns the plan: plan.esc = Esc presses are
    // allowed (the caller still checks that the game is paused). Sets whether the hooks send Back.
    ::menuclose::Out Step(double now, bool gameplay);
    // Done, given up or not started: the hooks stop hiding / sending Back (only if this user holds the closing).
    void End();
    bool Direct() const { return direct_; }
    int PageBacks() const { return pageBacks_.load(); }
    int ListBacks() const { return listBacks_.load(); }

private:
    friend void NoteMenu(int, bool);
    friend const char* Who();
    bool PadA(double now);
    int id_;
    const char* who_;
    std::atomic<bool> on_;
    bool direct_ = false;
    double t0_ = 0, padRetry_ = 0;
    bool padConnected_ = false;
    std::atomic<int> pageBacks_{0}, listBacks_{0};
};
}  // namespace menu::menuclose
