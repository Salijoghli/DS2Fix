// The book in front of the Soul Arbiter's Maze (window ui_arbiter/arbiterbookbase, movie ui_arbiter/ArbiterBook.swf).
//
// The movie: m_PageMC.m_Item1..10 are the levels the player has reached (m_List picks one, Accept starts there), beside
// them the maze's rules. The way through a level is only ever told by the scroll for it, once, when it is picked up.
//
// Added:
//   - a list of the way through all ten levels, to the stairs and to the secret room, and what the maze gives, over the
//     rules. A way is shown once its scroll is in the inventory (they stay there), "?" before that; opened and closed with a prompt of its own (Y, Tab, a click). The window's script sets only Accept and Back
//     and the movie does nothing with that key, so the three prompts are shown through navbar::SetPrompts;
//   - a fix for the game's marks: every row reads "Complete" and "Secret", finished or not. The row's code hides them
//     only if (m_Background != null), and the row has no part with that name. The data behind the rows is right
//     (m_ItemN.data.levelComplete / secretComplete), so it is applied here at every draw: each change of a row's look puts
//     fresh, visible texts in. The last level is never marked by the movie (it marks a level when the next one is
//     reached), so for it the flag of the Soul Arbiter's defeat counts.

#include "fixes/mazebook.h"

#include <windows.h>
#include <xinput.h>

#include <algorithm>
#include <atomic>
#include <format>
#include <string>

#include "fixes/cheats.h"
#include "fixes/foundry.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/hud.h"
#include "fixes/menutext.h"
#include "fixes/navbar.h"
#include "fixes/rename.h"
#include "gfx.h"
#include "gfxdraw.h"
#include "input.h"
#include "log.h"
#include "mazebooklogic.h"

