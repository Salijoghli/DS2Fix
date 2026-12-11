// The last 30 s before a problem report (see recent.h; decisions in recentlogic.h).
#include "diag/recent.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <format>
#include <mutex>
#include <string>

#include "accessinputlogic.h"
#include "config.h"
#include "fixes/devtools.h"
#include "fixes/framelimiter.h"
#include "fixes/gamestate.h"
#include "fixes/gearscroll.h"
#include "fixes/keybinds.h"
#include "fixes/padbinds.h"
#include "input.h"
#include "menu/menu.h"
#include "padbindslogic.h"
#include "recentlogic.h"
#include "timing.h"

namespace diag::recent {
namespace {
namespace rl = recentlogic;
namespace pr = accessinput::padremap;

std::mutex g_mx;  // the ring: game thread pushes, the report's worker thread reads
rl::Ring g_ring;

// Game thread state (last seen).
uint32_t g_serial = 0;
uint32_t g_keyPrev[256] = {}, g_padPrev[18] = {};
long g_wheelPrev = 0;
bool g_f2 = false, g_loading = false;
double g_loadStart = 0;
char g_reason[128] = "";
char g_move[96] = "";
int g_gearSlot = -3;  // -3 = not seen yet
double g_nextGear = 0, g_nextWhere = 0;
std::string g_world, g_area;
std::vector<std::string> g_equipped;
bool g_equipKnown = false;
// Cost: the tick and NoteMove.
std::atomic<uint64_t> g_frames{0};
std::atomic<double> g_sec{0};
uint64_t g_perfFrames = 0;
double g_perfSec = 0;

void Push(double t, rl::Kind k, std::string_view text) {
    std::lock_guard lock(g_mx);
    g_ring.Push(t, k, text);
}

std::string KeyText(int vk) {
    switch (vk) {
        case VK_LBUTTON: return "left mouse";
        case VK_RBUTTON: return "right mouse";
        case VK_MBUTTON: return "middle mouse";
        case VK_XBUTTON1: return "mouse 4";
        case VK_XBUTTON2: return "mouse 5";
        case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return "Shift";
        case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return "Ctrl";
        case VK_MENU: case VK_LMENU: case VK_RMENU: return "Alt";
    }
    std::wstring w = config::KeyName(vk);
    std::string s;
    for (wchar_t c : w) s += c < 0x80 ? static_cast<char>(c) : '?';
    return s;
}

void KeyPress(double now, int vk, bool gameplay) {
    int cmds[4] = {}, n = 0;
    if (gameplay) {
        int device = 1, key = vk;
        if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON)
            device = 2, key = vk == VK_LBUTTON ? 0x14 : vk == VK_RBUTTON ? 0x15 : 0x16;
        n = fixes::keybinds::CommandsOn(device, key, 0, cmds, 4);
        if (n < 0) n = 0;
    }
    Push(now, rl::Kind::Input, rl::PressText(KeyText(vk), cmds, n) + (gameplay ? "" : " (in a menu)"));
}

void PadPress(double now, int index, bool gameplay) {
    int b = index == 16 ? pr::LT : index == 17 ? pr::RT : -1;
    for (int i = 0; b < 0 && i < pr::kCount; ++i)
        if (pr::kBits[i] == (1u << index)) b = i;
    if (b < 0) return;
    std::string text = std::string("pad ") + pr::kValueNames[b];
    if (gameplay) {
        int a = padbinds::ActionOn(fixes::padbinds::Current(), b);
        if (a >= 0) text += std::string(" (") + padbinds::kInfo[a].label + ")";
    } else {
        text += " (in a menu)";
    }
    Push(now, rl::Kind::Input, text);
}

void Inputs(double now) {
    uint32_t serial = input::PressSerial();
    long wheel = input::WheelTotal();
    // Keys typed into a text field (weapon names, the report note) and anything meant for the F2 menu or a DS2Fix
    // prompt (input blocked) are left out; the counts are still taken so they don't show up later.
    const bool skip = input::TextEntry() || input::Blocked() || menu::IsOpen();
    const bool gameplay = fixes::gamestate::InGameplay();
    if (wheel != g_wheelPrev) {
        if (!skip) Push(now, rl::Kind::Input, wheel > g_wheelPrev ? "wheel up" : "wheel down");
        g_wheelPrev = wheel;
    }
    if (serial == g_serial) return;
    g_serial = serial;
    for (int vk = 1; vk < 256; ++vk) {
        uint32_t p = input::KeyPresses(vk).presses;
        if (p == g_keyPrev[vk]) continue;
        g_keyPrev[vk] = p;
        if (!skip) KeyPress(now, vk, gameplay);
    }
    for (int i = 0; i < 18; ++i) {
        uint32_t p = input::PadPresses(i).presses;
        if (p == g_padPrev[i]) continue;
        g_padPrev[i] = p;
        if (!skip) PadPress(now, i, gameplay);
    }
}

void Screens(double now) {
    bool f2 = menu::IsOpen();
    if (f2 != g_f2) Push(now, rl::Kind::Menu, f2 ? "F2 menu opened" : "F2 menu closed"), g_f2 = f2;
    bool loading = fixes::framelimiter::Loading();
    if (loading != g_loading) {
        if (loading) Push(now, rl::Kind::Load, "loading screen"), g_loadStart = now;
        else Push(now, rl::Kind::Load, std::format("loading done after {:.1f} s", now - g_loadStart));
        g_loading = loading;
    }
    const char* r = fixes::gamestate::Reason();
    if (r && std::strncmp(r, g_reason, sizeof g_reason - 1) != 0) {
        strncpy_s(g_reason, r, _TRUNCATE);
        if (std::strcmp(r, "loading") != 0) Push(now, rl::Kind::Screen, *r ? r : "gameplay");
    }
}

void Gear(double now) {
    if (now >= g_nextGear && fixes::gamestate::InGameplay()) {
        g_nextGear = now + 0.25;
        int slot = fixes::gearscroll::ActiveRadialSlot();
        if (slot != -2 && slot != g_gearSlot) {
            Push(now, rl::Kind::Gear, std::string("selected ") + rl::GearSlotName(slot));
            g_gearSlot = slot;
        }
    }
    if (now < g_nextWhere) return;
    g_nextWhere = now + 1.0;
    auto w = fixes::devtools::WhereNow();
    if (!w.ok) return;
    if (w.world != g_world) {
        Push(now, rl::Kind::World, "world " + w.world + (w.mapArea.empty() ? "" : ", area " + w.mapArea));
        g_world = w.world, g_area = w.mapArea;
    } else if (w.mapArea != g_area && !w.mapArea.empty()) {
        Push(now, rl::Kind::World, "area " + w.mapArea);
        g_area = w.mapArea;
    }
    if (g_equipKnown)
        for (auto& c : rl::EquipChanges(g_equipped, w.equipped)) Push(now, rl::Kind::Gear, "equipped " + c);
    g_equipped = std::move(w.equipped);
    g_equipKnown = true;
}

void OnTick() {
    double t0 = timing::Seconds();
    Inputs(t0);
    Screens(t0);
    Gear(t0);
    g_sec.store(g_sec.load(std::memory_order_relaxed) + (timing::Seconds() - t0), std::memory_order_relaxed);
    g_frames.fetch_add(1, std::memory_order_relaxed);
}
}  // namespace

