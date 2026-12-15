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
#include <string>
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

// ---- mouse buttons ----
// Combos with a mouse button (Shift + Mouse 4, ...). The game reads the mouse through Raw Input; keycombos.cpp's raw
// mouse filter hides a combo button's press and release (clears its RAWMOUSE button flags) and sends the combo's
// spare key's press and release instead. Movement and the wheel are never touched.

// The five raw input buttons (RI_MOUSE_*_DOWN / _UP flags) and their virtual-key codes.
struct MouseButton {
    uint16_t down, up;
    uint8_t vk;
};
constexpr MouseButton kMouseButtons[] = {
    {0x0001, 0x0002, 0x01},  // left    VK_LBUTTON
    {0x0004, 0x0008, 0x02},  // right   VK_RBUTTON
    {0x0010, 0x0020, 0x04},  // middle  VK_MBUTTON
    {0x0040, 0x0080, 0x05},  // 4       VK_XBUTTON1
    {0x0100, 0x0200, 0x06},  // 5       VK_XBUTTON2
};

// Mouse buttons that can take a modifier: middle, 4 and 5. Not left / right: they click the menus (the Key Bindings
// rows and the prompt itself, Ctrl / Shift + click in the menus), attack in play, and are swapped by Windows' "switch
// primary and secondary buttons" for GetAsyncKeyState but not for raw input, which the lost-release check relies on.
inline bool ComboButton(int vk) { return vk == 0x04 || vk == 0x05 || vk == 0x06; }

inline bool IsMouseVk(int vk) { return vk == 0x01 || vk == 0x02 || (vk >= 0x04 && vk <= 0x06); }

// What to do with one mouse button event.
enum class Btn : uint8_t {
    kPass,          // the game gets the button as itself
    kPressSpare,    // hide the button; the game gets the spare key's press
    kReleaseSpare,  // hide the button; the game gets the spare key's release
    kHide,          // hide the button, nothing else
};

// A button's press. active: the spare key the game got for this button's last press (0 = none), kept until its
// release. comboSpare: the spare key of a combo with this button whose modifier is held now (0 = none).
inline Btn ButtonDown(uint8_t& active, int comboSpare) {
    if (active) return Btn::kHide;  // its spare key is still down in the game (the release was lost): keep it so
    if (comboSpare <= 0 || comboSpare > 0xFF) return Btn::kPass;
    active = static_cast<uint8_t>(comboSpare);
    return Btn::kPressSpare;
}

// A button's release: the spare key its press became (whatever the modifier did meanwhile), else the button itself.
// spare: set to the spare key to release (0 = none).
inline Btn ButtonUp(uint8_t& active, uint8_t& spare) {
    spare = active;
    active = 0;
    return spare ? Btn::kReleaseSpare : Btn::kPass;
}

// ---- the copy next to controls.dcon (%LOCALAPPDATA%\Darksiders2\DS2Fix_keycombos.ini) ----
// The game keeps the spare keys F13-F24 bound in controls.dcon when DS2Fix (and its DS2Fix.ini) is deleted and
// installed again; DS2Fix keeps a copy of [KeyCombos] there, so those rows don't come back as a bare F14 / F15.

// A spare key's combo text as DS2Fix.ini / the copy hold it, e.g. "Shift+1", "Ctrl + Mouse 4", "Alt++": the modifier
// (1 Shift, 2 Ctrl or Control, 3 Alt; any case) and the key's name (config::ParseKey reads it), spaces trimmed. The
// '+' after the modifier splits (a '+' key keeps its own). False if there is no '+' after a first character or the
// modifier is none of those (the line is then ignored and logged).
inline bool SplitComboText(std::wstring_view s, int& mod, std::wstring& key) {
    auto trim = [](std::wstring_view t) {
        while (!t.empty() && std::iswspace(t.front())) t.remove_prefix(1);
        while (!t.empty() && std::iswspace(t.back())) t.remove_suffix(1);
        return t;
    };
    auto is = [](std::wstring_view a, std::wstring_view b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (std::towlower(a[i]) != std::towlower(b[i])) return false;
        return true;
    };
    mod = 0;
    key.clear();
    size_t plus = s.find(L'+', 1);
    if (plus == std::wstring_view::npos) return false;
    std::wstring_view m = trim(s.substr(0, plus));
    if (is(m, L"Shift")) mod = 1;
    else if (is(m, L"Ctrl") || is(m, L"Control")) mod = 2;
    else if (is(m, L"Alt")) mod = 3;
    else return false;
    key = std::wstring(trim(s.substr(plus + 1)));
    return !key.empty();
}

// One spare key at startup: DS2Fix.ini's value wins; missing there, the copy's is used and written back into
// DS2Fix.ini (restored = true: a reinstall).
struct Pick {
    std::wstring value;     // the combo text to use ("" = no combo on this spare key)
    bool restored = false;  // taken from the copy: write it into DS2Fix.ini
};
inline Pick PickCombo(const std::wstring& ini, const std::wstring& copy) {
    if (!ini.empty()) return {ini, false};
    if (!copy.empty()) return {copy, true};
    return {};
}

// The copy is brought up to date when its line differs from the combo's text: combos recorded before the copy existed
// get written at the next startup, not only at the next recording. Nothing to write when they match.
inline bool CopyNeedsWrite(std::wstring_view comboText, std::wstring_view copyLine) { return comboText != copyLine; }

}  // namespace keycombologic
