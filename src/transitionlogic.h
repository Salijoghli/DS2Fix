#pragma once
// Menu-close transition handshake (src/fixes/transition.cpp, known bugs #17 / #33: "freeze / white overlay after
// leaving a menu" at high FPS). Pure decisions, unit tested (tests/test_transition.cpp).
//
// The out transitions (ui_core/transitionscreenout, ...teleportout, ...vulgrimout; movie ui_core/MenuTransitionOut)
// wait for two things: the UI category they load (their script's onEnterUICategory) and the movie's ANIMATIONDONE.
// On the category the script calls the movie's onDesiredUICategoryLoaded, which starts the 15-frame wipe that ends in
// ANIMATIONDONE. MenuTransitionOut defines that function on its root's frame 2, reached 1/30 s after the movie
// starts. A call before that finds no function and is lost: no wipe, no ANIMATIONDONE, the window never changes (the
// wipe's first frame stays on screen, the input goes nowhere). The faster the frames, the sooner the category is in.
#include <string_view>

namespace transitionlogic {
// The game's call that must not be lost.
inline bool IsHandshake(std::string_view path) { return path == "onDesiredUICategoryLoaded"; }

// Longest a held call waits for the function (s); then it is passed on as the game made it.
inline constexpr double kMaxHold = 1.0;

enum class Action { Pass, Hold };
// fnDefined: the function exists in the movie now. frame / total: the movie root's current frame and frame count
// (<= 0 if unknown). heldSec: how long the call has been held so far.
inline Action Decide(bool fnDefined, double frame, double total, double heldSec) {
    if (fnDefined) return Action::Pass;
    if (frame <= 0 || total <= 0 || frame >= total) return Action::Pass;  // the root won't define anything more
    if (heldSec >= kMaxHold) return Action::Pass;
    return Action::Hold;
}

// A transition window by its name (the WindowManager's, any case).
inline bool IsTransitionWindow(std::string_view name) {
    constexpr std::string_view key = "transitionscreen";
    if (name.size() < key.size()) return false;
    for (size_t i = 0; i + key.size() <= name.size(); ++i) {
        bool eq = true;
        for (size_t j = 0; j < key.size() && eq; ++j) {
            char c = name[i + j];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            eq = c == key[j];
        }
        if (eq) return true;
    }
    return false;
}
}  // namespace transitionlogic
