#pragma once
// Middle click with Soul Splitter selected (gearscroll.cpp): who gets it. DS2Fix uses Soul Splitter only when the
// game's own gear button would use the active gear; otherwise the click goes to the game, which does what the
// current situation does with the gear button. Pure logic, unit tested (tests/test_splitterclick.cpp).

#include <cstdint>

namespace splitterclick {
enum Pass : int {
    kTake = 0,     // free state: the click uses Soul Splitter
    kHookTarget,   // a Deathgrip target in reach: the game's contextual Deathgrip wins
    kNoGearState,  // the move state doesn't allow gear (its own transition handles the button)
    kCarrying,     // Death carries something on an attach point (bomb ball, held bomb, lantern, stone, pickup gun):
                   // the game throws / uses it with the gear button, even in a state that allows gear
    kEnemyTarget,  // the gear under Soul Splitter is Deathgrip and its target record holds a creature (set, not
                   // validated as a contextual grab point): the game's Deathgrip pulls to it
    kDrop,         // the move state doesn't allow gear and the gear under Soul Splitter is only the stand-in Redemption:
                   // the press is hidden and does nothing (it fired the pistol after a roll, 2026-12-20 report)
    kCount
};

// The Deathgrip gear's target record (type, 0 = none; target-valid flag) as an enemy target for the gear under Soul
// Splitter. The game's GhostHookConditional (the contextual Deathgrip of any gear) pulls only with both set; a
// creature in reach fills the type but leaves the flag clear (the Swarm's phantoms: type 4, valid 0). The active gear
// Deathgrip itself still pulls to such a target, so with Deathgrip under Soul Splitter the target counts.
// Not while split (the player data's split flag): then the record fills with type 3, valid 0 a moment after every split
// and clears at the rejoin (regression launches 2026-12-11: 8 splits, never unsplit), so the press that should rejoin
// went to Deathgrip whenever the other body was in view (pad RT after Switch Forms: more than 4 s, no rejoin). While
// split the gear button rejoins, as it did before the enemy rule.
// What the record's target object is while split (types 3, 4 and 13 hold it at record +0x10).
enum SplitTarget : int {
    kTargetUnknown = 0,  // no object read (another type, or not an object)
    kTargetOtherSoul,    // the soul not in control (the splitter's +0x20 / +0x28)
    kTargetOther,        // anything else: Death's stone body, a creature, an object
};
// Split, Deathgrip under Soul Splitter and a target in the record that isn't the other soul (Death's stone body:
// type 3, valid 0, the Deathgrip mark on screen) give the press to Deathgrip, as the mark promises (splitGrip, on by
// default). The other soul or an unknown target leave it to the rejoin, as before. splitGrip off: never while split.
inline bool EnemyTarget(int recordType, bool valid, bool deathgripUnder, bool split = false,
                        int splitTarget = kTargetUnknown, bool splitGrip = true) {
    if (!deathgripUnder || recordType == 0 || valid) return false;
    if (!split) return true;
    return splitGrip && splitTarget == kTargetOther;
}

// stateAllowsGear: 1 the move state allows gear, 0 it doesn't, -1 unknown. carrying: the game's isCarrying.
// hookTarget: a contextual Deathgrip target (type and valid set). enemyTarget: EnemyTarget() above.
inline Pass Decide(int stateAllowsGear, bool carrying, bool hookTarget, bool carryWins, bool enemyTarget = false) {
    if (carryWins && carrying) return kCarrying;
    if (stateAllowsGear == 0) return kNoGearState;
    if (hookTarget) return kHookTarget;
    if (enemyTarget) return kEnemyTarget;
    return kTake;
}

// The controller's gear button (the right trigger; the game's pad map has no other layout) with Soul Splitter
// selected. The pad has no middle click, and RT reached the game, whose gear-button handler DS2Fix holds back while
// Soul Splitter is selected (or which used the real gear under it): a controller never split (0.7 report "Soul
// Splitter: nothing works"). Each XInput read of RT goes through PadStep: a press (down edge) DS2Fix may take (take:
// Soul Splitter selected on the body you control, gameplay, not riding, no aim up; pass: Decide() above) uses Soul
// Splitter as a taken middle click does; the trigger then reads 0 to the game until it is released. Any other press,
// and a press already held when the selection began, reaches the game unchanged.
struct PadGear {
    bool last = false;    // the button was down last frame
    bool hidden = false;  // the current press was taken for Soul Splitter
};
struct PadStepOut {
    bool hide = false;  // clear the down byte this frame
    bool use = false;   // this frame's press uses Soul Splitter
    bool passed = false;  // this frame's press goes to the game while Soul Splitter is selected (pass != kTake)
};
inline PadStepOut PadStep(PadGear& s, bool down, bool take, int pass) {
    PadStepOut out;
    if (down && !s.last) {
        s.hidden = take && (pass == kTake || pass == kDrop);
        out.use = take && pass == kTake;
        out.passed = take && pass != kTake && pass != kDrop;
    }
    if (!down) s.hidden = false;
    s.last = down;
    out.hide = down && s.hidden;
    return out;
}

// The keyboard / mouse inputs bound to the game's gear-use command (GAMEPLAY_POWERATTACK, gameplay context), not only
// the middle click: a player who bound "use gear" to a key or another button pressed it with Soul Splitter selected and
// the game, which can't use it, got the press (0.7 report "Soul Splitter: nothing works", keyboard). Each such input
// is an event input (press / release events); EventStep runs PadStep's rules on it. press: a down event (a key's
// auto-repeat is a down event while held); repeats: the input sends repeats (keys), so a down while down is no new
// press. Mouse buttons don't repeat: every down is a new press (its release may have been missed while the DS2Fix menu
// had the mouse). The release of a taken press is hidden too.
inline PadStepOut EventStep(PadGear& s, bool press, bool repeats, bool take, int pass) {
    if (press && !repeats) s.last = false;
    bool was = s.hidden;
    PadStepOut out = PadStep(s, press, take, pass);
    if (!press) out.hide = was;
    return out;
}

// Up to four gear-use inputs (Windows VK codes: keys, VK_LBUTTON / VK_RBUTTON / VK_MBUTTON), packed one per byte.
// None known (the input map unreadable, nothing bound): the middle click, as before.
constexpr int kMiddle = 0x04;  // VK_MBUTTON
inline uint32_t PackInputs(const int* vk, int n) {
    uint32_t p = 0;
    int k = 0;
    for (int i = 0; i < n && k < 4; ++i)
        if (vk[i] > 0 && vk[i] < 0xFF) p |= static_cast<uint32_t>(vk[i]) << (8 * k++);
    return p;
}
inline bool IsGearInput(uint32_t packed, int vk) {
    if (vk <= 0) return false;
    if (packed == 0) return vk == kMiddle;
    for (int k = 0; k < 4; ++k)
        if (static_cast<int>((packed >> (8 * k)) & 0xFF) == vk) return true;
    return false;
}
// Raw input reports Shift / Ctrl / Alt as VK_SHIFT / VK_CONTROL / VK_MENU; the input map binds a side (VK_LSHIFT ..
// VK_RMENU). The side comes from the scan code (right Shift 0x36) or the E0 prefix (right Ctrl / Alt).
inline int SidedVk(int vk, int makeCode, bool e0) {
    if (vk == 0x10) return makeCode == 0x36 ? 0xA1 : 0xA0;
    if (vk == 0x11) return e0 ? 0xA3 : 0xA2;
    if (vk == 0x12) return e0 ? 0xA5 : 0xA4;
    return vk;
}
// A raw key event's key is a gear-use input (never the middle-click fallback: that is a mouse button).
inline bool IsGearKey(uint32_t packed, int vk, int makeCode, bool e0) {
    if (vk <= 0 || vk >= 0xFF || vk == kMiddle) return false;
    int sided = SidedVk(vk, makeCode, e0);
    return IsGearInput(packed, vk) || (sided != vk && IsGearInput(packed, sided));
}

// DS2Fix's own mouse-wheel gear stepping (gearscroll.cpp) is free to use the wheel only while the game's gameplay
// commands on it are the default ones: GAMEPLAY_MOVE_FOCUS_RIGHT / LEFT (0x28 / 0x29: the lock-on target switch, which
// DS2Fix leaves to the game during focus anyway) or none. A player who bound the wheel to another command (the game's
// own GEAR_SCROLLUP / DOWN, 0x24 / 0x25, Num+ / Num- by default, or anything else) gets the wheel as bound, without
// DS2Fix stepping gear on top. cmds / n: the commands on the wheel's two directions in the gameplay context (n < 0:
// unreadable, then as before).
inline bool WheelFree(const int* cmds, int n) {
    for (int i = 0; i < n; ++i)
        if (cmds[i] != 0x28 && cmds[i] != 0x29) return false;
    return true;
}
}  // namespace splitterclick
