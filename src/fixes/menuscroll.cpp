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
// (zoom), the radial menu (stepping through items), the inventory item grid (requested: the presses moved the
// grid while "More Info" was open; the possessed weapon sacrifice list in it does scroll), the DS2Fix menu, and the
// Mod Settings page on a tab that scrolls (the wheel scrolls its rows there: menu::modpage::OwnsWheel).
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
// _root.m_PageMC.m_Info.m_DescriptionText). The Character and Skills pages do this (the Chronicle's quest text sits
// next to a quest list the wheel already moves through and stays as it was).
// Skills page (reported in play: a long skill description such as Frenzy could not be scrolled at all with mouse and
// keyboard): the component scrolls only on D-pad input, and there the D-pad / arrows (and DS2Fix's wheel and right
// stick presses) move through the skill tree instead; its scroll bar's thumb did not drag either. Now, on both pages:
//   - the wheel over the description (or its scroll bar) scrolls it;
//   - pressing the left button on the scroll bar and dragging moves the text with the pointer (DragFraction);
//   - Page Up / Page Down scroll the shown description by most of a box;
//   - on the Skills page the right stick scrolls the shown description (no arrow presses there: the tree has the
//     D-pad / left stick).
// Every way sets m_Text._y and m_Scrollbar.position as the component does, so its own scrolling agrees.
// The menu opens on whichever tab was last used, so the boxes are searched in every drawn movie of either page (up
// to kMaxRoots movies); a box only counts while it and its parents are visible.
//
// Log: the first wheel notch in every active window / dialog (overlay window) combination says what the wheel did
// there ("MenuScroll: wheel in ui_merchant/merchantmenu: Up / Down arrow presses ..."), up to 60 lines a session.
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
#include "menu/modpage.h"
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
constexpr const char* kDescWindows[] = {"ui_inventory/charactermenu", "ui_inventory/CharacterMenu_Character",
                                       "ui_inventory/CharacterMenu_Skills"};
// The pages' movies, by _root._url (lower case), and the other pages' movies, which are never searched.
constexpr const char* kPageUrls[] = {"charactermenu_character", "charactermenu_skills"};
constexpr const char* kSkillsUrl = "charactermenu_skills";
constexpr const char* kSkillsBox = "_root.m_PageMC.m_Info.m_DescriptionText";  // the Skills page's description
constexpr const char* kOtherPageUrls[] = {"charactermenu_inventory", "charactermenu_options", "charactermenu_movelist",
                                          "charactermenu_gamedata", "chronicle"};
// Without a URL: the inventory (item panel) layout.
constexpr const char* kOtherPageClips[] = {"_root.m_PageMC.m_ItemSelection"};
// Fallback paths when the InputDelegate lookup finds nothing (the Skills page's layout first).
constexpr const char* kDescGuesses[] = {
    "_root.m_PageMC.m_Info.m_DescriptionText", "_root.m_PageMC.m_DescriptionText",
    "_root.m_PageMC.m_Description",            "_root.m_PageMC.m_Info.m_Description",
    "_root.m_DescriptionText",
};
constexpr const char* kListeners = "_global.gfx.managers.InputDelegate._instance._listeners.input";
constexpr int kMaxBoxes = 6;
constexpr int kMaxRoots = 3;
constexpr int kMaxProbes = 40;    // probe frames per page visit (one in 15 frames: ~10 s at 60 fps)
constexpr int kPageNotches = 3;   // Page Up / Page Down: three wheel notches (3/4 of the box)
constexpr double kHoverMargin = 6;  // px around the box and its scroll bar that still count as "over"

