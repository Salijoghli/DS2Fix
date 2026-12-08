// Sound captions ([Captions] Enabled / Size, off by default).
//
// Every sound the game makes is a Wwise event it posts by name; fixes::audio's PostEvent hook hands each event that
// started (playing ID != 0) to OnEvent here, with the Wwise game object that plays it (the emitter). OnEvent looks the
// name up in captionlogic::kRules (a short curated table: health, quest, pickup, puzzle and enemy warning sounds).
// For a match whose sound has a place (puzzles, the world, enemies), the side it comes from is worked out from the
// emitter's position and the listener's (AK::SoundEngine::Query::GetPosition / GetListenerPosition, exported by the
// exe, called by name; listener 0, the one the game moves with the camera): left, right or behind, or nothing for a
// sound ahead (or a 2D sound). The caption goes on a board of at most four lines (captionlogic::Board: the same caption
// again refreshes its line) that the DS2Fix overlay draws at the bottom centre of the screen (menu.cpp, render thread):
// white text on a dark box, "<" / ">" and the box moved a little toward that side for left / right, "(behind)" for
// behind. Lines hold 2.5 s and fade out over half a second. Size scales the text (75 to 250 %).
//
// Log: each rule's first caption (text, event, side); "Captions: on / off" when the setting changes. Test aid: with
// captions on, the first 50 distinct event names heard while fighting are kept, and if two minutes of fighting go by
// without any caption they are logged ("Captions: no caption in 2 min of fighting; events heard: ..."), so the rules
// can be fixed from the names the game really posts (captionlogic::FightNames).
//
// Threads: OnEvent runs on whatever thread posts the event (mostly the game thread, somewhere inside the game's sound
// code) and only queues the match; the frame tick (game thread, outside the sound code) asks Wwise for the positions,
// since the Query calls take Wwise's main lock, which its audio thread holds while it calls back into the game. The
// queue and the board are behind a mutex.
#include "fixes/captions.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_set>

#include <imgui.h>

#include "captionlogic.h"
#include "config.h"
#include "fixes/audio.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "log.h"
#include "timing.h"

