// Clickable navigation-bar prompts: a left click on one of the prompts at the bottom of a menu ("Space Accept",
// "Esc Back", "Enter Toggle Stats", "Tab More Info", ...) sends that prompt's key, as if it had been pressed.
//
// The bar is its own movie, ui_core/SH_NavigationBar (one per menu window that shows prompts: character / inventory
// pages, options, key bindings, merchants, world map, pause, title menus...). _root.m_NavBar is a
// com.darksiders.components.NavigationBar; the game calls the movie's SetNavigationButton(name, label, enable) and
// the bar attaches one NavigationButton clip per prompt (m_AcceptButton, m_Context2Button, ...: navprompts.h), lays
// them out left to right and hides the ones turned off. Each NavigationButton (SH_CLIK_Library sprite 165) is the key
// glyph (m_Buttons, a 32 px picture the game swaps per platform) followed by the label (textField).
//
// The buttons are CLIK buttons and the movie even forwards their clicks (ExternalInterface "onNavigationButtonActivate"
// to the bar's owner), but no game script implements that function (it is not in scripts.obsp), so a click on them
// does nothing in the vanilla game.
//
// What DS2Fix does, on the game thread while a menu is open:
// - every movie draw (hud::AddDrawListener), a movie that has _root.m_NavBar.m_ButtonOrderArray is a bar; the stage
//   rectangle of each visible prompt is read with clip.getBounds(_root) (only while the pointer is near the bar);
// - the pointer is the movie's own _root._xmouse / _ymouse. All menu movies share the 1280x720 stage; if the bar
//   movie's own pointer never moves (the game may feed the mouse only to the menu page), the pointer of the menu
//   movie whose pointer moved last is used instead;
// - the prompt under the pointer gets a gold label (hover highlight), put back to its own colour when the pointer
//   leaves;
// - a left press on it is hidden from the game (input::AddMouseFilter clears the press flag, on the window thread),
//   so the menu behind the bar and the bar's own CLIK button never see it, and the release over the same prompt
//   queues the prompt's key: held for a frame and at least 15 ms, then released (as menuscroll sends its arrows).
//   Releases always reach the game.
// Not while the DS2Fix menu is open, the Key Bindings prompt waits for a key (it would bind the key we send), or a
// popup (genericpopup / InfoDialog) is up: there a key would answer the popup, not the bar behind it. Prompts without
// a keyboard key (navprompts.h) are not highlighted and their clicks pass to the game as before.
// DS2Fix's own prompts (SetPrompts, e.g. the weapon name editor's Accept / Cancel): see "Prompts set by DS2Fix" below.
// The world map: its own click handling (glide / select / double-click fast travel / waypoint, worldmap.cpp) asks
// PointerOnPrompt() when a button goes down and leaves such presses alone, holding the map still until release.
//
// Test (developer): an empty file DS2Fix_navbartest in the game folder (deleted at start) runs the check described in
// the test section below and logs "NavBarTest: ..." lines, one "NavBarTest: RESULT <inventory|map> PASS|FAIL ..."
// per screen it ran on (the inventory, the world map). File content "map" or "inventory" runs only that case; "open"
// makes it open the character menu itself (the key bound to the Character Menu command) after 2 s of gameplay.

#include "fixes/navbar.h"

#include <windows.h>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <iterator>
#include <string_view>
#include <string>
#include <vector>

#include "config.h"
#include "fixes/appearancemenu.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/itemhelp.h"
#include "fixes/keybinds.h"
#include "fixes/keycombos.h"
#include "fixes/worldmap.h"
#include "gfx.h"
#include "gfxdraw.h"
#include "input.h"
#include "log.h"
#include "navprompts.h"
#include "timing.h"

