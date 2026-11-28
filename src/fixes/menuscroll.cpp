// Mouse wheel, right stick and W / S scrolling in the game's menus.
//
// The menus' lists scroll with the arrow keys / D-pad but ignore the mouse wheel: the scroll bar has to be
// dragged. While a menu is open, DS2Fix turns each wheel notch into an Up / Down arrow key press (and the right
// stick on a controller into the same presses: one on a push, repeating while held, faster when pushed all the
// way), so the highlighted row moves and the list follows it. W and S do the same as Up and Down (an extra arrow
// press after each W / S press, key repeat included); W / S themselves still reach the game.
//
// Nothing of this runs while the Key Bindings prompt waits for a key: the prompt binds the first key press it
// gets, so S bound as itself and then its extra Down press bound the action again, to the arrow (which the game
// names "Num 2": it looks key names up by scan code without the extended bit, 0x14016E5B0, so the arrow keys read
// as the numpad keys; the presses sent here do carry KEYEVENTF_EXTENDEDKEY and reach the game as arrow keys).
//
// Why not deliver a real wheel event: the game's CLIK lists do have wheel handlers, but the game never passes the
// wheel to Scaleform, and the menu screens are stacked movies (background, header, list) whose full-screen layers
// sit on top of the list, so calling the handlers under the pointer from outside doesn't reach it.
//
// "A menu is open" = gamestate::InMenu(): the game is paused (pause menu, character / inventory / options screens),
// not in the world (main menu, no gameplay HUD), or a menu window is in front (merchant, Vulgrim, trainer, tome,
// chronicle: these don't pause the game). Not cutscenes or NPC dialogue. Skipped where the wheel already does something: gameplay (gear switching), the world map
// (zoom), the radial menu (stepping through items), the inventory item grid (user request: the presses moved the
// grid while "More Info" was open; the possessed weapon sacrifice list in it does scroll), and the DS2Fix menu.
//
// Description text boxes: on the Character page (ui_inventory/CharacterMenu_Character: Abilities row, Gear row, and
// a long lore description with its own scroll bar) the Up / Down presses moved the highlighted icon to the Gear row
// instead of scrolling the description. There, while the pointer is over the description (or its scroll bar) and
// the text is longer than the box, the wheel scrolls the text directly and sends no arrow press; with the pointer
// elsewhere the wheel moves the selection as before. Right stick and W / S are unchanged. The pointer comes from
// the movie (box._xmouse / _ymouse: the game feeds the mouse to its menus, the world map clicks use _root._xmouse).
// The description is the game's com.darksiders.components.ScrollingTextBox (the same component as the inventory's
// More Info text, the skill description on the Skills page and the quest text in the Chronicle), scrolled the way
// the component scrolls itself (textscroll.h). The Character movie has not been dumped, so the box is found at run
// time: every ScrollingTextBox registers with its movie's CLIK InputDelegate
// (_global.gfx.managers.InputDelegate._instance._listeners.input[i].listenerObject), and its _target gives its
// path. If that finds none, a few likely paths are tried (the Skills page's is
// _root.m_PageMC.m_Info.m_DescriptionText). Only the Character page does this (kDescWindows): on Skills and in the
// Chronicle the description sits next to a skill tree / quest list the wheel already moves through, and those pages
// stay as they were.

#include "fixes/menuscroll.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <xinput.h>

#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/keycombos.h"
#include "fixes/radialmenu.h"
#include "fixes/worldmap.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "textscroll.h"
#include "timing.h"

