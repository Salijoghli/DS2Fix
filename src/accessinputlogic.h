#pragma once
// Accessibility input options (fixes/accessinput.cpp applies them). Pure logic, unit tested
// (tests/test_accessinput.cpp) without a game.
//
//   latch      a held button as a toggle (lock-on on a controller)
//   mash       hold instead of button mashing (auto-repeat of a held mash button)
//   padremap   controller buttons swapped / reassigned before the game reads them, sticks swapped
//   aimassist  the aim camera's yaw / pitch eased toward the aimed enemy
//   autorun    keeps the move stick forward until cancelled
#include <string>
#include <string_view>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cwchar>

namespace accessinput {

// ---- latch: a held button as a toggle
namespace latch {
struct State {
    bool raw = false;  // the button as last seen
    bool on = false;   // the toggled state the game gets
};
// `allowed` false: the game gets the button as it is and the toggle is cleared (so leaving gameplay, or switching
// the option off, never leaves it held). Allowed: each press flips the toggle; releases do nothing.
inline bool Step(State& s, bool raw, bool allowed) {
    if (!allowed) {
        s.on = false;
        s.raw = raw;
        return raw;
    }
    if (raw && !s.raw) s.on = !s.on;
    s.raw = raw;
    return s.on;
}
}  // namespace latch

// ---- mash: holding the mash button counts as mashing, or no button is needed ([Controls] ButtonMashing)
namespace mash {
enum class Mode { Press, Hold, Automatic };  // Press = the game's
inline Mode ModeOf(std::wstring_view v) {
    auto is = [&](std::wstring_view name) {
        if (v.size() != name.size()) return false;
        for (size_t i = 0; i < v.size(); ++i) {
            wchar_t c = v[i] >= L'A' && v[i] <= L'Z' ? static_cast<wchar_t>(v[i] - L'A' + L'a') : v[i];
            if (c != name[i]) return false;
        }
        return true;
    };
    return is(L"hold") ? Mode::Hold : is(L"automatic") ? Mode::Automatic : Mode::Press;
}
constexpr double kPeriod = 0.1;  // one press every 0.1 s while held (10 per second, a quick human mash)
struct State {
    bool held = false;
    double nextAt = 0;
};
// held: the mash's button is down now; pressed: the game saw a real press of it this frame. True: count a press now.
// A real press restarts the wait, so tapping and holding mix without doubling up; a button already held when the
// prompt starts counts after one period.
inline bool Step(State& s, bool held, bool pressed, double now, double period = kPeriod) {
    if (!held) {
        s.held = false;
        return false;
    }
    if (pressed || !s.held) {
        s.held = true;
        s.nextAt = now + period;
        return false;
    }
    if (now + 1e-9 < s.nextAt) return false;
    s.nextAt = now + period;
    return true;
}
// The game's mash buttons (CharacterDoInteractiveDesc ButtonMashButton, desc +0x1E0): the player input bytes the mash
// update (0x1404AF690) reads as "pressed this frame", with the "held" byte right after each. 0 interact (context),
// 1 jump, 2 primary attack, 3 gear / power attack, 5 any of them; 4 none.
constexpr int kPressOffsets[4] = {0xA83, 0xA81, 0xA88, 0xA8C};
// Bit i set: kPressOffsets[i] counts for this mash button.
inline unsigned Candidates(int button) {
    if (button >= 0 && button <= 3) return 1u << button;
    if (button == 5) return 0xF;
    return 0;
}
// The press byte to set: the held button's; in Automatic without one the first that counts. -1 = none.
inline int PressOffset(Mode mode, unsigned candidates, int heldOffset) {
    if (heldOffset >= 0 || mode != Mode::Automatic) return heldOffset;
    for (int i = 0; i < 4; ++i)
        if (candidates & (1u << i)) return kPressOffsets[i];
    return -1;
}
}  // namespace mash

// ---- padremap: controller buttons as the game sees them
namespace padremap {
enum Button : int { A, B, X, Y, LB, RB, LT, RT, LS, RS, Back, Start, DUp, DDown, DLeft, DRight, kCount };
// Targets beyond the buttons.
constexpr int kSame = -1, kNone = -2, kAutoRun = -3;
// ini names (the [Controller] keys and the choice values), in Button order.
constexpr const wchar_t* kNames[kCount] = {L"A",  L"B",          L"X",         L"Y",    L"LB",     L"RB",
                                           L"LT", L"RT",         L"LeftStick", L"RightStick", L"Back", L"Start",
                                           L"DPadUp", L"DPadDown", L"DPadLeft",  L"DPadRight"};
// The buttons as the menus name them (the Controller tab's rows, short as on an Xbox pad), and as a row's value.
constexpr const char* kLabels[kCount] = {"A",        "B",          "X",          "Y",          "LB",      "RB",
                                         "LT",       "RT",         "LS click",   "RS click",   "Back",    "Start",
                                         "D-pad up", "D-pad down", "D-pad left", "D-pad right"};
constexpr const char* kValueNames[kCount] = {"A",  "B",  "X",        "Y",        "LB",   "RB",     "LT",     "RT",
                                             "LS click", "RS click", "Back", "Start", "D-up", "D-down", "D-left",
                                             "D-right"};
// The PlayStation names, while the game shows PlayStation button pictures (fixes/buttonart.cpp sets the flag).
constexpr const char* kPlayStationLabels[kCount] = {"Cross",    "Circle",     "Square",     "Triangle",   "L1",   "R1",
                                                    "L2",       "R2",         "L3",         "R3",         "Back", "Start",
                                                    "D-pad up", "D-pad down", "D-pad left", "D-pad right"};
inline std::atomic<bool> g_playStationNames{false};
inline const char* Label(int b) { return g_playStationNames ? kPlayStationLabels[b] : kLabels[b]; }
// A menu text written with the Xbox names (LB, RB, LT, RT as words of their own), as shown now. As long as before.
inline std::string Shown(std::string t) {
    if (!g_playStationNames) return t;
    auto word = [&](size_t i) { return i < t.size() && (std::isalnum(static_cast<unsigned char>(t[i])) || t[i] == '_'); };
    for (size_t i = 0; i + 1 < t.size(); ++i)
        if ((t[i] == 'L' || t[i] == 'R') && (t[i + 1] == 'B' || t[i + 1] == 'T') && !(i && word(i - 1)) && !word(i + 2))
            t[i + 1] = t[i + 1] == 'B' ? '1' : '2';
    return t;
}
// The game's own controller glyph of each button: a texture in its button icon packages (ui_buttons_xbox, _x360,
// _steam, _pc: one per platform, the same texture names in each), loaded as img://<package>/<texture>. The names are
// the ones the game's text button replacement (scripts.obsp, PlatformButtonTextReplacementItem) uses: the face buttons
// and the D-pad are numbered clockwise from the left (Face_0 = X, the primary attack; Face_3 = A, jump; DPAD_0 = left).
constexpr const char* kIcons[kCount] = {
    "ui_Button_Face_3",           "ui_Button_Face_2",           "ui_Button_Face_0", "ui_Button_Face_1",
    "ui_Button_Shoulder_L1_text", "ui_Button_Shoulder_R1_text", "ui_Button_Shoulder_L2_text",
    "ui_Button_Shoulder_R2_text", "ui_Button_L3",               "ui_Button_R3",     "ui_Button_Arrow_0",
    "ui_Button_Arrow_1",          "ui_Button_DPAD_1",           "ui_Button_DPAD_3", "ui_Button_DPAD_0",
    "ui_Button_DPAD_2"};

constexpr int kDPadAll = kCount;  // the D-pad as a whole, for an icon only
constexpr const char* IconName(int b) { return b == kDPadAll ? "ui_Button_DPAD" : kIcons[b]; }

// The game's pad icons are in memory only while the game shows pad prompts (its button package for the pad in use);
// on keyboard and mouse an img:// load of them gives the engine's 1 x 1 stand-in texture. The menus then draw a glyph of
// their own: the face buttons as a disc in the Xbox colour with the letter, the D-pad as a cross with the pressed arm
// lit, the rest as a key cap with the button's short name.
enum class GlyphShape { Face, Cap, DPad };
struct Glyph {
    GlyphShape shape;
    const char* text;  // Face / Cap: the letters
    uint32_t color;    // Face: the disc's colour
    int arm;           // DPad: 0 up, 1 right, 2 down, 3 left, -1 none
};
inline Glyph GlyphOf(int b) {
    if (g_playStationNames && b >= 0 && b <= RS) return {GlyphShape::Cap, kPlayStationLabels[b], 0, 0};
    switch (b) {
        case A: return {GlyphShape::Face, "A", 0x5DB82E, 0};
        case B: return {GlyphShape::Face, "B", 0xE0322B, 0};
        case X: return {GlyphShape::Face, "X", 0x2F7BE0, 0};
        case Y: return {GlyphShape::Face, "Y", 0xF2B500, 0};
        case kDPadAll: return {GlyphShape::DPad, "", 0, -1};
        case DUp: return {GlyphShape::DPad, "", 0, 0};
        case DRight: return {GlyphShape::DPad, "", 0, 1};
        case DDown: return {GlyphShape::DPad, "", 0, 2};
        case DLeft: return {GlyphShape::DPad, "", 0, 3};
        case LS: return {GlyphShape::Cap, "LS", 0, 0};
        case RS: return {GlyphShape::Cap, "RS", 0, 0};
        default: return {GlyphShape::Cap, b >= 0 && b < kCount ? kLabels[b] : "?", 0, 0};
    }
}

// XInput button bits (0 for the triggers, which are analog).
constexpr uint16_t kBits[kCount] = {0x1000, 0x2000, 0x4000, 0x8000, 0x0100, 0x0200, 0, 0,
                                    0x0040, 0x0080, 0x0020, 0x0010, 0x0001, 0x0002, 0x0004, 0x0008};
constexpr uint8_t kTriggerDown = 30;  // XINPUT_GAMEPAD_TRIGGER_THRESHOLD

// A [Controller] value: Same, None, AutoRun or a button name (case-insensitive). Unknown = Same.
inline int Parse(const wchar_t* v) {
    if (!v || !*v || _wcsicmp(v, L"Same") == 0) return kSame;
    if (_wcsicmp(v, L"None") == 0) return kNone;
    if (_wcsicmp(v, L"AutoRun") == 0) return kAutoRun;
    for (int i = 0; i < kCount; ++i)
        if (_wcsicmp(v, kNames[i]) == 0) return i;
    return kSame;
}

// How the menus show a row's value: "Same", "Nothing", "Auto-run" or the button's short name.
inline const char* ValueText(const wchar_t* v) {
    int t = Parse(v);
    return t == kSame ? "Same" : t == kNone ? "Nothing" : t == kAutoRun ? "Auto-run" : kValueNames[t];
}

// The button whose icon shows for button `row`'s value: the row's own for Same, -1 for None and AutoRun.
inline int ShownButton(int row, const wchar_t* v) {
    int t = Parse(v);
    return t == kSame ? row : t >= 0 ? t : -1;
}

struct Map {
    int target[kCount];
    bool swapSticks = false;
    Map() {
        for (int& t : target) t = kSame;
    }
    bool Identity() const {
        if (swapSticks) return false;
        for (int i = 0; i < kCount; ++i)
            if (target[i] != kSame && target[i] != i) return false;
        return true;
    }
};

struct Pad {  // the fields of XINPUT_GAMEPAD this needs
    uint16_t buttons = 0;
    uint8_t lt = 0, rt = 0;
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

inline uint32_t Pressed(const Pad& p) {  // bit i = Button i down
    uint32_t m = 0;
    for (int i = 0; i < kCount; ++i)
        if (kBits[i] && (p.buttons & kBits[i])) m |= 1u << i;
    if (p.lt > kTriggerDown) m |= 1u << LT;
    if (p.rt > kTriggerDown) m |= 1u << RT;
    return m;
}

struct State {
    bool active = false;     // the map applied on the last call
    uint32_t suppress = 0;   // buttons held when it switched on / off: ignored until released
    uint32_t last = 0;       // buttons down on the last call (for press edges)
};

// The pad as the game gets it. active: apply the map (gameplay); otherwise the pad passes as it is. A button held at
// the moment the map switches on or off is ignored until it is released, so it never reaches the game as another
// button's press (A held for a remapped jump must not confirm the menu that opens). autoRunPress: set when a button
// mapped to AutoRun was pressed now.
inline Pad Apply(State& s, const Map& m, const Pad& in, bool active, bool& autoRunPress) {
    autoRunPress = false;
    const uint32_t down = Pressed(in);
    if (active != s.active) {
        s.suppress |= down & s.last;  // held across the switch (a press that starts now is fine)
        s.active = active;
    }
    s.suppress &= down;  // released buttons count again
    const uint32_t pressedNow = down & ~s.last;
    s.last = down;
    const uint32_t use = down & ~s.suppress;
    Pad out = in;
    if (!active) {
        if (s.suppress) {
            for (int i = 0; i < kCount; ++i)
                if (s.suppress & (1u << i)) out.buttons &= static_cast<uint16_t>(~kBits[i]);
            if (s.suppress & (1u << LT)) out.lt = 0;
            if (s.suppress & (1u << RT)) out.rt = 0;
        }
        return out;
    }
    out.buttons = 0;
    out.lt = out.rt = 0;
    for (int i = 0; i < kCount; ++i) {
        int t = m.target[i] == kSame ? i : m.target[i];
        bool analog = (i == LT || i == RT);
        if (analog && !(s.suppress & (1u << i)) && t == i) {  // a trigger on itself keeps its analog value
            uint8_t v = i == LT ? in.lt : in.rt;
            (i == LT ? out.lt : out.rt) = std::max(i == LT ? out.lt : out.rt, v);
            continue;
        }
        if (!(use & (1u << i))) continue;
        if (t == kNone) continue;
        if (t == kAutoRun) {
            if (pressedNow & (1u << i)) autoRunPress = true;
            continue;
        }
        if (t == LT) out.lt = 255;
        else if (t == RT) out.rt = 255;
        else if (t >= 0 && t < kCount) out.buttons |= kBits[t];
    }
    if (m.swapSticks) {
        std::swap(out.lx, out.rx);
        std::swap(out.ly, out.ry);
    }
    return out;
}
}  // namespace padremap

// ---- autorun: the move stick held forward
namespace autorun {
// Keyboard move stick (the game's axes: y = back - forward, -1 = forward). Back cancels; otherwise forward, the
// left / right keys still steer. Returns false when it was cancelled.
inline bool KeyStick(float& x, float& y) {
    (void)x;
    if (y > 0.0f) return false;
    y = -1.0f;
    return true;
}
constexpr int16_t kPadBack = -16000;  // left stick pulled back this far cancels
// Controller left stick (XInput: +y = forward): full forward, left / right still steer.
inline bool PadStick(int16_t& lx, int16_t& ly) {
    (void)lx;
    if (ly < kPadBack) return false;
    ly = 32767;
    return true;
}
}  // namespace autorun

// ---- aimassist: the aim camera eased toward the aimed enemy
namespace aimassist {
constexpr float kRad = 0.017453293f;
constexpr float kLevel = 90.0f;          // the aim camera's pitch units: degrees from straight down, 90 = level
constexpr float kBodyLow = 20.0f;        // the part of the target the view may point at: from this high above its feet
constexpr float kBodyHigh = 160.0f;      // ... to this high (tall enemies: anywhere in between is "on" it)
constexpr float kMinDist = 60.0f, kMaxDist = 4000.0f;  // horizontal distance to the target
constexpr float kDeadDeg = 0.2f;         // closer than this: nothing to do

inline float Wrap180(float d) {
    while (d > 180.0f) d -= 360.0f;
    while (d < -180.0f) d += 360.0f;
    return d;
}
// The aim camera builds its matrix as rotation pitch-around-right then yaw-around-Z (rows right, up, back): back =
// (sin p sin y, -sin p cos y, cos p). The yaw that matrix was built with, in degrees (from the back row).
inline float YawOfBack(const float* back) { return std::atan2(back[0], -back[1]) / kRad; }
// The cone (degrees from the view) inside which a target is pulled, and the pull rate (per second), by strength 0..1.
inline float Cone(float strength) { return 6.0f + 6.0f * std::clamp(strength, 0.0f, 1.0f); }
inline float Rate(float strength) { return 2.0f + 8.0f * std::clamp(strength, 0.0f, 1.0f); }

struct Result {
    bool pull = false;      // in the cone: yaw / pitch were changed
    float dYaw = 0, dPitch = 0;  // the error before the pull (degrees)
};
// cam: the camera position; yaw / pitch: the aim camera's (degrees, game units); feet: the target's position (its
// feet). Moves yaw / pitch toward the target by the strength's rate over dt.
inline Result Step(const float* cam, float& yaw, float& pitch, const float* feet, float strength, float dt) {
    Result r;
    if (!(strength > 0.0f) || !(dt > 0.0f)) return r;
    const float dx = feet[0] - cam[0], dy = feet[1] - cam[1];
    const float h = std::hypot(dx, dy);
    if (!(h > kMinDist) || h > kMaxDist) return r;
    const float wantYaw = std::atan2(-dx, dy) / kRad;  // forward = (-sin y, cos y)
    r.dYaw = Wrap180(wantYaw - yaw);
    // Where the view ray passes the target's vertical line; pitch changes only when that is off its body.
    const float elev = (pitch - kLevel) * kRad;
    if (std::fabs(elev) > 1.5f) return r;
    const float rayZ = cam[2] + h * std::tan(elev);
    const float zt = std::clamp(rayZ, feet[2] + kBodyLow, feet[2] + kBodyHigh);
    const float wantPitch = kLevel + std::atan2(zt - cam[2], h) / kRad;
    r.dPitch = wantPitch - pitch;
    const float err = std::hypot(r.dYaw, r.dPitch);
    if (err > Cone(strength) || err < kDeadDeg) return r;
    const float k = 1.0f - std::exp(-Rate(strength) * std::min(dt, 0.1f));
    yaw += r.dYaw * k;
    pitch += r.dPitch * k;
    r.pull = true;
    return r;
}
}  // namespace aimassist

// ---- camera keys: keys that turn the camera like the mouse
namespace camkeys {
constexpr float kCountsPerSecond = 500.0f;  // mouse counts per second at speed 1.0
// Accumulates the movement for this frame; returns whole counts to send now (the rest is kept).
inline int Counts(float& carry, int dir, float speed, float dt) {
    if (!dir) {
        carry = 0.0f;
        return 0;
    }
    carry += dir * kCountsPerSecond * speed * std::clamp(dt, 0.0f, 0.1f);
    int n = static_cast<int>(carry);
    carry -= static_cast<float>(n);
    return n;
}
}  // namespace camkeys
}  // namespace accessinput
