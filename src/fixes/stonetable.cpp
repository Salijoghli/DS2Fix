// Blackroot's window (ui_merchant/blackrootmenu, movie ui_merchant/BlackrootMenu.swf): what the stones give, before they
// are traded. The game names the bonus only after the trade; its "are you sure" question doesn't either.
//
// The movie: three slots at the top (m_PageMC.m_StoneSlot1..3, their contents in _root.g_StoneSlots[i].data, null when
// empty; data.image is the stone's icon), the held stones (m_PageMC.m_Stones.m_Stone1..3) and the Trade Stones button
// (m_PageMC.m_Button1), which is only enabled, and only shows text, with three stones in. After a trade the clip
// m_CharacterUpgrade covers that lower part ("Attribute Bonus:") and the slots are empty.
//
// Added, all clips and fields of our own in m_PageMC, made when the window's movie is first drawn:
//   - the bonus of the three placed stones (stonetablelogic.h), one line between the held stones and the Trade Stones
//     button, which moves down a little for it. Name left, value right, as the game's own bonus line after the trade;
//   - a list of all ten combinations beside the box, opened and closed with the window's free prompt: the movie asks
//     its owner for four prompts (updateNavigationButton accept / cancel / context1 / context2) and always asks for an
//     empty context2 (Y, Tab). That request is replaced by one for "Combinations", except while the bonus of a trade is
//     shown. The movie does nothing with the key itself (handleInput only knows CONTEXT1 and BACK, a stone or the button
//     ignores the code), so DS2Fix only listens for it; a click on the prompt sends Tab (navbar.cpp). Stones can be
//     picked with the list open: combinations the placed stones rule out are dimmed, the one they make is marked.
// The names are the game's own text keys, so they are in the game's language. They are translated here: a field that the
// movie translates itself (its whole text a "$" key) comes out in a font the movie doesn't have.

#include "fixes/stonetable.h"

#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>

#include "dialogwidelogic.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/rename.h"
#include "gfx.h"
#include "input.h"
#include "log.h"
#include "stonetablelogic.h"