namespace fixes::menuscroll {
namespace {
// Each half of a press (key down, then key up before the next press) lasts at least one frame and at least this
// long: one frame each at 60 fps as before, a few frames at 144-240 fps so the game can't miss either half.
constexpr double kPhaseSeconds = 0.015;

long g_lastWheel = 0;  // game thread
int g_pending = 0;     // queued presses: + = Up, - = Down (game thread)
std::atomic<int> g_keyNotches{0};  // W / S presses from the window thread
WORD g_heldScan = 0;   // arrow currently held down by us (0 = none)
timing::Sustain g_phase;  // how long the current half (down, or up after a release) has lasted
bool g_inPhase = false;   // a press or its release gap is running

// Right stick up/down on the first controller as notches. Reads XInput directly (the game's own reads are
// unchanged; idle while another window is active); a disconnected controller is only re-checked every 2 s, since
// polling an empty slot is slow.
int PadNotches() {
    static uint64_t retryAt = 0, nextRepeat = 0;
    static int held = 0;  // -1 / 0 / +1
    uint64_t now = timing::Ms();  // GetTickCount64's 15.6 ms steps would make the 70 ms repeat uneven
    if (now < retryAt) return 0;
    XINPUT_STATE st = {};
    if (input::ReadPad(0, &st) != ERROR_SUCCESS) {
        retryAt = now + 2000;
        held = 0;
        return 0;
    }
    int y = st.Gamepad.sThumbRY;  // + = up
    int dir = y > 16000 ? 1 : y < -16000 ? -1 : 0;
    if (dir == 0) {
        held = 0;
        return 0;
    }
    bool full = y > 30000 || y < -30000;
    if (dir != held) {  // fresh push: one step now, repeat after a pause
        held = dir;
        nextRepeat = now + 350;
        return dir;
    }
    if (now < nextRepeat) return 0;
    nextRepeat = now + (full ? 70 : 140);
    return dir;
}

void SendArrow(WORD scan, bool up) {
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = scan;
    in.ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_EXTENDEDKEY | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void StartPhase(double now) {
    g_phase.Reset();
    g_phase.Update(true, now, 2, kPhaseSeconds);  // this frame is the phase's first
    g_inPhase = true;
}

// ---- Description text boxes (game thread) ------------------------------------------------------------------------
// Menu windows whose ScrollingTextBox description the wheel scrolls while the pointer is over it.
constexpr const char* kDescWindows[] = {"ui_inventory/CharacterMenu_Character"};
// Fallback paths when the InputDelegate lookup finds nothing (the Skills page's layout first).
constexpr const char* kDescGuesses[] = {
    "_root.m_PageMC.m_Info.m_DescriptionText", "_root.m_PageMC.m_DescriptionText",
    "_root.m_PageMC.m_Description",            "_root.m_PageMC.m_Info.m_Description",
    "_root.m_DescriptionText",
};
constexpr const char* kListeners = "_global.gfx.managers.InputDelegate._instance._listeners.input";
constexpr int kMaxBoxes = 4;
constexpr double kHoverMargin = 6;  // px around the box and its scroll bar that still count as "over"

std::atomic<DWORD> g_gameThread{0};
uint64_t g_frame = 0;  // OnTick count
struct DescState {
    const char* window = nullptr;  // kDescWindows entry in front, nullptr = none
    void* root = nullptr;          // movie root that holds the boxes (only touched while it is being drawn)
    std::string box[kMaxBoxes];
    int boxes = 0;
    uint64_t probedFrame = 0;      // last frame the drawn movies were searched (0 = never)
    int probes = 0;
    int over = -1;                 // box under the pointer with text to scroll, as of overFrame
    uint64_t overFrame = 0;
    int notches = 0;               // wheel notches for box `over` (+ = up)
    bool loggedNone = false;
};
DescState g_desc;
bool g_loggedScroll = false, g_loggedMiss = false;  // once per session

const char* DescWindow() {
    const char* name = gamestate::ActiveWindowName();
    for (const char* w : kDescWindows)
        if (_stricmp(name, w) == 0) return w;
    return nullptr;
}

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }

// A ScrollingTextBox: has the component's own members.
bool IsTextBox(void* root, const std::string& path) {
    double v;
    return Num(root, path + ".m_BaseHeight", v) && Num(root, path + ".m_ScrollSpeed", v) &&
           Num(root, path + ".m_Text._height", v);
}

void AddBox(const std::string& path) {
    if (g_desc.boxes >= kMaxBoxes) return;
    for (int i = 0; i < g_desc.boxes; ++i)
        if (g_desc.box[i] == path) return;
    g_desc.box[g_desc.boxes++] = path;
}

// Every ScrollingTextBox the movie has registered with its InputDelegate, by its _target path.
void FindRegisteredBoxes(void* root) {
    double n = 0;
    if (!Num(root, std::string(kListeners) + ".length", n)) return;
    int count = n > 32 ? 32 : static_cast<int>(n);
    for (int i = 0; i < count; ++i) {
        char obj[160];
        std::snprintf(obj, sizeof obj, "%s.%d.listenerObject", kListeners, i);
        if (!IsTextBox(root, obj)) continue;
        std::string target, path;
        if (gfx::GetString(root, (std::string(obj) + "._target").c_str(), target))
            path = textscroll::TargetToPath(target);
        AddBox(!path.empty() && IsTextBox(root, path) ? path : std::string(obj));
    }
}

void Probe(void* root) {
    g_desc.boxes = 0;
    FindRegisteredBoxes(root);
    bool registered = g_desc.boxes > 0;
    if (!registered)
        for (const char* p : kDescGuesses)
            if (IsTextBox(root, p)) AddBox(p);
    if (g_desc.boxes == 0) return;
    g_desc.root = root;
    std::string list;
    for (int i = 0; i < g_desc.boxes; ++i) list += (i ? ", " : "") + g_desc.box[i];
    logger::Info("MenuScroll: {}: description text box found ({}): {}", g_desc.window,
                 registered ? "InputDelegate" : "known path", list);
}

// The clip and all its parents are visible (only the clip itself for a path that isn't under _root).
bool Shown(void* root, const std::string& path) {
    if (path.rfind("_root.", 0) != 0) {
        double v = 0;
        return Num(root, path + "._visible", v) && v != 0;
    }
    for (size_t dot = path.find('.');; dot = path.find('.', dot + 1)) {
        std::string clip = dot == std::string::npos ? path : path.substr(0, dot);
        double v = 0;
        if (clip != "_root" && (!Num(root, clip + "._visible", v) || v == 0)) return false;
        if (dot == std::string::npos) return true;
    }
}

// Pointer over the box's visible text (box coordinates: the text field's x extent, 0 .. m_BaseHeight down) or over
// its scroll bar (scroll bar coordinates).
bool PointerOver(void* root, const std::string& b) {
    double mx, my, tx, tw, base, ys = 100;
    if (!Num(root, b + "._xmouse", mx) || !Num(root, b + "._ymouse", my) || !Num(root, b + ".m_Text._x", tx) ||
        !Num(root, b + ".m_Text._width", tw) || !Num(root, b + ".m_BaseHeight", base))
        return false;
    Num(root, b + "._yscale", ys);
    double h = ys > 1 ? base * 100 / ys : base;  // m_BaseHeight is the box's _height (parent units)
    if (textscroll::Inside(mx, my, tx, 0, tw, h, kHoverMargin)) return true;
    double sx, sy, sw, sh, sxs = 100, sys = 100, sv = 0;
    std::string sb = b + ".m_Scrollbar";
    if (!Num(root, sb + "._visible", sv) || sv == 0 || !Num(root, sb + "._xmouse", sx) ||
        !Num(root, sb + "._ymouse", sy) || !Num(root, sb + "._width", sw) || !Num(root, sb + "._height", sh))
        return false;
    Num(root, sb + "._xscale", sxs);
    Num(root, sb + "._yscale", sys);
    return textscroll::Inside(sx, sy, 0, 0, sxs > 1 ? sw * 100 / sxs : sw, sys > 1 ? sh * 100 / sys : sh,
                              kHoverMargin);
}

void Scroll(void* root, const std::string& b, int notches) {
    double th, base, ty;
    if (!Num(root, b + ".m_Text._height", th) || !Num(root, b + ".m_BaseHeight", base) ||
        !Num(root, b + ".m_Text._y", ty))
        return;
    if (textscroll::Range(th, base) <= 0) return;
    double y = textscroll::ScrolledY(ty, th, base, notches);
    gfx::SetNumber(root, (b + ".m_Text._y").c_str(), y);
    gfx::SetNumber(root, (b + ".m_Scrollbar.position").c_str(), textscroll::ScrollbarPosition(y, th, base));
    if (!g_loggedScroll) {
        g_loggedScroll = true;
        logger::Info("MenuScroll: {}: mouse wheel scrolls the description ({}; text {:.0f} px in a {:.0f} px box)",
                     g_desc.window, b, th, base);
    }
}

void DescDraw(void* root) {
    if (!g_desc.root) {
        // Search the drawn movies on one frame in 15 until the box is found (the page may still be building).
        if (g_desc.probedFrame != g_frame) {
            if (g_desc.probedFrame && g_frame - g_desc.probedFrame < 15) return;
            g_desc.probedFrame = g_frame;
            if (++g_desc.probes == 40 && !g_desc.loggedNone) {
                g_desc.loggedNone = true;
                logger::Info("MenuScroll: {}: no description text box found; the wheel moves the selection there",
                             g_desc.window);
            }
        }
        Probe(root);
        if (!g_desc.root) return;
    }
    if (root != g_desc.root) return;
    if (!IsTextBox(root, g_desc.box[0])) {  // the movie was replaced: search again
        g_desc.root = nullptr;
        g_desc.boxes = 0;
        g_desc.over = -1;
        return;
    }
    if (g_desc.notches != 0 && g_desc.over >= 0 && g_desc.over < g_desc.boxes)
        Scroll(root, g_desc.box[g_desc.over], g_desc.notches);
    g_desc.notches = 0;
    g_desc.over = -1;
    for (int i = 0; i < g_desc.boxes; ++i) {
        const std::string& b = g_desc.box[i];
        double th = 0, base = 0;
        if (!Num(root, b + ".m_Text._height", th) || !Num(root, b + ".m_BaseHeight", base) ||
            textscroll::Range(th, base) <= 0 || !Shown(root, b) || !PointerOver(root, b))
            continue;
        g_desc.over = i;
        g_desc.overFrame = g_frame;
        break;
    }
}

bool SafeDescDraw(void* root) {
    __try {
        DescDraw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Every movie draw: on a kDescWindows page, find the description and note whether the pointer is over it.
void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed) || !g_desc.window) return;
    static bool failed = false;
    if (failed) return;
    if (!SafeDescDraw(root)) {
        failed = true;  // off for the session
        g_desc.root = nullptr;
        g_desc.over = -1;
        logger::Write("MenuScroll: exception while reading a description text box; description scrolling off");
    }
}

// Start of the frame: which page is in front (a new page starts a new search).
void DescTick() {
    const char* w = DescWindow();
    if (w == g_desc.window) return;
    g_desc = DescState();
    g_desc.window = w;
}

// Last frame's pointer was over a description with text to scroll.
bool OverDescription() { return g_desc.window && g_desc.over >= 0 && g_frame - g_desc.overFrame <= 2; }

bool MenuOpen() {
    if (input::Blocked() || radialmenu::Open() || worldmap::IsOpen() || keycombos::PromptOpen()) return false;
    // Inventory grid: the wheel would move the grid under "More Info". Except the possessed weapon upgrade's
    // sacrifice list, which has no other wheel use.
    if (itemhelp::InventoryOpen()) return itemhelp::FeedListOpen();
    return gamestate::InMenu();
}

// Window thread: W / S in a menu queue an Up / Down press.
void OnKey(RAWKEYBOARD& k) {
    if (k.Flags & RI_KEY_BREAK) return;
    if (k.VKey != 'W' && k.VKey != 'S') return;
    if (!MenuOpen()) return;
    g_keyNotches += k.VKey == 'W' ? 1 : -1;
}

// Game thread, start of every frame. A press is held down for a while, then released, and the next one waits a while
// after the release (the game reads key state once per frame and would miss a press and release that arrive
// together, or a release and the next press). "A while" = at least one frame and kPhaseSeconds: counting frames
// alone made a press only ~4 ms long at 240 fps.
void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    ++g_frame;
    DescTick();
    double now = timing::Seconds();
    bool phaseDone = !g_inPhase || g_phase.Update(true, now, 2, kPhaseSeconds);
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    int notches = PadNotches() + g_keyNotches.exchange(0);
    bool menu = MenuOpen();
    if (dw <= -120 || dw >= 120) {
        g_lastWheel = wheel - dw % 120;
        int wheelNotches = static_cast<int>(dw / 120);
        if (menu && OverDescription()) {
            g_desc.notches += wheelNotches;  // scrolled by the page's next draw; no arrow press
        } else {
            notches += wheelNotches;
            if (menu && g_desc.root && !g_loggedMiss) {
                g_loggedMiss = true;
                logger::Info("MenuScroll: {}: wheel with the pointer off the description: moves the selection",
                             g_desc.window);
            }
        }
    }
    if (menu) g_pending += notches;
    else g_pending = 0;
    if (!phaseDone) return;
    g_inPhase = false;
    if (g_heldScan) {
        SendArrow(g_heldScan, true);
        g_heldScan = 0;
        StartPhase(now);  // the gap before the next press
        return;
    }
    if (!menu || g_pending == 0) return;
    g_heldScan = g_pending > 0 ? 0x48 : 0x50;  // Up / Down
    g_pending += g_pending > 0 ? -1 : 1;
    SendArrow(g_heldScan, false);
    StartPhase(now);
}
}  // namespace

void Install() {
    g_lastWheel = input::WheelTotal();
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    input::AddKeyFilter(OnKey);
    logger::Write("MenuScroll: installed (mouse wheel, right stick and W / S scroll menus)");
}
}  // namespace fixes::menuscroll