namespace fixes::mazebook {
namespace {
namespace mz = ::mazebook;
using namespace gfxdraw;

constexpr const char* kWindow = "ui_arbiter/arbiterbookbase";
constexpr const char* kPrompt = "Directions";
const std::string kPage = "_root.m_PageMC";
const std::string kList = kPage + ".ds2fixMaze";
constexpr const char* kFont = "$MenuFontLarge";  // the only one the movie has

// Page coordinates (1280 x 720): over the movie's two boxes with the rules and the warning.
constexpr double kX = 672, kY = 129, kW = 544, kH = 480, kPad = 22, kRight = kW - 18;
constexpr double kTitleY = 10, kTitleSize = 25, kHeadY = 52, kRowsY = 80, kRowH = 35, kSize = 18, kMaxSize = 21;
constexpr double kWayX = 122, kSecretX = 254, kPrizeX = 386;
constexpr double kWhite = 0xFFFFFF, kGrey = 0x999999, kBlue = 0x9C94D0;

std::atomic<bool> g_front{false};   // the book is in front, no question over it
std::atomic<bool> g_toggle{false};  // Y / Tab pressed, for the next draw
std::atomic<DWORD> g_gameThread{0};
// Game thread.
void* g_window = nullptr;
bool g_open = false, g_failed = false, g_prompts = false, g_arbiterDone = false;
mz::Found g_found;  // read when the book opens
int g_marked = -1;  // the row that is marked in the list
std::string g_marks;
int g_logs = 0;

void Log(const std::string& line) {
    if (g_logs < 40) logger::Write("Maze: " + line);
    ++g_logs;
}

std::string Row(int i) { return kList + ".row" + std::to_string(i); }

bool Build(void* root) {
    const double size = std::min(kSize * menutext::TextScale(), kMaxSize);
    double probe = 0;
    Clip(root, kPage, "ds2fixMaze", 16300);
    if (!Num(root, kList + "._x", probe)) return false;
    Show(root, kList, false);
    Set(root, kList + "._x", kX);
    Set(root, kList + "._y", kY);
    Clip(root, kList, "bg", 1);
    Fill(root, kList + ".bg", kW, kH, 0x000000, 100, true);

    double widest = 0;
    int depth = 2;
    auto put = [&](const std::string& parent, const char* name, double x, double right, double y, double s, double color,
                   const std::string& text) {
        if (!Field(root, kPage + ".a", parent, name, depth++, x, y, right - x, kFont, s, color, "left")) return false;
        widest = std::max(widest, Text(root, parent + "." + name, text.c_str(), s, right - x - 6));
        return true;
    };
    if (!put(kList, "title", kPad, kRight, kTitleY, kTitleSize, kWhite, kPrompt) ||
        !put(kList, "found", kPrizeX, kRight, kTitleY + (kTitleSize - kSize) * 0.6, kSize, kGrey,
             std::format("Scrolls: {} / {}", g_found.Count(), 2 * mz::kLevels)) ||
        !put(kList, "way", kWayX, kSecretX, kHeadY, kSize, kGrey, "Stairs") ||
        !put(kList, "secret", kSecretX, kPrizeX, kHeadY, kSize, kGrey, rename::Translate("$UI.Arbiter.Secret")) ||
        !put(kList, "prize", kPrizeX, kRight, kHeadY, kSize, kGrey, "Reward"))
        return false;
    const mz::Letters letters =
        mz::LettersFrom(rename::Translate(mz::ScrollKey(0, false)), rename::Translate(mz::ScrollKey(0, true)));
    for (int i = 0; i <= mz::kLevels; ++i) {
        Clip(root, kList, "row" + std::to_string(i), 100 + i);
        const std::string row = Row(i);
        Set(root, row + "._y", kRowsY + kRowH * i);
        Clip(root, row, "mark", 1);
        Set(root, row + ".mark._x", kPad - 8);
        Fill(root, row + ".mark", kRight + 6 - (kPad - 8), kRowH - 2, 0x5A3C9C, 60, false);
        Show(root, row + ".mark", false);
        const double y = (kRowH - 2) / 2 - 2 - size * 0.58;
        if (i == mz::kLevels) {
            const std::string prizes = rename::Translate(mz::kArbiterPrizes[0]) + ", " + rename::Translate(mz::kArbiterPrizes[1]);
            if (!put(row, "level", kPad, kSecretX - 100, y, size, kGrey, "Soul Arbiter") ||
                !put(row, "prize", kSecretX - 100, kRight, y, size, kBlue, prizes))
                return false;
            break;
        }
        const mz::Level& l = mz::kTable[i];
        const std::string way = g_found.have[i][0] ? mz::Directions(l.way, letters) : mz::kUnknown;
        const std::string secret = g_found.have[i][1] ? mz::Directions(l.secret, letters) : mz::kUnknown;
        const std::string prize = l.prize ? rename::Translate(l.prize) : "Large chest";
        if (!put(row, "level", kPad, kWayX, y, size, kGrey, rename::Translate("$UI.Arbiter.Level" + std::to_string(i + 1))) ||
            !put(row, "way", kWayX, kSecretX, y, size, g_found.have[i][0] ? kWhite : kGrey, way) ||
            !put(row, "secret", kSecretX, kPrizeX, y, size, g_found.have[i][1] ? kWhite : kGrey, secret) ||
            !put(row, "prize", kPrizeX, kRight, y, size, l.prize ? kBlue : kGrey, prize))
            return false;
        Log(std::format("level {}: {} | {} | {}", i + 1, way, secret, prize));
    }
    return widest > 1;  // no text at all: the font isn't there
}

// The marks behind the rows, applied to the rows. Logged when they change.
void Marks(void* root) {
    std::string marks;
    for (int i = 1; i <= mz::kLevels; ++i) {
        const std::string item = kPage + ".m_Item" + std::to_string(i);
        double complete = 0, secret = 0;
        if (!Num(root, item + ".data.levelComplete", complete) || !Num(root, item + ".data.secretComplete", secret)) continue;
        if (i == mz::kLevels && g_arbiterDone) complete = 1;
        Show(root, item + ".m_LevelComplete", complete != 0);
        Show(root, item + ".m_SecretComplete", secret != 0);
        marks += std::format(" {}{}{}", i, complete != 0 ? "C" : "", secret != 0 ? "S" : "");
    }
    if (marks == g_marks) return;
    g_marks = marks;
    Log("levels (C complete, S secret found):" + marks);
}

void Draw(void* root) {
    std::string url;
    if (!gfx::GetString(root, "_root._url", url)) return;
    std::transform(url.begin(), url.end(), url.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (url.find("arbiterbook") == std::string::npos) return;
    Marks(root);
    double v = 0;
    if (!Num(root, kList + "._x", v)) {
        if (!Num(root, kPage + ".a._x", v)) return;  // the page isn't there yet
        if (!Build(root)) {
            g_failed = true;
            Show(root, kList, false);
            Log("the list could not be set up");
            return;
        }
        g_marked = -1;
    }
    if (g_toggle.exchange(false)) {
        g_open = !g_open;
        Show(root, kList, g_open);
        gfx::Call(root, "_root.PlaySound", {Value::Bool(true), S(g_open ? "UI_info_window_opens" : "UI_info_window_closes")});
        Log(g_open ? "directions opened" : "directions closed");
    }
    const int on = Num(root, kPage + ".m_List.selectedIndex", v) && v >= 0 && v < mz::kLevels ? static_cast<int>(v) : -1;
    if (on == g_marked) return;
    if (g_marked >= 0) Show(root, Row(g_marked) + ".mark", false);
    if (on >= 0) Show(root, Row(on) + ".mark", true);
    g_marked = on;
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
        logger::Write("Maze: exception in the maze's book; left as the game's until it is opened again");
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
        g_open = g_failed = false;
        g_marks.clear();
        g_toggle.store(false);
        for (int i = 0; window && i < 2 * mz::kLevels; ++i)
            g_found.have[i / 2][i % 2] = cheats::dev::Holds(mz::ScrollItem(i / 2, i % 2 != 0).c_str()) > 0;
        if (window) g_arbiterDone = foundry::SaveFlag("Z2_MD5", "Z2_MD5_Rm11_Enc_Complete") == "True";
    }
    const bool prompts = window && !g_failed;
    if (prompts != g_prompts) {
        g_prompts = prompts;
        if (prompts)
            navbar::SetPrompts({{"accept", "$UI.Nav.Accept", nullptr, VK_SPACE},
                                {"cancel", "$UI.Nav.Back", nullptr, VK_ESCAPE},
                                {"context2", kPrompt, nullptr, VK_TAB}});
        else
            navbar::ClearPrompts();
    }
    g_front.store(window && !gamestate::OverlayWindowNow(), std::memory_order_relaxed);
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
    if (!gfx::Install()) {
        logger::Write("Maze: not installed (no Scaleform hook)");
        return;
    }
    framelimiter::AddTickListener(&Tick);
    hud::AddDrawListener(&OnDraw);
    input::AddKeyFilter(&OnKey);
    input::AddPadFilter(&OnPad);
    logger::Write("Maze: installed (directions and marks in the Soul Arbiter's Maze book)");
}
}  // namespace fixes::mazebook
