#pragma once
// Key combos (src/fixes/keycombos.cpp): when the game gets the press of a modifier (Shift / Ctrl / Alt) that is bound
// to an action of its own and also used in combos, e.g. Alt = roll plus Alt+E. Pure, unit tested
// (tests/test_keycombos.cpp) without a game.
//
// One Gate per modifier side (left / right Shift, Ctrl, Alt). Per modifier, the player picks:
//   Instant  the modifier's press reaches the game at once, as for any key. A combo still fires while it is held,
//            but the modifier's own action has fired too (Alt+E rolls and does E's action).
//   Wait     the press is held back and decided when it is clear:
//              - a combo key goes down while it is held: only the combo fires, the modifier never reaches the game
//                (nor its release);
//              - held longer than the hold time with no combo key: the press is sent then, so held actions
//                (sprint-like) keep working, a little late;
//              - another key that is not a combo: the press is sent right away (it was meant as the modifier);
//              - released before any of that (a tap): pressed at the release, released a moment later.
// Wait only applies while the modifier is bound to an action AND some combo uses it; otherwise it passes straight
// through (nothing to decide). While the Key Bindings prompt waits for a key, every modifier press is held back for
// the prompt (rec), whatever the mode.

#include <cstdint>
#include <cwctype>
#include <string_view>

namespace keycombologic {

enum class Mode : uint8_t { kInstant, kWait };

constexpr uint32_t kDefaultHoldMs = 200;  // Wait: a modifier held this long without a combo key is sent
constexpr uint32_t kMinHoldMs = 50, kMaxHoldMs = 1000;

inline uint32_t ClampHoldMs(int ms) {
    if (ms < static_cast<int>(kMinHoldMs)) return kMinHoldMs;
    if (ms > static_cast<int>(kMaxHoldMs)) return kMaxHoldMs;
    return static_cast<uint32_t>(ms);
}

inline const wchar_t* ModeName(Mode m) { return m == Mode::kInstant ? L"Instant" : L"Wait"; }

// "Instant" / "Wait" (any case, surrounding spaces ignored). False for anything else (m unchanged).
inline bool ParseMode(std::wstring_view s, Mode& m) {
    while (!s.empty() && std::iswspace(s.front())) s.remove_prefix(1);
    while (!s.empty() && std::iswspace(s.back())) s.remove_suffix(1);
    auto is = [&](std::wstring_view w) {
        if (s.size() != w.size()) return false;
        for (size_t i = 0; i < s.size(); ++i)
            if (std::towlower(s[i]) != std::towlower(w[i])) return false;
        return true;
    };
    if (is(L"Instant")) m = Mode::kInstant;
    else if (is(L"Wait")) m = Mode::kWait;
    else return false;
    return true;
}

// What to do with the modifier's raw key event.
enum class Out : uint8_t {
    kPass,  // give it to the game unchanged
    kHide,  // the game doesn't see it
    kTap,   // a release that becomes the modifier's press now; its release follows a moment later
};

class Gate {
public:
    enum class St : uint8_t {
        kUp,
        kPassed,    // the game got the press
        kWithheld,  // press held back, not decided yet
        kUsed,      // a combo used it: the game never gets this press (nor its release)
    };

    // A press or key repeat. recording: the key prompt is open. waits: Wait mode, the modifier is bound to an action
    // and some combo uses it.
    Out Down(uint64_t nowMs, bool recording, bool waits) {
        if (st_ == St::kUp) {
            rec_ = recording;
            since_ = nowMs;
            st_ = recording || waits ? St::kWithheld : St::kPassed;
        }
        return st_ == St::kWithheld || st_ == St::kUsed ? Out::kHide : Out::kPass;
    }

    // The release. A held-back press nothing used is the modifier on its own: a tap. A prompt's held-back press
    // whose prompt has closed meanwhile is dropped (the game never saw it).
    Out Up(bool recording) {
        St was = st_;
        bool rec = rec_;
        Reset();
        if (was == St::kWithheld && (!rec || recording)) return Out::kTap;
        if (was == St::kWithheld || was == St::kUsed) return Out::kHide;
        return Out::kPass;
    }

    // A combo key with this modifier went down while it is held: the press is the combo's, not the modifier's.
    // Also when the key prompt takes a key while a modifier is held (every held-back side, the prompt's too).
    void ComboKey() {
        if (st_ == St::kWithheld) st_ = St::kUsed;
    }

    // Another key (no combo) went down while held. True: send the modifier's press now (it was meant as itself).
    bool OtherKey() {
        if (st_ != St::kWithheld || rec_) return false;
        st_ = St::kPassed;
        return true;
    }

    // Wait: held this long with no combo key -> send the press now (and call Sent). Never for the prompt.
    bool HoldDue(uint64_t nowMs, uint32_t holdMs) const {
        return st_ == St::kWithheld && !rec_ && nowMs - since_ >= holdMs;
    }
    void Sent() { st_ = St::kPassed; }

    void Reset() {
        st_ = St::kUp;
        rec_ = false;
        since_ = 0;
    }

    St State() const { return st_; }
    bool IsDown() const { return st_ != St::kUp; }
    bool Rec() const { return rec_; }
    uint64_t Since() const { return since_; }

private:
    St st_ = St::kUp;
    bool rec_ = false;
    uint64_t since_ = 0;
};

}  // namespace keycombologic