void Install() {
    g_serial = input::PressSerial();
    for (int vk = 0; vk < 256; ++vk) g_keyPrev[vk] = input::KeyPresses(vk).presses;
    for (int i = 0; i < 18; ++i) g_padPrev[i] = input::PadPresses(i).presses;
    g_wheelPrev = input::WheelTotal();
    fixes::framelimiter::AddTickListener(&OnTick);
}

void NoteMove(const char* state) {
    if (!state || !*state || std::strncmp(state, g_move, sizeof g_move - 1) == 0) return;
    double t0 = timing::Seconds();
    strncpy_s(g_move, state, _TRUNCATE);
    Push(t0, rl::Kind::Move, state);
    g_sec.store(g_sec.load(std::memory_order_relaxed) + (timing::Seconds() - t0), std::memory_order_relaxed);
}

std::vector<std::string> ReportLines(double until) {
    double now = until >= 0 ? until : timing::Seconds();
    std::lock_guard lock(g_mx);
    return g_ring.Lines(now);
}

std::string CostText() {
    uint64_t n = g_frames.load();
    return n ? std::format("{:.1f} us per frame over {} frames", g_sec.load() * 1e6 / static_cast<double>(n), n)
             : std::string("not run");
}

std::string PerfText() {
    uint64_t n = g_frames.load();
    double s = g_sec.load();
    uint64_t dn = n - g_perfFrames;
    double ds = s - g_perfSec;
    g_perfFrames = n, g_perfSec = s;
    return dn ? std::format("ring {:.2f} us", ds * 1e6 / static_cast<double>(dn)) : std::string("ring not run");
}
}  // namespace diag::recent
