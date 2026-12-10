#pragma once
// Closing the game's menus with Esc, as the player would (the camera editor and "Appearance..." from the Mod Settings
// page: Back on the page returns to the pause menu, Esc there resumes).
//
// The game reads the keyboard once a frame: a down and an up sent back to back land in the same frame and the menu
// never sees the key (session 2026-12-01: five taps, the page stayed). So each tap holds Esc for kHold, and the next
// tap waits until the menu reacted: the caller's state signature (whatever it can see: page shown, paused, gameplay)
// changed and then kSettle passed (the next menu is up and takes input), or kRetry passed without a change.
// Pure timing apart from the key events (input::Send; refused in the background outside a test session); any thread, one
// instance per user.

#include <windows.h>

#include "input.h"

namespace esctap {
constexpr double kHold = 0.1, kSettle = 0.5, kRetry = 1.5;

struct Closer {
    int count = 0;  // taps sent
    bool held = false;
    double upAt = 0, tapAt = 0, notBefore = 0, changedAt = -1;
    unsigned tapSig = 0;

    void Reset(double now, double firstDelay) {
        Release();
        count = 0;
        notBefore = now + firstDelay;
        tapAt = -1e9;
        changedAt = -1;
    }
    static bool Send(bool up) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(VK_ESCAPE, MAPVK_VK_TO_VSC));
        in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
        return input::Send(in);
    }
    // Lets go of a held Esc at once (closing gave up, or the player's request ended).
    void Release() {
        if (held) Send(true);  // also when the window went away meanwhile: Windows then sees no stuck key
        held = false;
    }
    enum class Step { None, Pressed, Released };
    // Every frame while closing. `sig`: the caller's view of the menus now; `allowed`: an Esc may go to the game now
    // (paused, a menu in front: in gameplay it would open the pause menu); `maxTaps`: give up pressing after that many.
    Step Update(double now, unsigned sig, bool allowed, int maxTaps) {
        if (held) {
            if (now < upAt) return Step::None;
            Release();
            return Step::Released;
        }
        if (count > 0 && changedAt < 0 && sig != tapSig) changedAt = now;
        bool ready = now >= notBefore &&
                     (count == 0 || (changedAt >= 0 ? now - changedAt >= kSettle : now - tapAt >= kRetry));
        if (!ready || !allowed || count >= maxTaps || !Send(false)) return Step::None;
        held = true;
        upAt = now + kHold;
        tapAt = now;
        tapSig = sig;
        changedAt = -1;
        ++count;
        return Step::Pressed;
    }
};
}  // namespace esctap