namespace fixes::captions {
namespace {
namespace cl = captionlogic;

// AK::SoundEngine::Query::GetPosition(AkGameObjectID, AkSoundPosition&) and GetListenerPosition(AkUInt32,
// AkListenerPosition&), exported by the exe. This Wwise (2014) has AkSoundPosition = {Position, Orientation} and
// AkListenerPosition = {OrientationFront, OrientationTop, Position}, three floats each. AK_Success = 1.
using GetPosition_t = int(__fastcall*)(uint64_t obj, float* pos);
using GetListener_t = int(__fastcall*)(uint32_t index, float* pos);
GetPosition_t g_getPosition = nullptr;
GetListener_t g_getListener = nullptr;

std::atomic<bool> g_enabled{false}, g_log{false};
std::atomic<float> g_size{1.0f};
std::mutex g_mutex;
cl::Board g_board;  // g_mutex
std::atomic<bool> g_any{false};  // lines on the board (Active without the lock)
struct Pending {
    const cl::Rule* rule;
    uint64_t obj;
    char event[64];
};
Pending g_pending[16];  // g_mutex: matches waiting for the tick
int g_pendingN = 0;
std::atomic<bool> g_anyPending{false};
std::mutex g_logMutex;
std::unordered_set<std::string> g_logged;  // g_logMutex
bool g_ruleLogged[std::size(cl::kRules)] = {};  // game thread
cl::FightNames g_fight;                         // g_mutex
cl::Cooldowns g_cooldowns;                      // g_mutex (repeating sounds, Rule::cooldown)

cl::Side SideOfSafe(uint64_t obj) {
    if (!g_getPosition || !g_getListener) return cl::Side::None;
    float s[6] = {}, l[9] = {};
    __try {
        if (g_getPosition(obj, s) != 1 || g_getListener(0, l) != 1) return cl::Side::None;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return cl::Side::None;
    }
    return cl::SideOf(cl::Vec{l[0], l[1], l[2]}, cl::Vec{l[3], l[4], l[5]}, cl::Vec{l[6], l[7], l[8]},
                      cl::Vec{s[0], s[1], s[2]});
}

void LogName(const char* name) {
    std::lock_guard lock(g_logMutex);
    if (g_logged.size() >= 4000 || !g_logged.insert(name).second) return;
    logger::Info("Captions: event '{}'{}", name, cl::Match(name) ? " (has a caption)" : "");
}

void OnEvent(const char* name, uint32_t, uint64_t obj) {
    if (g_log.load(std::memory_order_relaxed)) LogName(name);
    if (!g_enabled.load(std::memory_order_relaxed)) return;
    const cl::Rule* r = cl::Match(name);
    std::lock_guard lock(g_mutex);
    g_fight.Event(name, r != nullptr, timing::Seconds());
    if (!r) return;
    if (g_pendingN == static_cast<int>(std::size(g_pending))) return;  // a burst: the rest of this frame's go
    Pending& p = g_pending[g_pendingN++];
    p.rule = r;
    p.obj = obj;
    strncpy_s(p.event, name, _TRUNCATE);
    g_anyPending = true;
}

const char* SideName(cl::Side s) {
    return s == cl::Side::Left ? "left" : s == cl::Side::Right ? "right" : s == cl::Side::Behind ? "behind" : "ahead / no place";
}

// Test aid (see the top): two minutes of fighting without a caption log the names heard.
void FightTick(double now) {
    static double last = 0;
    double dt = last > 0 ? now - last : 0;
    last = now;
    if (dt > 0.5) dt = 0.5;  // a load or a pause in the ticks
    std::string list;
    {
        std::lock_guard lock(g_mutex);
        if (!g_fight.Tick(dt, now, gamestate::InGameplay())) return;
        for (int i = 0; i < g_fight.n; ++i) list += (i ? ", " : "") + g_fight.names[i];
    }
    logger::Info("Captions: no caption in {:.0f} s of fighting; {} distinct events heard in the fights: {}",
                 cl::FightNames::kFightSeconds, std::count(list.begin(), list.end(), ',') + (list.empty() ? 0 : 1),
                 list.empty() ? "(none)" : list);
}

// Frame tick (game thread): the queued matches go on the board, with their side.
void OnTick() {
    if (g_enabled.load(std::memory_order_relaxed)) FightTick(timing::Seconds());
    if (!g_anyPending.load(std::memory_order_relaxed)) return;
    Pending p[std::size(g_pending)];
    int n = 0;
    {
        std::lock_guard lock(g_mutex);
        n = g_pendingN;
        for (int i = 0; i < n; ++i) p[i] = g_pending[i];
        g_pendingN = 0;
        g_anyPending = false;
    }
    cl::Side side[std::size(g_pending)];
    for (int i = 0; i < n; ++i) {
        side[i] = p[i].rule->group == cl::Group::Ui ? cl::Side::None : SideOfSafe(p[i].obj);
        size_t k = static_cast<size_t>(p[i].rule - cl::kRules);
        if (k < std::size(g_ruleLogged) && !g_ruleLogged[k]) {  // each rule's first caption
            g_ruleLogged[k] = true;
            logger::Info("Captions: '{}' for event '{}' ({}); further ones of this rule not logged", p[i].rule->text,
                         p[i].event, SideName(side[i]));
        }
    }
    double now = timing::Seconds();
    std::lock_guard lock(g_mutex);
    if (!g_enabled.load()) return;
    for (int i = 0; i < n; ++i)
        if (g_cooldowns.Allow(p[i].rule, side[i], now)) g_board.Add(p[i].rule->text, side[i], now);
    g_any = g_board.n > 0;
}

void UpdateWatcher() {
    bool on = g_enabled.load() || g_log.load();
    audio::SetCaptionWatcher(on ? &OnEvent : nullptr);
}
}  // namespace

void Install() {
    if (!kAvailable) {
        logger::Info("Captions: not installed: being redesigned, disabled for now ([Captions] in DS2Fix.ini is ignored)");
        return;
    }
    HMODULE exe = GetModuleHandleW(nullptr);
    g_getPosition = reinterpret_cast<GetPosition_t>(
        GetProcAddress(exe, "?GetPosition@Query@SoundEngine@AK@@YA?AW4AKRESULT@@_KAEAUAkSoundPosition@@@Z"));
    g_getListener = reinterpret_cast<GetListener_t>(
        GetProcAddress(exe, "?GetListenerPosition@Query@SoundEngine@AK@@YA?AW4AKRESULT@@KAEAUAkListenerPosition@@@Z"));
    Reload();
    framelimiter::AddTickListener(&OnTick);
    logger::Info("Captions: {} (sound events {}, sound positions {})", g_enabled ? "on" : "off",
                 audio::PostHooked() ? "watched" : "NOT watched (no captions)",
                 g_getPosition && g_getListener ? "found" : "NOT found (no left / right)");
}

void Reload() {
    bool was = g_enabled.load();
    g_enabled = config::GetBool(L"Captions", L"Enabled", false);
    if (g_enabled != was) {
        logger::Info("Captions: {}", g_enabled ? "on" : "off");
        std::lock_guard lock(g_mutex);
        g_fight = cl::FightNames{};
    }
    float size = config::GetFloat(L"Captions", L"Size", 100.0f);
    g_size = (size < 75 ? 75 : size > 250 ? 250 : size) / 100.0f;
    if (!g_enabled) {
        std::lock_guard lock(g_mutex);
        g_board = cl::Board{};
        g_pendingN = 0;
        g_any = g_anyPending = false;
    }
    UpdateWatcher();
}

bool Active() { return g_any.load(std::memory_order_relaxed); }

void Draw() {
    cl::Board b;
    double now = timing::Seconds();
    {
        std::lock_guard lock(g_mutex);
        g_board.Expire(now);
        g_any = g_board.n > 0;
        b = g_board;
    }
    if (!b.n) return;
    auto& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImFont* font = ImGui::GetFont();
    float size = ImGui::GetFontSize() * 1.3f * g_size.load();
    float pad = size * 0.35f, gap = size * 0.25f;
    float bottom = io.DisplaySize.y * 0.78f;  // above the game's subtitles
    char text[96];
    for (int i = b.n - 1; i >= 0; --i) {
        const auto& l = b.lines[i];
        float a = cl::Board::Alpha(l, now);
        if (a <= 0) continue;
        if (l.side == cl::Side::Left) std::snprintf(text, sizeof text, "<  %s", l.text);
        else if (l.side == cl::Side::Right) std::snprintf(text, sizeof text, "%s  >", l.text);
        else if (l.side == cl::Side::Behind) std::snprintf(text, sizeof text, "%s (behind)", l.text);
        else std::snprintf(text, sizeof text, "%s", l.text);
        ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0, text);
        float cx = io.DisplaySize.x * 0.5f;
        if (l.side == cl::Side::Left) cx -= io.DisplaySize.x * 0.12f;
        if (l.side == cl::Side::Right) cx += io.DisplaySize.x * 0.12f;
        float y1 = bottom, y0 = y1 - ts.y - 2 * pad;
        ImVec2 p0(cx - ts.x * 0.5f - pad, y0), p1(cx + ts.x * 0.5f + pad, y1);
        dl->AddRectFilled(p0, p1, IM_COL32(0, 0, 0, static_cast<int>(170 * a)), pad * 0.6f);
        dl->AddText(font, size, ImVec2(p0.x + pad, p0.y + pad), IM_COL32(255, 255, 255, static_cast<int>(255 * a)), text);
        bottom = y0 - gap;
    }
}

bool LogEvents() { return g_log.load(); }

void SetLogEvents(bool on) {
    g_log = on;
    UpdateWatcher();
    logger::Info("Captions: sound event names {}", on ? "logged (once each)" : "no longer logged");
}
}  // namespace fixes::captions
