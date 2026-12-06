#pragma once
// Soul Splitter and aiming: when DS2Fix holds back the aim key, the gear key and middle click (gun.cpp,
// gearscroll.cpp). Soul Splitter can't aim, so with it selected the keys must not START aim mode on the gear under
// it. But aim can already be up: started before Soul Splitter was selected, or on the other split body (each body
// keeps its own state; the camera shows the body you control). Then the same keys are how the player leaves it (the
// aim key toggles it off, the gear key fires / ends it), so they must reach the game: blocking them left the aim stuck
// (reported in play, v0.6.0: aim on one soul, gear used on the other, aim stuck until another gear was selected).
// Pure logic, unit tested (tests/test_splitteraim.cpp).

namespace splitteraim {
struct Input {
    bool splitterSelected = false;  // DS2Fix has Soul Splitter selected for the body you control
    bool aiming = false;            // the aim camera is up (the body you control is aiming)
    bool leaveAllowed = true;       // an aim already up can be left (false = the old block, unit tests only)
};

// The aim key: held back only to keep aim mode from starting.
inline bool BlockAimKey(const Input& in) {
    if (!in.splitterSelected) return false;
    return !(in.aiming && in.leaveAllowed);
}

// The gear key (the game's gear-button handler) and DS2Fix's middle click for Soul Splitter: taken from the game only
// while not aiming; while aiming they go to the game, which fires / ends the aim of the aimed gear.
inline bool TakeGearKey(const Input& in) {
    if (!in.splitterSelected) return false;
    return !(in.aiming && in.leaveAllowed);
}
}  // namespace splitteraim
