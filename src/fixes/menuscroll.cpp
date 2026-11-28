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
// Description text boxes: on the Character page (Abilities row, Gear row, and a long lore description with its own
// scroll bar) the Up / Down presses moved the highlighted icon to the Gear row instead of scrolling the description.
// There, while the pointer is over the description (or its scroll bar) and the text is longer than the box, the
// wheel scrolls the text directly and sends no arrow press; with the pointer elsewhere the wheel moves the selection
// as before. Right stick and W / S are unchanged. The pointer comes from the movie (box._xmouse / _ymouse: the game
// feeds the mouse to its menus, the world map clicks use _root._xmouse).
// Which window is in front on that page: when the character menu opens, the WindowManager's active window is the
// menu itself, ui_inventory/charactermenu, whichever page it opens on (the game remembers the last tab,
// CharacterLastTabID); only switching tabs puts the page's own window, ui_inventory/CharacterMenu_Character, in
// front (a session that opened the menu on the Character page logged only "menu window: ui_inventory/charactermenu",
// and the first fix, keyed on CharacterMenu_Character alone, never ran there). Both windows count (kDescWindows).
// The page's movie is then picked by its _root._url (CharacterMenu_Character); movies that are another page
// (inventory, skills, ... when the menu opens on one of them) are skipped, by URL or, without one, by layout.
// The description is the game's com.darksiders.components.ScrollingTextBox (the same component as the inventory's
// More Info text, the skill description on the Skills page and the quest text in the Chronicle), scrolled the way
// the component scrolls itself (textscroll.h). The Character movie has not been dumped, so the box is found at run
// time: every ScrollingTextBox registers with its movie's CLIK InputDelegate
// (_global.gfx.managers.InputDelegate._instance._listeners.input[i].listenerObject), and its _target gives its
// path. If that finds none, a few likely paths are tried (the Skills page's is
// _root.m_PageMC.m_Info.m_DescriptionText). Only the Character page does this: on Skills and in the Chronicle the
// description sits next to a skill tree / quest list the wheel already moves through, and those pages stay as they
// were.
//
// Test (developer): an empty file DS2Fix_menuscrolltest in the game folder (deleted at start) makes the DLL move the
// pointer onto the description once it is found and log the text's scroll position before and after every wheel
// notch ("MenuScrollTest: ..."); the wheel itself comes from outside (tools/play.ps1 wheel:<n>).

#include "fixes/menuscroll.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <algorithm>
#include <cctype>
#include <cmath>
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
// Menu windows in front while the Character page shows (the menu itself when it opens on the page, the page's own
// window after switching tabs). Its description is scrolled by the wheel while the pointer is over it.
constexpr const char* kDescWindows[] = {"ui_inventory/charactermenu", "ui_inventory/CharacterMenu_Character"};
// The Character page's movie, by _root._url (lower case), and the other pages' movies, which are never searched.
constexpr const char* kPageUrl = "charactermenu_character";
constexpr const char* kOtherPageUrls[] = {"charactermenu_inventory", "charactermenu_skills", "charactermenu_options",
                                          "charactermenu_movelist",  "charactermenu_gamedata", "chronicle"};
// Without a URL: the inventory (item panel) and skills (skill tree drop-down) layouts.
constexpr const char* kOtherPageClips[] = {"_root.m_PageMC.m_ItemSelection", "_root.m_PageMC.m_DropdownMenu"};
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
    std::string movies[8];         // movies searched so far, for the log ("url: what was found")
    int movieCount = 0;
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

// The movie's _root._url in lower case ("" if it has none).
std::string MovieUrl(void* root) {
    std::string url;
    if (!gfx::GetString(root, "_root._url", url)) return {};
    for (char& c : url) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return url;
}

// Notes a searched movie for the "no description text box found" line (each URL once).
void NoteMovie(const std::string& url, const char* what) {
    std::string entry = (url.empty() ? std::string("(no url)") : url) + ": " + what;
    for (int i = 0; i < g_desc.movieCount; ++i)
        if (g_desc.movies[i] == entry) return;
    if (g_desc.movieCount < 8) g_desc.movies[g_desc.movieCount++] = entry;
}

// A movie that is another character menu page (searched for nothing).
bool OtherPage(void* root, const std::string& url) {
    for (const char* u : kOtherPageUrls)
        if (url.find(u) != std::string::npos) return true;
    if (!url.empty()) return false;
    double v;
    for (const char* clip : kOtherPageClips)
        if (Num(root, std::string(clip) + "._visible", v)) return true;
    return false;
}