namespace fixes::stonetable {
namespace {
namespace st = ::stonetable;
using Value = gfx::Value;

constexpr const char* kWindow = "ui_merchant/blackrootmenu";
constexpr const char* kPrompt = "Combinations";
const std::string kPage = "_root.m_PageMC";
const std::string kList = kPage + ".ds2fixStones";
const std::string kName = kPage + ".ds2fixBonusName", kValue = kPage + ".ds2fixBonusValue";
constexpr const char* kFmt = "_root.ds2fixStoneFmt";
constexpr const char *kFontSmall = "$MenuFontSmall", *kFontLarge = "$MenuFontLarge";

// Page coordinates (1280 x 720). The game's box is 153..417 x 195..525, the held stones 175..398, down to 440.
constexpr double kButtonY = 475;  // Trade Stones; the game has it at 463.9
constexpr double kBonusX = 174, kBonusRight = 400, kBonusY = 447, kBonusSize = 16;
constexpr double kListX = 452, kListY = 195, kListW = 350, kListH = 330;
constexpr double kTitleX = 16, kTitleY = 10, kTitleSize = 24;
constexpr double kRowsY = 46, kRowH = 27.5, kIconSize = 24, kIconStep = 24.5, kIconArt = 64;
constexpr double kNameX = 98, kValueRight = kListW - 14, kRowSize = 17, kMarkX = kNameX - 6;
// The game's box, in the texture its movie draws it from: the whole picture (with its rough edge), and its even inside.
constexpr const char* kBoxArt[] = {"img://ui_merchant/ui_BlackrootMenu_I8", "img://ui_BlackrootMenu_I8"};
constexpr double kArtX = 624, kArtY = 610, kArtW = 306, kArtH = 359, kArtLeft = 21, kArtTop = 6, kArtInW = 264, kArtInH = 330;
constexpr int kArtFrames = 90;  // drawn frames to wait for a name
constexpr double kNameColor = 0x9C94D0, kValueColor = 0xFFFFFF, kTitleColor = 0x999999;
constexpr double kDimAlpha = 38;

std::atomic<bool> g_front{false};    // the window is in front, no question over it
std::atomic<bool> g_toggle{false};   // Y / Tab pressed, for the next draw
std::atomic<DWORD> g_gameThread{0};
// Game thread.
void* g_window = nullptr;
bool g_open = false;
bool g_failed = false;       // this window could not be set up (logged once)
bool g_prompt = false;       // the window's last Accept prompt was one of picking stones
st::Placed g_drawn;          // what the bonus line and the list's marks were last drawn for
bool g_drawnValid = false;
int g_art = 0;               // the list's box: index into kBoxArt being loaded, -1 when settled
int g_artFrames = 0;
int g_logs = 0;

bool Num(void* root, const std::string& path, double& out) { return gfx::GetNumber(root, path.c_str(), out); }
void Set(void* root, const std::string& path, double v) { gfx::SetNumber(root, path.c_str(), v); }
void Show(void* root, const std::string& path, bool v) { gfx::SetBool(root, (path + "._visible").c_str(), v); }
Value N(double v) { return Value::Number(v); }
Value S(const char* v) { return Value::String(v); }
bool IsObject(const Value& v) { return (v.type & 0x8F) >= 8 && (v.type & 0x8F) <= 11; }

void Log(const std::string& line) {
    if (g_logs < 60) logger::Write("Stones: " + line);
    ++g_logs;
}

// A one-line text field in `parent` with the window's own text format (the merchant's name), our font, size and colour.
bool Field(void* root, const std::string& parent, const std::string& name, double depth, double x, double y, double w,
           const char* font, double size, double color, const char* align) {
    gfx::Call(root, parent + ".createTextField", {S(name.c_str()), N(depth), N(x), N(y), N(w), N(size * 1.5)});
    const std::string f = parent + "." + name, model = kPage + ".m_MerchantName";
    double probe = 0;
    if (!Num(root, f + "._x", probe)) return false;
    Value fmt;
    bool ok = gfx::InvokeResult(root, (model + ".getTextFormat").c_str(), nullptr, 0, fmt) && IsObject(fmt) &&
              gfx::SetValue(root, kFmt, fmt);
    gfx::ReleaseValue(fmt);
    if (!ok) return false;
    const std::string t = kFmt;
    gfx::SetString(root, (t + ".align").c_str(), align);
    gfx::SetString(root, (t + ".font").c_str(), font);
    Set(root, t + ".size", size);
    Set(root, t + ".color", color);
    double embed = 1;
    Num(root, model + ".embedFonts", embed);
    gfx::SetBool(root, (f + ".embedFonts").c_str(), embed != 0);
    for (const char* off : {".selectable", ".multiline", ".wordWrap", ".html"}) gfx::SetBool(root, (f + off).c_str(), false);
    Value fv;
    if (gfx::GetValue(root, kFmt, fv)) gfx::Invoke(root, (f + ".setNewTextFormat").c_str(), &fv, 1);
    gfx::ReleaseValue(fv);
    return true;
}

// The field's text, made smaller until it fits `width` (long names in other languages). Returns its width.
double Text(void* root, const std::string& f, const char* text, double size, double width) {
    gfx::SetString(root, (f + ".text").c_str(), text);
    double w = 0;
    for (double s = size; Num(root, f + ".textWidth", w) && w > width && s > size * 0.6; s -= 1) {
        Value fmt;
        if (gfx::InvokeResult(root, (f + ".getTextFormat").c_str(), nullptr, 0, fmt) && IsObject(fmt) &&
            gfx::SetValue(root, kFmt, fmt)) {
            Set(root, std::string(kFmt) + ".size", s - 1);
            Value fv;
            if (gfx::GetValue(root, kFmt, fv)) gfx::Invoke(root, (f + ".setTextFormat").c_str(), &fv, 1);
            gfx::ReleaseValue(fv);
        }
        gfx::ReleaseValue(fmt);
    }
    return w;
}

void Clip(void* root, const std::string& parent, const std::string& name, double depth) {
    gfx::Call(root, parent + ".createEmptyMovieClip", {S(name.c_str()), N(depth)});
}

// A filled rectangle; rough: with the uneven ink edge of the game's boxes.
void Fill(void* root, const std::string& clip, double w, double h, double color, double alpha, bool rough) {
    constexpr double kStep = 6;
    gfx::Call(root, clip + ".beginFill", {N(color), N(alpha)});
    gfx::Call(root, clip + ".moveTo", {N(0), N(0)});
    if (rough) {
        int n = 0;
        auto edge = [&] { return ::dialogwide::InkEdge(++n) * 1.5; };
        auto to = [&](double x, double y) { gfx::Call(root, clip + ".lineTo", {N(x), N(y)}); };
        for (double x = kStep; x < w; x += kStep) to(x, -edge());
        for (double y = 0; y < h; y += kStep) to(w + edge(), y);
        for (double x = w; x > 0; x -= kStep) to(x, h + edge());
        for (double y = h; y > 0; y -= kStep) to(-edge(), y);
    } else {
        gfx::Call(root, clip + ".lineTo", {N(w), N(0)});
        gfx::Call(root, clip + ".lineTo", {N(w), N(h)});
        gfx::Call(root, clip + ".lineTo", {N(0), N(h)});
    }
    gfx::Call(root, clip + ".lineTo", {N(0), N(0)});
    gfx::Call(root, clip + ".endFill");
}

// The list's box in the game's own art: the texture in a clip, cut to the box and stretched to the list's width.
void LoadArt(void* root) {
    const std::string art = kList + ".art";
    Clip(root, kList, "art", 2);
    Show(root, art, false);
    const double sx = kListW / kArtInW, sy = kListH / kArtInH;
    Set(root, art + "._x", -kArtLeft * sx);
    Set(root, art + "._y", -kArtTop * sy);
    Set(root, art + "._xscale", sx * 100);
    Set(root, art + "._yscale", sy * 100);
    Clip(root, art, "pic", 1);
    Set(root, art + ".pic._x", -kArtX);
    Set(root, art + ".pic._y", -kArtY);
    Clip(root, art + ".pic", "img", 1);
    Clip(root, art, "cut", 2);
    Fill(root, art + ".cut", kArtW, kArtH, 0, 100, false);
    Value cut;
    if (gfx::GetValue(root, (art + ".cut").c_str(), cut) && IsObject(cut))
        gfx::Invoke(root, (art + ".pic.setMask").c_str(), &cut, 1);
    gfx::ReleaseValue(cut);
    gfx::Call(root, art + ".pic.img.loadMovie", {S(kBoxArt[g_art])});
    g_artFrames = 0;
}

// Pictures load on their own; until (and unless) it is there the list keeps the plain box.
void PollArt(void* root) {
    if (g_art < 0) return;
    double w = 0;
    if (Num(root, kList + ".art.pic.img._width", w) && w > 1) {
        const bool whole = w > 1000 && w < 1050;  // another size (a texture pack): the cut would be wrong
        if (whole) {
            Show(root, kList + ".art", true);
            Show(root, kList + ".bg", false);
        }
        Log(std::format("the list's box: {} ({:.0f} px wide){}", kBoxArt[g_art], w, whole ? "" : ", not used"));
        g_art = -1;
    } else if (++g_artFrames > kArtFrames) {
        if (++g_art < static_cast<int>(std::size(kBoxArt))) return LoadArt(root);
        Log("the list's box: the game's art did not load; plain box kept");
        g_art = -1;
    }
}

std::string Row(int i) { return kList + ".row" + std::to_string(i); }

bool Build(void* root) {
    bool ok = Field(root, kPage, "ds2fixBonusName", 16301, kBonusX, kBonusY, kBonusRight - kBonusX, kFontSmall,
                    kBonusSize, kNameColor, "left") &&
              Field(root, kPage, "ds2fixBonusValue", 16302, kBonusX, kBonusY, kBonusRight - kBonusX, kFontSmall,
                    kBonusSize, kValueColor, "right");
    if (!ok) return false;
    Show(root, kName, false);
    Show(root, kValue, false);

    Clip(root, kPage, "ds2fixStones", 16300);
    double probe = 0;
    if (!Num(root, kList + "._x", probe)) return false;
    Show(root, kList, false);
    Set(root, kList + "._x", kListX);
    Set(root, kList + "._y", kListY);
    Clip(root, kList, "bg", 1);
    Fill(root, kList + ".bg", kListW, kListH, 0x000000, 100, true);
    g_art = 0;
    LoadArt(root);
    if (!Field(root, kList, "title", 3, kTitleX, kTitleY, kListW - 2 * kTitleX, kFontLarge, kTitleSize, kTitleColor, "left"))
        return false;
    Text(root, kList + ".title", kPrompt, kTitleSize, kListW - 2 * kTitleX);
    double widest = 0;
    for (int i = 0; i < st::kCombos; ++i) {
        const st::Combo& c = st::kTable[i];
        Clip(root, kList, "row" + std::to_string(i), 10 + i);
        const std::string row = Row(i);
        Set(root, row + "._y", kRowsY + kRowH * i);
        Clip(root, row, "mark", 1);
        Set(root, row + ".mark._x", kMarkX);  // beside the stones: their art has a black ground
        Fill(root, row + ".mark", kValueRight + 6 - kMarkX, kRowH - 1.5, 0x5A3C9C, 60, false);
        Show(root, row + ".mark", false);
        for (int k = 0; k < st::kSlots; ++k) {
            const std::string icon = "s" + std::to_string(k), path = row + "." + icon;
            Clip(root, row, icon, 2 + k);
            Set(root, path + "._x", kTitleX + kIconStep * k);
            Set(root, path + "._y", (kRowH - 1 - kIconSize) / 2);
            Set(root, path + "._xscale", kIconSize / kIconArt * 100);
            Set(root, path + "._yscale", kIconSize / kIconArt * 100);
            Clip(root, path, "img", 1);
            gfx::Call(root, path + ".img.loadMovie", {S(st::IconOf(st::StoneAt(c, k)))});
        }
        if (!Field(root, row, "name", 8, kNameX, 1, kValueRight - kNameX, kFontSmall, kRowSize, kNameColor, "left") ||
            !Field(root, row, "value", 9, kNameX, 1, kValueRight - kNameX, kFontSmall, kRowSize, kValueColor, "right"))
            return false;
        double v = Text(root, row + ".value", c.value, kRowSize, 80);
        widest = std::max(widest, Text(root, row + ".name", rename::Translate(c.label).c_str(), kRowSize, kValueRight - kNameX - v - 14));
    }
    Log(std::format("window set up (longest name {:.0f} of {:.0f} units)", widest, kValueRight - kNameX));
    return widest > 1;  // no text at all: the font isn't there
}

st::Placed ReadPlaced(void* root) {
    st::Placed p;
    for (int i = 0; i < st::kSlots; ++i) {
        std::string image;
        if (!gfx::GetString(root, ("_root.g_StoneSlots." + std::to_string(i) + ".data.image").c_str(), image)) continue;
        int s = st::StoneOf(image);
        if (s >= 0) ++p.count[s];
    }
    return p;
}

// What the player reads, back from the movie (test sessions check this line).
std::string Shown(void* root) {
    std::string name, value;
    gfx::GetString(root, (kName + ".text").c_str(), name);
    gfx::GetString(root, (kValue + ".text").c_str(), value);
    return name + " " + value;
}

void Update(void* root, const st::Placed& p) {
    const int result = st::Result(p);
    if (result >= 0) {
        const st::Combo& c = st::kTable[result];
        double v = Text(root, kValue, c.value, kBonusSize, 80);
        Text(root, kName, rename::Translate(c.label).c_str(), kBonusSize, kBonusRight - kBonusX - v - 12);
    }
    Show(root, kName, result >= 0);
    Show(root, kValue, result >= 0);
    for (int i = 0; i < st::kCombos; ++i) {
        Set(root, Row(i) + "._alpha", st::Reachable(st::kTable[i], p) ? 100 : kDimAlpha);
        Show(root, Row(i) + ".mark", i == result);
    }
    if (result >= 0)
        Log(std::format("{} red, {} blue, {} yellow placed: {}", p.count[st::kPower], p.count[st::kMystic],
                        p.count[st::kResistance], Shown(root)));
}

void SetOpen(void* root, bool open) {
    g_open = open;
    Show(root, kList, open);
    gfx::Call(root, "_root.PlaySound", {Value::Bool(true), S(open ? "UI_info_window_opens" : "UI_info_window_closes")});
    Log(open ? "list of combinations opened" : "list of combinations closed");
}

void Draw(void* root) {
    std::string url;
    if (!gfx::GetString(root, "_root._url", url)) return;
    std::transform(url.begin(), url.end(), url.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (url.find("blackrootmenu") == std::string::npos) return;
    double probe = 0;
    bool built = Num(root, kList + "._x", probe);
    if (!built) {
        if (g_failed || !Num(root, kPage + ".m_Stones.m_Stone1._x", probe)) return;  // the page isn't there yet
        if (!Build(root)) {
            g_failed = true;
            Show(root, kList, false);
            Log("the window could not be set up; it stays as the game's");
            return;
        }
        Set(root, kPage + ".m_Button1._y", kButtonY);
        g_drawnValid = false;
    }
    if (g_failed) return;
    PollArt(root);
    if (g_toggle.exchange(false) && (g_open || g_prompt)) SetOpen(root, !g_open);
    const st::Placed p = ReadPlaced(root);
    if (g_drawnValid && p == g_drawn) return;
    g_drawn = p;
    g_drawnValid = true;
    Update(root, p);
}

bool SafeDraw(void* root) {
    __try {
        Draw(root);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnDraw(void* root) {
    if (!g_window || g_failed || GetCurrentThreadId() != g_gameThread.load(std::memory_order_relaxed)) return;
    if (!SafeDraw(root)) {
        g_failed = true;
        logger::Write("Stones: exception in Blackroot's window; left as the game's until it is opened again");
    }
}

// Game thread, start of every frame.
void Tick() {
    g_gameThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    void* active = gamestate::ActiveWindowNow();
    const char* name = gamestate::WindowName(active);
    void* window = name && _stricmp(name, kWindow) == 0 ? active : nullptr;
    if (window != g_window) {
        g_window = window;
        g_open = g_failed = g_drawnValid = false;
        g_toggle.store(false);
    }
    g_front.store(window && !gamestate::OverlayWindowNow(), std::memory_order_relaxed);
}

// The window's prompts (see the top of the file). The Accept prompt comes first in each round and tells which it is.
bool OnExternal(void*, const char* method, Value* a, unsigned n) {
    if (n < 4 || std::strcmp(method, "A") != 0) return false;
    const char *target = a[0].Str(), *fn = a[1].Str(), *slot = a[2].Str(), *label = a[3].Str();
    if (!target || !fn || !slot || std::strcmp(fn, "updateNavigationButton") != 0 || std::strcmp(target, "parent") != 0)
        return false;
    if (std::strcmp(slot, "accept") == 0) {
        g_prompt = label && st::WantsPrompt(label);
        return false;
    }
    if (std::strcmp(slot, "context2") != 0 || !g_prompt) return false;
    Value args[5] = {S("parent"), S("updateNavigationButton"), S("context2"), S(kPrompt), Value::Bool(true)};
    return gfx::CallGame("A", args, 5);  // in place of the window's empty one
}

bool Listening() { return g_front.load(std::memory_order_relaxed) && input::IsGameActive(); }

void OnKey(RAWKEYBOARD& k) {  // window thread
    static bool down = false;
    if (k.VKey != VK_TAB) return;
    const bool press = !(k.Flags & RI_KEY_BREAK), fresh = press && !down;
    down = press;
    if (fresh && Listening() && !input::KeyDown(VK_MENU) && !input::TextEntry()) g_toggle.store(true);
}

void OnPad(DWORD user, WORD& buttons) {
    static WORD last[XUSER_MAX_COUNT] = {};
    if (user >= XUSER_MAX_COUNT) return;
    const bool fresh = (buttons & XINPUT_GAMEPAD_Y) && !(last[user] & XINPUT_GAMEPAD_Y);
    last[user] = buttons;
    if (fresh && Listening()) g_toggle.store(true);
}
}  // namespace

void Install() {
    if (!gfx::Install() || !gfx::InstallExternal()) {
        logger::Write("Stones: not installed (no Scaleform hook)");
        return;
    }
    framelimiter::AddTickListener(&Tick);
    hud::AddDrawListener(&OnDraw);
    gfx::AddExternalFilter(&OnExternal);
    input::AddKeyFilter(&OnKey);
    input::AddPadFilter(&OnPad);
    logger::Write("Stones: installed (bonus and list of combinations in Blackroot's window)");
}
}  // namespace fixes::stonetable