std::atomic<DWORD> g_gameThread{0};
uint64_t g_frame = 0;  // OnTick count
struct DescState {
    const char* window = nullptr;  // kDescWindows entry in front, nullptr = none
    void* roots[kMaxRoots] = {};   // movie roots that hold boxes (only touched while they are being drawn)
    int rootCount = 0;
    std::string box[kMaxBoxes];
    void* boxRoot[kMaxBoxes] = {};
    bool boxSkills[kMaxBoxes] = {};  // the Skills page's description (right stick scrolls it)
    int boxes = 0;
    int drag = -1;                   // box whose scroll bar is being dragged
    int keyNotches = 0;              // Page Up / Down and (Skills page) right stick, for the shown description
    double testDrag = -1;            // probe: drag fraction to apply (-1 none)
    int shownSkills = -1;            // a shown Skills page description, as of shownSkillsFrame
    uint64_t shownSkillsFrame = 0;
    int shownAny = -1;               // a shown description with text to scroll, as of shownAnyFrame
    uint64_t shownAnyFrame = 0;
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
bool g_loggedScroll = false, g_loggedMiss = false, g_loggedDrag = false;  // once per session
std::atomic<int> g_pageNotches{0};  // Page Up / Page Down from the window thread
bool g_lmb = false, g_lmbPressed = false;  // left button held / went down this frame (game thread)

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

void AddBox(void* root, const std::string& path, bool skills) {
    if (g_desc.boxes >= kMaxBoxes) return;
    for (int i = 0; i < g_desc.boxes; ++i)
        if (g_desc.box[i] == path && g_desc.boxRoot[i] == root) return;
    g_desc.boxRoot[g_desc.boxes] = root;
    g_desc.boxSkills[g_desc.boxes] = skills;
    g_desc.box[g_desc.boxes++] = path;
}

bool KnownRoot(void* root) {
    for (int i = 0; i < g_desc.rootCount; ++i)
        if (g_desc.roots[i] == root) return true;
    return false;
}

// Forgets a movie and its boxes (it was replaced or unloaded).
void DropRoot(void* root) {
    int n = 0;
    for (int i = 0; i < g_desc.boxes; ++i) {
        if (g_desc.boxRoot[i] == root) continue;
        g_desc.box[n] = g_desc.box[i];
        g_desc.boxRoot[n] = g_desc.boxRoot[i];
        g_desc.boxSkills[n] = g_desc.boxSkills[i];
        ++n;
    }
    g_desc.boxes = n;
    int r = 0;
    for (int i = 0; i < g_desc.rootCount; ++i)
        if (g_desc.roots[i] != root) g_desc.roots[r++] = g_desc.roots[i];
    g_desc.rootCount = r;
    g_desc.over = g_desc.drag = g_desc.shownSkills = g_desc.shownAny = -1;
}

// Every ScrollingTextBox the movie has registered with its InputDelegate, by its _target path.
void FindRegisteredBoxes(void* root, bool skills) {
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
        std::string use = !path.empty() && IsTextBox(root, path) ? path : std::string(obj);
        AddBox(root, use, skills || use == kSkillsBox);
    }
}