namespace fixes::navbar {
namespace {
namespace np = navprompts;

constexpr double kPhaseSeconds = 0.015;   // each half of a key press (down, up gap), as menuscroll
constexpr double kHoverMargin = 2;        // stage px around a prompt that still count as on it
constexpr double kBarMargin = 12;         // pointer this close to the bar: read the prompts' rectangles
constexpr uint64_t kHoverMaxAgeMs = 150;  // a hover older than this (bar no longer drawn) doesn't take clicks
constexpr double kTint = 0xF2C14E;        // hover label colour (the game's gold accent)
constexpr const char* kRectVar = "_root.ds2NavRect";
constexpr const char* kBar = "_root.m_NavBar";

std::atomic<DWORD> g_gameThread{0};
uint64_t g_frame = 0;      // OnTick count (game thread)
bool g_active = false;     // game thread: a menu is open and nothing above blocks the bar
bool g_enabled = false;    // game thread: clicks may act (g_active and no popup / key prompt)
uint64_t g_popupFrame = 0; // last frame a popup movie was drawn
bool g_testOn = false;     // DS2Fix_navbartest

// ---- Pointer per movie (game thread) ------------------------------------------------------------------------------
struct MouseSeen {
    void* root = nullptr;
    double x = 0, y = 0;
    uint64_t seen = 0, changed = 0;
    bool fed = false;  // its pointer has moved since it was first seen: the game feeds this movie the mouse
};
MouseSeen g_mice[16];

MouseSeen* NoteMouse(void* root, double x, double y) {
    MouseSeen* slot = nullptr;
    for (auto& m : g_mice)
        if (m.root == root) {
            slot = &m;
            break;
        }
    if (slot && g_frame - slot->seen > 30) *slot = MouseSeen();  // not drawn for a while: maybe another movie now
    if (!slot || !slot->root) {
        if (!slot) {
            slot = &g_mice[0];
            for (auto& m : g_mice)
                if (!m.root || m.seen < slot->seen) slot = &m;
        }
        *slot = MouseSeen();
        slot->root = root;
        slot->x = x;
        slot->y = y;
        slot->seen = g_frame;
        return slot;
    }
    if (x != slot->x || y != slot->y) {
        slot->fed = true;
        slot->changed = g_frame;
        slot->x = x;
        slot->y = y;
    }
    slot->seen = g_frame;
    return slot;
}

// Pointer for a bar movie: the menu movie whose pointer moved last, its own first. (Its own alone kept a prompt under the
// pointer after a click on it: the bar got no more mouse moves once the pointer had gone to the page tabs.)
bool PointerFor(const MouseSeen* own, double& x, double& y, bool& fromOther) {
    fromOther = false;
    const MouseSeen* best = nullptr;
    for (auto& m : g_mice)
        if (&m != own && m.root && m.fed && g_frame - m.seen <= 30 && (!best || m.changed > best->changed)) best = &m;
    // The movies are drawn one after the other: a change one frame apart is the same movement.
    if (own && own->fed && (!best || own->changed + 1 >= best->changed)) {
        x = own->x;
        y = own->y;
        return true;
    }
    if (best) {
        x = best->x;
        y = best->y;
        fromOther = true;
        return true;
    }
    if (!own) return false;
    x = own->x;
    y = own->y;
    return true;
}

// ---- Bar state (game thread) --------------------------------------------------------------------------------------
struct Bar {
    void* root = nullptr;
    uint64_t frame = 0;
    np::Rect rect[np::kCount];
    bool visible[np::kCount] = {};
    int key[np::kCount] = {};
    bool rectsRead = false;
    double px = 0, py = 0;
    bool havePointer = false;
    int hover = -1;
};
Bar g_bar;  // last bar drawn
uint64_t g_hitFrame = 0;
std::string g_lastPrompts;
int g_promptLogs = 0;
bool g_loggedSource = false, g_loggedPopup = false, g_loggedNoRect = false;

// Hover highlight: the label tinted, and its own colour to put back.
struct Tint {
    void* root = nullptr;
    int idx = -1;
    double orig = 0xFFFFFF;
    uint64_t frame = 0;  // last draw of its bar
};
Tint g_tint;

// Shared with the window thread: the prompt under the pointer (idx + 1, key << 8; 0 = none) and when it was seen.
std::atomic<uint32_t> g_hover{0};
std::atomic<uint64_t> g_hoverMs{0};
// A click to send: (idx + 1) | key << 8, 0 = none (window thread -> game thread).
std::atomic<uint32_t> g_click{0};
std::atomic<int> g_pressedSwallowed{0};  // presses hidden from the game (test)

// Key press being sent (game thread).
int g_heldVk = 0;          // key currently held down by us
bool g_inGap = false;      // released, waiting before the next one
timing::Sustain g_phase;
int g_keysSent = 0;        // key presses sent this session

std::string Path(const char* clip, const char* member) { return std::string(kBar) + "." + clip + "." + member; }

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }

// clip.getBounds(_root) into r (stage coordinates).
bool Bounds(void* root, const std::string& clip, np::Rect& r) {
    gfx::Value rootValue, res;
    if (!gfx::GetValue(root, "_root", rootValue)) return false;
    bool ok = gfx::InvokeResult(root, (clip + ".getBounds").c_str(), &rootValue, 1, res) && (res.type & 0x8F) >= 8 &&
              gfx::SetValue(root, kRectVar, res);
    gfx::ReleaseValue(res);
    gfx::ReleaseValue(rootValue);
    if (!ok) return false;
    std::string v = kRectVar;
    return Num(root, v + ".xMin", r.xMin) && Num(root, v + ".yMin", r.yMin) && Num(root, v + ".xMax", r.xMax) &&
           Num(root, v + ".yMax", r.yMax) && r.Valid();
}

const char* KeyName(int vk) {
    switch (vk) {
        case VK_SPACE: return "Space";
        case VK_ESCAPE: return "Esc";
        case VK_RETURN: return "Enter";
        case VK_TAB: return "Tab";
        default: return nullptr;
    }
}

std::string KeyText(int vk) {
    if (const char* n = KeyName(vk)) return n;
    if (vk == 0) return "no key";
    std::wstring w = config::KeyName(vk);
    std::string s;
    for (wchar_t c : w) s += static_cast<char>(c);  // ASCII names
    return s.empty() ? "key " + std::to_string(vk) : s;
}

void SetTint(void* root, int idx) {
    std::string clip = std::string(kBar) + "." + np::ClipName(np::kNames[idx]);
    std::string color = clip + ".textField.textColor";
    double c = 0;
    if (!Num(root, color, c)) return;
    if (g_tint.root != root || g_tint.idx != idx) {
        g_tint.root = root;
        g_tint.idx = idx;
        g_tint.orig = c == kTint ? 0xFFFFFF : c;
    }
    if (c != kTint) gfx::SetNumber(root, color.c_str(), kTint);  // a re-created label field needs it again
}

void ClearTint(void* root) {
    if (g_tint.root != root || g_tint.idx < 0) return;
    std::string color = std::string(kBar) + "." + np::ClipName(np::kNames[g_tint.idx]) + ".textField.textColor";
    double c = 0;
    if (Num(root, color, c) && c == kTint) gfx::SetNumber(root, color.c_str(), g_tint.orig);
    g_tint = Tint();
}

// The bar's prompts as text (label, name, key).
std::string PromptList(void* root, const Bar& b) {
    std::string list;
    for (int i = 0; i < np::kCount; ++i) {
        if (!b.visible[i]) continue;
        std::string label;
        gfx::GetString(root, Path(np::ClipName(np::kNames[i]).c_str(), "textField.text").c_str(), label);
        if (!list.empty()) list += ", ";
        list += "\"" + label + "\" (" + np::kNames[i] + ": " + KeyText(b.key[i]) + ")";
    }
    return list;
}

// Logs the bar's prompts when they change.
void LogPrompts(void* root, const Bar& b) {
    std::string list = PromptList(root, b);
    if (list == g_lastPrompts) return;
    g_lastPrompts = list;
    if (g_promptLogs >= 200) return;
    if (++g_promptLogs == 200) logger::Write("NavBar: (further prompt changes not logged)");
    else logger::Info("NavBar: prompts in {}: {}", gamestate::ActiveWindowName()[0] ? gamestate::ActiveWindowName() : "?",
                      list.empty() ? "none" : list);
}

// ---- Prompts set by DS2Fix (SetPrompts; game thread) ---------------------------------------------------------------
// A bar drawn while DS2Fix's prompts are on is "taken": the state of each prompt is saved (the bar's m_ButtonLookup
// entry: visible, the label key as the game gave it, the glyph clip's _xscale), the other prompts are turned off and
// DS2Fix's turned on (the bar's own SetNavigationButton: same clips, glyphs, font and layout). While it is taken, the
// game's own SetNavigationButton calls on that movie are recorded into the saved state and dropped, so when DS2Fix's
// prompts go (ClearPrompts) the next draw puts back exactly what the game wants shown then.
struct SavedPrompt {
    bool visible = false;
    std::string label;
    double xscale = 100;
};
struct Taken {
    void* root = nullptr;
    uint64_t frame = 0;
    SavedPrompt slot[np::kCount];
};
std::vector<Prompt> g_over;
bool g_overOn = false;        // DS2Fix's prompts wanted
bool g_restoring = false;     // DS2Fix's prompts gone, taken bars not yet put back
uint64_t g_restoreFrame = 0;  // when ClearPrompts ran
Taken g_taken[4];
std::string g_before;  // PromptList of the first bar taken, before DS2Fix's prompts
int g_overLogs = 0;

std::string LookupPath(int i, const char* member) {
    return std::string(kBar) + ".m_ButtonLookup." + np::kNames[i] + "." + member;
}
std::string ClipPath(int i) { return std::string(kBar) + "." + np::ClipName(np::kNames[i]); }

bool LookupVisible(void* root, int i) {
    double v = 0;
    return Num(root, LookupPath(i, "visible"), v) && v != 0;
}

const Prompt* OverFor(int i) {
    for (const Prompt& p : g_over)
        if (np::IndexOf(p.slot) == i) return &p;
    return nullptr;
}

Taken* FindTaken(void* root) {
    for (Taken& t : g_taken)
        if (t.root && t.root == root) return &t;
    return nullptr;
}

// The bar's own SetNavigationButton (no layout: UpdateButtonPositioning once afterwards).
void NavSet(void* root, int i, const char* label, bool enable) {
    gfx::Value a[4] = {gfx::Value::String(np::kNames[i]), gfx::Value::String(label), gfx::Value::Bool(enable),
                       gfx::Value::Bool(false)};
    gfx::Invoke(root, (std::string(kBar) + ".SetNavigationButton").c_str(), a, 4);
}

void Layout(void* root) { gfx::Invoke(root, (std::string(kBar) + ".UpdateButtonPositioning").c_str(), nullptr, 0); }

constexpr int kExtraSlot = np::kCount - 1;  // SetExtra's
static_assert(std::string_view(np::kNames[kExtraSlot]) == "r3");
constexpr double kDimAlpha = 55;

// A picture of DS2Fix's own in a prompt (`clip`), over the place of the game's: `key` on the game's blank key, with controller prompts
// the picture `pad`. The game keeps only the package of the device in use in memory; a picture of another one comes back 1 x 1
// (menu/modpage.cpp), so the one that has a size is shown, as the other prompts are.
constexpr const char* kKeyArt[] = {"img://ui_buttons_pc/button_generic_64"};
constexpr const char* kPadArt[] = {"img://ui_buttons_x360/", "img://ui_buttons_steam/", "img://ui_buttons_xbox/"};
constexpr const char* kOwnClip[2] = {"ds2fixKey", "ds2fixPad"};  // by device

void HideOwnPicture(void* root, const std::string& clip) {
    double v = 0;
    bool had = false;
    for (const char* name : kOwnClip) {
        const std::string k = clip + "." + name + "._visible";
        if (!Num(root, k, v) || v == 0) continue;
        gfx::SetBool(root, k.c_str(), false);
        had = true;
    }
    if (had) gfx::SetNumber(root, (clip + ".m_Buttons._alpha").c_str(), 100);
}

void OwnPicture(void* root, const std::string& clip, const char* key, const char* pad) {
    const bool onPad = input::GamePromptsPad();
    const std::string own = clip + ".m_Buttons", k = clip + "." + kOwnClip[onPad], other = clip + "." + kOwnClip[!onPad];
    const int arts = static_cast<int>(onPad ? std::size(kPadArt) : std::size(kKeyArt));
    double x = 0, w = 0, h = 0;
    if (!Num(root, k + "._x", x)) {
        if (!Num(root, own + "._x", x) || !Num(root, own + "._width", w) || !Num(root, own + "._height", h) || w <= 0 || h <= 0) return;
        double y = 0;
        Num(root, own + "._y", y);
        const double side = std::min(w, h);
        gfx::Call(root, clip + ".createEmptyMovieClip", {gfx::Value::String(kOwnClip[onPad]), gfx::Value::Number(16200 + onPad)});
        gfx::SetNumber(root, (k + "._x").c_str(), x - side / 2);  // the bar's own picture has its origin in its middle
        gfx::SetNumber(root, (k + "._y").c_str(), y - side / 2);
        for (int i = 0; i < arts; ++i) {
            const std::string name = "a" + std::to_string(i), art = onPad ? std::string(kPadArt[i]) + pad : kKeyArt[i];
            gfx::Call(root, k + ".createEmptyMovieClip", {gfx::Value::String(name.c_str()), gfx::Value::Number(1 + i)});
            gfx::Call(root, k + "." + name + ".createEmptyMovieClip", {gfx::Value::String("img"), gfx::Value::Number(1)});
            gfx::Call(root, k + "." + name + ".img.loadMovie", {gfx::Value::String(art.c_str())});
            gfx::SetBool(root, (k + "." + name + "._visible").c_str(), false);
        }
        gfxdraw::Field(root, clip + ".textField", k, "t", 16, 0, side * 0.17, side, "$MenuFontMedium", side * 0.46, 0xFFFFFF, "center");
        gfx::SetString(root, (k + ".t.text").c_str(), key);
        gfx::SetNumber(root, (k + ".side").c_str(), side);
        gfx::SetNumber(root, (k + ".art").c_str(), -1);
    }
    gfx::SetNumber(root, (own + "._alpha").c_str(), 0);
    double art = -1, side = 32, v = 1;
    if (Num(root, k + "._visible", v) && v == 0) gfx::SetBool(root, (k + "._visible").c_str(), true);
    if (Num(root, other + "._visible", v) && v != 0) gfx::SetBool(root, (other + "._visible").c_str(), false);
    Num(root, k + ".art", art);
    Num(root, k + ".side", side);
    for (int i = 0; art < 0 && i < arts; ++i) {
        const std::string a = k + ".a" + std::to_string(i);
        if (!Num(root, a + "._width", w) || !Num(root, a + "._height", h) || w <= 2 || h <= 2) continue;
        art = i;
        gfx::SetNumber(root, (k + ".art").c_str(), i);
        gfx::SetNumber(root, (a + "._xscale").c_str(), side / std::max(w, h) * 100);
        gfx::SetNumber(root, (a + "._yscale").c_str(), side / std::max(w, h) * 100);
        gfx::SetBool(root, (a + "._visible").c_str(), true);
        static int logged = 0;
        if (logged++ < 4) logger::Info("NavBar: picture of DS2Fix's prompt: {}{} ({:.0f} x {:.0f})", onPad ? kPadArt[i] : kKeyArt[i], onPad ? pad : "", w, h);
    }
    gfx::SetBool(root, (k + ".t._visible").c_str(), !onPad || art < 0);  // the letter: on the key, or alone without any picture
}

// The glyph of prompt i: another prompt's picture (the clip's m_ButtonActionName names the frame of its m_Buttons
// clip), or none (m_Buttons scaled to 0 wide: NavigationButton puts the label at m_Buttons._width). True if changed.
bool ApplyGlyph(void* root, int i, const Prompt& p) {
    std::string clip = ClipPath(i);
    const bool own = p.Own(), ownPicture = own && (input::GamePromptsPad() ? *p.pad != 0 : !p.key.empty());
    bool none = own ? !ownPicture : p.glyph && !*p.glyph;
    std::string want = own ? np::kNames[kExtraSlot] : p.glyph && *p.glyph ? p.glyph : np::kNames[i];  // own: over that one's place
    std::string have;
    bool changed = false;
    if (gfx::GetString(root, (clip + ".m_ButtonActionName").c_str(), have) && have != want) {
        gfx::SetString(root, (clip + ".m_ButtonActionName").c_str(), want.c_str());
        changed = true;
    }
    double xs = 0;
    if (Num(root, clip + ".m_Buttons._xscale", xs) && (none ? xs != 0 : xs == 0)) {
        gfx::SetNumber(root, (clip + ".m_Buttons._xscale").c_str(), none ? 0 : 100);
        changed = true;
    }
    if (changed) gfx::Invoke(root, (clip + ".UpdateButtonImage").c_str(), nullptr, 0);
    if (ownPicture) OwnPicture(root, clip, p.key.c_str(), p.pad);
    else HideOwnPicture(root, clip);
    const double alpha = p.dim ? kDimAlpha : 100;
    double now = alpha;
    if (Num(root, clip + ".textField._alpha", now) && std::fabs(now - alpha) > 1) gfx::SetNumber(root, (clip + ".textField._alpha").c_str(), alpha);
    return changed;
}

void Take(void* root, const Bar& b) {
    Taken* t = nullptr;
    for (Taken& x : g_taken)
        if (!x.root || g_frame - x.frame > 60) {
            t = &x;
            break;
        }
    if (!t) return;
    *t = Taken();
    t->root = root;
    t->frame = g_frame;
    for (int i = 0; i < np::kCount; ++i) {
        SavedPrompt& s = t->slot[i];
        s.visible = LookupVisible(root, i);
        gfx::GetString(root, LookupPath(i, "movieClip._label").c_str(), s.label);
        if (!Num(root, ClipPath(i) + ".m_Buttons._xscale", s.xscale) || s.xscale == 0) s.xscale = 100;
    }
    std::string before = PromptList(root, b);
    if (g_before.empty()) g_before = before;
    if (g_overLogs++ < 20)
        logger::Info("NavBar: DS2Fix's prompts in {} (game's were: {})",
                     gamestate::ActiveWindowName()[0] ? gamestate::ActiveWindowName() : "?",
                     before.empty() ? "none" : before);
}

void Apply(void* root) {
    bool changed = false;
    for (int i = 0; i < np::kCount; ++i) {
        const Prompt* p = OverFor(i);
        bool vis = LookupVisible(root, i);
        if (!p) {
            if (vis) {
                NavSet(root, i, "", false);
                changed = true;
            }
            continue;
        }
        std::string label;
        gfx::GetString(root, LookupPath(i, "movieClip._label").c_str(), label);
        if (!vis || label != p->label) {
            NavSet(root, i, p->label.c_str(), true);
            changed = true;
        }
        if (ApplyGlyph(root, i, *p)) changed = true;
    }
    if (changed) Layout(root);
}

void Restore(void* root, const Taken& t) {
    for (int i = 0; i < np::kCount; ++i) {
        const SavedPrompt& s = t.slot[i];
        std::string clip = ClipPath(i);
        double xs = 0;
        if (Num(root, clip + ".m_Buttons._xscale", xs) && xs != s.xscale)
            gfx::SetNumber(root, (clip + ".m_Buttons._xscale").c_str(), s.xscale);
        HideOwnPicture(root, clip);
        if (Num(root, clip + ".textField._alpha", xs) && xs < 99) gfx::SetNumber(root, (clip + ".textField._alpha").c_str(), 100);
        if (s.visible) {
            // The movie's own frame function (keeps its PC rule for dpad13), as the game calls it.
            gfx::Value a[3] = {gfx::Value::String(np::kNames[i]), gfx::Value::String(s.label.c_str()),
                               gfx::Value::Bool(true)};
            gfx::Invoke(root, "_root.SetNavigationButton", a, 3);
        } else if (LookupVisible(root, i) || OverFor(i)) {
            NavSet(root, i, "", false);  // also gives the clip its own glyph back (buttonAction)
        }
    }
    Layout(root);
}

// The game's calls on a taken bar (game thread): its SetNavigationButton goes into the saved state.
bool OnInvoke(void* root, const char* path, const gfx::Value* args, unsigned n) {
    if (!path || (!g_overOn && !g_restoring)) return false;
    Taken* t = FindTaken(root);
    if (!t) return false;
    const char* name = std::strrchr(path, '.');
    name = name ? name + 1 : path;
    if (std::strcmp(name, "SetNavigationButton") == 0 && n >= 2 && args[0].Str()) {
        int i = np::IndexOf(args[0].Str());
        if (i < 0) return false;
        bool enable = true;
        double v = 0;
        if (n >= 3 && (args[2].type & 0x8F) == 2) enable = args[2].b;
        else if (n >= 3 && args[2].Num(v)) enable = v != 0;
        t->slot[i].visible = enable;
        t->slot[i].label = args[1].Str() ? args[1].Str() : "";
        if (g_overLogs++ < 20)
            logger::Info("NavBar: the game set prompt {} to \"{}\" ({}) while DS2Fix's prompts show: kept for later",
                         np::kNames[i], t->slot[i].label, enable ? "on" : "off");
        return true;
    }
    if (g_overLogs++ < 20) logger::Info("NavBar: the game calls {} on a bar showing DS2Fix's prompts", path);
    return false;
}

// Per bar draw (b built from the bar as it is): take / apply / put back.
void OverrideDraw(void* root, const Bar& b, bool shown) {
    Taken* t = FindTaken(root);
    if (t) t->frame = g_frame;
    if (g_overOn) {
        if (!shown) return;
        if (!t) {
            Take(root, b);
            t = FindTaken(root);
        }
        if (t) Apply(root);
        return;
    }
    if (!g_restoring || !t) return;
    if (g_tint.root == root) ClearTint(root);
    Restore(root, *t);
    *t = Taken();
}

// ---- One prompt beside the game's (SetExtra): the bar's r3 slot, which no menu uses on PC and which comes last.
struct Extra {
    std::string label;
    const char* key = "";
    int vk = 0;
} g_extra;
void* g_extraRoot = nullptr;  // the bar that shows it

void ExtraDraw(void* root, Bar& b, bool shown) {
    if (gamestate::OverlayWindowNow()) {
        if (root == g_extraRoot) b.key[kExtraSlot] = 0;  // the popup in front has the keys
        return;
    }
    const bool vis = LookupVisible(root, kExtraSlot);
    if (g_extra.label.empty()) {
        if (root != g_extraRoot) return;
        g_extraRoot = nullptr;
        if (vis) NavSet(root, kExtraSlot, "", false), Layout(root);
        b.visible[kExtraSlot] = false;
        return;
    }
    if (!shown) return;
    std::string label;
    gfx::GetString(root, LookupPath(kExtraSlot, "movieClip._label").c_str(), label);
    if (!vis || label != g_extra.label) {
        NavSet(root, kExtraSlot, g_extra.label.c_str(), true);
        Layout(root);
        g_extraRoot = root;
    }
    OwnPicture(root, ClipPath(kExtraSlot), g_extra.key, "ui_Button_R3");
    b.key[kExtraSlot] = g_extra.vk;
}

void BarDraw(void* root, const MouseSeen* own) {
    double v = 1, alpha = 100;
    bool shown = Num(root, std::string(kBar) + "._visible", v) && v != 0 &&
                 (!Num(root, std::string(kBar) + "._alpha", alpha) || alpha > 0);
    Bar b;
    b.root = root;
    b.frame = g_frame;
    bool fromOther = false;
    b.havePointer = PointerFor(own, b.px, b.py, fromOther);
    if (b.havePointer && !g_loggedSource && (fromOther || (own && own->fed))) {
        g_loggedSource = true;
        logger::Info("NavBar: pointer from {}", fromOther ? "another menu movie (the bar movie gets no mouse moves)"
                                                         : "the bar movie itself");
    }
    for (int i = 0; i < np::kCount; ++i) {
        double vis = 0;
        b.visible[i] = shown && Num(root, Path(np::ClipName(np::kNames[i]).c_str(), "_visible"), vis) && vis != 0;
        if (!b.visible[i]) continue;
        int cmd = np::PromptCommand(np::kNames[i]);
        b.key[i] = np::PromptKey(np::kNames[i], cmd ? keybinds::BoundKey(cmd) : 0);
        if (g_overOn && FindTaken(root))
            if (const Prompt* p = OverFor(i)) b.key[i] = p->vk;
    }
    if (g_overOn || g_restoring) OverrideDraw(root, b, shown);
    else if (!g_extra.label.empty() || g_extraRoot) ExtraDraw(root, b, shown);
    LogPrompts(root, b);

    // Rectangles only while the pointer is near the bar (or for the test).
    np::Rect barRect;
    bool nearBar = shown && b.havePointer && Bounds(root, kBar, barRect) && barRect.Contains(b.px, b.py, kBarMargin);
    if (nearBar || ((g_testOn || g_overOn) && shown)) {
        b.rectsRead = true;
        bool any = false;
        for (int i = 0; i < np::kCount; ++i)
            if (b.visible[i] && Bounds(root, std::string(kBar) + "." + np::ClipName(np::kNames[i]), b.rect[i])) any = true;
        if (!any && !g_loggedNoRect && nearBar) {
            g_loggedNoRect = true;
            logger::Write("NavBar: could not read the prompts' bounds (getBounds); clicks on the bar do nothing");
        }
    }
    bool clickable[np::kCount] = {};
    for (int i = 0; i < np::kCount; ++i) clickable[i] = b.visible[i] && b.key[i] != 0;
    if (b.rectsRead && b.havePointer && g_enabled)
        b.hover = np::HitPrompt(b.rect, clickable, np::kCount, b.px, b.py, kHoverMargin);

    if (g_tint.root && g_tint.root != root && g_frame - g_tint.frame > 2) g_tint = Tint();  // its bar is gone
    if (g_tint.root == root) g_tint.frame = g_frame;
    if (b.hover >= 0) {
        if (g_tint.root == root && g_tint.idx != b.hover) ClearTint(root);
        // Another bar still drawn has a tinted label: that bar puts it back first (only touched while it draws).
        if (!g_tint.root || g_tint.root == root) {
            SetTint(root, b.hover);
            g_tint.frame = g_frame;
        }
        g_hitFrame = g_frame;
        g_hover.store(static_cast<uint32_t>(b.hover + 1) | static_cast<uint32_t>(b.key[b.hover]) << 8);
        g_hoverMs.store(timing::Ms());
    } else if (g_tint.root == root) {
        ClearTint(root);
    }
    g_bar = b;
}

// ---- Test (flag file DS2Fix_navbartest) ---------------------------------------------------------------------------
struct InvSeen {
    void* root = nullptr;
    uint64_t frame = 0;
    bool moreInfo = false;
    bool itemView = false;
};
InvSeen g_inv;  // the inventory page movie, as of its last draw
struct MapSeen {
    void* root = nullptr;
    uint64_t frame = 0;
    bool questList = false;
};
MapSeen g_mapMv;  // the map screen movie, as of its last draw
void InventoryDraw(void* root) {
    double more = 0, sel = 0;
    if (!Num(root, "_root.m_PageMC.m_ItemSelection.m_MoreInfoMC._visible", more)) return;
    g_inv.root = root;
    g_inv.frame = g_frame;
    g_inv.moreInfo = more != 0;
    g_inv.itemView = Num(root, "_root.m_PageMC.m_ItemSelection._visible", sel) && sel != 0;
}

bool IsPopupUrl(const std::string& url) {
    return url.find("genericpopup") != std::string::npos || url.find("infodialog") != std::string::npos;
}

void Draw(void* root) {
    double x = 0, y = 0;
    MouseSeen* own = nullptr;
    if (gfx::GetNumber(root, "_root._xmouse", x) && gfx::GetNumber(root, "_root._ymouse", y)) own = NoteMouse(root, x, y);
    std::string url;
    if (gfx::GetString(root, "_root._url", url)) {
        for (char& c : url) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (IsPopupUrl(url)) {
            g_popupFrame = g_frame;
            if (!g_loggedPopup) {
                g_loggedPopup = true;
                logger::Info("NavBar: popup up ({}): bar prompts not clickable while it shows", url);
            }
            return;
        }
    }
    double n = 0;
    if (gfx::GetNumber(root, "_root.m_NavBar.m_ButtonOrderArray.length", n) && n > 0) {
        BarDraw(root, own);
        return;
    }
    if (!g_testOn) return;
    InventoryDraw(root);
    double quest = 0;
    if (gfx::GetNumber(root, "_root.g_QuestMenuVisible", quest)) {  // the map screen (ChronicleMenu_Quest)
        g_mapMv.root = root;
        g_mapMv.frame = g_frame;
        g_mapMv.questList = quest != 0;
    }
}

bool SafeDraw(void* root) {
    __try {
        Draw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SafeClearTint(void* root) {
    __try {
        ClearTint(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    static bool failed = false;
    if (failed) return;
    if (!g_active) {  // e.g. the DS2Fix menu opened over a hovered prompt: give the label its colour back
        if (g_tint.root == root && !SafeClearTint(root)) g_tint = Tint();
        return;
    }
    if (!SafeDraw(root)) {
        failed = true;
        g_hover.store(0);
        g_tint = Tint();
        logger::Write("NavBar: exception while reading the navigation bar; clickable prompts off");
    }
}

// ---- Window thread: clicks ----------------------------------------------------------------------------------------
std::atomic<int> g_pressIdx{-1};  // prompt the left button went down on (written by the window thread)

bool HoverNow(int& idx, int& vk) {
    uint32_t h = g_hover.load();
    if (!h || timing::Ms() - g_hoverMs.load() > kHoverMaxAgeMs) return false;
    idx = static_cast<int>(h & 0xFF) - 1;
    vk = static_cast<int>(h >> 8);
    return idx >= 0 && vk != 0;
}

void OnMouse(RAWMOUSE& m) {
    USHORT f = m.usButtonFlags;
    if (f & RI_MOUSE_LEFT_BUTTON_DOWN) {
        int idx, vk;
        if (HoverNow(idx, vk)) {
            g_pressIdx = idx;
            m.usButtonFlags &= static_cast<USHORT>(~RI_MOUSE_LEFT_BUTTON_DOWN);  // the game never sees this press
            ++g_pressedSwallowed;
        } else {
            g_pressIdx = -1;
        }
    }
    if ((f & RI_MOUSE_LEFT_BUTTON_UP) && g_pressIdx >= 0) {  // the release itself still reaches the game
        int idx, vk;
        if (HoverNow(idx, vk) && idx == g_pressIdx) {
            uint32_t expected = 0;
            g_click.compare_exchange_strong(expected, static_cast<uint32_t>(idx + 1) | static_cast<uint32_t>(vk) << 8);
        }
        g_pressIdx = -1;
    }
}

}  // namespace

bool PointerOnPrompt() {
    int idx, vk;
    return g_pressIdx.load() >= 0 || HoverNow(idx, vk);
}

namespace {
// ---- Game thread: key presses -------------------------------------------------------------------------------------
void SendKey(int vk, bool up) {
    UINT scan = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = static_cast<WORD>(scan & 0xFF);
    in.ki.dwFlags = KEYEVENTF_SCANCODE | ((scan >> 8) == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0) | (up ? KEYEVENTF_KEYUP : 0);
    input::Send(in);
}

void StartPhase(double now) {
    g_phase.Reset();
    g_phase.Update(true, now, 2, kPhaseSeconds);
}

void KeyTick(double now) {
    if (g_heldVk || g_inGap) {
        if (!g_phase.Update(true, now, 2, kPhaseSeconds)) return;
        if (g_heldVk) {
            SendKey(g_heldVk, true);
            g_heldVk = 0;
            g_inGap = true;
            StartPhase(now);
            return;
        }
        g_inGap = false;
    }
    uint32_t c = g_click.exchange(0);
    if (!c) return;
    int idx = static_cast<int>(c & 0xFF) - 1;
    int vk = static_cast<int>(c >> 8);
    if (!g_enabled || idx < 0 || idx >= np::kCount || !vk) return;
    std::string label;
    if (g_bar.root && g_bar.frame + 2 >= g_frame)
        gfx::GetString(g_bar.root, Path(np::ClipName(np::kNames[idx]).c_str(), "textField.text").c_str(), label);
    logger::Info("NavBar: click on \"{}\" ({}) -> {}", label, np::kNames[idx], KeyText(vk));
    SendKey(vk, false);
    g_heldVk = vk;
    ++g_keysSent;
    StartPhase(now);
}

// ---- Test ---------------------------------------------------------------------------------------------------------
// Real mouse input throughout (SendInput: moves steered on the movie pointer, left button down / up), so the click
// goes the way a player's does: raw input -> OnMouse -> key press, and the world map's own click handling sees the
// button as well. Each case runs once, when its screen is in front:
//
// Inventory (the session opens it; file content "open" makes the test press the Character Menu key itself), once the
// item view shows the "More Info" prompt:
//   1. moves onto "More Info" (context2): the hover must find it and tint its label; clicks: More Info must open
//      (m_MoreInfoMC._visible), with exactly one key press sent and the press hidden from the game;
//   2. clicks "More Info" again: it must close;
//   3. moves onto "Back" (cancel) and clicks: the page must react (the item view closes, or the inventory window is
//      left).
// World map (the session opens it: O menu, map tab), with the quest list closed and the map at rest:
//   1. moves onto "Toggle Quest Display" (context2, Tab) and clicks, moving the pointer 2 px while the button is held
//      (a shaky click): the quest list must open (_root.g_QuestMenuVisible) with one key press sent and one press
//      hidden, the map's view center must not move from the press until the key has gone out, and no click glide /
//      double-click fast travel may start;
//   2. clicks it again: the quest list closes, same checks;
//   3. double-clicks it (two clicks about 120 ms apart; the second used to count as a double click and fast travel):
//      two key presses, the list ends closed, the center still put, no fast travel.
// Each case logs "NavBarTest: RESULT <case> PASS|FAIL ...".
enum class TCase { Inventory, Map };
enum class TStep { WaitMenu, WaitPrompt, Move, Press, Release, Check, Done };
struct Test {
    bool open = false;          // press the Character Menu key ourselves
    bool opened = false;
    double openedAt = -1;
    double gameplaySince = -1;
    int tabClicks = 0;          // Inventory tab clicks while waiting for the inventory page
    double tabAt = -1;
    bool invDone = false, mapDone = false;
    TCase kase = TCase::Inventory;
    TStep step = TStep::WaitMenu;
    int stage = 0;
    double t = 0;               // step start
    double waitLog = 0;
    int target = -1;            // prompt index being clicked
    int moves = 0;
    uint64_t nextFrame = 0;
    double lastX = 0, lastY = 0, sentX = 0, sentY = 0, gainX = 1, gainY = 1;
    bool moved = false;
    int clicks = 1, clicksLeft = 0;  // clicks in this stage, still to do
    bool jiggled = false;
    bool beforeItems = false;
    std::string beforeWindow;
    int keysBefore = 0, swallowedBefore = 0;
    // Map: view center at the press, largest drift from it until the key went out, and whether a glide started.
    bool haveCenter = false, watchCenter = false;
    float cx = 0, cy = 0;
    double drift = 0;
    bool glided = false;
    int passed = 0;
    std::string fails;
};
Test g_test;

const char* CaseName() { return g_test.kase == TCase::Map ? "map" : "inventory"; }

void TestFinish() {
    bool pass = g_test.passed == 3 && g_test.fails.empty();
    logger::Info("NavBarTest: RESULT {} {} ({}/3 steps ok{}{})", CaseName(), pass ? "PASS" : "FAIL", g_test.passed,
                 g_test.fails.empty() ? "" : "; ", g_test.fails);
    (g_test.kase == TCase::Map ? g_test.mapDone : g_test.invDone) = true;
    g_test.step = g_test.invDone && g_test.mapDone ? TStep::Done : TStep::WaitMenu;
    g_test.passed = 0;
    g_test.fails.clear();
    g_test.waitLog = 0;
    g_test.watchCenter = false;
}

void TestFail(const char* what) {
    if (!g_test.fails.empty()) g_test.fails += "; ";
    g_test.fails += what;
    logger::Info("NavBarTest: FAIL ({}): {}", CaseName(), what);
}

void SendMouse(DWORD flags, long dx = 0, long dy = 0) {
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = flags;
    input::Send(in);
}

bool BarFresh() { return g_bar.root && g_frame - g_bar.frame <= 2; }
bool InvFresh() { return g_inv.root && g_frame - g_inv.frame <= 2; }
bool MapFresh() { return g_mapMv.root && g_frame - g_mapMv.frame <= 2; }

void StartStage(int stage, double now) {
    Test& t = g_test;
    t.stage = stage;
    bool map = t.kase == TCase::Map;
    t.target = np::IndexOf(!map && stage == 2 ? "cancel" : "context2");
    t.clicks = map && stage == 2 ? 2 : 1;
    t.step = TStep::Move;
    t.t = now;
    t.moves = 0;
    t.moved = false;
    static const char* kInv[] = {"click More Info (opens it)", "click More Info again (closes it)", "click Back"};
    static const char* kMap[] = {"click Toggle Quest Display, pointer shaking 2 px while held (opens the list)",
                                 "click it again (closes the list)", "double-click it (opens and closes the list)"};
    logger::Info("NavBarTest: {} step {}: {}", CaseName(), stage + 1, map ? kMap[stage] : kInv[stage]);
}

// Map case: follows the view center from the press until the (last) key press has gone out.
void WatchCenter() {
    Test& t = g_test;
    if (t.kase != TCase::Map || !t.watchCenter) return;
    float x = 0, y = 0;
    if (t.haveCenter && worldmap::ViewCenter(x, y))
        t.drift = std::max(t.drift, static_cast<double>(std::hypot(x - t.cx, y - t.cy)));
    if (worldmap::ClickMoving()) t.glided = true;
    if (g_keysSent - t.keysBefore >= t.clicks) t.watchCenter = false;  // the last key is out: Tab may move it now
}

void BeginClick(double now) {
    Test& t = g_test;
    SendMouse(MOUSEEVENTF_LEFTDOWN);
    t.jiggled = false;
    t.step = TStep::Press;
    t.t = now;
}

// Whether the screen did what the stage's click should do.
bool Reacted(const char*& how) {
    Test& t = g_test;
    if (t.kase == TCase::Map) {
        how = t.stage == 0 ? "quest list opened" : t.stage == 1 ? "quest list closed" : "quest list toggled twice";
        if (t.stage == 2) return MapFresh() && !g_mapMv.questList && g_keysSent - t.keysBefore >= 2;
        return MapFresh() && g_mapMv.questList == (t.stage == 0);
    }
    if (t.stage == 0) {
        how = "More Info opened";
        return InvFresh() && g_inv.moreInfo;
    }
    if (t.stage == 1) {
        how = "More Info closed";
        return InvFresh() && !g_inv.moreInfo;
    }
    if (!itemhelp::InventoryOpen()) {
        how = "inventory window left";
        return true;
    }
    if (t.beforeWindow != gamestate::ActiveWindowName()) {
        how = "window changed";
        return true;
    }
    how = "item view closed";
    return InvFresh() && t.beforeItems && !g_inv.itemView;
}

void RunTest(double now) {
    Test& t = g_test;
    WatchCenter();
    switch (t.step) {
        case TStep::WaitMenu: {
            if (!t.invDone && itemhelp::InventoryOpen()) {
                t.kase = TCase::Inventory;
                t.step = TStep::WaitPrompt;
                t.t = now;
                logger::Write("NavBarTest: inventory open; waiting for the More Info prompt");
                return;
            }
            if (!t.mapDone && worldmap::IsOpen()) {
                t.kase = TCase::Map;
                t.step = TStep::WaitPrompt;
                t.t = now;
                logger::Write("NavBarTest: world map open; waiting for the Toggle Quest Display prompt");
                return;
            }
            if (t.open && !t.opened && !t.invDone) {
                if (gamestate::InGameplay()) {
                    if (t.gameplaySince < 0) t.gameplaySince = now;
                    if (now - t.gameplaySince > 2) {
                        int key = keybinds::BoundKey(np::kCmdChronicleMenu);  // O: the tabbed menu; Character Menu (I) opens the pause menu
                        t.opened = true;
                        t.openedAt = now;
                        if (key && !np::IsMouseVk(key)) {
                            logger::Info("NavBarTest: opening the Chronicle menu ({}), then its Inventory tab", KeyText(key));
                            SendKey(key, false);
                            g_heldVk = key;  // released by KeyTick
                            StartPhase(now);
                        } else {
                            logger::Write("NavBarTest: no key bound to the Character Menu command; open it by hand");
                        }
                    }
                } else {
                    t.gameplaySince = -1;
                }
            }
            // The tabbed menu reopens on the page it was last on (another probe may have left it elsewhere): once
            // it is in front without the inventory, click its Inventory tab as the tab row does (up to 3, 2 s apart).
            const char* win = gamestate::ActiveWindowName();
            if (t.opened && !t.invDone && now - t.openedAt > 1.5 && win && _strnicmp(win, "ui_inventory/", 13) == 0 &&
                t.tabClicks < 3 && (t.tabAt < 0 || now - t.tabAt > 2.0)) {
                static const char* const kInventoryTab[] = {"inventory"};
                char tabs[256];
                int index = -1;
                int r = appearancemenu::ClickMenuTab(kInventoryTab, 1, tabs, sizeof tabs, &index);
                if (r != 0) {
                    t.tabAt = now;
                    ++t.tabClicks;
                    if (r != 2)
                        logger::Info("NavBarTest: the menu opened on {}: Inventory tab {} {} (tabs: {})", win, index + 1,
                                     r == 1 ? "clicked" : r == -1 ? "NOT FOUND" : "click FAILED", tabs);
                    if (r == -1) t.tabClicks = 3;
                }
            }
            if (t.opened && !t.invDone && now - t.waitLog > 10 && gamestate::InMenu()) {
                t.waitLog = now;
                logger::Info("NavBarTest: waiting for the inventory page (menu window {})",
                             gamestate::ActiveWindowName());
            }
            return;
        }
        case TStep::WaitPrompt: {
            int more = np::IndexOf("context2");
            bool prompt = BarFresh() && g_bar.visible[more] && g_bar.rect[more].Valid();
            bool ready, open;
            if (t.kase == TCase::Map) {
                open = worldmap::IsOpen();
                ready = prompt && MapFresh() && !g_mapMv.questList && !worldmap::ClickMoving() && now - t.t > 1.5;
            } else {
                open = itemhelp::InventoryOpen();
                ready = prompt && InvFresh() && g_inv.itemView && !g_inv.moreInfo;
            }
            if (ready) {
                StartStage(0, now);
                return;
            }
            if (now - t.waitLog > 10) {
                t.waitLog = now;
                if (t.kase == TCase::Map)
                    logger::Info("NavBarTest: waiting: bar {}, Toggle Quest Display prompt {}, map movie {}, quest list "
                                 "open {} (close it), map moving {}",
                                 BarFresh() ? 1 : 0, prompt ? 1 : 0, MapFresh() ? 1 : 0, g_mapMv.questList ? 1 : 0,
                                 worldmap::ClickMoving() ? 1 : 0);
                else
                    logger::Info("NavBarTest: waiting: bar {}, More Info prompt {}, inventory movie {}, item view {}, "
                                 "More Info open {}",
                                 BarFresh() ? 1 : 0, prompt ? 1 : 0, InvFresh() ? 1 : 0, g_inv.itemView ? 1 : 0,
                                 g_inv.moreInfo ? 1 : 0);
            }
            if (!open && now - t.t > 5) {
                t.step = TStep::WaitMenu;
                logger::Info("NavBarTest: {} closed before the test could run; waiting again", CaseName());
            }
            return;
        }
        case TStep::Move: {
            if (!BarFresh() || !g_bar.havePointer || t.target < 0 || !g_bar.rect[t.target].Valid()) {
                if (now - t.t > 5) {
                    TestFail("bar or prompt rectangle not available");
                    TestFinish();
                }
                return;
            }
            const np::Rect& r = g_bar.rect[t.target];
            if (g_bar.hover == t.target) {
                double c = 0;
                std::string color = Path(np::ClipName(np::kNames[t.target]).c_str(), "textField.textColor");
                bool tinted = Num(g_bar.root, color, c) && c == kTint;
                logger::Info("NavBarTest: pointer on \"{}\" after {} moves at ({:.0f}, {:.0f}), prompt ({:.0f}, {:.0f})-"
                             "({:.0f}, {:.0f}), label tinted {}",
                             np::kNames[t.target], t.moves, g_bar.px, g_bar.py, r.xMin, r.yMin, r.xMax, r.yMax,
                             tinted ? 1 : 0);
                if (!tinted) TestFail("hover label not tinted");
                t.beforeItems = g_inv.itemView;
                t.beforeWindow = gamestate::ActiveWindowName();
                t.keysBefore = g_keysSent;
                t.swallowedBefore = g_pressedSwallowed.load();
                t.haveCenter = t.kase == TCase::Map && worldmap::ViewCenter(t.cx, t.cy);
                t.watchCenter = t.kase == TCase::Map;
                t.drift = 0;
                t.glided = false;
                t.clicksLeft = t.clicks;
                BeginClick(now);
                return;
            }
            if (g_frame < t.nextFrame) return;
            if (t.moves >= 80) {
                TestFail("pointer never got onto the prompt (hover not found)");
                TestFinish();
                return;
            }
            if (t.moved) {
                double ox = g_bar.px - t.lastX, oy = g_bar.py - t.lastY;
                if (std::fabs(ox) > 1 && std::fabs(t.sentX) > 2) t.gainX = std::clamp(t.sentX / ox, 0.1, 20.0);
                if (std::fabs(oy) > 1 && std::fabs(t.sentY) > 2) t.gainY = std::clamp(t.sentY / oy, 0.1, 20.0);
            }
            double dx = std::clamp((r.CenterX() - g_bar.px) * t.gainX, -300.0, 300.0);
            double dy = std::clamp((r.CenterY() - g_bar.py) * t.gainY, -300.0, 300.0);
            if (t.moves % 10 == 0)
                logger::Info("NavBarTest: move {}: pointer ({:.1f}, {:.1f}), target ({:.1f}, {:.1f}), sending ({:.0f}, "
                             "{:.0f})",
                             t.moves, g_bar.px, g_bar.py, r.CenterX(), r.CenterY(), dx, dy);
            t.lastX = g_bar.px;
            t.lastY = g_bar.py;
            t.sentX = dx;
            t.sentY = dy;
            t.moved = true;
            ++t.moves;
            t.nextFrame = g_frame + 4;
            SendMouse(MOUSEEVENTF_MOVE, static_cast<long>(dx), static_cast<long>(dy));
            return;
        }
        case TStep::Press: {
            bool shaky = t.kase == TCase::Map && t.stage == 0;
            double hold = shaky ? 0.25 : t.clicks > 1 ? 0.05 : 0.08;
            if (shaky && !t.jiggled && now - t.t > 0.1) {  // a couple of px of drag while held
                SendMouse(MOUSEEVENTF_MOVE, 2, 1);
                t.jiggled = true;
            }
            if (now - t.t < hold) return;
            SendMouse(MOUSEEVENTF_LEFTUP);
            --t.clicksLeft;
            t.step = TStep::Release;
            t.t = now;
            return;
        }
        case TStep::Release:
        case TStep::Check: {
            if (t.step == TStep::Release && t.clicksLeft > 0) {  // double click: the second press shortly after
                if (now - t.t < 0.07) return;
                BeginClick(now);
                return;
            }
            const char* how = "";
            bool reacted = Reacted(how);
            bool timeUp = now - t.t > 2.0;
            if (!reacted && !timeUp) return;
            // Let a late extra key press (or a glide / fast travel) show up before judging.
            if (reacted && t.step == TStep::Release) {
                t.step = TStep::Check;
                t.t = now;
                return;
            }
            if (t.step == TStep::Check && now - t.t < 0.5) return;
            if (t.kase == TCase::Map && worldmap::ClickMoving()) t.glided = true;
            int keys = g_keysSent - t.keysBefore;
            int swallowed = g_pressedSwallowed.load() - t.swallowedBefore;
            bool ok = reacted && keys == t.clicks && swallowed == t.clicks;
            char extra[160] = "";
            if (t.kase == TCase::Map) {
                bool still = t.haveCenter && t.drift < 1e-3;
                ok = ok && still && !t.glided;
                std::snprintf(extra, sizeof extra, ", map center %s (moved %.4f), click glide / fast travel %s",
                              !t.haveCenter ? "unknown" : still ? "held" : "MOVED", t.drift,
                              t.glided ? "STARTED" : "none");
            }
            logger::Info("NavBarTest: {} step {}: {} ({} key press(es) sent, {} press(es) hidden from the game{})",
                         CaseName(), t.stage + 1, reacted ? how : "no reaction within 2 s", keys, swallowed, extra);
            if (ok) {
                ++t.passed;
            } else {
                char what[256];
                std::snprintf(what, sizeof what, "step %d: %s, %d key press(es), %d hidden press(es)%s", t.stage + 1,
                              reacted ? "reacted" : "no reaction", keys, swallowed, extra);
                TestFail(what);
            }
            t.watchCenter = false;
            if (t.stage < 2 && reacted) StartStage(t.stage + 1, now);
            else TestFinish();
            return;
        }
        case TStep::Done:
            return;
    }
}

// ---- Frame --------------------------------------------------------------------------------------------------------
void OnTick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    ++g_frame;
    double now = timing::Seconds();
    g_active = gamestate::InMenu() && !input::Blocked();
    g_enabled = g_active && !keycombos::PromptOpen() && g_frame - g_popupFrame > 2;
    if (g_hitFrame + 1 < g_frame || !g_enabled) g_hover.store(0);  // no prompt under the pointer last frame
    if (g_tint.root && g_frame - g_tint.frame > 30) g_tint = Tint();  // its bar is gone
    if (!g_active) {
        g_bar.root = nullptr;
        g_inv.root = nullptr;
        g_mapMv.root = nullptr;
    }
    KeyTick(now);
    if (g_testOn) RunTest(now);
    if (g_restoring) {
        bool left = false;
        for (Taken& t : g_taken)
            if (t.root) {
                if (g_frame - g_restoreFrame > 60) t = Taken();  // its bar was not drawn again: gone
                else left = true;
            }
        if (!left) g_restoring = false;
    }
}
}  // namespace

void SetPrompts(const std::vector<Prompt>& prompts) {
    bool same = g_overOn && prompts.size() == g_over.size();
    for (size_t i = 0; same && i < prompts.size(); ++i)
        same = prompts[i].slot == g_over[i].slot && prompts[i].label == g_over[i].label &&
               prompts[i].vk == g_over[i].vk && prompts[i].key == g_over[i].key && std::strcmp(prompts[i].pad, g_over[i].pad) == 0 &&
               prompts[i].dim == g_over[i].dim && (prompts[i].glyph == nullptr) == (g_over[i].glyph == nullptr) &&
               (!prompts[i].glyph || std::strcmp(prompts[i].glyph, g_over[i].glyph) == 0);
    if (same) return;
    if (!g_overOn && !g_restoring) {
        g_before.clear();
        for (Taken& t : g_taken) t = Taken();
    }
    g_over = prompts;
    g_overOn = true;
    g_restoring = false;
}

void SetExtra(const std::string& label, const char* key, int vk) { g_extra = {label, key, vk}; }
void ClearExtra(const std::string& label) {
    if (g_extra.label == label) g_extra = {};
}

void ClearPrompts() {
    if (!g_overOn) return;
    g_overOn = false;
    g_over.clear();
    g_restoring = true;
    g_restoreFrame = g_frame;
}

bool ShowingPrompts() { return g_overOn; }
std::string PromptsShown() { return g_lastPrompts; }
std::string PromptsBefore() { return g_before; }

bool PromptGeometry(const char* slot, navprompts::Rect& rect, double& px, double& py) {
    int i = np::IndexOf(slot ? slot : "");
    if (i < 0 || !g_bar.root || g_frame - g_bar.frame > 2 || !g_bar.visible[i] || !g_bar.rect[i].Valid() ||
        !g_bar.havePointer)
        return false;
    rect = g_bar.rect[i];
    px = g_bar.px;
    py = g_bar.py;
    return true;
}

void Install(const std::wstring& gameDir) {
    std::wstring flag = gameDir + L"DS2Fix_navbartest";
    if (GetFileAttributesW(flag.c_str()) != INVALID_FILE_ATTRIBUTES) {
        char buf[32]{};
        if (FILE* f = _wfopen(flag.c_str(), L"rb")) {
            size_t n = std::fread(buf, 1, sizeof buf - 1, f);
            buf[n] = 0;
            std::fclose(f);
        }
        DeleteFileW(flag.c_str());  // one run
        g_testOn = true;
        g_test.open = std::strstr(buf, "open") != nullptr;
        // "map" / "inventory": only that screen's case (a combined session opens the other screen for other checks).
        if (std::strstr(buf, "map")) g_test.invDone = true;
        if (std::strstr(buf, "inventory")) g_test.mapDone = true;
        logger::Info("NavBarTest: on ({})", g_test.open ? "opens the character menu after 2 s of gameplay"
                                                        : "waits for the inventory / world map to be opened");
    }
    if (!gfx::Install()) {
        logger::Write("NavBar: NOT applied (no Scaleform hook)");
        return;
    }
    framelimiter::AddTickListener(OnTick);
    hud::AddDrawListener(OnDraw);
    gfx::AddInvokeFilter(OnInvoke);
    input::AddMouseFilter(OnMouse);
    logger::Write("NavBar: installed (click a navigation bar prompt to press its key)");
}
}  // namespace fixes::navbar
