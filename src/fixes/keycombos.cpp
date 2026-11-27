// Modifier key combos on the Key Bindings screen: Shift+1, Ctrl+Q, Alt+E, ...
//
// The game binds exactly one key per action, so DS2Fix adds combos by indirection. Each recorded combo gets a spare
// key nobody can press, one of F13 to F24, and the game binds the action to that spare key through its own remap
// path. DS2Fix remembers spare key -> combo in DS2Fix.ini ([KeyCombos], e.g. F13 = Shift+1), since the game saves
// only the spare key (controls.dcon).
//
// Recording. While the remap prompt waits for a key (from requestKeyRemapping, 0x1401A843C, until the game answers
// CallbackKeyRemapResponse), the game takes the first key press it gets (remap handler 0x1401A8488, fed the frame's
// key presses by the CharacterMenu input code at 0x14019E59C), Shift / Ctrl / Alt included. DS2Fix hides modifier
// presses from the game there. A key pressed while one is held reaches the game as the combo's spare key instead: a
// free spare for a new combo, or the spare the combo already has (then the game's "already mapped / press it again
// to swap" flow applies, as for any key). A modifier released without another key reaches the game as its own press
// at that moment, so a modifier alone can still be bound (on release instead of press).
//
// Playing. The game's keyboard code (raw input handler 0x140751B38) reads RAWKEYBOARD.Message and VKey (the Shift /
// Ctrl / Alt side from GetAsyncKeyState) and keeps one "down" byte per key (0x140752060): a release of a key it
// doesn't think is down does nothing. DS2Fix's raw input key filter rewrites a combo key's press into the spare
// key's press while the combo's modifier is held, and remembers it, so that key's release becomes the spare key's
// release whatever the modifier did meanwhile: presses and releases always pair up. Without the modifier the key is
// untouched. If a release is lost anyway (focus change), the spare key is released once the key is seen up.
//
// Modifier state. Raw input stops while another window is active (input.cpp drops RIDEV_INPUTSINK), so a modifier
// released there (Alt+Tab: Alt goes down in the game, up in the other app) never sends its release here. A modifier
// therefore only counts as held while Windows also has it physically down (input::PhysicalKeyDown); a modifier seen
// up without its release is forgotten after kLostReleaseSeconds, and losing focus forgets all of them. Otherwise a
// stale Alt would turn every later key in the prompt into Alt + key.
//
// A modifier bound to an action itself (e.g. Shift): while a combo with that modifier exists, its press is held back
// and decided when it is clear. A combo key -> the modifier never reaches the game (nor its release). Another key,
// or held for 200 ms -> the modifier press is sent then. Released before that -> pressed then, released a couple of
// frames and at least 30 ms later (a tap). So that action fires on release of a short tap (or 200 ms late when held), and never with Shift+1.
// Modifiers no action uses pass straight through.
//
// Display: the game names a key with GetKeyNameText of its scan code, and Windows has no name for F13-F24 on most
// keyboard layouts, so the rows and the prompt show "Unlocalizable_Key" (code 0x14016E5B0) for every spare key: the
// text alone can't tell which spare it is. keybinds.cpp passes the spare keys it knows are meant (a row's action's
// keys from the input map, the key DS2Fix just gave the prompt) to RewriteKeyText, which replaces the game's name
// with the combo ("Shift + 1"), or with the plain F13 name if no combo is known, so a spare key never shows raw.
// Every remap and Reset Keys reload the list; combos whose spare key no action has any more are dropped then.

#include "fixes/keycombos.h"

#include <windows.h>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <string>

#include <safetyhook.hpp>

#include "config.h"
#include "fixes/framelimiter.h"
#include "fixes/hud.h"
#include "input.h"
#include "log.h"
#include "memory.h"
#include "patches.h"
#include "timing.h"