void Probe(void* root) {
    g_desc.boxes = 0;
    std::string url = MovieUrl(root);
    bool page = url.find(kPageUrl) != std::string::npos;
    if (!page && OtherPage(root, url)) {
        NoteMovie(url, "another page");
        return;
    }
    FindRegisteredBoxes(root);
    bool registered = g_desc.boxes > 0;
    if (!registered)
        for (const char* p : kDescGuesses)
            if (IsTextBox(root, p)) AddBox(p);
    if (g_desc.boxes == 0) {
        NoteMovie(url, page ? "Character page, no text box" : "no text box");
        return;
    }
    g_desc.root = root;
    std::string list;
    for (int i = 0; i < g_desc.boxes; ++i) list += (i ? ", " : "") + g_desc.box[i];
    logger::Info("MenuScroll: {}: description text box found in {} ({}): {}", g_desc.window,
                 url.empty() ? "a movie without a URL" : url, registered ? "InputDelegate" : "known path", list);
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

// ---- Test (flag file DS2Fix_menuscrolltest) ----------------------------------------------------------------------
// Moves the pointer onto the found description in small relative mouse moves, steering on the box's own _xmouse /
// _ymouse (the pixels per box unit are measured from each move), then logs the scroll position around every wheel
// notch. Game thread.
struct TestState {
    bool on = false;
    bool placed = false;    // pointer reached the description
    int steps = 0;
    uint64_t nextFrame = 0;
    double lastX = 0, lastY = 0, sentX = 0, sentY = 0;
    double gainX = 1, gainY = 1;  // screen px per box unit
    bool moved = false;
};
TestState g_test;

void SendMouseMove(long dx, long dy) {
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    input::Send(in);
}

double TextY(void* root, const std::string& b) {
    double y = 0;
    Num(root, b + ".m_Text._y", y);
    return y;
}

void TestDraw(void* root) {
    if (!g_test.on || g_desc.boxes == 0) return;
    const std::string& b = g_desc.box[0];
    if (g_desc.over >= 0) {
        if (!g_test.placed) {
            g_test.placed = true;
            double th = 0, base = 0;
            Num(root, b + ".m_Text._height", th);
            Num(root, b + ".m_BaseHeight", base);
            logger::Info("MenuScrollTest: pointer over the description after {} moves: text y {:.1f} (range {:.1f}, "
                         "text {:.1f} px in a {:.1f} px box)",
                         g_test.steps, TextY(root, b), textscroll::Range(th, base), th, base);
        }
        return;
    }
    if (g_test.placed || g_frame < g_test.nextFrame) return;
    if (g_test.steps >= 60) {
        if (g_test.steps++ == 60) logger::Info("MenuScrollTest: FAIL: pointer never got over the description");
        return;
    }
    double mx, my, tx, tw, base, ys = 100;
    if (!Num(root, b + "._xmouse", mx) || !Num(root, b + "._ymouse", my) || !Num(root, b + ".m_Text._x", tx) ||
        !Num(root, b + ".m_Text._width", tw) || !Num(root, b + ".m_BaseHeight", base))
        return;
    Num(root, b + "._yscale", ys);
    double h = ys > 1 ? base * 100 / ys : base;
    if (g_test.moved) {  // measure what the last move did
        double ox = mx - g_test.lastX, oy = my - g_test.lastY;
        if (std::fabs(ox) > 1 && std::fabs(g_test.sentX) > 2) g_test.gainX = std::clamp(g_test.sentX / ox, 0.1, 20.0);
        if (std::fabs(oy) > 1 && std::fabs(g_test.sentY) > 2) g_test.gainY = std::clamp(g_test.sentY / oy, 0.1, 20.0);
    }
    double cx = tx + tw / 2, cy = h / 3;
    double dx = std::clamp((cx - mx) * g_test.gainX, -300.0, 300.0);
    double dy = std::clamp((cy - my) * g_test.gainY, -300.0, 300.0);
    if (g_test.steps % 10 == 0)
        logger::Info("MenuScrollTest: move {}: pointer at ({:.1f}, {:.1f}) in the box, target ({:.1f}, {:.1f}), "
                     "sending ({:.0f}, {:.0f})",
                     g_test.steps, mx, my, cx, cy, dx, dy);
    g_test.lastX = mx;
    g_test.lastY = my;
    g_test.sentX = dx;
    g_test.sentY = dy;
    g_test.moved = true;
    ++g_test.steps;
    g_test.nextFrame = g_frame + 4;
    SendMouseMove(static_cast<long>(dx), static_cast<long>(dy));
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
    if (g_test.on)
        logger::Info("MenuScrollTest: wheel {} notch(es): text y {:.1f} -> {:.1f} (read back {:.1f}), scroll bar {:.1f}",
                     notches, ty, y, TextY(root, b), textscroll::ScrollbarPosition(y, th, base));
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
                std::string seen;
                for (int i = 0; i < g_desc.movieCount; ++i) seen += (i ? "; " : "") + g_desc.movies[i];
                logger::Info("MenuScroll: {}: no description text box found; the wheel moves the selection there "
                             "(movies searched: {})",
                             g_desc.window, seen.empty() ? "none drawn" : seen);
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
    TestDraw(root);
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
    if (g_test.on) {  // place the pointer again on the next page
        bool on = g_test.on;
        g_test = TestState();
        g_test.on = on;
        logger::Info("MenuScrollTest: description window {}", w ? w : "none");
    }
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
            if (menu && g_test.on)
                logger::Info("MenuScrollTest: wheel {} notch(es) sent as arrow presses (window {})", wheelNotches,
                             gamestate::ActiveWindowName());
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

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_menuscrolltest";
    if (GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileW(flag.c_str());  // one run
        g_test.on = true;
        logger::Write("MenuScrollTest: on (moves the pointer onto the Character page description once found)");
    }
    g_lastWheel = input::WheelTotal();
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    input::AddKeyFilter(OnKey);
    logger::Write("MenuScroll: installed (mouse wheel, right stick and W / S scroll menus)");
}
}  // namespace fixes::menuscroll