// The movie's _root._url in lower case ("" if it has none).
std::string MovieUrl(void* root) {
    std::string url;
    if (!gfx::GetString(root, "_root._url", url)) return {};
    return textscroll::UrlKey(url);  // the game's URLs are %-escaped ("charactermenu%5fskills")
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
    if (g_desc.rootCount >= kMaxRoots) return;
    std::string url = MovieUrl(root);
    bool page = false;
    for (const char* u : kPageUrls) page |= url.find(u) != std::string::npos;
    bool skills = url.find(kSkillsUrl) != std::string::npos;
    if (!page && OtherPage(root, url)) {
        NoteMovie(url, "another page");
        return;
    }
    int before = g_desc.boxes;
    FindRegisteredBoxes(root, skills);
    bool registered = g_desc.boxes > before;
    if (!registered)
        for (const char* p : kDescGuesses)
            if (IsTextBox(root, p)) AddBox(root, p, skills || std::strcmp(p, kSkillsBox) == 0);
    if (g_desc.boxes == before) {
        NoteMovie(url, page ? "page, no text box" : "no text box");
        return;
    }
    g_desc.roots[g_desc.rootCount++] = root;
    std::string list;
    for (int i = before; i < g_desc.boxes; ++i) list += (i > before ? ", " : "") + g_desc.box[i];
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

// The box's scroll bar, if shown: the pointer in its own units and its own size (its _width / _height undone by its
// scale). The bar's clip is the component's m_Scrollbar (a sibling clip, set by its `scrollbar` property).
struct Bar {
    double mx = 0, my = 0, w = 0, h = 0, thumb = 0;
};
bool ReadBar(void* root, const std::string& b, Bar& out) {
    double sw, sh, sxs = 100, sys = 100, sv = 0;
    std::string sb = b + ".m_Scrollbar";
    if (!Num(root, sb + "._visible", sv) || sv == 0 || !Num(root, sb + "._xmouse", out.mx) ||
        !Num(root, sb + "._ymouse", out.my) || !Num(root, sb + "._width", sw) || !Num(root, sb + "._height", sh))
        return false;
    Num(root, sb + "._xscale", sxs);
    Num(root, sb + "._yscale", sys);
    out.w = sxs > 1 ? sw * 100 / sxs : sw;
    out.h = sys > 1 ? sh * 100 / sys : sh;
    if (!Num(root, sb + ".thumb._height", out.thumb)) out.thumb = 0;  // CLIK ScrollBar's thumb (bar units)
    return out.h > 0;
}

bool PointerOverBar(void* root, const std::string& b) {
    Bar bar;
    return ReadBar(root, b, bar) && textscroll::Inside(bar.mx, bar.my, 0, 0, bar.w, bar.h, kHoverMargin);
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
    return PointerOverBar(root, b);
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
    if (!g_test.on || g_desc.boxes == 0 || g_desc.boxRoot[0] != root) return;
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

// Text at `y`, scroll bar to match (as the component's own scrolling sets both).
void SetTextY(void* root, const std::string& b, double y, double th, double base) {
    gfx::SetNumber(root, (b + ".m_Text._y").c_str(), y);
    gfx::SetNumber(root, (b + ".m_Scrollbar.position").c_str(), textscroll::ScrollbarPosition(y, th, base));
}

// Scroll bar drag (the pointer, or the probe's fraction when frac >= 0).
void Drag(void* root, const std::string& b, double frac) {
    double th, base;
    if (!Num(root, b + ".m_Text._height", th) || !Num(root, b + ".m_BaseHeight", base) ||
        textscroll::Range(th, base) <= 0)
        return;
    if (frac < 0) {
        Bar bar;
        if (!ReadBar(root, b, bar)) return;
        frac = textscroll::DragFraction(bar.my, bar.h, bar.thumb);
    }
    SetTextY(root, b, textscroll::DraggedY(frac, th, base), th, base);
    if (!g_loggedDrag) {
        g_loggedDrag = true;
        logger::Info("MenuScroll: {}: scroll bar dragged ({}; text {:.0f} px in a {:.0f} px box)", g_desc.window, b,
                     th, base);
    }
}

void Scroll(void* root, const std::string& b, int notches) {
    double th, base, ty;
    if (!Num(root, b + ".m_Text._height", th) || !Num(root, b + ".m_BaseHeight", base) ||
        !Num(root, b + ".m_Text._y", ty))
        return;
    if (textscroll::Range(th, base) <= 0) return;
    double y = textscroll::ScrolledY(ty, th, base, notches);
    SetTextY(root, b, y, th, base);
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
    if (!KnownRoot(root)) {
        // Search the drawn movies on one frame in 15 (the page may still be building), kMaxProbes times per page.
        if (g_desc.probes > kMaxProbes || g_desc.rootCount >= kMaxRoots) return;
        if (g_desc.probedFrame != g_frame) {
            if (g_desc.probedFrame && g_frame - g_desc.probedFrame < 15) return;
            g_desc.probedFrame = g_frame;
            if (++g_desc.probes == kMaxProbes && g_desc.boxes == 0 && !g_desc.loggedNone) {
                g_desc.loggedNone = true;
                std::string seen;
                for (int i = 0; i < g_desc.movieCount; ++i) seen += (i ? "; " : "") + g_desc.movies[i];
                logger::Info("MenuScroll: {}: no description text box found; the wheel moves the selection there "
                             "(movies searched: {})",
                             g_desc.window, seen.empty() ? "none drawn" : seen);
            }
        }
        Probe(root);
        if (!KnownRoot(root)) return;
    }
    int first = -1;
    for (int i = 0; i < g_desc.boxes && first < 0; ++i)
        if (g_desc.boxRoot[i] == root) first = i;
    if (first < 0 || !IsTextBox(root, g_desc.box[first])) {  // the movie was replaced: search again
        DropRoot(root);
        g_desc.probes = 0;
        return;
    }
    if (g_desc.notches != 0 && g_desc.over >= 0 && g_desc.over < g_desc.boxes && g_desc.boxRoot[g_desc.over] == root) {
        Scroll(root, g_desc.box[g_desc.over], g_desc.notches);
        g_desc.notches = 0;
    }
    if (g_desc.over >= 0 && g_desc.boxRoot[g_desc.over] == root) g_desc.over = -1;
    // The scroll bar drag: starts with a left button press on a shown bar, follows the pointer until released.
    if (g_desc.drag >= 0 && g_desc.boxRoot[g_desc.drag] == root) {
        if (!g_lmb || !Shown(root, g_desc.box[g_desc.drag])) g_desc.drag = -1;
        else Drag(root, g_desc.box[g_desc.drag], -1);
    }
    for (int i = 0; i < g_desc.boxes; ++i) {
        if (g_desc.boxRoot[i] != root) continue;
        const std::string& b = g_desc.box[i];
        double th = 0, base = 0;
        if (!Num(root, b + ".m_Text._height", th) || !Num(root, b + ".m_BaseHeight", base) || !Shown(root, b))
            continue;
        if (g_desc.boxSkills[i]) {
            g_desc.shownSkills = i;
            g_desc.shownSkillsFrame = g_frame;
        }
        if (textscroll::Range(th, base) <= 0) continue;
        g_desc.shownAny = i;
        g_desc.shownAnyFrame = g_frame;
        if (g_desc.keyNotches != 0) {  // Page Up / Down, Skills right stick, the probe
            Scroll(root, b, g_desc.keyNotches);
            g_desc.keyNotches = 0;
        }
        if (g_desc.testDrag >= 0) {
            Drag(root, b, g_desc.testDrag);
            g_desc.testDrag = -1;
        }
        if (g_desc.drag < 0 && g_lmbPressed && PointerOverBar(root, b)) {
            g_desc.drag = i;
            Drag(root, b, -1);
        }
        if (g_desc.over < 0 && PointerOver(root, b)) {
            g_desc.over = i;
            g_desc.overFrame = g_frame;
        }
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
        g_desc.rootCount = g_desc.boxes = 0;
        g_desc.over = g_desc.drag = -1;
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

// A description with text to scroll was shown in the last frames (skills: a Skills page description, scrollable or
// not: the right stick is its scroll there either way).
bool DescriptionShown(bool skills) {
    if (!g_desc.window) return false;
    return skills ? g_desc.shownSkills >= 0 && g_frame - g_desc.shownSkillsFrame <= 2
                  : g_desc.shownAny >= 0 && g_frame - g_desc.shownAnyFrame <= 2;
}

bool MenuOpen() {
    if (input::Blocked() || input::TextEntry() || radialmenu::Open() || worldmap::IsOpen() || keycombos::PromptOpen())
        return false;
    // Inventory grid: the wheel would move the grid under "More Info". Except the possessed weapon upgrade's
    // sacrifice list, which has no other wheel use.
    if (itemhelp::InventoryOpen()) return itemhelp::FeedListOpen();
    return gamestate::InMenu();
}

// ---- Log: what the wheel does in each window (once per active window / overlay pair, game thread) -----------------
// After a report of a list that stopped scrolling (a merchant after its Buy? / Sell? question) the log said nothing
// about where the wheel went; now the first notch in every window / dialog combination says it.
void* g_ctxActive = nullptr;
void* g_ctxOverlay = nullptr;
bool g_ctxLogged = false;
int g_ctxLogs = 0;

const char* WindowOr(void* w, const char* none) {
    if (!w) return none;
    const char* n = gamestate::WindowName(w);
    return n ? n : "(window without a known name)";
}

void TrackWheelContext() {
    void* a = gamestate::ActiveWindowNow();
    void* o = gamestate::OverlayWindowNow();
    if (a == g_ctxActive && o == g_ctxOverlay) return;
    g_ctxActive = a;
    g_ctxOverlay = o;
    g_ctxLogged = false;
}

const char* OffReason() {
    if (input::Blocked()) return "game window in the background";
    if (radialmenu::Open()) return "radial menu";
    if (worldmap::IsOpen()) return "world map (zoom)";
    if (keycombos::PromptOpen()) return "key binding prompt";
    if (itemhelp::InventoryOpen()) return "inventory grid (scrolled by ItemHelp)";
    return "no menu (gameplay, cutscene or dialogue)";
}

void LogWheel(bool menu, const char* what) {
    if (g_ctxLogged || g_ctxLogs >= 60) return;
    // Outside menus only where a menu window is up (gameplay wheel use is gear switching, logged by GearScroll).
    if (!menu && (!g_ctxActive || gamestate::IsHudWindow(gamestate::WindowName(g_ctxActive))) && !g_ctxOverlay) return;
    g_ctxLogged = true;
    if (++g_ctxLogs == 60) {
        logger::Write("MenuScroll: (further wheel targets not logged)");
        return;
    }
    logger::Info("MenuScroll: wheel in {}{}{}: {}", WindowOr(g_ctxActive, "no menu window"),
                 g_ctxOverlay ? ", dialog " : "", g_ctxOverlay ? WindowOr(g_ctxOverlay, "") : "",
                 menu ? what : OffReason());
}

// Window thread: W / S in a menu queue an Up / Down press; Page Up / Page Down scroll a shown description.
void OnKey(RAWKEYBOARD& k) {
    if (k.Flags & RI_KEY_BREAK) return;
    if (k.VKey == VK_PRIOR || k.VKey == VK_NEXT) {
        if (MenuOpen()) g_pageNotches += k.VKey == VK_PRIOR ? kPageNotches : -kPageNotches;
        return;
    }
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
    TrackWheelContext();
    double now = timing::Seconds();
    bool phaseDone = !g_inPhase || g_phase.Update(true, now, 2, kPhaseSeconds);
    long wheel = input::WheelTotal();
    long dw = wheel - g_lastWheel;
    bool menu = MenuOpen();
    int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;  // the primary button
    bool lmb = menu && g_desc.window && input::KeyDown(button);
    g_lmbPressed = lmb && !g_lmb;
    g_lmb = lmb;
    int pad = PadNotches();
    int page = g_pageNotches.exchange(0);
    if (menu && DescriptionShown(false)) g_desc.keyNotches += page;
    if (menu && pad != 0 && DescriptionShown(true)) {
        g_desc.keyNotches += pad;  // Skills page: the right stick scrolls the description, the tree keeps the D-pad
        pad = 0;
    }
    int notches = pad + g_keyNotches.exchange(0);
    if (dw <= -120 || dw >= 120) {
        g_lastWheel = wheel - dw % 120;
        int wheelNotches = static_cast<int>(dw / 120);
        if (::menu::modpage::OwnsWheel()) {
            // The Mod Settings page on a tab that scrolls: it scrolls its rows itself, no arrow press.
            LogWheel(true, "the Mod Settings page scrolls its rows");
        } else if (menu && OverDescription()) {
            g_desc.notches += wheelNotches;  // scrolled by the page's next draw; no arrow press
            LogWheel(true, "scrolls the description under the pointer");
        } else {
            notches += wheelNotches;
            LogWheel(menu, "Up / Down arrow presses to the menu in front");
            if (menu && g_test.on)
                logger::Info("MenuScrollTest: wheel {} notch(es) sent as arrow presses (window {})", wheelNotches,
                             gamestate::ActiveWindowName());
            if (menu && g_desc.rootCount > 0 && !g_loggedMiss) {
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

void TestScrollDescription(int notches) { g_desc.keyNotches += notches; }
void TestDragDescription(double fraction) { g_desc.testDrag = fraction; }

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
    logger::Write("MenuScroll: installed (mouse wheel, right stick and W / S scroll menus; Character and Skills page "
                  "descriptions: wheel over them, scroll bar drag, Page Up / Page Down)");
}
}  // namespace fixes::menuscroll
