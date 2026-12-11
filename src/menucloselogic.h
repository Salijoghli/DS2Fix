#pragma once
// How a DS2Fix action gets from the Mod Settings page / the pause menu to gameplay (menu/menuclose.cpp, used by the
// camera editor and "Appearance..."; pure decisions, unit tested).
//
// Direct closing (each user's F2 Dev > Testing switch, on by default): the menus close by their own Back, called in
// the movies (gfx::SendKeyUp: the Mod Settings page's Esc release, the pause list's Cancel release), with no key event
// sent to the game. The pause list that comes back after the page is hidden (its root not drawn) from the click until
// the user is done closing, so no frame of it is seen. The Back calls wait until the keys / buttons that choose a row
// are up (a release reaching the pause list would click its highlighted row: CLIK's Button.handleInput clicks on any
// keyUp of Enter), the F2 menu is closed and no DS2Fix input block is held (the pause list's returnCancel is dropped
// then, see menu/native.cpp), and the pause list only once its intro is over (menu/native.cpp).
// Fallback: if no page or pause list is seen for kQuiet s while the game is still paused (some other menu in front),
// Esc is pressed as before (esctap.h). Switch off: Esc presses only, as before.

namespace menuclose {
constexpr double kFirstBack = 0.1;   // s after the request (the F2 menu's own close first)
constexpr double kRetryBack = 1.0;   // s between two Back calls to the same kind of menu
constexpr double kFallback = 2.0;    // s after the request before Esc presses may start (direct closing)
constexpr double kQuiet = 1.5;       // s without a page / pause list seen before Esc presses may start

struct In {
    bool direct = true;          // direct closing for this request (switch on, nobody else closing)
    double sinceRequest = 0;     // s since the request
    bool acceptHeld = false;     // Enter / Space / left mouse / pad A down
    bool f2Open = false;         // the F2 menu is open
    bool blocked = false;        // DS2Fix holds the game's input (a menu, a key capture)
    double sinceMenuSeen = 1e9;  // s since the page or a pause list was last seen while closing
};

struct Out {
    bool hide = false;  // the pause list is not drawn
    bool back = false;  // the page / pause list may get their Back now
    bool esc = false;   // Esc presses are allowed (the caller still checks that the game is paused)
};

inline Out Decide(const In& in) {
    Out o;
    if (!in.direct) {
        o.esc = true;
        return o;
    }
    o.hide = true;
    o.back = in.sinceRequest >= kFirstBack && !in.acceptHeld && !in.f2Open && !in.blocked;
    double quiet = in.sinceMenuSeen < in.sinceRequest ? in.sinceMenuSeen : in.sinceRequest;
    o.esc = in.sinceRequest >= kFallback && quiet >= kQuiet;
    return o;
}

// A Back to a menu of one kind is due: the first one, or kRetryBack after the last (the menu didn't react).
inline bool BackDue(double now, double lastBack) { return lastBack < 0 || now - lastBack >= kRetryBack; }

// Who closes the menus directly: one user at a time (ids > 0; 0 nobody). Take: at the click (hiding starts there) and
// again when the request is taken; true = this user closes directly (its switch is on and nobody else is closing; a
// second user while one is under way gets the Esc presses). Release: only the holder lets go.
struct Owner {
    int id = 0;
    bool Take(int me, bool on) {
        if (!on || (id != 0 && id != me)) return false;
        id = me;
        return true;
    }
    bool Release(int me) {
        if (id != me) return false;
        id = 0;
        return true;
    }
};
}  // namespace menuclose