namespace fixes::keycombos {
namespace {
constexpr int kSpares = 12;                    // VK_F13 .. VK_F24
constexpr ULONG_PTR kMarker = 0x44533246;      // dwExtraInfo of the keys DS2Fix sends
constexpr uint64_t kHoldMs = 200;              // a held-back modifier is sent after this long
// Waits counted in frames shrink as the frame rate rises (3 frames = 12 ms at 240 fps), so they are also given a
// minimum time: at least that many frames and at least this long.
constexpr double kTapSeconds = 0.03;           // a modifier tap: press, then release this much later
constexpr double kLostReleaseSeconds = 0.05;   // a key seen up this long without its release event: release lost
constexpr double kPromptGoneSeconds = 1.0;     // out of the menus this long: the key prompt is gone
constexpr double kRefreshSeconds = 2.0;        // re-read which keys are bound this often
constexpr const wchar_t* kSection = L"KeyCombos";

enum Mod : uint8_t { kNone, kShift, kCtrl, kAlt };
const char* const kModNames[] = {"", "Shift", "Ctrl", "Alt"};

struct Combo {
    uint8_t mod = kNone;
    uint8_t vk = 0;
};

// Modifier sides 0..5 = VK_LSHIFT + side (LShift RShift LCtrl RCtrl LAlt RAlt).
enum class Side : uint8_t { kUp, kPassed, kWithheld, kUsed };
struct SideState {
    Side st = Side::kUp;
    bool rec = false;  // held back by the remap prompt (not by a bound modifier)
    timing::Sustain up;  // kUsed: how long the key has been seen up (its release may have been lost)
    uint64_t since = 0;  // timing::Ms() of the press
};
Mod ModOf(int side) { return static_cast<Mod>(side / 2 + 1); }

struct Send {
    uint8_t vk;
    bool up;
    int ticks;   // delayed sends: frames to wait at least
    double at;   // ... and the timing::Seconds() not to send before
};

// All guarded by g_lock (raw input thread and game thread).
SRWLOCK g_lock = SRWLOCK_INIT;
Combo g_combos[kSpares];        // spare index -> combo
bool g_dirty = false;           // ini needs saving
SideState g_sides[6];
uint8_t g_active[256] = {};     // raw VKey -> spare key the game got for its press (0 = none)
timing::Sustain g_activeUp[256];  // how long that key has been seen up while still active
uint8_t g_plain[256] = {};      // raw VKey -> its press reached the game as itself (key repeats stay plain)
timing::Sustain g_plainUp[256];   // how long a plain key has been seen up without its release event
Send g_later[16];
int g_laterCount = 0;

std::atomic<bool> g_recording{false};
std::atomic<int> g_promptSpare{0};         // spare key DS2Fix gave the current key prompt (0 = a plain key / none)
std::atomic<uint32_t> g_boundSpares{0};    // bit i: some action has F13 + i
std::atomic<uint32_t> g_boundSides{0x3F};  // bit i: some action has VK_LSHIFT + i (all until the map was read)
timing::Sustain g_notInMenu;               // game thread: out of the menus while recording
const void* (*g_inputMap)() = nullptr;
SafetyHookInline g_requestHook;

struct Lock {
    Lock() { AcquireSRWLockExclusive(&g_lock); }
    ~Lock() { ReleaseSRWLockExclusive(&g_lock); }
};

template <class T>
T At(const void* p, int off) {
    return *reinterpret_cast<const T*>(static_cast<const char*>(p) + off);
}

// ---- names ----

std::string Utf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string Narrow(const std::wstring& w) {
    std::string s;
    for (wchar_t c : w) s += c < 128 ? static_cast<char>(c) : '?';
    return s;
}

bool Extended(int vk) {
    switch (vk) {
        case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME: case VK_LEFT: case VK_UP: case VK_RIGHT:
        case VK_DOWN: case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_NUMLOCK:
            return true;
        default:
            return false;
    }
}

// Windows' name of a key, as the game shows key names (GetKeyNameText of its scan code).
std::string WindowsKeyName(int vk) {
    UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    wchar_t buf[64] = {};
    if (scan && GetKeyNameTextW(static_cast<LONG>((scan << 16) | (Extended(vk) ? 1u << 24 : 0)), buf, 64) > 0)
        return Utf8(buf);
    return {};
}

std::string HtmlEscape(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}

std::string ComboLabel(const Combo& c) {  // HTML, e.g. "Shift + 1"
    std::string key = WindowsKeyName(c.vk);
    if (key.empty()) key = Narrow(config::KeyName(c.vk));
    return std::string(kModNames[c.mod]) + " + " + HtmlEscape(key);
}

std::string ComboText(const Combo& c) {  // log / ini, e.g. "Shift+1"
    return std::string(kModNames[c.mod]) + "+" + Narrow(config::KeyName(c.vk));
}

std::wstring SpareName(int i) { return L"F" + std::to_wstring(13 + i); }

// ---- the game's input map ----

// Keys any action has: bits of the spare keys (F13 + i) and of the modifier sides (VK_LSHIFT + i). The map is the
// std::map<int command, Action*> at +0x88 (layout in keybinds.cpp). Plain data only (runs under SEH).
bool ReadBound(const void* map, uint32_t& spares, uint32_t& sides) {
    spares = sides = 0;
    __try {
        const void* head = At<const void*>(map, 0x88);
        if (!head) return false;
        const void* stack[96];
        int sp = 0, visited = 0;
        const void* root = At<const void*>(head, 8);
        if (root && !At<uint8_t>(root, 0x19)) stack[sp++] = root;
        while (sp > 0) {
            const void* n = stack[--sp];
            if (++visited > 4096) return false;
            const void* left = At<const void*>(n, 0);
            const void* right = At<const void*>(n, 0x10);
            if (left && !At<uint8_t>(left, 0x19)) {
                if (sp >= 96) return false;
                stack[sp++] = left;
            }
            if (right && !At<uint8_t>(right, 0x19)) {
                if (sp >= 96) return false;
                stack[sp++] = right;
            }
            const void* action = At<const void*>(n, 0x28);
            if (!action) continue;
            auto entries = At<const void* const*>(action, 0x10);
            int ne = At<int>(action, 0x18);
            for (int i = 0; entries && i < ne && i < 64; ++i) {
                const void* e = entries[i];
                if (!e) continue;
                auto binds = At<const void* const*>(e, 0x10);
                int nb = At<int>(e, 0x18);
                for (int j = 0; binds && j < nb && j < 64; ++j) {
                    if (!binds[j]) continue;
                    int key = At<int>(binds[j], 0x10);
                    if (key >= VK_F13 && key < VK_F13 + kSpares) spares |= 1u << (key - VK_F13);
                    else if (key >= VK_LSHIFT && key <= VK_RMENU) sides |= 1u << (key - VK_LSHIFT);
                }
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool RefreshBound() {  // game thread
    const void* map = g_inputMap ? g_inputMap() : nullptr;
    uint32_t spares, sides;
    if (!map || !ReadBound(map, spares, sides)) return false;
    g_boundSpares = spares;
    g_boundSides = sides;
    return true;
}

// ---- ini ----

void Load() {
    int n = 0;
    std::string list;
    for (int i = 0; i < kSpares; ++i) {
        std::wstring s = config::GetString(kSection, SpareName(i).c_str());
        if (s.empty()) continue;
        size_t plus = s.find(L'+', 1);
        Combo c;
        if (plus != std::wstring::npos) {
            auto trim = [](std::wstring t) {
                while (!t.empty() && iswspace(t.back())) t.pop_back();
                while (!t.empty() && iswspace(t.front())) t.erase(t.begin());
                return t;
            };
            std::wstring mod = trim(s.substr(0, plus)), key = trim(s.substr(plus + 1));
            if (_wcsicmp(mod.c_str(), L"Shift") == 0) c.mod = kShift;
            else if (_wcsicmp(mod.c_str(), L"Ctrl") == 0 || _wcsicmp(mod.c_str(), L"Control") == 0) c.mod = kCtrl;
            else if (_wcsicmp(mod.c_str(), L"Alt") == 0) c.mod = kAlt;
            if (auto vk = config::ParseKey(key)) c.vk = static_cast<uint8_t>(*vk);
        }
        if (c.mod == kNone || c.vk == 0) {
            logger::Info("KeyCombos: [KeyCombos] {} = \"{}\" is not valid (expected e.g. Shift+1), ignored",
                         Narrow(SpareName(i)), Narrow(s));
            continue;
        }
        g_combos[i] = c;
        list += (n++ ? ", " : "") + Narrow(SpareName(i)) + " = " + ComboText(c);
    }
    logger::Info("KeyCombos: {} combos from DS2Fix.ini{}{}", n, n ? ": " : "", list);
}

void Save(const Combo (&combos)[kSpares]) {  // game thread
    for (int i = 0; i < kSpares; ++i) {
        if (combos[i].mod == kNone) {
            config::RemoveKey(kSection, SpareName(i).c_str());
        } else {
            std::string t = ComboText(combos[i]);
            config::SetString(kSection, SpareName(i).c_str(), std::wstring(t.begin(), t.end()));
        }
    }
}

// ---- key filter (raw input thread) ----

int FindCombo(Mod mod, int vk) {
    for (int i = 0; i < kSpares; ++i)
        if (g_combos[i].mod == mod && g_combos[i].vk == vk) return i;
    return -1;
}

bool ModInUse(Mod mod) {
    for (auto& c : g_combos)
        if (c.mod == mod) return true;
    return false;
}

// The combo's spare key, taking a free one for a new combo; -1 if none is free.
int Record(Mod mod, int vk) {
    int i = FindCombo(mod, vk);
    if (i >= 0) {
        logger::Info("KeyCombos: {} pressed in the key prompt, already on {}", ComboText({mod, static_cast<uint8_t>(vk)}),
                     Narrow(SpareName(i)));
        return i;
    }
    uint32_t bound = g_boundSpares;
    for (i = 0; i < kSpares; ++i) {
        if (g_combos[i].mod != kNone || (bound & (1u << i))) continue;
        g_combos[i] = {mod, static_cast<uint8_t>(vk)};
        g_dirty = true;
        logger::Info("KeyCombos: recorded {} as {}", ComboText(g_combos[i]), Narrow(SpareName(i)));
        return i;
    }
    logger::Info("KeyCombos: no free spare key (F13-F24 all used), {} binds the plain key",
                 ComboText({mod, static_cast<uint8_t>(vk)}));
    return -1;
}

// Keys that can take a modifier: not modifiers, Windows keys, the spare keys themselves, or keys the game refuses
// in the prompt (Esc cancels it; Backspace, Pause, Print Screen, Delete, Menu, Num Lock, numpad * + - /).
bool Eligible(int vk) {
    switch (vk) {
        case VK_ESCAPE: case VK_BACK: case VK_PAUSE: case VK_SNAPSHOT: case VK_DELETE: case VK_APPS:
        case VK_MULTIPLY: case VK_ADD: case VK_SUBTRACT: case VK_DIVIDE: case VK_NUMLOCK: case VK_LWIN:
        case VK_RWIN: case VK_SHIFT: case VK_CONTROL: case VK_MENU:
            return false;
        default:
            break;
    }
    if (vk >= VK_LSHIFT && vk <= VK_RMENU) return false;
    if (vk >= VK_F13 && vk <= VK_F24) return false;
    return vk > 0 && vk < 0xFF;
}

// Modifier side of a key event, -1 for other keys, -2 for the fake Shift Windows adds around some extended keys.
int SideOf(const RAWKEYBOARD& k) {
    switch (k.VKey) {
        case VK_SHIFT:
            if (k.Flags & RI_KEY_E0) return -2;
            return k.MakeCode == 0x36 ? 1 : 0;
        case VK_CONTROL:
            return (k.Flags & RI_KEY_E0) ? 3 : 2;
        case VK_MENU:
            return (k.Flags & RI_KEY_E0) ? 5 : 4;
        default:
            if (k.VKey >= VK_LSHIFT && k.VKey <= VK_RMENU) return k.VKey - VK_LSHIFT;
            return -1;
    }
}

void Hide(RAWKEYBOARD& k) {
    k.VKey = 0xFF;
    k.MakeCode = 0;
}

void ToSpare(RAWKEYBOARD& k, int spareVk) {  // keeps press / release
    k.VKey = static_cast<USHORT>(spareVk);
    k.MakeCode = static_cast<USHORT>(MapVirtualKeyW(spareVk, MAPVK_VK_TO_VSC));
    k.Flags &= ~(RI_KEY_E0 | RI_KEY_E1);
}

void ToPress(RAWKEYBOARD& k, int side) {  // a modifier side's press, given straight as VK_LSHIFT + side
    int vk = VK_LSHIFT + side;
    k.VKey = static_cast<USHORT>(vk);
    k.MakeCode = static_cast<USHORT>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    k.Flags = (vk == VK_RCONTROL || vk == VK_RMENU) ? RI_KEY_E0 : 0;
    k.Message = WM_KEYDOWN;
}

void Later(uint8_t vk, bool up, int ticks, double seconds) {
    if (g_laterCount < static_cast<int>(sizeof g_later / sizeof g_later[0]))
        g_later[g_laterCount++] = {vk, up, ticks, timing::Seconds() + seconds};
}

// Held only while Windows has the key physically down too: a release lost to a focus change must not leave the
// modifier "held" (see the top of the file).
bool Held(Mod mod) {
    for (int s = (mod - 1) * 2, end = s + 2; s < end; ++s)
        if (g_sides[s].st != Side::kUp && input::PhysicalKeyDown(VK_LSHIFT + s)) return true;
    return false;
}

void MarkUsed(Mod mod) {  // kNone = all modifiers
    for (int s = 0; s < 6; ++s)
        if (g_sides[s].st == Side::kWithheld && (mod == kNone || ModOf(s) == mod)) g_sides[s].st = Side::kUsed;
}

void ModifierEvent(RAWKEYBOARD& k, int side, bool up, bool recording) {
    SideState& s = g_sides[side];
    if (!up) {
        if (s.st == Side::kUp) {
            if (recording) s = {Side::kWithheld, true, {}, timing::Ms()};
            else if (ModInUse(ModOf(side)) && (g_boundSides & (1u << side))) s = {Side::kWithheld, false, {}, timing::Ms()};
            else s = {Side::kPassed, false, {}, timing::Ms()};
        }
        if (s.st == Side::kWithheld || s.st == Side::kUsed) Hide(k);  // key repeat included
        return;
    }
    SideState was = s;
    s = {};
    if (was.st == Side::kWithheld && (!was.rec || recording)) {
        // Nothing used it: the modifier on its own. Pressed now, released a couple of frames and kTapSeconds later
        // (the game reads key state once per frame and misses a press and release that arrive together).
        ToPress(k, side);
        Later(static_cast<uint8_t>(VK_LSHIFT + side), true, 2, kTapSeconds);
    } else if (was.st == Side::kWithheld || was.st == Side::kUsed) {
        Hide(k);  // the game never saw its press
    }
}

void KeyEvent(RAWKEYBOARD& k, bool up, bool recording, Send* now, int& n) {
    int vk = k.VKey;
    if (g_active[vk]) {  // release or key repeat of a key that went down as a spare key
        int spare = g_active[vk];
        ToSpare(k, spare);
        if (up) {
            g_active[vk] = 0;
            g_activeUp[vk].Reset();
        }
        return;
    }
    if (up) {
        g_plain[vk] = 0;
        return;
    }
    if (g_plain[vk]) return;  // key repeat of a key held before the modifier: stays that key
    if (recording) {
        Mod mod = Held(kCtrl) ? kCtrl : Held(kAlt) ? kAlt : Held(kShift) ? kShift : kNone;
        int i = mod != kNone && Eligible(vk) ? Record(mod, vk) : -1;
        if (i < 0) {  // a plain key: the game binds it
            g_plain[vk] = 1;
            g_promptSpare = 0;
            return;
        }
        g_promptSpare = VK_F13 + i;
        g_active[vk] = static_cast<uint8_t>(VK_F13 + i);
        g_activeUp[vk].Reset();
        ToSpare(k, VK_F13 + i);
        MarkUsed(kNone);
        return;
    }
    if (Eligible(vk)) {
        for (Mod mod : {kCtrl, kAlt, kShift}) {
            if (!Held(mod)) continue;
            int i = FindCombo(mod, vk);
            if (i < 0) continue;
            g_active[vk] = static_cast<uint8_t>(VK_F13 + i);
            g_activeUp[vk].Reset();
            ToSpare(k, VK_F13 + i);
            MarkUsed(mod);
            return;
        }
    }
    // Not a combo: held-back modifiers are for real, send their presses (right after this key).
    g_plain[vk] = 1;
    for (int s = 0; s < 6; ++s) {
        if (g_sides[s].st != Side::kWithheld || g_sides[s].rec) continue;
        g_sides[s].st = Side::kPassed;
        if (n < 6) now[n++] = {static_cast<uint8_t>(VK_LSHIFT + s), false, 0, 0};
    }
}

void SendKey(int vk, bool up) {
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = static_cast<WORD>(vk);
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | ((vk == VK_RCONTROL || vk == VK_RMENU) ? KEYEVENTF_EXTENDEDKEY : 0);
    in.ki.dwExtraInfo = kMarker;
    input::Send(in);
}

void OnKey(RAWKEYBOARD& k) {
    if (k.ExtraInformation == kMarker) return;  // sent by DS2Fix
    if (k.VKey == 0 || k.VKey >= 0xFF) return;
    int side = SideOf(k);
    if (side == -2) return;
    bool up = (k.Flags & RI_KEY_BREAK) != 0;
    bool recording = g_recording;
    Send now[6];
    int n = 0;
    {
        Lock lock;
        if (side >= 0) ModifierEvent(k, side, up, recording);
        else KeyEvent(k, up, recording, now, n);
    }
    for (int i = 0; i < n; ++i) SendKey(now[i].vk, now[i].up);
}

// ---- game thread ----

bool InMenu() { return framelimiter::Paused() || !hud::ActiveGearRoot(); }

void OnTick() {
    double secs = timing::Seconds();
    static double refreshAt = 0;
    if (secs >= refreshAt && !g_recording) {
        if (refreshAt != 0) RefreshBound();
        refreshAt = secs + kRefreshSeconds;
    }
    if (!g_recording) {
        g_notInMenu.Reset();
    } else {  // the prompt can only be open in a menu; don't stay in recording mode if it vanished
        if (g_notInMenu.Update(!InMenu(), secs, 60, kPromptGoneSeconds)) {
            g_recording = false;
            logger::Write("KeyCombos: key prompt gone without an answer, recording stopped");
        }
    }
    bool active = input::IsGameActive();
    Send out[24];
    int n = 0;
    bool save = false;
    Combo combos[kSpares];
    {
        Lock lock;
        uint64_t now = timing::Ms();
        // PhysicalKeyDown below is the physical key, also while another app is active: it only looks for keys up.
        static bool wasActive = true;
        if (wasActive && !active) {  // focus lost: releases now go to the other app; the game clears its own keys
            for (auto& st : g_sides) st = {};
            for (int vk = 0; vk < 256; ++vk) {
                g_plain[vk] = 0;
                g_plainUp[vk].Reset();
            }
        }
        wasActive = active;
        for (int s = 0; s < 6; ++s) {
            SideState& st = g_sides[s];
            if (st.st == Side::kWithheld && !st.rec && now - st.since >= kHoldMs) {  // held: it's for real
                if (active) {
                    st.st = Side::kPassed;
                    out[n++] = {static_cast<uint8_t>(VK_LSHIFT + s), false, 0, 0};
                } else {
                    st = {};
                }
            }
            if (st.st != Side::kUp) {  // up without its release event (lost to a focus change): forget it
                bool down = input::PhysicalKeyDown(VK_LSHIFT + s);
                if (st.up.Update(!down, secs, 3, kLostReleaseSeconds)) {
                    // The game got its press: release it there too (a release of a key it thinks is up does nothing).
                    if (st.st == Side::kPassed && active) out[n++] = {static_cast<uint8_t>(VK_LSHIFT + s), true, 0, 0};
                    st = {};
                }
            }
        }
        for (int vk = 1; vk < 256; ++vk)  // a plain key's release was lost: forget it
            if (g_plainUp[vk].Update(g_plain[vk] && !input::PhysicalKeyDown(vk), secs, 3, kLostReleaseSeconds))
                g_plain[vk] = 0;
        if (active) {  // a combo key's release was lost (focus change): release the spare key
            for (int vk = 1; vk < 256 && n < 16; ++vk) {
                if (!g_active[vk]) continue;
                if (g_activeUp[vk].Update(!input::PhysicalKeyDown(vk), secs, 3, kLostReleaseSeconds)) {
                    out[n++] = {g_active[vk], true, 0, 0};
                    g_active[vk] = 0;
                    g_activeUp[vk].Reset();
                }
            }
        }
        int kept = 0;
        for (int i = 0; i < g_laterCount; ++i) {
            if (--g_later[i].ticks > 0 || secs < g_later[i].at) {
                g_later[kept++] = g_later[i];
            } else if (active && n < 24) {
                out[n++] = g_later[i];
            }
        }
        g_laterCount = kept;
        if (g_dirty) {
            g_dirty = false;
            save = true;
            for (int i = 0; i < kSpares; ++i) combos[i] = g_combos[i];
        }
    }
    for (int i = 0; i < n; ++i) SendKey(out[i].vk, out[i].up);
    if (save) Save(combos);
}

using Request_t = void(__fastcall*)(void* menu, void* movie, void* callbackName, int row);

void __fastcall RequestDetour(void* menu, void* movie, void* callbackName, int row) {
    g_requestHook.call<void>(menu, movie, callbackName, row);
    RefreshBound();
    g_notInMenu.Reset();
    g_promptSpare = 0;
    g_recording = true;
}
}  // namespace

void OnRemapResponse() { g_recording = false; }

void OnKeyBindingsList() {
    if (!RefreshBound()) return;
    uint32_t bound = g_boundSpares;
    Lock lock;
    for (int i = 0; i < kSpares; ++i) {
        if (g_combos[i].mod == kNone || (bound & (1u << i))) continue;
        logger::Info("KeyCombos: {} ({}) is no longer bound, forgotten", Narrow(SpareName(i)), ComboText(g_combos[i]));
        g_combos[i] = {};
        g_dirty = true;
    }
}

bool Any() {
    Lock lock;
    for (auto& c : g_combos)
        if (c.mod != kNone) return true;
    return false;
}

int PromptSpare() { return g_promptSpare; }

bool PromptOpen() { return g_recording; }

namespace {
// Replaces whole-word occurrences of name (up to max of them) with label. Returns the number replaced.
int ReplaceWord(std::string& html, const std::string& name, const std::string& label, bool anyCase, int max) {
    if (name.empty()) return 0;
    auto eq = [anyCase](char a, char b) {
        return anyCase ? std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b))
                       : a == b;
    };
    int done = 0;
    for (size_t pos = 0; done < max && pos + name.size() <= html.size();) {
        size_t i = 0;
        while (i < name.size() && eq(html[pos + i], name[i])) ++i;
        size_t end = pos + name.size();
        bool word = i == name.size() && (pos == 0 || !std::isalnum(static_cast<unsigned char>(html[pos - 1]))) &&
                    (end >= html.size() || !std::isalnum(static_cast<unsigned char>(html[end])));
        if (!word) {
            ++pos;
            continue;
        }
        html.replace(pos, name.size(), label);
        pos += label.size();
        ++done;
    }
    return done;
}
}  // namespace

bool RewriteKeyText(std::string& html, const int* spares, int count) {
    Combo combos[kSpares];
    {
        Lock lock;
        for (int i = 0; i < kSpares; ++i) combos[i] = g_combos[i];
    }
    int changed = 0;
    // The game's names for a key Windows can't name: one per spare key this text is known to show, in order.
    static const char* const kNoName[] = {"Unlocalizable_Key", "Unknown_Key"};
    for (int k = 0; k < count; ++k) {
        int i = spares[k] - VK_F13;
        if (i < 0 || i >= kSpares) continue;
        std::string label = combos[i].mod != kNone ? ComboLabel(combos[i]) : Narrow(SpareName(i));
        for (const char* name : kNoName)
            if (int r = ReplaceWord(html, name, label, true, 1)) {
                changed += r;
                break;
            }
    }
    // Spare keys the game could name ("F13" on layouts that have it): unambiguous wherever they appear.
    for (int i = 0; i < kSpares; ++i) {
        bool listed = false;
        for (int k = 0; k < count; ++k) listed |= spares[k] == VK_F13 + i;
        if (combos[i].mod == kNone && !listed) continue;
        std::string label = combos[i].mod != kNone ? ComboLabel(combos[i]) : Narrow(SpareName(i));
        if (label == Narrow(SpareName(i))) continue;  // F13 without a combo stays F13
        changed += ReplaceWord(html, Narrow(SpareName(i)), label, false, 1 << 20);
        std::string win = HtmlEscape(WindowsKeyName(VK_F13 + i));
        if (win != Narrow(SpareName(i))) changed += ReplaceWord(html, win, label, false, 1 << 20);
    }
    return changed > 0;
}

bool RewriteKeyText(std::string& html) { return RewriteKeyText(html, nullptr, 0); }

void Install(const void* (*inputMap)()) {
    g_inputMap = inputMap;
    uintptr_t at = memory::Resolve(patches::kKeyRemapRequest);
    if (at)
        g_requestHook = safetyhook::create_inline(reinterpret_cast<void*>(at), reinterpret_cast<void*>(&RequestDetour));
    if (!g_requestHook) {
        logger::Write("KeyCombos: NOT applied (key prompt not found)");
        return;
    }
    Load();
    input::AddKeyFilter(OnKey);
    framelimiter::AddTickListener(OnTick);
    logger::Info("KeyCombos: hooked at {:#x}, Shift / Ctrl / Alt + key in the key prompt binds a combo (spare keys F13-F24)",
                 at);
}
}  // namespace fixes::keycombos
