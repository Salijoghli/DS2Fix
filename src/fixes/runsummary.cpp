// The run summary (see runsummary.h). The epilogue opens the window ui_hud/endcreditshandler after the credits, which asks its
// question a moment later (ngplus.cpp). The numbers are read as that window opens: answering Yes clears them.
//
// The box (movie genericpopup, layout in menu/native.cpp and popuplogic.h) keeps its frame, shade, font, sounds and Accept row.
// Its title and question are hidden and ours stand in their place, in a clip of our own with the movie's own text formats.
#include "fixes/runsummary.h"

#include <windows.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

#include "fixes/cheats.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "gfx.h"
#include "gfxdraw.h"
#include "log.h"
#include "ngpluslogic.h"
#include "runsummarylogic.h"
#include "timing.h"

namespace fixes::runsummary {
namespace {
using namespace gfxdraw;
const std::string kPage = "_root.m_PageMC", kClip = kPage + ".ds2fixSummary";
constexpr const char* kFont = "$MenuFontLarge";  // the only one in this movie
constexpr double kNoKeys = 0.7;
// Page coordinates: the frame's middle is x 642, the question starts at y 247; six rows and Accept fill the frame at its own size.
constexpr double kX = 400, kWidth = 484, kTitleY = 175, kTitleSize = 35, kRowsY = 243, kRowStep = 30, kRowSize = 20;
constexpr double kAcceptY = 433;

bool g_windowUp = false, g_wanted = false;
runsummarylogic::Run g_run;
void* g_root = nullptr;  // the box with the summary
double g_mode = 0, g_at = 0;
std::atomic<bool> g_active{false};

bool ReadTracker(uint8_t (&out)[runsummarylogic::kTrackerBytes]) {
    auto* data = static_cast<char*>(cheats::PlayerDataObject());
    if (!data) return false;
    __try {
        const char* tracker = *reinterpret_cast<char**>(data + runsummarylogic::kTracker);
        if (!tracker) return false;
        std::memcpy(out, tracker, sizeof out);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void OnTick() {
    void* w = gamestate::ActiveWindowNow();
    const bool up = w && ngpluslogic::IsEndGameWindow(gamestate::WindowName(w));
    if (up == g_windowUp) return;
    g_windowUp = up;
    g_wanted = false;
    if (!up) {
        g_root = nullptr;
        g_active = false;
        return;
    }
    uint8_t raw[runsummarylogic::kTrackerBytes];
    if (!ReadTracker(raw)) {
        logger::Write("RunSummary: not shown, the game's statistics could not be read");
        return;
    }
    g_run = runsummarylogic::Read(raw);
    g_wanted = true;
    logger::Info("RunSummary: run {}: {} s, {} deaths, {} kills, best combo {}, {} kills with one attack, {} chests",
                 g_run.finished + 1, g_run.seconds, g_run.deaths, g_run.kills, g_run.combo, g_run.multiKill, g_run.chests);
}

void Texts(void* root, bool ours) {
    gfxdraw::Show(root, kPage + ".m_TitleText", !ours);
    gfxdraw::Show(root, kPage + ".m_MessageText", !ours);
    gfxdraw::Show(root, kClip, ours);
}
}  // namespace

void Install() { framelimiter::AddTickListener(&OnTick); }
bool Wanted() { return g_wanted; }
bool ShownIn(void* root) { return g_root && root == g_root; }
bool MayClose() { return timing::Seconds() - g_at > kNoKeys; }
bool Active() { return g_active; }

bool Show(void* root) {
    g_wanted = false;
    const std::string title = kPage + ".m_TitleText", message = kPage + ".m_MessageText";
    double titleColor = 0xFFFFFF, color = 0xFFFFFF;
    Num(root, title + ".textColor", titleColor);
    Num(root, message + ".textColor", color);
    Clip(root, kPage, "ds2fixSummary", 1100);
    if (!Field(root, title, kClip, "title", 1, kX, kTitleY, kWidth, kFont, kTitleSize, titleColor, "center")) {
        logger::Write("RunSummary: not shown, the game's box could not take the text");
        return false;
    }
    Text(root, kClip + ".title", runsummarylogic::Title(g_run).c_str(), kTitleSize, kWidth);
    double depth = 10, y = kRowsY;
    for (const auto& [name, value] : runsummarylogic::Rows(g_run)) {
        const std::string n = std::to_string(static_cast<int>(depth));
        Field(root, message, kClip, "name" + n, depth, kX, y, kWidth, kFont, kRowSize, color, "left");
        Field(root, message, kClip, "value" + n, depth + 1, kX, y, kWidth, kFont, kRowSize, 0xFFFFFF, "right");
        gfx::SetString(root, (kClip + ".name" + n + ".text").c_str(), name.c_str());
        gfx::SetString(root, (kClip + ".value" + n + ".text").c_str(), value.c_str());
        depth += 2;
        y += kRowStep;
    }
    gfx::GetNumber(root, "_root.g_SelectionMode", g_mode);
    gfx::Call(root, "_root.Callback_SetSelectionMode", {N(2)});  // Accept alone
    Set(root, kPage + ".m_Button1._y", kAcceptY);
    Texts(root, true);
    g_root = root;
    g_at = timing::Seconds();
    g_active = true;
    logger::Info("RunSummary: shown in the game's box (its own buttons: mode {:.0f})", g_mode);
    return true;
}

void Hide(void* root) {
    Texts(root, false);
    gfx::Call(root, "_root.Callback_SetSelectionMode", {N(g_mode)});
    g_root = nullptr;
    g_active = false;
    logger::Info("RunSummary: closed, the game's question is up");
}
}  // namespace fixes::runsummary
